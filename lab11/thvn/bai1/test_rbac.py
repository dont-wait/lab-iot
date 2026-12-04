"""Automated verification for Platform RBAC and Broker ACL (zero external deps)."""

from __future__ import annotations

import json
import os
import threading
import unittest
import urllib.error
import urllib.request
from typing import Any

from rbac_core import ROLE_ADMIN, ROLE_VIEWER, BrokerACL
from server import create_server


class RBACVerificationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        os.environ["IOT_QUIET_LOG"] = "1"
        cls.server, cls.platform, cls.stop_event = create_server("127.0.0.1", 0)
        port = cls.server.server_address[1]
        cls.base_url = f"http://127.0.0.1:{port}"
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls) -> None:
        cls.stop_event.set()
        cls.server.shutdown()
        cls.server.server_close()

    def _request(
        self,
        method: str,
        path: str,
        body: dict[str, Any] | None = None,
        token: str | None = None,
    ) -> tuple[int, dict[str, Any]]:
        data = None if body is None else json.dumps(body).encode("utf-8")
        headers: dict[str, str] = {}
        if data is not None:
            headers["Content-Type"] = "application/json"
        if token is not None:
            headers["Authorization"] = f"Bearer {token}"

        req = urllib.request.Request(
            f"{self.base_url}{path}", data=data, headers=headers, method=method
        )
        try:
            with urllib.request.urlopen(req, timeout=5) as resp:
                return resp.status, json.loads(resp.read().decode("utf-8"))
        except urllib.error.HTTPError as err:
            try:
                return err.code, json.loads(err.read().decode("utf-8"))
            finally:
                err.close()

    def _login(self, username: str, password: str) -> str:
        status, data = self._request(
            "POST", "/api/login", {"username": username, "password": password}
        )
        self.assertEqual(status, 200, f"Login failed for {username}: {data}")
        return data["token"]

    def test_broker_acl_topic_rules(self) -> None:
        acl = BrokerACL()
        self.assertTrue(acl.authorize_subscribe(ROLE_ADMIN, "devices/ESP32_01/telemetry"))
        self.assertTrue(acl.authorize_subscribe(ROLE_VIEWER, "devices/ESP32_01/telemetry"))
        self.assertTrue(acl.authorize_publish(ROLE_ADMIN, "devices/ESP32_01/control"))
        self.assertFalse(acl.authorize_publish(ROLE_VIEWER, "devices/ESP32_01/control"))

    def test_unauthenticated_rejected(self) -> None:
        status, _ = self._request("GET", "/api/devices")
        self.assertEqual(status, 401)
        status, _ = self._request(
            "POST", "/api/devices/ESP32_01/control", {"led": True}
        )
        self.assertEqual(status, 401)

    def test_admin_can_monitor_and_control(self) -> None:
        admin_token = self._login("admin", "admin123")

        status, dev_data = self._request("GET", "/api/devices", token=admin_token)
        self.assertEqual(status, 200)
        self.assertEqual(dev_data["devices"][0]["device_id"], "ESP32_01")

        status, ctrl_data = self._request(
            "POST",
            "/api/devices/ESP32_01/control",
            {"led": True, "fan_speed": 75},
            token=admin_token,
        )
        self.assertEqual(status, 200)
        self.assertTrue(ctrl_data["device"]["led"])
        self.assertEqual(ctrl_data["device"]["fan_speed"], 75)
        self.assertEqual(ctrl_data["device"]["last_command_by"], "admin")

    def test_viewer_can_monitor_but_cannot_control(self) -> None:
        admin_token = self._login("admin", "admin123")
        # Ensure known baseline state
        self._request(
            "POST",
            "/api/devices/ESP32_01/control",
            {"led": False, "fan_speed": 20},
            token=admin_token,
        )

        viewer_token = self._login("viewer", "viewer123")

        # 1. Viewer CAN read telemetry
        status, dev_data = self._request("GET", "/api/devices", token=viewer_token)
        self.assertEqual(status, 200)
        self.assertFalse(dev_data["devices"][0]["led"])
        self.assertEqual(dev_data["devices"][0]["fan_speed"], 20)

        # 2. Viewer CANNOT send control command directly to Platform/Broker API
        status, err_data = self._request(
            "POST",
            "/api/devices/ESP32_01/control",
            {"led": True, "fan_speed": 100},
            token=viewer_token,
        )
        self.assertEqual(status, 403)
        self.assertIn("Tu choi quyen", err_data["error"])

        # 3. Verify device state was NOT modified
        status, after_data = self._request("GET", "/api/devices", token=viewer_token)
        self.assertEqual(status, 200)
        self.assertFalse(after_data["devices"][0]["led"])
        self.assertEqual(after_data["devices"][0]["fan_speed"], 20)

        # 4. Verify DENIED event was recorded in Audit Log
        status, audit_data = self._request("GET", "/api/audit", token=viewer_token)
        self.assertEqual(status, 200)
        denied = [
            log
            for log in audit_data["logs"]
            if log["username"] == "viewer" and log["status"] == "DENIED"
        ]
        self.assertTrue(len(denied) >= 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
