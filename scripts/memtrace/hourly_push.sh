#!/bin/bash
# ---------------------------------------------------------------------------
# hourly_push.sh - push the latest five-app chart.png to a WeCom group robot
# once per hour (aligned to the hour, just after the memtrace 10-minute refresh).
#
#   WECOM_WEBHOOK='https://qyapi.weixin.qq.com/cgi-bin/webhook/send?key=...' \
#       PUSH_IMMEDIATE=1 nohup setsid bash hourly_push.sh &
#
# env:
#   WECOM_WEBHOOK   required, the group robot webhook URL
#                   (or put the URL on one line in <PUSH_RUNS>/.wecom_webhook)
#   PUSH_RUNS       memtrace base dir (default ~/memtrace)
#   PUSH_TEXT       text prefix sent before the image
#                   (default "CDROID 5-app 内存趋势 · <date HH:MM> 推送")
#   PUSH_LOG        log file (default <PUSH_RUNS>/push-wecom.log)
#   PUSH_IMMEDIATE  1 = push once right away, then align to the hour
#   PUSH_RETRIES    attempts per hour on failure (default 3)
# Stop with: kill "$(cat <PUSH_RUNS>/hourly-push.pid)"
# ---------------------------------------------------------------------------
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
RUNS="${PUSH_RUNS:-$HOME/memtrace}"
LOG="${PUSH_LOG:-$RUNS/push-wecom.log}"
WEBHOOK="${WECOM_WEBHOOK:-}"
if [ -z "$WEBHOOK" ] && [ -f "$RUNS/.wecom_webhook" ]; then
    WEBHOOK=$(head -1 "$RUNS/.wecom_webhook" | tr -d '[:space:]')
fi
RETRIES="${PUSH_RETRIES:-3}"
mkdir -p "$RUNS"
if [ -z "$WEBHOOK" ]; then
    echo "hourly_push: WECOM_WEBHOOK is not set" >&2
    exit 2
fi
echo $$ > "$RUNS/hourly-push.pid"

log() { echo "$(date '+%F %T') $*" | tee -a "$LOG"; }
rotate_log() {
    local size
    size=$(stat -c %s "$LOG" 2>/dev/null || echo 0)
    if [ "$size" -gt 10485760 ]; then
        mv -f "$LOG" "$LOG.1"
    fi
}

push_once() {
    local text
    text="${PUSH_TEXT:-CDROID 5-app 内存趋势 · $(date '+%F %H:%M') 推送}"
    local attempt=1 rc=0
    while [ "$attempt" -le "$RETRIES" ]; do
        if python3 "$HERE/push_wecom.py" --runs "$RUNS" \
                --webhook "$WEBHOOK" --text "$text" >> "$LOG" 2>&1; then
            log "push OK (attempt $attempt)"
            return 0
        fi
        rc=$?
        log "push FAILED rc=$rc (attempt $attempt/$RETRIES)"
        attempt=$((attempt + 1))
        [ "$attempt" -le "$RETRIES" ] && sleep 60
    done
    return 1
}

trap 'log "hourly_push stopped (pid $$)"; exit 0' TERM INT
log "hourly_push started (pid $$, webhook ...${WEBHOOK: -12})"
if [ "${PUSH_IMMEDIATE:-0}" = "1" ]; then
    rotate_log
    push_once || true
fi
while :; do
    # align to the next hour + 30s: memtrace refreshes at HH:00, so the pushed
    # image is the freshest one of that hour.
    now=$(date +%s)
    next=$(( (now / 3600 + 1) * 3600 + 30 ))
    sleep $((next - now))
    rotate_log
    push_once || true
done
