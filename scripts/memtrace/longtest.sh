#!/bin/bash
# ---------------------------------------------------------------------------
# longtest.sh [hours]   - start a long memory test in this tree (one command)
# longtest.sh --check   - preflight only: print the resolved paths and check deps
#
#   1. builds any missing audit app (ninja in the resolved build dir)
#   2. stops the previous supervised run, its apps and its Xvfb
#   3. starts a fresh audit through daemon.sh, fully detached (setsid), so it
#      keeps running after the shell / ssh / DSH go away
#
# Works from the tree root (./scripts/memtrace/longtest.sh), from the build dir
# (../scripts/memtrace/longtest.sh) or from anywhere with an absolute path:
# the checkout is never assumed to have a particular name.
#
# Result: ~/memtrace/<YYYY-MM-DD>/ with chart.png, <app>.png and <app>.csv,
# sampled every 30 s; the PNGs refresh every 10 minutes.
#
# env overrides: MEMTRACE_BASE (~/memtrace), CDROID_BUILD,
#                MEMTRACE_DISPLAY (:62), MEMTRACE_REPO
# stop with:    kill "$(cat ~/memtrace/daemon.pid)"
# ---------------------------------------------------------------------------
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
APPS="deskclock preferencedemo printerdemo widgetsDemo weardemos"

is_build_dir() {   # cwd (or $1) looks like a build dir with the audit binaries
    local d=$1 a
    for a in $APPS; do
        [ -x "$d/apps/$a/$a" ] || return 1
    done
    return 0
}

# ---- resolve the checkout root ---------------------------------------------
# 1) MEMTRACE_REPO  2) cwd = tree root  3) cwd = build dir (parent)  4) script path
if [ -n "${MEMTRACE_REPO:-}" ]; then
    REPO="$MEMTRACE_REPO"
elif [ -f "$PWD/scripts/memtrace/memtrace.py" ]; then
    REPO="$PWD"
elif [ -f "$PWD/../scripts/memtrace/memtrace.py" ]; then
    REPO=$(cd "$PWD/.." && pwd)
else
    REPO=$(cd "$HERE/../.." && pwd)
fi

# ---- resolve the build dir --------------------------------------------------
# 1) CDROID_BUILD  2) cwd = build dir  3) <repo>/outX64-Debug  4) <repo>/out*
if [ -n "${CDROID_BUILD:-}" ]; then
    BUILD="$CDROID_BUILD"
elif is_build_dir "$PWD"; then
    BUILD="$PWD"
elif is_build_dir "$REPO/outX64-Debug"; then
    BUILD="$REPO/outX64-Debug"
else
    BUILD=""
    for d in "$REPO"/out*/; do
        if is_build_dir "${d%/}"; then BUILD=${d%/}; break; fi
    done
    [ -n "$BUILD" ] || BUILD="$REPO/outX64-Debug"
fi

BASE="${MEMTRACE_BASE:-$HOME/memtrace}"
DISPLAY_ARG="${MEMTRACE_DISPLAY:-:62}"

# ---- --check: preflight without starting anything ---------------------------
if [ "${1:-}" = "--check" ] || [ "${1:-}" = "check" ]; then
    rc=0
    echo "== resolved"
    echo "   tree:    $REPO"
    echo "   build:   $BUILD"
    echo "   output:  $BASE/<date>/"
    echo "   display: $DISPLAY_ARG (memtrace reuses a LIVE server there, else starts Xvfb)"
    echo "== dependencies"
    for cmd in Xvfb python3 gcc ninja; do
        if command -v "$cmd" >/dev/null 2>&1; then
            echo "   ok   $cmd ($(command -v "$cmd"))"
        else
            echo "   MISS $cmd"; rc=1
        fi
    done
    if python3 -c "import matplotlib" 2>/dev/null; then
        echo "   ok   matplotlib ($(python3 -c 'import matplotlib;print(matplotlib.__version__)'))"
    else
        echo "   MISS matplotlib (pip3 install matplotlib)"; rc=1
    fi
    echo "== audit binaries"
    for a in $APPS; do
        if [ -x "$BUILD/apps/$a/$a" ]; then
            echo "   ok   $a"
        else
            echo "   MISS $a ($BUILD/apps/$a/$a) - longtest would build it"; rc=1
        fi
    done
    echo "== result: $([ "$rc" = 0 ] && echo READY || echo 'NOT READY (see MISS above)')"
    exit "$rc"
