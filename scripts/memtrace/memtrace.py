#!/usr/bin/env python3
"""memtrace - run CDROID demo apps in --auto-test under Xvfb and trend their memory.

The run directory is named after the start date (<root>/<YYYY-MM-DD>, a same-day
second run gets -2): a long audit runs for a day or more, so the date is the
natural handle. Charts sit flat in that directory so feh can flip through them:

    <outdir>/chart.png         the combined five-panel audit chart (refresh 600s)
    <outdir>/<app>.png         one trend chart per app (same refresh)
    <outdir>/<app>.csv         that app's samples (one row per --interval, 30s)
    <outdir>/logs/<app>.log    app stdout/stderr
    <outdir>/malloc/<app>.txt  the LD_PRELOAD shim's last in-use value
    <outdir>/events.log        start/exit/restart events
    <outdir>/meta.json         run parameters and restart counters

The five series mirror the memory audit: RSS / PSS / PrivateDirty come from
/proc/<pid>/smaps_rollup, VmData from /proc/<pid>/status, and InUse from
malloc_inuse.c - an LD_PRELOAD shim publishing mallinfo2().uordblks once a
second, because no /proc file exposes the allocator's own accounting.

Usage
  ./memtrace.py --hours 31                  # the long audit run (30s samples)
  ./memtrace.py --hours 0.1 --interval 5    # a shorter pipeline check
  ./memtrace.py --hours 0                   # run until Ctrl-C
"""
import argparse
import csv
import datetime
import fcntl
import json
import os
import shutil
import signal
import subprocess
import sys
import time


DEFAULT_APPS = ["deskclock", "preferencedemo", "printerdemo", "widgetsDemo", "weardemos"]

# Per-app window geometry the porting layer expects (AGENTS.md: preferencedemo
# and printerdemo pin SCREEN_SIZE; the rest take the porting default).
SCREEN_SIZES = {
    "preferencedemo": "1280*960",
    "printerdemo": "1280*960",
}

# key, legend label, colour, linestyle - the audit palette
SERIES = [
    ("rss", "RSS", "#1f77b4", "-"),
    ("pss", "PSS", "#ff7f0e", "-"),
    ("private_dirty", "PrivateDirty", "#2ca02c", "-"),
    ("vmdata", "VmData", "#e8b83a", "--"),
    ("inuse", "InUse", "#9467bd", "-"),
]
MB = 1024.0           # kB -> MB
MB_BYTES = 1048576.0  # bytes -> MB
CSV_COLUMNS = ["elapsed_h", "wall", "pid", "alive", "rss_mb", "pss_mb",
               "private_dirty_mb", "vmdata_mb", "inuse_mb"]


def log(msg):
    print(f"[memtrace {datetime.datetime.now().strftime('%H:%M:%S')}] {msg}", flush=True)


_PLT = None


def _pyplot():
    """matplotlib.pyplot on the Agg backend, or None when matplotlib is not
    installed: the sampler keeps collecting the CSVs, only the PNG charts are
    skipped (a test machine may have python3 without matplotlib)."""
    global _PLT
    if _PLT is None:
        try:
            import matplotlib
            matplotlib.use("Agg")
            import matplotlib.pyplot as plt
            _PLT = plt
        except ImportError:
            _PLT = False
            log("matplotlib not installed - charts disabled "
                "(apt install python3-matplotlib / pip3 install matplotlib)")
    return _PLT or None


def read_status(pid):
    """VmData (kB) from /proc/<pid>/status; {} when the process is gone."""
    try:
        out = {}
        with open(f"/proc/{pid}/status", "r") as f:
            for line in f:
                if line.startswith("VmData:"):
                    out["vmdata"] = int(line.split()[1])
                elif line.startswith("VmRSS:"):
                    out["rss"] = int(line.split()[1])
        return out
    except (OSError, ValueError):
        return {}


def read_smaps_rollup(pid):
    """Rss / Pss / Private_Dirty (kB) from smaps_rollup; {} when unavailable."""
    try:
        out = {}
        with open(f"/proc/{pid}/smaps_rollup", "r") as f:
            for line in f:
                k = line.split(":", 1)[0].strip()
                if k in ("Rss", "Pss", "Private_Dirty"):
                    out[k.lower()] = int(line.split()[1])
        return out
    except (OSError, ValueError, IndexError):
        return {}


