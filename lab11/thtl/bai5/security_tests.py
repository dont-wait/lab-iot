#!/usr/bin/env python3
"""Kiểm thử bảo mật Lab 11 Bài 5 (chỉ dùng thư viện chuẩn).

  1) Xác thực MQTT: gửi gói CONNECT với thông tin đúng/sai, đọc mã CONNACK.
  2) Lệnh điều khiển: gửi RPC hợp lệ và không hợp lệ qua ThingsBoard REST, so mã lỗi của thiết bị.

Ví dụ:
  python security_tests.py --host https://demo.thingsboard.io --user EMAIL --password PW ^
      --device-uuid DEVICE_UUID --token DEVICE_ACCESS_TOKEN
Biến môi trường thay cho tham số: TB_USER, TB_PASSWORD, TB_DEVICE_TOKEN.
Không in token hoặc mật khẩu ra màn hình. JSON lỗi cú pháp không đi qua REST được:
hãy dùng lệnh Serial "raw <json>" trên ESP32.
"""
import argparse
import csv
import json
import os
import socket
import sys
import urllib.error
import urllib.request
from urllib.parse import urlparse

DEVICE_ID = "ESP32_01"

CONNACK = {0: "ACCEPTED", 1: "BAD_PROTOCOL", 2: "BAD_CLIENT_ID", 3: "UNAVAILABLE", 4: "BAD_CREDENTIALS", 5: "NOT_AUTHORIZED"}


def connack_name(code):
    return "NO_RESPONSE" if code is None else CONNACK.get(code, str(code))


def mqtt_connack(host, port, client_id, username, password=None, timeout=8):
    """Gửi MQTT 3.1.1 CONNECT tối thiểu, trả về return code của CONNACK."""

    def field(data):
        raw = data.encode("utf-8")
        return len(raw).to_bytes(2, "big") + raw

    flags = 0x02
    payload = field(client_id)
    if username is not None:
        flags |= 0x80
        payload += field(username)
        if password:
            flags |= 0x40
            payload += field(password)
    variable = field("MQTT") + bytes([4, flags]) + (30).to_bytes(2, "big")
    body = variable + payload
    packet = bytes([0x10, len(body)]) + body if len(body) < 128 else None
    if packet is None:
        raise ValueError("Goi CONNECT qua dai")
    with socket.create_connection((host, port), timeout=timeout) as sock:
        sock.sendall(packet)
        data = sock.recv(4)
    if len(data) < 4 or data[0] != 0x20:
        return None
    return data[3]


def rpc(host, jwt, device_uuid, method, params, timeout_ms=6000):
    url = host.rstrip("/") + "/api/plugins/rpc/twoway/" + device_uuid
    body = json.dumps({"method": method, "params": params, "timeout": timeout_ms}).encode("utf-8")
    request = urllib.request.Request(
        url, data=body, method="POST",
        headers={"Content-Type": "application/json", "X-Authorization": "Bearer " + jwt},
    )
    try:
        with urllib.request.urlopen(request, timeout=timeout_ms / 1000 + 5) as response:
            return json.loads(response.read().decode("utf-8") or "{}")
    except urllib.error.HTTPError as error:
        return {"http_error": error.code}
    except (urllib.error.URLError, OSError) as error:
        return {"http_error": str(error)}


def login(host, user, password):
    request = urllib.request.Request(
        host.rstrip("/") + "/api/auth/login",
        data=json.dumps({"username": user, "password": password}).encode("utf-8"),
        headers={"Content-Type": "application/json"}, method="POST",
    )
    with urllib.request.urlopen(request, timeout=10) as response:
        return json.loads(response.read().decode("utf-8"))["token"]