fi

HOURS="${1:-31}"
echo "== tree:   $REPO"
echo "== build:  $BUILD"
echo "== output: $BASE/<date>/   hours=$HOURS"

missing=""
for a in $APPS; do
    [ -x "$BUILD/apps/$a/$a" ] || missing="$missing $a"
done
if [ -n "$missing" ]; then
    echo "== building:$missing"
    ( cd "$BUILD" && ninja -j"$(nproc)" $missing ) || exit 1
else
    echo "== all five audit binaries present"
fi

echo "== stopping the previous run (self-cleaning)"
cmdline() { cat "/proc/${1:-0}/cmdline" 2>/dev/null | tr '\0' ' '; }
envof()   { cat "/proc/${1:-0}/environ" 2>/dev/null | tr '\0' '\n'; }

# 1) pidfiles - kill only when the PID really is ours (PIDs get reused), then
#    drop the file either way: the next start must never inherit stale state.
for f in "$BASE/daemon.pid" "$BASE/current.pid"; do
    if [ -s "$f" ]; then
        pid=$(cat "$f" 2>/dev/null || true)
        case "$(cmdline "$pid")" in
            *memtrace.py*|*daemon.sh*) kill "$pid" 2>/dev/null && echo "   stopped $(basename "$f")=$pid" ;;
        esac
    fi
    rm -f "$f"
done

# 2) orphan daemons / in-flight run_audit helpers of THIS base (a previous launcher's supervisor that the
#    pidfile no longer knows about would otherwise race the new run):
for pid in $(pgrep -f "scripts/memtrace/(daemon|run_audit)[.]sh" 2>/dev/null); do
    case "$(envof "$pid")" in
        *"MEMTRACE_BASE=$BASE"*) kill "$pid" 2>/dev/null && echo "   stopped orphan daemon/helper $pid" ;;
    esac
done

# 3) orphans of THIS base only: memtrace whose cmdline carries
#    "--outdir $BASE/", its apps (MALLOC_INUSE_OUT=$BASE/...), and the Xvfb it
#    recorded in <outdir>/xvfb.pid. Another checkout/base is never touched.
for pid in $(pgrep -f "memtrace[.]py" 2>/dev/null); do
    case "$(cmdline "$pid")" in
        *"--outdir $BASE/"*) kill "$pid" 2>/dev/null && echo "   stopped orphan memtrace $pid" ;;
    esac
done
for pid in $(pgrep -f "apps/.*--auto-test" 2>/dev/null); do
    case "$(envof "$pid")" in
        *"MALLOC_INUSE_OUT=$BASE/"*) kill "$pid" 2>/dev/null && echo "   stopped orphan app $pid" ;;
    esac
done
for xf in "$BASE"/*/xvfb.pid; do
    [ -s "$xf" ] || continue
    xpid=$(cat "$xf" 2>/dev/null || true)
    case "$(cmdline "$xpid")" in
        *Xvfb*) kill "$xpid" 2>/dev/null && echo "   stopped orphan Xvfb $xpid" ;;
    esac
    rm -f "$xf"
done
rm -f "$BASE/current"

# 4) wait for a graceful exit, then SIGKILL whatever of ours is still around
sleep 6
for pid in $(pgrep -f "memtrace[.]py" 2>/dev/null); do
    case "$(cmdline "$pid")" in *"--outdir $BASE/"*) kill -9 "$pid" 2>/dev/null ;; esac
done
for pid in $(pgrep -f "apps/.*--auto-test" 2>/dev/null); do
    case "$(envof "$pid")" in *"MALLOC_INUSE_OUT=$BASE/"*) kill -9 "$pid" 2>/dev/null ;; esac
done
sleep 1

mkdir -p "$BASE"
echo "== starting the supervisor (the five apps come up next; up to ~40 s)"
export CDROID_BUILD="$BUILD"
export MEMTRACE_HOURS="$HOURS"
export MEMTRACE_BASE="$BASE"
export MEMTRACE_DISPLAY="$DISPLAY_ARG"
setsid nohup bash "$HERE/daemon.sh" >> "$BASE/daemon-boot.log" 2>&1 < /dev/null &

for _ in $(seq 1 100); do [ -s "$BASE/current.pid" ] && break; sleep 0.2; done
if [ ! -s "$BASE/current.pid" ]; then
    echo "== memtrace did NOT come up - recent logs:" >&2
    echo "--- $BASE/daemon.log" >&2
    tail -20 "$BASE/daemon.log" 2>/dev/null >&2
    for f in "$BASE"/*/memtrace.log; do
        [ -f "$f" ] && { echo "--- $f" >&2; tail -25 "$f" >&2; }
    done
    echo "   hint: run 'bash $HERE/longtest.sh --check' on this machine" >&2
    exit 1
