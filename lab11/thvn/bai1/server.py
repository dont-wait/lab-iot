"""Zero-dependency HTTP IoT Platform & Dashboard server with RBAC + Broker ACL."""

from __future__ import annotations

import json
import os
import threading
import time
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Any
from urllib.parse import urlparse

from rbac_core import AuthenticationError, AuthorizationError, IoTPlatform

DASHBOARD_HTML = r"""<!DOCTYPE html>
<html lang="vi">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>IoT Platform - Phan quyen RBAC & Broker ACL</title>
  <style>
    :root {
      --bg: #0f172a; --card: #1e293b; --border: #334155;
      --text: #e2e8f0; --muted: #94a3b8;
      --accent: #38bdf8; --ok: #22c55e; --warn: #f59e0b; --err: #ef4444;
    }
    * { box-sizing: border-box; font-family: system-ui, -apple-system, sans-serif; }
    body { margin: 0; background: var(--bg); color: var(--text); padding: 24px; }
    .container { max-width: 1020px; margin: 0 auto; display: grid; gap: 16px; }
    .card { background: var(--card); border: 1px solid var(--border); border-radius: 10px; padding: 18px; }
    h1, h2, h3 { margin: 0 0 12px 0; }
    .row { display: flex; gap: 12px; flex-wrap: wrap; align-items: center; }
    .grid-2 { display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 16px; }
    input, button { padding: 8px 12px; border-radius: 6px; border: 1px solid var(--border); font-size: 14px; }
    input { background: #0f172a; color: var(--text); }
    button { background: var(--accent); color: #0f172a; font-weight: 600; cursor: pointer; border: none; }
    button.secondary { background: #334155; color: var(--text); }
    button.danger { background: var(--err); color: #fff; }
    button:disabled { opacity: 0.45; cursor: not-allowed; }
    .badge { padding: 4px 10px; border-radius: 999px; font-size: 12px; font-weight: 700; text-transform: uppercase; }
    .badge.admin { background: rgba(34,197,94,.2); color: var(--ok); border: 1px solid var(--ok); }
    .badge.viewer { background: rgba(245,158,11,.2); color: var(--warn); border: 1px solid var(--warn); }
    .metric { font-size: 28px; font-weight: 700; color: var(--accent); }
    .muted { color: var(--muted); font-size: 13px; }
    .status-box { padding: 10px 12px; border-radius: 6px; font-size: 13px; margin-top: 10px; display: none; }
    .status-box.ok { display: block; background: rgba(34,197,94,.15); border: 1px solid var(--ok); color: #bbf7d0; }
    .status-box.err { display: block; background: rgba(239,68,68,.15); border: 1px solid var(--err); color: #fecaca; }
    table { width: 100%; border-collapse: collapse; font-size: 13px; }
    th, td { text-align: left; padding: 8px; border-bottom: 1px solid var(--border); }
    .pill-ok { color: var(--ok); font-weight: 700; }
    .pill-err { color: var(--err); font-weight: 700; }
  </style>
</head>
<body>
<div class="container">
  <div class="card">
    <h1>IoT Platform &amp; Broker ACL — Phan quyen Giam sat / Dieu khien</h1>
    <p class="muted">
      Quyen duoc kiem tra o phia <strong>Platform RBAC</strong> va <strong>Broker ACL</strong> (backend),
      khong chi an nut tren giao dien.
    </p>
  </div>

  <div class="card" id="loginCard">
    <h2>Dang nhap he thong</h2>
    <div class="row">
      <input id="username" placeholder="Username (admin / viewer)" value="viewer" />
      <input id="password" type="password" placeholder="Password" value="viewer123" />
      <button onclick="login()">Dang nhap</button>
      <button class="secondary" onclick="quickLogin('admin','admin123')">Dung tai khoan Admin</button>
      <button class="secondary" onclick="quickLogin('viewer','viewer123')">Dung tai khoan Viewer</button>
    </div>
    <div id="loginMsg" class="status-box"></div>
  </div>

  <div id="appArea" style="display:none; gap:16px;" class="container">
    <div class="card row" style="justify-content: space-between;">
      <div>
        <strong>Nguoi dung:</strong> <span id="userLabel"></span>
        <span id="roleBadge" class="badge"></span>
        <div class="muted" id="permLabel"></div>
      </div>
      <button class="secondary" onclick="logout()">Dang xuat</button>
    </div>

    <div class="grid-2">
      <div class="card">
        <h3>Giam sat Telemetry (ESP32_01)</h3>
        <div class="row" style="gap:24px; margin-top:8px;">
          <div>
            <div class="muted">Nhiet do</div>
            <div class="metric" id="tempVal">-- °C</div>
          </div>
          <div>
            <div class="muted">Do am</div>
            <div class="metric" id="humVal">-- %</div>
          </div>
        </div>
        <p class="muted" style="margin-top:12px;">
          Trang thai hien tai: LED = <strong id="ledVal">--</strong>,
          Quat = <strong id="fanVal">--</strong>%
          (Cap nhat boi: <span id="byVal">--</span>)
        </p>
      </div>

      <div class="card">
        <h3>Dieu khien thiet bi</h3>
        <div class="row" style="margin-bottom:10px;">
          <button id="btnLedOn" onclick="sendControl({led: true})">Bat LED</button>
          <button id="btnLedOff" class="secondary" onclick="sendControl({led: false})">Tat LED</button>
        </div>
        <div class="row" style="margin-bottom:12px;">
          <label class="muted">Toc do quat:</label>
          <input id="fanInput" type="number" min="0" max="100" value="60" style="width:80px;" />
          <button id="btnFan" onclick="sendControl({fan_speed: Number(document.getElementById('fanInput').value)})">Dat toc do</button>
        </div>
        <hr style="border-color: var(--border);" />
        <p class="muted">Kiem thu bao mat: Gui lenh truc tiep toi API Platform/Broker (bo qua an nut tren UI):</p>
        <button class="danger" onclick="sendControl({led: true, fan_speed: 100})">
          Kiem thu bo qua UI (POST /api/devices/ESP32_01/control)
        </button>
        <div id="ctrlMsg" class="status-box"></div>
      </div>
    </div>

    <div class="card">
      <h3>Nhat ky kiem soat truy cap (Platform RBAC &amp; Broker ACL Audit Log)</h3>
      <table>
        <thead>
          <tr><th>Thoi gian</th><th>Tai khoan</th><th>Vai tro</th><th>Hanh dong</th><th>Ket qua</th><th>Chi tiet</th></tr>
        </thead>
        <tbody id="auditBody"></tbody>
      </table>
    </div>
  </div>
</div>

<script>
let authToken = null;
let currentRole = null;
let pollTimer = null;

function showBox(id, ok, text) {
  const el = document.getElementById(id);
  el.className = "status-box " + (ok ? "ok" : "err");
  el.textContent = text;
}

async function quickLogin(u, p) {
  document.getElementById("username").value = u;
  document.getElementById("password").value = p;
  await login();
}

async function login() {
  const username = document.getElementById("username").value.trim();
  const password = document.getElementById("password").value;
  const res = await fetch("/api/login", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ username, password }),
  });
  const data = await res.json();
  if (!res.ok) {
    showBox("loginMsg", false, data.error || "Dang nhap that bai");
    return;
  }
  authToken = data.token;
  currentRole = data.role;
  document.getElementById("loginMsg").style.display = "none";
  document.getElementById("loginCard").style.display = "none";
  document.getElementById("appArea").style.display = "grid";

  document.getElementById("userLabel").textContent = data.username;
  const badge = document.getElementById("roleBadge");
  badge.textContent = data.role;
  badge.className = "badge " + data.role;
  document.getElementById("permLabel").textContent = "Quyen: " + data.permissions.join(", ");

  const canControl = data.role === "admin";
  document.getElementById("btnLedOn").disabled = !canControl;
  document.getElementById("btnLedOff").disabled = !canControl;
  document.getElementById("btnFan").disabled = !canControl;
  document.getElementById("fanInput").disabled = !canControl;
  document.getElementById("ctrlMsg").style.display = "none";

  await refreshData();
  if (pollTimer) clearInterval(pollTimer);
  pollTimer = setInterval(refreshData, 2000);
}

async function logout() {
  if (authToken) {
    await fetch("/api/logout", {
      method: "POST",
      headers: { "Authorization": "Bearer " + authToken },
    });
  }
  authToken = null;
  currentRole = null;
  if (pollTimer) clearInterval(pollTimer);
  document.getElementById("appArea").style.display = "none";
  document.getElementById("loginCard").style.display = "block";
}

async function refreshData() {
  if (!authToken) return;
  const headers = { "Authorization": "Bearer " + authToken };
  const [devRes, audRes] = await Promise.all([
    fetch("/api/devices", { headers }),
    fetch("/api/audit", { headers }),
  ]);
  if (devRes.ok) {
    const devData = await devRes.json();
    const d = devData.devices[0];
    if (d) {
      document.getElementById("tempVal").textContent = d.temperature + " °C";
      document.getElementById("humVal").textContent = d.humidity + " %";
      document.getElementById("ledVal").textContent = d.led ? "BAT" : "TAT";
      document.getElementById("fanVal").textContent = d.fan_speed;
      document.getElementById("byVal").textContent = d.last_command_by;
    }
  }
  if (audRes.ok) {
    const audData = await audRes.json();
    const tbody = document.getElementById("auditBody");
    tbody.innerHTML = audData.logs.slice(0, 12).map(l => `
      <tr>
        <td>${l.timestamp}</td>
        <td>${l.username}</td>
        <td>${l.role}</td>
        <td>${l.action}</td>
        <td class="${l.status === 'ALLOWED' ? 'pill-ok' : 'pill-err'}">${l.status}</td>
        <td>${l.detail}</td>
      </tr>
    `).join("");
  }
}

async function sendControl(payload) {
  const res = await fetch("/api/devices/ESP32_01/control", {
    method: "POST",
    headers: {
      "Content-Type": "application/json",
      "Authorization": "Bearer " + authToken,
    },
    body: JSON.stringify(payload),
  });
  const data = await res.json();
  if (res.ok) {
    showBox("ctrlMsg", true, `HTTP ${res.status} OK — Dieu khien thanh cong: LED=${data.device.led}, Quat=${data.device.fan_speed}%`);
  } else {
    showBox("ctrlMsg", false, `HTTP ${res.status} — ${data.error}`);
  }
  await refreshData();
}
</script>
</body>
</html>
"""


