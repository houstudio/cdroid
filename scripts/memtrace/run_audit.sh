#!/bin/bash
# ---------------------------------------------------------------------------
# run_audit.sh - idempotent "make sure the 31h memtrace audit is running".
#
# Adopts an already-running memtrace (writes its pid to <base>/current.pid),
# otherwise starts a fresh 31h run detached from the caller (setsid + nohup):
# it keeps running after DSH / the ssh session / the terminal goes away.
#
# env: MEMTRACE_BASE (default ~/memtrace)
#      MEMTRACE_REPO (default the checkout containing this script)
#      MEMTRACE_DISPLAY (default :62)
# ---------------------------------------------------------------------------
set -u
BASE="${MEMTRACE_BASE:-$HOME/memtrace}"
HERE=$(cd "$(dirname "$0")" && pwd)
# ${PWD} wins when it is the tree root or a build dir under the tree, else fall
# back to this script's location.
if [ -n "${MEMTRACE_REPO:-}" ]; then
    REPO="$MEMTRACE_REPO"
elif [ -f "$PWD/scripts/memtrace/memtrace.py" ]; then
    REPO="$PWD"
elif [ -f "$PWD/../scripts/memtrace/memtrace.py" ]; then
    REPO=$(cd "$PWD/.." && pwd)
else
    REPO=$(cd "$HERE/../.." && pwd)
fi
mkdir -p "$BASE"
PIDF="$BASE/current.pid"

# A live runner that owns THIS base wins, and the pidfile alone is not proof of
# one (PIDs get reused). Adopting the live runner keeps exactly one runner per
# base: a leftover supervisor's in-flight launch must not start a duplicate -
# two runners reset the same date directory and both look broken.
LIVE=""
for p in $(pgrep -f "memtrace[.]py" 2>/dev/null); do
    case "$(tr '\0' ' ' < "/proc/$p/cmdline" 2>/dev/null || true)" in
        *"--outdir $BASE/"*) LIVE=$p; break ;;
    esac
done
if [ -n "$LIVE" ]; then
    echo "$LIVE" > "$PIDF"
    LATEST=$(find "$BASE" -maxdepth 1 -type d -name '[0-9]*-[0-9]*-[0-9]*' \
        -printf '%T@ %p\n' 2>/dev/null | sort -n | tail -1 | cut -d' ' -f2-)
    [ -n "$LATEST" ] && ln -sfn "$LATEST" "$BASE/current"
    echo "$(date '+%F %T') adopted running memtrace pid=$LIVE"
    exit 0
fi
rm -f "$PIDF"

# One directory per date; a restart the same day takes it over (memtrace wipes
# its own previous artifacts - one date = one directory, no -2/-3 clutter).
OUT="$BASE/$(date +%Y-%m-%d)"
cd "$REPO" || exit 1
# --detach re-execs memtrace.py in its own session (setsid), so the audit keeps
# running after this script / ssh / DSH go away; the parent returns immediately
# and the child publishes <OUT>/memtrace.pid once the runners are up.
python3 scripts/memtrace/memtrace.py --hours "${MEMTRACE_HOURS:-31}" --detach \
    --display "${MEMTRACE_DISPLAY:-:62}" --outdir "$OUT" > "$OUT.log" 2>&1
for i in $(seq 1 50); do [ -s "$OUT/memtrace.pid" ] && break; sleep 0.2; done
NEWPID=$(cat "$OUT/memtrace.pid" 2>/dev/null || echo "")
echo "${NEWPID:-0}" > "$PIDF"
ln -sfn "$OUT" "$BASE/current"
echo "$(date '+%F %T') started memtrace pid=${NEWPID:-?} out=$OUT"
