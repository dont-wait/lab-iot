#!/usr/bin/env python3
"""Gui chuoi nhiet do kiem thu Rule Chain Lab 10 Bai 4 (chi dung thu vien chuan).

Vi du:
    python send_telemetry.py --dry-run
    python send_telemetry.py --url https://demo.thingsboard.io --token YOUR_DEVICE_ACCESS_TOKEN
Co the dat token qua bien moi truong TB_DEVICE_TOKEN.
"""
import argparse
import json
import os
import sys
import time
import urllib.error
import urllib.request

# (nhiet do, mo ta)
SCENARIO = [
    (25.0, "Binh thuong"),
    (31.0, "Vao vung Warning"),
    (33.0, "Van Warning (khong doi muc)"),
    (36.0, "Len Critical"),
    (38.0, "Van Critical (khong gui lai)"),
    (34.0, "Ha xuong Warning (cap nhat muc, khong gui)"),
    (29.0, "Vung dem 28..30 (giu nguyen)"),
    (27.0, "Duoi 28: Clear Alarm"),
    (25.0, "Van binh thuong (khong gui)"),
]


def classify(temp, old):
    """Giong Switch Script trong Rule Chain; tra ve (muc moi, hanh dong)."""
    level = None
    if temp > 35:
        level = "CRITICAL"
    elif temp >= 30:
        level = "WARNING"
    elif temp < 28:
        level = "NORMAL"
    if level is None or level == old:
        return old, "No Change"
    if level == "CRITICAL":
        return level, "Critical New -> tao Alarm + gui Email/Telegram"
    if level == "WARNING":
        return level, "Warning New -> tao/cap nhat Alarm, khong gui"
    return level, "Clear -> Clear Alarm + gui email xac nhan"


def post(url, token, payload):
    endpoint = url.rstrip("/") + "/api/v1/" + token + "/telemetry"
    request = urllib.request.Request(
        endpoint,
        data=json.dumps(payload).encode("utf-8"),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(request, timeout=10) as response:
        return response.status


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--url", default="https://demo.thingsboard.io")
    parser.add_argument("--token", default=os.environ.get("TB_DEVICE_TOKEN"))
    parser.add_argument("--delay", type=float, default=3.0, help="giay giua hai ban tin")
    parser.add_argument("--dry-run", action="store_true", help="chi in kich ban, khong gui")
    args = parser.parse_args()

    if not args.dry_run and not args.token:
        parser.error("can --token hoac bien moi truong TB_DEVICE_TOKEN")

    level = "NORMAL"
    print("%-3s %-7s %-44s %s" % ("#", "T (C)", "Mo ta", "Hanh dong mong doi"))
    for step, (temp, note) in enumerate(SCENARIO, 1):
        level, action = classify(temp, level)
        print("%-3d %-7.1f %-44s %s" % (step, temp, note, action))
        if args.dry_run:
            continue
        try:
            status = post(args.url, args.token, {"temperature": temp})
            print("    HTTP %d" % status)
        except (urllib.error.URLError, OSError) as error:
            print("    Loi gui: %s" % error, file=sys.stderr)
            return 1
        time.sleep(args.delay)
    return 0


if __name__ == "__main__":
    sys.exit(main())
