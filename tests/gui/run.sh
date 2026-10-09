#!/bin/bash
# Sharded gui_test runner: K independent shards on private Xvfb displays,
# merged machine-readable summary. gtest does the split natively via
# GTEST_TOTAL_SHARDS/GTEST_SHARD_INDEX — the binary needs zero changes.
#
# Usage (from the build dir, e.g. outX64-Debug):
#   ../tests/gui/run.sh [shards] [gui_test args...]
#   ../tests/gui/run.sh 4 -all            # everything, 4-way
#   ../tests/gui/run.sh 6                  # default pure mode, 6-way
# Env: GUI_TEST_BIN (default tests/gui/gui_test), GUI_TEST_TIMEOUT_MS
#      (per-case watchdog budget, see testmain.cc), SHARD_TIMEOUT (default 2400s).
#
# The top-14 suites hold ~78% of the wall clock (focus/scroll CTS families,
# independent cases) — sharding is near-linear until CPU-bound.
set -u

SHARDS=${1:-4}
[ $# -ge 1 ] && shift
SHARD_TIMEOUT=${SHARD_TIMEOUT:-2400}
BIN=${GUI_TEST_BIN:-$PWD/tests/gui/gui_test}
[ -x "$BIN" ] || { echo "gui_test binary not found/executable: $BIN (run from the build dir, or set GUI_TEST_BIN)" >&2; exit 2; }

D=$(mktemp -d /tmp/gui-test-shards.XXXXXX)
PIDS=()
XVFB_PIDS=()
DISP_BASE=210   # displays :210.. — script picks the next free block

cleanup() {
    for p in "${XVFB_PIDS[@]:-}" "${PIDS[@]:-}"; do
        [ -n "$p" ] && kill "$p" 2>/dev/null
    done
    wait 2>/dev/null
    rm -rf "$D"
}
trap cleanup EXIT

free_display() { # echo the first display number >= $1 whose xdpyinfo fails
    local d=$1
    while xdpyinfo -display :$d >/dev/null 2>&1; do d=$((d + SHARDS)); done
    echo $d
}

BASE=$(free_display $DISP_BASE)
echo "== gui_test sharded run: K=$SHARDS bin=$BIN args='$*' =="

for i in $(seq 0 $((SHARDS - 1))); do
    DISP=$((BASE + i))
    Xvfb :$DISP -screen 0 1024x768x24 >"$D/xvfb$i.log" 2>&1 &
    XVFB_PIDS+=($!)
    # wait for the display to answer (or fail fast)
    for _ in $(seq 1 20); do xdpyinfo -display :$DISP >/dev/null 2>&1 && break; sleep 0.2; done
    DISPLAY=:$DISP GTEST_TOTAL_SHARDS=$SHARDS GTEST_SHARD_INDEX=$i \
        timeout $SHARD_TIMEOUT "$BIN" -ci --gtest_output=xml:"$D/shard$i.xml" "$@" \
        >"$D/shard$i.log" 2>&1 &
    PIDS+=($!)
done

FAIL=0
for i in "${!PIDS[@]}"; do
    wait "${PIDS[$i]}" || { rc=$?; echo "shard $i exited rc=$rc"; [ "$rc" -ne 0 ] && FAIL=1; }
done

# Merged summary: per-shard counts (gtest's own tail) + union of red cases.
OK=0; BAD=0
for i in $(seq 0 $((SHARDS - 1))); do
    o=$(grep -cE '^\[       OK \]' "$D/shard$i.log" || true)
    b=$(grep -cE '^\[  FAILED  \]' "$D/shard$i.log" || true)
    t=$(grep -oE 'ran\. \([0-9]+ ms total\)' "$D/shard$i.log" | grep -oE '[0-9]+' || echo 0)
    OK=$((OK + o)); BAD=$((BAD + b))
    echo "shard $i: OK=$o FAILED=$b ${t}ms"
done
echo "== TOTAL OK=$OK FAILED=$BAD =="
grep -hE '^\[  FAILED  \]' "$D"/shard*.log | grep -v 'listed below' | sort -u || true
exit $FAIL