class IoTRequestHandler(BaseHTTPRequestHandler):
    platform: IoTPlatform

    def log_message(self, format: str, *args: Any) -> None:
        # Suppress default stderr noise during tests; keep output clean.
        if os.environ.get("IOT_QUIET_LOG") != "1":
            super().log_message(format, *args)

    def _send_json(self, status: int, payload: dict[str, Any]) -> None:
        body = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _read_json(self) -> dict[str, Any]:
        length = int(self.headers.get("Content-Length", "0"))
        if length <= 0:
            return {}
        raw = self.rfile.read(length)
        return json.loads(raw.decode("utf-8"))

    def _bearer_token(self) -> str | None:
        header = self.headers.get("Authorization", "")
        if header.startswith("Bearer "):
            return header[7:].strip()
        return None

    def do_GET(self) -> None:
        path = urlparse(self.path).path
        if path == "/":
            body = DASHBOARD_HTML.encode("utf-8")
            self.send_response(HTTPStatus.OK)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        try:
            user = self.platform.resolve_user(self._bearer_token())
            if path == "/api/devices":
                devices = self.platform.get_devices(user)
                self._send_json(HTTPStatus.OK, {"devices": devices})
                return
            if path == "/api/audit":
                logs = self.platform.get_audit_logs(user)
                self._send_json(HTTPStatus.OK, {"logs": logs})
                return
            self._send_json(HTTPStatus.NOT_FOUND, {"error": "Khong tim thay endpoint."})
        except AuthenticationError as exc:
            self._send_json(HTTPStatus.UNAUTHORIZED, {"error": str(exc)})
        except AuthorizationError as exc:
            self._send_json(HTTPStatus.FORBIDDEN, {"error": str(exc)})

    def do_POST(self) -> None:
        path = urlparse(self.path).path
        if path == "/api/login":
            try:
                body = self._read_json()
                session = self.platform.authenticate(
                    str(body.get("username", "")),
                    str(body.get("password", "")),
                )
                self._send_json(HTTPStatus.OK, session)
            except (AuthenticationError, json.JSONDecodeError) as exc:
                self._send_json(HTTPStatus.UNAUTHORIZED, {"error": str(exc)})
            return

        if path == "/api/logout":
            token = self._bearer_token()
            if token:
                self.platform.logout(token)
            self._send_json(HTTPStatus.OK, {"ok": True})
            return

        if path.startswith("/api/devices/") and path.endswith("/control"):
            parts = path.strip("/").split("/")
            if len(parts) != 4:
                self._send_json(HTTPStatus.BAD_REQUEST, {"error": "URL khong hop le."})
                return
            device_id = parts[2]
            try:
                user = self.platform.resolve_user(self._bearer_token())
                body = self._read_json()
                device = self.platform.control_device(user, device_id, body)
                self._send_json(HTTPStatus.OK, {"device": device})
            except AuthenticationError as exc:
                self._send_json(HTTPStatus.UNAUTHORIZED, {"error": str(exc)})
            except AuthorizationError as exc:
                self._send_json(HTTPStatus.FORBIDDEN, {"error": str(exc)})
            except KeyError as exc:
                self._send_json(HTTPStatus.NOT_FOUND, {"error": str(exc)})
            except (ValueError, json.JSONDecodeError) as exc:
                self._send_json(HTTPStatus.BAD_REQUEST, {"error": str(exc)})
            return

        self._send_json(HTTPStatus.NOT_FOUND, {"error": "Khong tim thay endpoint."})


def create_server(host: str = "127.0.0.1", port: int = 8080) -> tuple[ThreadingHTTPServer, IoTPlatform, threading.Event]:
    platform = IoTPlatform()
    stop_event = threading.Event()

    class BoundHandler(IoTRequestHandler):
        pass

    BoundHandler.platform = platform
    server = ThreadingHTTPServer((host, port), BoundHandler)

    def telemetry_loop() -> None:
        while not stop_event.is_set():
            platform.step_telemetry()
            stop_event.wait(2.0)

    threading.Thread(target=telemetry_loop, daemon=True).start()
    return server, platform, stop_event


def main() -> None:
    host = os.environ.get("IOT_HOST", "127.0.0.1")
    port = int(os.environ.get("IOT_PORT", "8080"))
    server, _, stop_event = create_server(host, port)
    print(f"IoT Platform dang chay tai: http://{host}:{port}")
    print("Tai khoan mau:")
    print("  - Admin  : admin  / admin123  (giam sat + dieu khien)")
    print("  - Viewer : viewer / viewer123 (chi giam sat)")
    print("Nhan Ctrl+C de dung.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        stop_event.set()
        server.shutdown()
        server.server_close()


if __name__ == "__main__":
    main()
