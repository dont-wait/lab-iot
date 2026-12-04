import argparse
import csv
import statistics
import time

import requests


def login(host, user, password):
    r = requests.post(
        f"{host}/api/auth/login", json={"username": user, "password": password}, timeout=10
    )
    r.raise_for_status()
    return r.json()["token"]


def rpc(host, jwt, device_id, method, params, timeout_ms=5000):
    url = f"{host}/api/plugins/rpc/twoway/{device_id}"
    body = {"method": method, "params": params, "timeout": timeout_ms}
    h = {"X-Authorization": f"Bearer {jwt}"}
    t0 = time.perf_counter()
    r = requests.post(url, json=body, headers=h, timeout=timeout_ms / 1000 + 5)
    rtt = (time.perf_counter() - t0) * 1000
    return r, rtt


def pct(data, p):
    if not data:
        return float("nan")
    s = sorted(data)
    k = max(0, min(len(s) - 1, round(p / 100 * (len(s) - 1))))
    return s[k]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("--user", required=True)
    ap.add_argument("--password", required=True)
    ap.add_argument("--device-id", required=True, help="UUID thiết bị trong ThingsBoard")
    ap.add_argument("--esp-id", default="ESP32_01", help="device_id trong firmware")
    ap.add_argument("--n", type=int, default=30)
    ap.add_argument("--gap", type=float, default=1.0, help="giây giữa 2 lệnh")
    ap.add_argument("--label", default="wifi_normal", help="nhãn kịch bản, ghi vào CSV")
    ap.add_argument("--out", default="latency_results.csv")
    a = ap.parse_args()

    jwt = login(a.host, a.user, a.password)
    r, _ = rpc(a.host, jwt, a.device_id, "setMode", {"device_id": a.esp_id, "mode": "MANUAL"})
    print("setMode MANUAL ->", r.status_code, r.text)

    rows, rtts, ups, downs, fails = [], [], [], [], 0
    for i in range(1, a.n + 1):
        state = i % 2 == 1
        ts_send = int(time.time() * 1000)
        params = {"device_id": a.esp_id, "state": state, "req_id": i, "ts": ts_send}
        try:
            r, rtt = rpc(a.host, jwt, a.device_id, "setFan", params)
            ts_recv = int(time.time() * 1000)
            ok = r.status_code == 200
            data = r.json() if ok and r.text else {}
            ok = ok and data.get("ok", False) and data.get("fan") == state
        except Exception as e:  # timeout, mất mạng...
            ok, rtt, data, ts_recv = False, float("nan"), {"error": str(e)}, None

        up = down = None
        if ok and "t_dev_recv" in data:
            up = data["t_dev_recv"] - ts_send
            down = ts_recv - data["t_dev_recv"]
            ups.append(up)
            downs.append(down)
        if ok:
            rtts.append(rtt)
        else:
            fails += 1

        rows.append(
            {
                "label": a.label,
                "req_id": i,
                "cmd": f"fan={state}",
                "ok": ok,
                "rtt_ms": round(rtt, 1),
                "uplink_ms": up,
                "downlink_ms": down,
                "proc_us": data.get("proc_us"),
                "error": data.get("error", ""),
            }
        )
        print(f"#{i:02d} fan={state!s:5} ok={ok!s:5} rtt={rtt:7.1f} ms  up={up} down={down}")
        time.sleep(a.gap)

    rpc(a.host, jwt, a.device_id, "setMode", {"device_id": a.esp_id, "mode": "AUTO"})

    with open(a.out, "a", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        if f.tell() == 0:
            w.writeheader()
        w.writerows(rows)

    print("\n===== KẾT QUẢ:", a.label, "=====")
    print(
        f"Số lệnh: {a.n}  | Thành công: {len(rtts)}  | Lỗi/timeout: {fails} "
        f"({fails / a.n * 100:.1f}%)"
    )
    if rtts:
        print(
            f"RTT (ms): min={min(rtts):.0f}  avg={statistics.mean(rtts):.0f}  "
            f"p50={pct(rtts, 50):.0f}  p95={pct(rtts, 95):.0f}  max={max(rtts):.0f}"
        )
    if ups:
        print(
            f"Uplink App->ESP32 avg={statistics.mean(ups):.0f} ms | "
            f"Downlink ESP32->App avg={statistics.mean(downs):.0f} ms (ước lượng, phụ thuộc NTP)"
        )
    print("Đã ghi:", a.out)


if __name__ == "__main__":
    main()
