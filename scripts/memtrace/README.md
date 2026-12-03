# memtrace — five-app memory trend under Xvfb + --auto-test

Reproduces the memory-audit chart: five CDROID demo apps run their semantic
`--auto-test` sweeps while an outside sampler trends each process every 30
seconds and refreshes the chart PNGs every 10 minutes.

## Layout

The run directory is named after the **start date** (a long audit runs for a day
or more, so the date is the natural handle; a second run started the same day
gets `-2`, `-3`, …). The charts sit flat in that directory so `feh` (or any
directory browser) flips through the combined panel and the five per-app trends
in one listing:

```
~/memtrace/
├── 2026-12-03/
│   ├── chart.png            combined five-panel audit chart (refresh 600 s)
│   ├── deskclock.png        per-app trend charts, one file per app
│   ├── preferencedemo.png
│   ├── printerdemo.png
│   ├── widgetsDemo.png
│   ├── weardemos.png
│   ├── <app>.csv            that app's samples (one row per 30 s tick)
│   ├── logs/<app>.log       app stdout/stderr
│   ├── malloc/<app>.txt     the LD_PRELOAD shim's last in-use value
│   ├── events.log           start / exit / restart events
│   └── meta.json            run parameters and restart counters
└── 2026-12-03-2/            a second run started the same day
```

## Columns

| series | source |
|---|---|
| RSS | `/proc/<pid>/smaps_rollup` `Rss` |
| PSS | `/proc/<pid>/smaps_rollup` `Pss` |
| PrivateDirty | `/proc/<pid>/smaps_rollup` `Private_Dirty` |
| VmData | `/proc/<pid>/status` `VmData` |
| InUse | `malloc_inuse.c` LD_PRELOAD shim: `mallinfo2().uordblks` once a second (`MALLOC_INUSE_OUT` file) — the allocator's own accounting, invisible to `/proc` |

## Quick check

```bash
cd ~/cdroidTest
python3 scripts/memtrace/memtrace.py --hours 0.03 --chart-interval 60 \
    --outdir /tmp/memtrace-check
# charts: /tmp/memtrace-check/chart.png + /tmp/memtrace-check/<app>.png
feh /tmp/memtrace-check/*.png
```

## The audit run (31 hours)

```bash
cd ~/cdroidTest
# --detach re-execs in its own session (setsid) and returns at once, so the
# audit keeps running after the shell / DSH closes. Log: <outdir>/memtrace.log.
python3 scripts/memtrace/memtrace.py --hours 31 --detach
# default outdir: ~/memtrace/$(date +%Y-%m-%d)
# mid-run: <outdir>/chart.png and <outdir>/<app>.png refresh every 10 min
# stop:    kill "$(cat <outdir>/memtrace.pid)"
```

### One command

```bash
# from the tree root, from outX64-Debug, or by absolute path from anywhere:
bash scripts/memtrace/longtest.sh          # 31 h, this tree's build dir (auto-detected)
bash ../scripts/memtrace/longtest.sh 168   # a week, run from the build dir
bash /path/to/tree/scripts/memtrace/longtest.sh --check   # preflight only
```

`--check` prints the resolved tree / build dir / output dir / display and checks
Xvfb, python3, matplotlib, gcc, ninja and the five audit binaries, without
starting anything - run it first on a new machine.

The display: memtrace reuses a **live** X server on `--display` (default `:62`)
and otherwise starts its own Xvfb on the first display number with no socket at
all; a stale `/tmp/.X11-unix/X<n>` left by a crashed Xvfb is skipped, never
reused.

Starting a run cleans up the previous one by itself - nothing to do by hand:

- stale `daemon.pid` / `current.pid` are validated against the process cmdline
  (a reused PID is never killed) and removed;
- an orphan memtrace of THIS base (its `--outdir <base>/...`), the five apps it
  started (matched by their `MALLOC_INUSE_OUT=<base>/...`) and the Xvfb it
  recorded in `<outdir>/xvfb.pid` are reaped, with SIGKILL as the fallback;
- the `current` symlink is dropped; another checkout / another `MEMTRACE_BASE`
  is never touched.

matplotlib is optional: without it the sampler still writes the CSVs and the
charts are skipped with one log line (`--no-charts` forces that). Install it with
`apt install python3-matplotlib` (or `pip3 install matplotlib`) to get the PNGs.

It builds any missing audit app, stops the previous run, and starts a fresh
detached audit through the supervisor (`daemon.sh` -> `run_audit.sh` ->
`memtrace.py --detach`). Output: `~/memtrace/<date>/` (charts + CSVs flat).

`--hours 0` runs until Ctrl-C. Defaults: apps
`deskclock,preferencedemo,printerdemo,widgetsDemo,weardemos`; sample interval
30 s; chart refresh 600 s; build dir `$CDROID_BUILD` or the
checkout's `outX64-Debug` (auto-detected from this script's location); display `:61` (reuses an Xvfb already listening
there, otherwise starts one). `preferencedemo` and `printerdemo` get
`SCREEN_SIZE=1280*960` (AGENTS.md), the others take the porting default;
`--screen-size` forces one value for all. Apps that crash are restarted (up to
`--max-restarts`, default 20) and the restart lands in `events.log` / `meta.json`.

The title's commit comes from `git -C <build-dir> rev-parse --short HEAD`;
`--commit` overrides it.

## Daemon / hourly push helpers

* `run_audit.sh` — idempotent "make sure a 31 h audit is running" (adopts a
  running instance, else starts one under `<base>/<YYYY-MM-DD>`, detached).
* `daemon.sh` — supervises the audit every ~5 min and pushes the combined chart
  once per hour via `push_once.sh` (WeCom group robot; no-op without a webhook).
* `push_once.sh` / `push_wecom.py` / `hourly_push.sh` — the push path.

## LD_PRELOAD shim

`malloc_inuse.c` compiles on demand next to the artifacts
(`<outdir>/bin/libmalloc_inuse.so`, `gcc -O2 -fPIC -shared`). It is a no-op
unless `MALLOC_INUSE_OUT` is exported, and memtrace sets that per app.

Note: the shim reports glibc's malloc accounting — that is what the "InUse"
line in the audit chart measures.