fi
sleep 2
OUT=$(readlink -f "$BASE/current" 2>/dev/null || true)
if [ -z "${OUT:-}" ] || [ ! -d "${OUT:-/nonexistent}" ]; then
    OUT=$(find "$BASE" -maxdepth 1 -type d -name '[0-9]*' \
        -printf '%T@ %p\n' 2>/dev/null | sort -n | tail -1 | cut -d' ' -f2-)
fi
MPID=$(cat "$OUT/memtrace.pid" 2>/dev/null || cat "$BASE/current.pid" 2>/dev/null || echo "?")
MPARENT=""
for _ in $(seq 1 10); do
    MPARENT=$(ps -o ppid= -p "${MPID:-0}" 2>/dev/null | tr -d ' ')
    [ -n "$MPARENT" ] && break
    sleep 0.2
done
# Verify the runners really came up: all five app processes must be children of
# memtrace (Xvfb is a sixth child). "started" alone is not proof - an app that
# dies on a broken display/library would otherwise be invisible here.
APPCOUNT=0
for i in $(seq 1 30); do
    APPCOUNT=$(ps --ppid "${MPID:-0}" -o args= 2>/dev/null \
        | grep -c -E "apps/(deskclock|preferencedemo|printerdemo|widgetsDemo|weardemos)/")
    [ "$APPCOUNT" -ge 5 ] && break
    [ $((i % 5)) = 0 ] && echo "   ... $APPCOUNT/5 apps up, waiting"
    sleep 1
done
if [ "$APPCOUNT" -lt 5 ]; then
    echo "== only $APPCOUNT/5 audit apps are running under memtrace ${MPID:-?} - logs:" >&2
    echo "--- $OUT (listing)" >&2
    ls -la "$OUT" 2>/dev/null | head -15 >&2
    echo "--- memtrace process ${MPID:-?}" >&2
    ps -o pid,ppid,etime,args -p "${MPID:-0}" 2>/dev/null >&2
    echo "--- $OUT/memtrace.log" >&2
    tail -25 "$OUT/memtrace.log" 2>/dev/null >&2
    for l in "$OUT"/logs/*.log; do
        [ -f "$l" ] && { echo "--- $l" >&2; tail -12 "$l" >&2; }
    done
    echo "   hint: run 'bash $HERE/longtest.sh --check'; a crashing app leaves its" >&2
    echo "         reason in the per-app log above (missing lib, display, assets)" >&2
    exit 1
fi

echo
echo "== running"
echo "   daemon:   $BASE/daemon.pid -> $(cat "$BASE/daemon.pid" 2>/dev/null)"
echo "   memtrace: $MPID (detached: ppid=${MPARENT:-?})"
echo "   apps:     $APPCOUNT/5 running under memtrace"
echo "   output:   ${OUT:-<not started>}"
echo "   log:      $BASE/daemon.log"
echo
echo "== watch"
echo "   feh ${OUT:-$BASE/<date>}/*.png"
echo "   tail -f $BASE/daemon.log"
echo "   stop: kill \"\$(cat $BASE/daemon.pid)\""
