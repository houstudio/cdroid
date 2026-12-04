#!/bin/bash
# ---------------------------------------------------------------------------
# push_once.sh - one WeCom group-robot push of the latest five-app chart.png.
# Used by daemon.sh (hourly) and by hand. Reads the webhook from $WECOM_WEBHOOK
# or from <base>/.wecom_webhook (one line, chmod 600 - never committed).
# Retries twice on failure; a missing webhook is a logged no-op, not an error.
# ---------------------------------------------------------------------------
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
BASE="${MEMTRACE_BASE:-$HOME/memtrace}"
WEBHOOK="${WECOM_WEBHOOK:-}"
if [ -z "$WEBHOOK" ] && [ -f "$BASE/.wecom_webhook" ]; then
    WEBHOOK=$(head -1 "$BASE/.wecom_webhook" | tr -d '[:space:]')
fi
if [ -z "$WEBHOOK" ]; then
    echo "$(date '+%F %T') push skipped: no webhook ($BASE/.wecom_webhook not found)"
    exit 0
fi
TEXT="${PUSH_TEXT:-CDROID 5-app 内存趋势 · $(date '+%F %H:%M') 推送}"
for attempt in 1 2 3; do
    if python3 "$HERE/push_wecom.py" --runs "$BASE" --webhook "$WEBHOOK" \
            --text "$TEXT" 2>&1; then
        echo "$(date '+%F %T') push OK (attempt $attempt)"
        exit 0
    fi
    echo "$(date '+%F %T') push FAILED (attempt $attempt/3)"
    [ "$attempt" -lt 3 ] && sleep 60
done
exit 1
