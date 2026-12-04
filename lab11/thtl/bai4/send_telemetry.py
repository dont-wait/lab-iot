#!/usr/bin/env python3
"""Gia lap thiet bi cho Lab11 bai4; --dry-run khong can board/token/thu vien ngoai.

Mac dinh: kiem tra va loc du lieu tai thiet bi truoc khi gui.
--raw: gui loi dang JSON hop le de kiem tra lop bao ve Rule Chain.
"""
import argparse
import json
import math
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

LIMITS = {"temperature": (-40, 80), "humidity": (0, 100), "light": (0, 1000)}
# Mo ta, temperature, humidity, light. Lap loi trong cung dot, roi phuc hoi.
SCENARIO = [
    ("Hop le: bat ca hai LED", 38, 60, 200),
    ("Nhiet do NaN: tat ca hai", math.nan, 60, 200),
    ("Lap NaN: khong thong bao lai", math.nan, 60, 200),
    ("Phuc hoi: bat lai ca hai", 38, 60, 200),
    ("Do am am", 38, -1, 200),
    ("Lap loi do am", 38, -1, 200),
    ("Phuc hoi", 38, 60, 200),
    ("Do am > 100", 38, 101, 200),
    ("Anh sang am, cung dot loi", 38, 60, -1),
    ("Anh sang > 1000", 38, 60, 1001),
    ("Nhiet do > 80", 81, 60, 200),
    ("Anh sang vo cuc", 38, 60, math.inf),
    ("Phuc hoi: bat lai ca hai", 38, 60, 200),
    ("Hop le: tat theo nguong Auto", 25, 60, 800),
]


def valid(value, bounds):
    return (isinstance(value, (float, int)) and not isinstance(value, bool)
            and math.isfinite(value) and bounds[0] <= value <= bounds[1])


def process(values, fan=False, led=False):
    """Mo phong chinh sach firmware; sensor_logic.h moi la code chay tren ESP32."""
    flags = {key: valid(values.get(key), bounds) for key, bounds in LIMITS.items()}
    errors = [key for key, ok in flags.items() if not ok]
    if errors:
        fan = led = False
    else:
        if values["temperature"] > 35:
            fan = True
        elif values["temperature"] < 30:
            fan = False
        if values["light"] < 300:
            led = True
        elif values["light"] > 500:
            led = False
    payload = {key: values[key] for key, ok in flags.items() if ok}
    payload.update({key + "_valid": ok for key, ok in flags.items()})
    payload.update(sensor_status="SENSOR_ERROR" if errors else "OK",
                   sensor_error=",".join(errors) if errors else "NONE", fan=fan, led=led,
                   device_id="PYTHON_LAB11_BAI4")
    return payload


def raw_payload(values, checked):
    # NaN/Infinity khong thuoc JSON: dung chuoi de thu nhanh sai kieu o server.
    result = dict(checked)
    for key, value in values.items():
        result[key] = value if math.isfinite(value) else ("NaN" if math.isnan(value) else "Infinity")
        result[key + "_valid"] = True
    result["sensor_status"] = "OK"  # Server phai tu phat hien, khong tin co nay.
    result["sensor_error"] = "NONE"
    return result


def post(url, token, payload):
    endpoint = url.rstrip("/") + "/api/v1/" + urllib.parse.quote(token, safe="") + "/telemetry"
    request = urllib.request.Request(endpoint, data=json.dumps(payload, allow_nan=False).encode("utf-8"),
                                     headers={"Content-Type": "application/json"}, method="POST")
    with urllib.request.urlopen(request, timeout=10) as response:
        return response.status


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default="https://demo.thingsboard.io")
    parser.add_argument("--token", default=os.environ.get("TB_DEVICE_TOKEN"))
    parser.add_argument("--delay", type=float, default=6.0)
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--raw", action="store_true")
    args = parser.parse_args()
    if args.delay < 0 or not math.isfinite(args.delay):
        parser.error("--delay phai la so huu han >= 0")
    if not args.dry_run and not args.token:
        parser.error("can --token hoac bien moi truong TB_DEVICE_TOKEN")
    fan = led = active_alarm = False
    for step, (note, temperature, humidity, light) in enumerate(SCENARIO, 1):
        values = dict(temperature=temperature, humidity=humidity, light=light)
        checked = process(values, fan, led)
        fan, led = checked["fan"], checked["led"]
        error = checked["sensor_status"] == "SENSOR_ERROR"
        action = ("Created: thong bao 1 lan" if not active_alarm else "Updated: khong thong bao") if error else (
            "Cleared: phuc hoi" if active_alarm else "Khong co Alarm")
        active_alarm = error
        payload = raw_payload(values, checked) if args.raw else checked
        print(f"{step:02d}. {note} | {action}")
        print("    " + json.dumps(payload, allow_nan=False))
        if not args.dry_run:
            try:
                print(f"    HTTP {post(args.url, args.token, payload)}")
            except (urllib.error.URLError, OSError):
                # Khong in URL vi endpoint co chua token.
                print("Gui that bai; kiem tra host, mang va token.", file=sys.stderr)
                return 1
            if step < len(SCENARIO):
                time.sleep(args.delay)
    return 0


if __name__ == "__main__":
    sys.exit(main())
