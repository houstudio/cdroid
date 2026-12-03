#!/usr/bin/env python3
"""push_wecom - post the latest five-app chart.png to a WeCom group robot.

The memtrace run writes <outdir>/chart.png every 10 minutes; this tool pushes it
as a WeCom group-robot image message (base64 + md5, <=2MB, PNG only), so a
cron/loop wrapper can deliver it hourly:

    WECOM_WEBHOOK='https://qyapi.weixin.qq.com/cgi-bin/webhook/send?key=...' \\
        ./push_wecom.py --outdir ~/memtrace/2026-12-03

--dry-run validates the chart without calling the webhook. --text adds a text
message before the image (e.g. the covered time window). Exits non-zero on any
send failure so a wrapper can log it.
"""
import argparse
import base64
import hashlib
import json
import os
import sys
import time
import urllib.error
import urllib.request

MAX_IMAGE_BYTES = 2 * 1024 * 1024
WEBHOOK_ENV = "WECOM_WEBHOOK"


def latest_audit_dir(base):
    """Newest run directory under base that has a combined chart.png (run dirs
    are named after the start date, e.g. 2026-12-03 or 2026-12-03-2)."""
    candidates = [os.path.join(base, d) for d in os.listdir(base)
                  if os.path.isdir(os.path.join(base, d))
                  and os.path.exists(os.path.join(base, d, "chart.png"))]
    if not candidates:
        sys.exit(f"no run directory with chart.png under {base}")
    return max(candidates, key=lambda p: os.path.getmtime(os.path.join(p, "chart.png")))


def post_json(url, payload, timeout=30):
    body = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(url, data=body,
                                 headers={"Content-Type": "application/json"},
                                 method="POST")
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        raw = resp.read().decode("utf-8", "replace")
    try:
        return json.loads(raw)
    except json.JSONDecodeError:
        return {"errcode": -1, "errmsg": raw[:200]}


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--webhook", default=os.environ.get(WEBHOOK_ENV),
                    help=f"WeCom group robot webhook URL (default: ${WEBHOOK_ENV})")
    ap.add_argument("--runs", default=os.path.expanduser("~/memtrace"),
                    help="memtrace base dir holding <date>/ runs")
    ap.add_argument("--outdir", default=None,
                    help="specific audit run dir (default: latest with a chart)")
    ap.add_argument("--chart", default=None,
                    help="chart path (default: <outdir>/chart.png)")
    ap.add_argument("--text", default=None,
                    help="optional text message sent before the image")
    ap.add_argument("--stale-minutes", type=float, default=30.0,
                    help="warn (text) when the chart is older than this (default 30)")
    ap.add_argument("--dry-run", action="store_true",
                    help="validate the chart and print the payload plan, no POST")
    args = ap.parse_args()

    outdir = args.outdir or latest_audit_dir(args.runs)
    chart = args.chart or os.path.join(outdir, "chart.png")
    if not os.path.isfile(chart):
        sys.exit(f"chart not found: {chart}")
    with open(chart, "rb") as f:
        data = f.read()
    if len(data) > MAX_IMAGE_BYTES:
        sys.exit(f"chart too large for a WeCom image message: {len(data)} bytes "
                 f"(limit {MAX_IMAGE_BYTES})")
    if not data.startswith(b"\x89PNG"):
        sys.exit(f"not a PNG: {chart}")
    digest = hashlib.md5(data).hexdigest()
    age_min = (time.time() - os.path.getmtime(chart)) / 60.0
    print(f"chart: {chart}")
    print(f"size:  {len(data)} bytes  md5: {digest}  age: {age_min:.1f} min  "
          f"outdir: {outdir}")
    if args.dry_run:
        print("dry-run: payload OK (image + md5); webhook not called")
        return 0
    if not args.webhook:
        sys.exit(f"no webhook: pass --webhook or set ${WEBHOOK_ENV}")

    failures = 0
    if args.text:
        res = post_json(args.webhook, {"msgtype": "text", "text": {"content": args.text}})
        print(f"text  -> {res}")
        failures += 0 if res.get("errcode") == 0 else 1
    if age_min > args.stale_minutes:
        warn = (f"{args.text + chr(10) if args.text else ''}"
                f"警告: chart.png 已 {age_min:.0f} 分钟未更新（监控可能已停）")
        res = post_json(args.webhook, {"msgtype": "text", "text": {"content": warn}})
        print(f"stale -> {res}")
        failures += 0 if res.get("errcode") == 0 else 1
    res = post_json(args.webhook, {"msgtype": "image", "image": {
        "base64": base64.b64encode(data).decode("ascii"), "md5": digest}})
    print(f"image -> {res}")
    if res.get("errcode") != 0:
        failures += 1
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
