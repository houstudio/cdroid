#!/bin/bash
# ---------------------------------------------------------------------------
# daemon.sh - keep the audit running and push the chart to WeCom every hour.
#
# Runs detached from DSH / ssh (started with setsid nohup), so closing the
# DeepSeek Harness app does not affect it:
#   1. every ~5 min: run_audit.sh (restarts a crashed/absent 31h memtrace run)
#   2. once per hour, at :00:30 (right after the memtrace 10-min refresh):
#      push_once.sh (WeCom group robot; no-op until .wecom_webhook exists)
#
# start:  cd ~/cdroidTest && setsid nohup bash scripts/memtrace/daemon.sh \
#             >> memtrace/daemon-boot.log 2>&1 < /dev/null &
# stop:   kill "$(cat memtrace/daemon.pid)"
# log:    memtrace/daemon.log
# ---------------------------------------------------------------------------
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
BASE="${MEMTRACE_BASE:-$HOME/memtrace}"
LOG="$BASE/daemon.log"
mkdir -p "$BASE"
echo $$ > "$BASE/daemon.pid"

log() { echo "$(date '+%F %T') $*" >> "$LOG"; }
trap 'log "daemon stopped (pid $$)"; exit 0' TERM INT

log "daemon started pid=$$"
LAST_HOUR=""
while :; do
    bash "$HERE/run_audit.sh" >> "$LOG" 2>&1 || log "run_audit rc=$?"
    HOUR=$(date +%H)
    if [ "$HOUR" != "$LAST_HOUR" ]; then
        # :00:30 - memtrace refreshed the chart at :00, push the fresh one
        sleep 30
        bash "$HERE/push_once.sh" >> "$LOG" 2>&1 || log "push_once rc=$?"
        LAST_HOUR=$(date +%H)
    fi
    sleep 270
done