# (tên, method, params, mã lỗi mong đợi; None = được chấp nhận)
COMMAND_CASES = [
    ("Dat MANUAL hop le", "setMode", {"device_id": DEVICE_ID, "mode": "MANUAL"}, None),
    ("Bat quat hop le (MANUAL)", "control", {"device_id": DEVICE_ID, "device": "fan", "action": "ON"}, None),
    ("Thieu device_id", "control", {"device": "fan", "action": "ON"}, "MISSING_DEVICE_ID"),
    ("device_id sai kieu", "control", {"device_id": 123, "device": "fan", "action": "ON"}, "BAD_TYPE_DEVICE_ID"),
    ("Sai ma thiet bi", "control", {"device_id": "ESP32_99", "device": "fan", "action": "ON"}, "WRONG_DEVICE_ID"),
    ("Thieu action", "control", {"device_id": DEVICE_ID, "device": "fan"}, "MISSING_ACTION"),
    ("action sai gia tri", "control", {"device_id": DEVICE_ID, "device": "fan", "action": "TOGGLE"}, "BAD_ACTION"),
    ("action sai kieu", "control", {"device_id": DEVICE_ID, "device": "fan", "action": True}, "BAD_TYPE_ACTION"),
    ("Thiet bi khong ton tai", "control", {"device_id": DEVICE_ID, "device": "heater", "action": "ON"}, "UNKNOWN_DEVICE"),
    ("mode sai gia tri", "setMode", {"device_id": DEVICE_ID, "mode": "TURBO"}, "BAD_MODE"),
    ("Thieu mode", "setMode", {"device_id": DEVICE_ID}, "MISSING_MODE"),
    ("params khong phai object", "control", "ON", "BAD_PARAMS"),
    ("Lenh la", "reboot", {"device_id": DEVICE_ID}, "UNKNOWN_METHOD"),
    ("Dat AUTO hop le", "setMode", {"device_id": DEVICE_ID, "mode": "AUTO"}, None),
    ("Lenh tay khi AUTO", "control", {"device_id": DEVICE_ID, "device": "fan", "action": "ON"}, "REJECTED_AUTO_MODE"),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", default="https://demo.thingsboard.io")
    parser.add_argument("--user", default=os.environ.get("TB_USER"))
    parser.add_argument("--password", default=os.environ.get("TB_PASSWORD"))
    parser.add_argument("--device-uuid")
    parser.add_argument("--token", default=os.environ.get("TB_DEVICE_TOKEN"))
    parser.add_argument("--out", default="security_results.csv")
    args = parser.parse_args()

    rows = []
    mqtt_host = urlparse(args.host).hostname

    print("== Xac thuc MQTT ==")
    auth_cases = [("Token sai", "WRONG_TOKEN_FOR_TEST", False), ("Token rong", "", False)]
    if args.token:
        auth_cases.insert(0, ("Token dung", args.token, True))
    for name, token, should_pass in auth_cases:
        try:
            code = mqtt_connack(mqtt_host, 1883, "security-test", token)
        except (OSError, ValueError) as error:
            code = None
            print("  Loi ket noi:", error, file=sys.stderr)
        ok = (code == 0) if should_pass else (code is not None and code != 0)
        print("  %-12s -> CONNACK %s (%s)  %s" % (name, code, connack_name(code), "PASS" if ok else "FAIL"))
        rows.append({"group": "auth", "case": name, "expected": "ACCEPTED" if should_pass else "REFUSED",
                     "actual": connack_name(code), "result": "PASS" if ok else "FAIL"})

    if args.user and args.password and args.device_uuid:
        print("== Lenh dieu khien ==")
        jwt = login(args.host, args.user, args.password)
        for name, method, params, expected in COMMAND_CASES:
            answer = rpc(args.host, jwt, args.device_uuid, method, params)
            if "http_error" in answer:
                actual = "HTTP/timeout: %s" % answer["http_error"]
                ok = False
            elif expected is None:
                actual = "ok" if answer.get("ok") else str(answer.get("error"))
                ok = bool(answer.get("ok"))
            else:
                actual = str(answer.get("error"))
                ok = (answer.get("ok") is False) and answer.get("error") == expected
            print("  %-28s mong doi=%-20s thuc te=%-20s %s" % (name, expected or "ok", actual, "PASS" if ok else "FAIL"))
            rows.append({"group": "command", "case": name, "expected": expected or "ok", "actual": actual,
                         "result": "PASS" if ok else "FAIL"})
    else:
        print("(Bo qua phan lenh: thieu --user/--password/--device-uuid)")

    with open(args.out, "w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=["group", "case", "expected", "actual", "result"])
        writer.writeheader()
        writer.writerows(rows)
    failed = sum(1 for row in rows if row["result"] == "FAIL")
    print("\nTong: %d, loi: %d. Da ghi %s" % (len(rows), failed, args.out))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