def read_malloc_inuse(path):
    """The preload shim's last uordblks value, in bytes; None on race/absent."""
    for _ in range(2):
        try:
            with open(path, "r") as f:
                text = f.read().strip()
            if text:
                return int(text)
        except (OSError, ValueError):
            pass
        time.sleep(0.05)
    return None


def _repo_root():
    """The checkout root, resolved from how the tool was invoked:
    cwd = tree root, or cwd = a build dir under the tree (../scripts/memtrace),
    or the script's own location (absolute invocation from anywhere else)."""
    cwd = os.getcwd()
    if os.path.isfile(os.path.join(cwd, "scripts", "memtrace", "memtrace.py")):
        return cwd
    if os.path.isfile(os.path.join(cwd, "..", "scripts", "memtrace", "memtrace.py")):
        return os.path.dirname(cwd)
    return os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def _default_build_dir():
    """The build dir carrying the audit binaries: the invocation cwd when it is
    one (you may run from <tree>/outX64-XXX), else <repo>/outX64-Debug, else the
    first <repo>/out*/ that has them - no checkout or build name is assumed."""
    cwd = os.getcwd()
    if os.path.isfile(os.path.join(cwd, "apps", "deskclock", "deskclock")):
        return cwd
    root = _repo_root()
    candidates = [os.path.join(root, "outX64-Debug")]
    try:
        candidates += [os.path.join(root, d) for d in sorted(os.listdir(root))
                       if d.startswith("out") and os.path.isdir(os.path.join(root, d))]
    except OSError:
        pass
    for cand in candidates:
        if os.path.isfile(os.path.join(cand, "apps", "deskclock", "deskclock")):
            return cand
    return candidates[0]


def _default_outdir(root):
    """One directory per run date: a restart the same day reuses (and wipes) it,
    so a day never fragments into <date>-2, <date>-3, ..."""
    return os.path.join(root, datetime.datetime.now().strftime("%Y-%m-%d"))


class Runner:
    def __init__(self, args):
        self.args = args
        self.build_dir = os.path.abspath(os.path.expanduser(args.build_dir))
        self.outdir = os.path.abspath(os.path.expanduser(args.outdir or
            _default_outdir(os.path.expanduser("~/memtrace"))))
        self.app_names = args.apps.split(",") if args.apps else DEFAULT_APPS
        self.procs = {}       # app -> subprocess.Popen
        self.pids = {}        # app -> last known pid
        self.restarts = {a: 0 for a in self.app_names}
        self.events = []
        self.display = args.display
        self.xvfb = None
        self.stop = False
        self.started = time.time()

    # ---- environment plumbing -------------------------------------------------
    def _csv_path(self, app):
        # One flat file per app next to its chart: <outdir>/<app>.csv.
        return os.path.join(self.outdir, app + ".csv")

    def _lock_run_dir(self):
        """One runner per run directory: a duplicate started by a leftover
        supervisor would wipe this run's artifacts (it resets the same date dir)
        and both would look broken. The lock lives next to the directory so the
        reset cannot delete it, and is released when this process dies."""
        os.makedirs(os.path.dirname(self.outdir) or ".", exist_ok=True)
        self._lock_path = self.outdir.rstrip("/") + ".lock"
        self._lock_fd = open(self._lock_path, "a+")
        try:
            fcntl.flock(self._lock_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            try:
                self._lock_fd.seek(0)
                holder = self._lock_fd.read().strip()
            except OSError:
                holder = ""
            sys.exit(f"another memtrace already owns {self.outdir} "
                     f"(lock {self._lock_path}{', pid ' + holder if holder else ''})")
        self._lock_fd.seek(0)
        self._lock_fd.truncate()
        self._lock_fd.write(str(os.getpid()))
        self._lock_fd.flush()

    def prepare(self):
        self._lock_run_dir()
        self._reset_outdir()
        os.makedirs(self.outdir, exist_ok=True)
        os.makedirs(os.path.join(self.outdir, "logs"), exist_ok=True)
        os.makedirs(os.path.join(self.outdir, "malloc"), exist_ok=True)
        self.pidfile = os.path.join(self.outdir, "memtrace.pid")
        with open(self.pidfile, "w") as f:
            f.write(str(os.getpid()))

        missing = [a for a in self.app_names
                   if not os.path.isfile(self._binary(a))]
        if missing:
            sys.exit("missing binaries: " + ", ".join(missing)
                     + f" (build them in {self.build_dir})")

        self.display, self.xvfb = self._ensure_display()
        self.preload = self._build_shim()
        if self.preload is None:
            log("malloc-inuse shim unavailable - the run continues, InUse stays empty")

    def _reset_outdir(self):
        """A same-date restart takes the directory over: wipe the previous
        run's own artifacts. A directory that does not look like a memtrace run
        is left alone (refuse rather than delete someone else's files)."""
        if not os.path.isdir(self.outdir):
            return
        entries = os.listdir(self.outdir)
        own_names = {"meta.json", "memtrace.log", "memtrace.pid", "events.log",
                     "chart.png", "logs", "malloc", "bin", "xvfb.pid"}
        looks_ours = any(e in own_names or e.endswith((".csv", ".png"))
                         for e in entries)
        if entries and not looks_ours:
            sys.exit(f"--outdir {self.outdir} exists and does not look like a "
                     "memtrace run; refusing to overwrite it")
        for name in entries:
            # Never unlink the file this process writes its own log to: with
            # --detach the parent creates <outdir>/memtrace.log (and hands the
            # fd to this child) BEFORE prepare() runs, so deleting it here sends
            # every later message - including the crash traceback - into an
            # unlinked inode, i.e. the operator sees an empty log and a silent
            # exit.
            if name == "memtrace.log":
                continue
            path = os.path.join(self.outdir, name)
            if os.path.isdir(path):
                shutil.rmtree(path)
            else:
                os.remove(path)
        log(f"reusing {self.outdir} (previous same-date run cleared)")

    def _binary(self, app):
        return os.path.join(self.build_dir, "apps", app, app)

    def _display_socket(self, display):
        n = display.split(":")[-1].split(".")[0]
        return f"/tmp/.X11-unix/X{n}"

    @staticmethod
    def _display_alive(display):
        """Does an X server really answer on this display? A socket file alone
        is not enough: a crashed Xvfb leaves /tmp/.X11-unix/X<n> behind, and
        reusing that dead display makes every app die on startup."""
        try:
            import ctypes
            x11 = ctypes.CDLL("libX11.so.6")
            x11.XOpenDisplay.restype = ctypes.c_void_p
            x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
            x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
            dpy = x11.XOpenDisplay(display.encode())
            if not dpy:
                return False
            x11.XCloseDisplay(dpy)
            return True
        except OSError:
            pass
        # No libX11 to ask: a socket alone is the best we can do.
        n = display.split(":")[-1].split(".")[0]
        return os.path.exists(f"/tmp/.X11-unix/X{n}")

    def _ensure_display(self):
        """Return (display, xvfb_proc|None).

        Reuse a LIVE X server on the requested display; otherwise start our own
        Xvfb. A stale socket (crashed Xvfb) or a display owned by another live
        server is skipped in favour of the next free number, so one bad
        /tmp/.X11-unix entry can never make the audit fail to bring its apps
        up. The resolved display is what the apps get in DISPLAY."""
        requested = self.args.display
        try:
            base = int(requested.split(":")[1].split(".")[0])
        except (IndexError, ValueError):
            base = 62
        candidates = [requested] + [f":{n}" for n in range(base + 1, base + 60)]

        # 1) the requested display, when a server really answers there
        if self._display_alive(requested):
            log(f"reusing live X display {requested}")
            return requested, None

        # 2) get a dedicated display: start our own Xvfb on the first number that
        #    has no socket at all (a stale socket of a crashed server is skipped,
        #    never reused - that is what killed the apps on the test machine)
        if shutil.which("Xvfb") is not None:
            for display in candidates:
                if os.path.exists(self._display_socket(display)):
                    continue
                cmd = ["Xvfb", display, "-screen", "0", self.args.xvfb_size]
                log("starting " + " ".join(cmd))
                proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL,
                                        stderr=subprocess.DEVNULL)
                for _ in range(100):
                    if self._display_alive(display):
                        return display, proc
                    if proc.poll() is not None:
                        break
                    time.sleep(0.1)
                if proc.poll() is None:
                    proc.terminate()
                log(f"Xvfb {display} did not come alive; trying the next display")

        # 3) no Xvfb to start: share any live server rather than failing outright
        for display in candidates:
            if self._display_alive(display):
                log(f"no usable Xvfb; reusing live X display {display}")
                return display, None
        sys.exit("no Xvfb on PATH and no live X display found (install xvfb, or "
                 "point --display at a running server)")


    def _build_shim(self):
        """Compile the LD_PRELOAD shim. It is an optional metric: a toolchain
        without mallinfo2 (glibc < 2.33) or a missing gcc must not abort the
        whole audit, so failures are logged and InUse is simply left empty."""
        lib = os.path.join(self.outdir, "bin", "libmalloc_inuse.so")
        os.makedirs(os.path.dirname(lib), exist_ok=True)
        src = self.args.preload_source or os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                       "malloc_inuse.c")
        if os.path.isfile(lib):
            return lib
        cc = os.environ.get("CC", "gcc")
        cmd = [cc, "-O2", "-fPIC", "-shared", "-o", lib, src, "-lpthread"]
        log("building " + " ".join(cmd))
        try:
            res = subprocess.run(cmd, capture_output=True, text=True)
        except OSError as e:
            log(f"shim build failed ({e}); InUse disabled")
            return None
        if res.returncode != 0:
            tail = (res.stderr or res.stdout or "").strip().splitlines()[-8:]
            log("shim build failed; InUse disabled. compiler said:")
            for line in tail:
                log("  " + line)
            return None
        return lib

    # ---- app lifecycle --------------------------------------------------------
    def _app_env(self, app):
        env = dict(os.environ)
        env["DISPLAY"] = self.display
        if self.preload:
            env["LD_PRELOAD"] = (self.preload + ":" + env["LD_PRELOAD"]) \
                if env.get("LD_PRELOAD") else self.preload
            env["MALLOC_INUSE_OUT"] = os.path.join(self.outdir, "malloc", app + ".txt")
        else:
            env.pop("LD_PRELOAD", None)
            env.pop("MALLOC_INUSE_OUT", None)
        screen = self.args.screen_size if self.args.screen_size else SCREEN_SIZES.get(app)
        if screen:
            env["SCREEN_SIZE"] = screen
        else:
            env.pop("SCREEN_SIZE", None)
        return env

    def _launch(self, app):
        binary = self._binary(app)
        log_path = os.path.join(self.outdir, "logs", app + ".log")
        log(f"launching {app} (auto-test) log={os.path.basename(log_path)}")
        out = open(log_path, "ab", buffering=0)
        proc = subprocess.Popen([binary, "--auto-test"], cwd=self.build_dir,
                                env=self._app_env(app), stdout=out, stderr=subprocess.STDOUT,
                                start_new_session=True)
        self.procs[app] = proc
        self.pids[app] = proc.pid
        self._event(f"start {app} pid={proc.pid}")

    def _event(self, text):
        entry = f"{datetime.datetime.now().isoformat(timespec='seconds')} {text}"
        self.events.append(entry)
        with open(os.path.join(self.outdir, "events.log"), "a") as f:
            f.write(entry + "\n")

    def start_all(self):
        for app in self.app_names:
            self._launch(app)
            time.sleep(self.args.stagger)

    def _reap(self):
        """Restart apps that died (crash/exit), with a small backoff."""
        for app in list(self.procs):
            proc = self.procs[app]
            rc = proc.poll()
            if rc is None:
                continue
            self._event(f"exit {app} pid={proc.pid} rc={rc}")
            self.procs.pop(app, None)
            try:
                proc.stdout and proc.stdout.close()
            except Exception:
                pass
            if not self.args.restart or self.stop:
                continue
            if self.restarts[app] >= self.args.max_restarts:
                log(f"{app} exceeded --max-restarts ({self.args.max_restarts}); not restarting")
                continue
            self.restarts[app] += 1
            log(f"{app} exited rc={rc}; restart #{self.restarts[app]}")
            time.sleep(min(30, 5 * self.restarts[app]))
            if not self.stop:
                self._launch(app)

    # ---- sampling -------------------------------------------------------------
    def sample(self, elapsed_h):
        stamp = datetime.datetime.now().isoformat(timespec="seconds")
        for app in self.app_names:
            pid = self.pids.get(app)
            row = {"elapsed_h": f"{elapsed_h:.5f}", "wall": stamp, "app": app,
                   "pid": pid or "", "alive": 0,
                   "rss_mb": "", "pss_mb": "", "private_dirty_mb": "",
                   "vmdata_mb": "", "inuse_mb": ""}
            if pid and os.path.exists(f"/proc/{pid}"):
                st = read_status(pid)
                roll = read_smaps_rollup(pid)
                rss = roll.get("rss", st.get("rss"))
                if rss is not None:
                    row["rss_mb"] = f"{rss / MB:.3f}"
                if "pss" in roll:
                    row["pss_mb"] = f"{roll['pss'] / MB:.3f}"
                if "private_dirty" in roll:
                    row["private_dirty_mb"] = f"{roll['private_dirty'] / MB:.3f}"
                if "vmdata" in st:
                    row["vmdata_mb"] = f"{st['vmdata'] / MB:.3f}"
                inuse = read_malloc_inuse(os.path.join(self.outdir, "malloc", app + ".txt"))
                if inuse is not None:
                    row["inuse_mb"] = f"{inuse / MB_BYTES:.3f}"
                row["alive"] = 1
            path = self._csv_path(app)
            new_file = not os.path.exists(path)
            with open(path, "a", newline="") as f:
                w = csv.DictWriter(f, fieldnames=CSV_COLUMNS)
                if new_file:
                    w.writeheader()
                w.writerow({k: row[k] for k in CSV_COLUMNS})

    # ---- charts ---------------------------------------------------------------
    def _commit(self):
        if self.args.commit:
            return self.args.commit
        try:
            return subprocess.check_output(["git", "-C", self.build_dir, "rev-parse",
                                            "--short", "HEAD"], text=True,
                                           stderr=subprocess.DEVNULL).strip()
        except Exception:
            return "unknown"

    def _load(self):
        """series[app][key] = (hours[], MB[]); also the widest x span."""
        series = {a: {k: ([], []) for k, *_ in SERIES} for a in self.app_names}
        span = 0.0
        for app in self.app_names:
            try:
                with open(self._csv_path(app), newline="") as f:
                    for row in csv.DictReader(f):
                        try:
                            x = float(row["elapsed_h"])
                        except (KeyError, ValueError):
                            continue
                        span = max(span, x)
                        for key, _l, _c, _s in SERIES:
                            v = row.get(key + "_mb", "")
                            if v != "":
                                series[app][key][0].append(x)
                                series[app][key][1].append(float(v))
            except FileNotFoundError:
                pass
        return series, span

    @staticmethod
    def _decorate(ax, span, day_label=True):
        ax.grid(True, which="major", color="#dddddd", lw=0.5)
        ax.set_axisbelow(True)
        ax.spines["top"].set_visible(False)
        ax.spines["right"].set_visible(False)
        ax.tick_params(labelsize=7)
        ax.set_ylabel("MB", fontsize=7)
        if day_label:
            day = 0
            while (day + 1) * 24 <= span + 1e-6:
                day += 1
                ax.axvline(day * 24, color="#999999", lw=0.8, ls=(0, (4, 3)))
                ax.text(day * 24 + 0.3, ax.get_ylim()[1] * 0.99, f"Day{day + 1}",
                        fontsize=6.5, color="#555555", va="top")

    def _plot_series(self, ax, data, span, endpoint_labels=True):
        for key, label, color, style in SERIES:
            xs, ys = data[key]
            if not xs:
                continue
            ax.plot(xs, ys, style, color=color, lw=1.1, label=label,
                    solid_capstyle="round")
            if endpoint_labels and len(xs) > 0 and (xs[-1] - xs[0]) > 0.02 * max(span, 1e-9):
                ax.annotate(label, (xs[-1], ys[-1]), fontsize=6.5, color=color,
                            xytext=(2, 0), textcoords="offset points", va="center")

    def _legend(self, fig):
        plt = _pyplot()
        if plt is None:
            return
        handles = [plt.Line2D([0], [0], color=c, ls=s, lw=1.4, label=l)
                   for _k, l, c, s in SERIES]
        fig.legend(handles=handles, loc="lower center", ncol=len(SERIES), frameon=False,
                   fontsize=8, bbox_to_anchor=(0.5, 0.005))

    def _hours_label(self, span):
        return self.args.label_hours or (f"{span:.1f}h" if span < 1 else f"{span:.0f}h")

    def render_combined(self, series, span):
        plt = _pyplot()
        if plt is None or not span:
            return None
        cols = 3
        rows = max(1, (len(self.app_names) + cols - 1) // cols)
        fig, axes = plt.subplots(rows, cols, figsize=(13.36, 7.45), dpi=100)
        axes = list(axes.flat) if hasattr(axes, "flat") else [axes]
        for ax in axes[len(self.app_names):]:
            ax.set_visible(False)
        for ax, app in zip(axes, self.app_names):
            self._plot_series(ax, series[app], span)
            ax.set_title(app, fontsize=10, fontweight="bold", loc="left")
            ax.set_xlabel("hours since start", fontsize=7)
            self._decorate(ax, span)
        self._legend(fig)
        title = (f"Memory trend \u2014 all apps \u00b7 auto \u00b7 "
                 f"{self._hours_label(span)} \u00b7 {self._commit()}")
        fig.suptitle(title, x=0.01, ha="left", fontsize=11, y=0.975)
        fig.tight_layout(rect=(0, 0.04, 1, 0.96))
        path = os.path.join(self.outdir, "chart.png")
        fig.savefig(path, dpi=100)
        plt.close(fig)
        return path

    def render_app(self, app, data, span):
        plt = _pyplot()
        if plt is None or not span:
            return None
        fig, ax = plt.subplots(figsize=(12, 5), dpi=100)
        self._plot_series(ax, data, span)
        ax.set_xlabel("hours since start", fontsize=8)
        self._decorate(ax, span)
        title = (f"{app} \u2014 memory trend \u00b7 auto \u00b7 "
                 f"{self._hours_label(span)} \u00b7 {self._commit()}")
        fig.suptitle(title, x=0.01, ha="left", fontsize=11, y=0.97)
        self._legend(fig)
        fig.tight_layout(rect=(0, 0.06, 1, 0.94))
        # Flat next to the combined chart: <outdir>/<app>.png, so feh (or any
        # directory browser) flips through the all-app panel and the five
        # per-app trends in one listing.
        path = os.path.join(self.outdir, app + ".png")
        fig.savefig(path, dpi=100)
        plt.close(fig)
        return path

    def render(self):
        if self.args.no_charts:
            return None
        series, span = self._load()
        if not span:
            log("chart: no samples yet")
            return None
        paths = [self.render_combined(series, span)]
        for app in self.app_names:
            paths.append(self.render_app(app, series[app], span))
        return [p for p in paths if p]

    # ---- main loop ------------------------------------------------------------
    def run(self):
        self.prepare()
        try:
            self.start_all()
            next_sample = time.time()
            # First chart soon after the sweeps start (a couple of samples), then
            # refresh every --chart-interval seconds - the file exists early and
            # keeps following the run.
            next_chart = time.time() + min(60.0, self.args.chart_interval)
            end = self.started + self.args.hours * 3600 if self.args.hours > 0 else None
            while not self.stop:
                now = time.time()
                if end is not None and now >= end:
                    log("duration reached")
                    break
                self._reap()
                if now >= next_sample:
                    self.sample((now - self.started) / 3600.0)
                    next_sample += self.args.interval
                if now >= next_chart:
                    for path in self.render() or []:
                        log(f"chart -> {path}")
                    next_chart = now + self.args.chart_interval
                sleep_for = max(0.2, min(next_sample, next_chart) - time.time())
                deadline = time.time() + sleep_for
                while time.time() < deadline and not self.stop:
                    time.sleep(min(0.2, max(0.01, deadline - time.time())))
        finally:
            self.shutdown()
        for path in self.render() or []:
            log(f"chart -> {path}")
        log(f"done; artifacts in {self.outdir}")

    def shutdown(self):
        self.stop = True
        for app, proc in list(self.procs.items()):
            if proc.poll() is None:
                try:
                    proc.terminate()
                except Exception:
                    pass
        deadline = time.time() + 5
        for proc in list(self.procs.values()):
            while proc.poll() is None and time.time() < deadline:
                time.sleep(0.1)
            if proc.poll() is None:
                try:
                    proc.kill()
                except Exception:
                    pass
        self.procs.clear()
        meta = {
            "started": self.started, "apps": self.app_names,
            "build_dir": self.build_dir, "display": self.display,
            "interval": self.args.interval, "chart_interval": self.args.chart_interval,
            "hours": self.args.hours,
            "restarts": {a: self.restarts[a] for a in self.app_names},
            "events": self.events,
        }
        with open(os.path.join(self.outdir, "meta.json"), "w") as f:
            json.dump(meta, f, indent=2)
        if self.xvfb is not None and self.xvfb.poll() is None:
            self.xvfb.terminate()


def detach(args):
    """Re-exec in its own session so the audit survives the launching shell and
    DSH: the child gets setsid (start_new_session=True), no stdio tied to the
    terminal, and logs to <outdir>/memtrace.log. This parent returns at once;
    the child writes its own <outdir>/memtrace.pid once the runners are up."""
    outdir = (os.path.abspath(os.path.expanduser(args.outdir)) if args.outdir
              else _default_outdir(os.path.expanduser("~/memtrace")))
    os.makedirs(outdir, exist_ok=True)
    log_path = os.path.join(outdir, "memtrace.log")
    argv = [a for a in sys.argv[1:]
            if a != "--detach" and not a.startswith("--detach=")]
    if not any(a == "--outdir" or a.startswith("--outdir=") for a in argv):
        argv += ["--outdir", outdir]
    cmd = [sys.executable, os.path.abspath(__file__)] + argv
    logf = open(log_path, "ab", buffering=0)
    proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=logf,
                            stderr=subprocess.STDOUT, start_new_session=True,
                            cwd=os.getcwd())
    print(f"memtrace detached: pid={proc.pid} outdir={outdir} log={log_path}", flush=True)
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--apps", default=os.environ.get("MEMTRACE_APPS"),
                    help="comma-separated app names (default: the five audit apps)")
    ap.add_argument("--hours", type=float, default=31.0,
                    help="run length in hours; 0 = until Ctrl-C (default 31)")
    ap.add_argument("--interval", type=float, default=30.0,
                    help="sampling interval in seconds (default 30)")
    ap.add_argument("--chart-interval", type=float, default=600.0,
                    help="refresh the chart PNGs every N seconds (default 600 = 10 min)")
    ap.add_argument("--display", default=":61", help="X display (default :61)")
    ap.add_argument("--xvfb-size", default="1920x1080x24",
                    help="Xvfb screen geometry (default 1920x1080x24)")
    ap.add_argument("--screen-size", default=None,
                    help="force SCREEN_SIZE for every app (default: per-app table)")
    ap.add_argument("--build-dir", default=os.environ.get(
        "CDROID_BUILD", _default_build_dir()))
    ap.add_argument("--outdir", default=os.environ.get("MEMTRACE_OUT"),
                    help="artifact directory (default ~/memtrace/<YYYY-MM-DD>)")
    ap.add_argument("--preload-source", default=None,
                    help="malloc_inuse.c path (default next to this script)")
    ap.add_argument("--stagger", type=float, default=1.0,
                    help="seconds between app launches (default 1)")
    ap.add_argument("--restart", dest="restart", action="store_true", default=True)
    ap.add_argument("--no-restart", dest="restart", action="store_false")
    ap.add_argument("--max-restarts", type=int, default=20,
                    help="per-app restart cap (default 20)")
    ap.add_argument("--commit", default=os.environ.get("MEMTRACE_COMMIT"),
                    help="label for the chart title commit (default: git HEAD)")
    ap.add_argument("--label-hours", default=None,
                    help="label used in the chart title (default: measured span)")
    ap.add_argument("--no-charts", action="store_true",
                    help="samples only: skip the PNG charts (also automatic when "
                         "matplotlib is missing)")
    ap.add_argument("--detach", action="store_true",
                    help="re-exec in its own session (setsid) and return at once, so the "
                         "audit keeps running after the shell / DSH closes; logs to "
                         "<outdir>/memtrace.log")
    args = ap.parse_args()
    if args.detach:
        sys.exit(detach(args))

    runner = Runner(args)

    def on_signal(signum, _frame):
        log(f"signal {signum}; stopping")
        runner.stop = True

    signal.signal(signal.SIGINT, on_signal)
    signal.signal(signal.SIGTERM, on_signal)
    runner.run()


if __name__ == "__main__":
    main()
