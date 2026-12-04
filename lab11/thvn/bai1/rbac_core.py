"""Core RBAC (Platform) and ACL (Broker) logic for IoT monitoring & control."""

from __future__ import annotations

import hashlib
import hmac
import math
import secrets
import threading
import time
from dataclasses import dataclass, field
from typing import Any

ROLE_ADMIN = "admin"
ROLE_VIEWER = "viewer"

PERM_TELEMETRY_READ = "telemetry:read"
PERM_DEVICE_CONTROL = "device:control"
PERM_AUDIT_READ = "audit:read"

ROLE_PERMISSIONS: dict[str, set[str]] = {
    ROLE_ADMIN: {PERM_TELEMETRY_READ, PERM_DEVICE_CONTROL, PERM_AUDIT_READ},
    ROLE_VIEWER: {PERM_TELEMETRY_READ, PERM_AUDIT_READ},
}


class AuthorizationError(PermissionError):
    """Raised when Platform RBAC or Broker ACL denies an action."""


class AuthenticationError(PermissionError):
    """Raised when credentials or session tokens are invalid."""


@dataclass(frozen=True)
class UserAccount:
    username: str
    role: str
    salt: str
    password_hash: str


def _hash_password(password: str, salt: str) -> str:
    digest = hashlib.pbkdf2_hmac(
        "sha256", password.encode("utf-8"), salt.encode("utf-8"), 100_000
    )
    return digest.hex()


def _matches_topic(pattern: str, topic: str) -> bool:
    """Match MQTT-style topic with '+' single-level wildcard."""
    p_parts = pattern.split("/")
    t_parts = topic.split("/")
    if len(p_parts) != len(t_parts):
        return False
    return all(p == "+" or p == t for p, t in zip(p_parts, t_parts))


class BrokerACL:
    """Broker-side topic ACL enforced independently of any Dashboard UI."""

    SUBSCRIBE_RULES: dict[str, tuple[str, ...]] = {
        ROLE_ADMIN: ("devices/+/telemetry", "devices/+/state", "devices/+/control"),
        ROLE_VIEWER: ("devices/+/telemetry", "devices/+/state"),
    }

    PUBLISH_RULES: dict[str, tuple[str, ...]] = {
        ROLE_ADMIN: ("devices/+/control",),
        ROLE_VIEWER: (),
    }

    def authorize_subscribe(self, role: str, topic: str) -> bool:
        patterns = self.SUBSCRIBE_RULES.get(role, ())
        return any(_matches_topic(pat, topic) for pat in patterns)

    def authorize_publish(self, role: str, topic: str) -> bool:
        patterns = self.PUBLISH_RULES.get(role, ())
        return any(_matches_topic(pat, topic) for pat in patterns)


@dataclass
class DeviceState:
    device_id: str
    name: str
    led: bool = False
    fan_speed: int = 0
    temperature: float = 27.5
    humidity: float = 62.0
    last_updated: float = field(default_factory=time.time)
    last_command_by: str = "system"

    def to_dict(self) -> dict[str, Any]:
        return {
            "device_id": self.device_id,
            "name": self.name,
            "led": self.led,
            "fan_speed": self.fan_speed,
            "temperature": round(self.temperature, 2),
            "humidity": round(self.humidity, 2),
            "last_updated": self.last_updated,
            "last_command_by": self.last_command_by,
        }


class IoTPlatform:
    """Simulated IoT Platform + MQTT Broker with server-side RBAC & ACL."""

    def __init__(self) -> None:
        self._lock = threading.RLock()
        self.acl = BrokerACL()
        self._users: dict[str, UserAccount] = {}
        self._sessions: dict[str, tuple[str, float]] = {}
        self._devices: dict[str, DeviceState] = {
            "ESP32_01": DeviceState(device_id="ESP32_01", name="Phong Lab ESP32"),
        }
        self._audit_logs: list[dict[str, Any]] = []
        self._tick_count = 0

        self._register_default_users()

    def _register_default_users(self) -> None:
        defaults = [
            ("admin", "admin123", ROLE_ADMIN),
            ("viewer", "viewer123", ROLE_VIEWER),
        ]
        for username, password, role in defaults:
            salt = secrets.token_hex(16)
            self._users[username] = UserAccount(
                username=username,
                role=role,
                salt=salt,
                password_hash=_hash_password(password, salt),
            )

    def _record_audit(
        self,
        username: str,
        role: str,
        action: str,
        target: str,
        allowed: bool,
        detail: str,
    ) -> None:
        entry = {
            "timestamp": time.strftime("%Y-%m-%d %H:%M:%S"),
            "username": username,
            "role": role,
            "action": action,
            "target": target,
            "status": "ALLOWED" if allowed else "DENIED",
            "detail": detail,
        }
        self._audit_logs.insert(0, entry)
        if len(self._audit_logs) > 100:
            self._audit_logs.pop()

    def authenticate(self, username: str, password: str) -> dict[str, Any]:
        with self._lock:
            account = self._users.get(username)
            if account is None:
                self._record_audit(
                    username or "<empty>",
                    "unknown",
                    "LOGIN",
                    "platform",
                    False,
                    "Unknown username",
                )
                raise AuthenticationError("Sai ten dang nhap hoac mat khau.")

            candidate = _hash_password(password, account.salt)
            if not hmac.compare_digest(candidate, account.password_hash):
                self._record_audit(
                    username,
                    account.role,
                    "LOGIN",
                    "platform",
                    False,
                    "Invalid password",
                )
                raise AuthenticationError("Sai ten dang nhap hoac mat khau.")

            token = secrets.token_urlsafe(32)
            self._sessions[token] = (account.username, time.time() + 3600)
            self._record_audit(
                account.username,
                account.role,
                "LOGIN",
                "platform",
                True,
                "Authenticated successfully",
            )
            return {
                "token": token,
                "username": account.username,
                "role": account.role,
                "permissions": sorted(ROLE_PERMISSIONS[account.role]),
            }

    def logout(self, token: str) -> None:
        with self._lock:
            self._sessions.pop(token, None)

    def resolve_user(self, token: str | None) -> UserAccount:
        if not token:
            raise AuthenticationError("Thieu token xac thuc.")
        with self._lock:
            session = self._sessions.get(token)
            if session is None:
                raise AuthenticationError("Token khong hop le hoac da het han.")
            username, expires_at = session
            if time.time() > expires_at:
                self._sessions.pop(token, None)
                raise AuthenticationError("Phien dang nhap da het han.")
            return self._users[username]

    def _require_permission(self, user: UserAccount, permission: str, target: str) -> None:
        allowed_perms = ROLE_PERMISSIONS.get(user.role, set())
        if permission not in allowed_perms:
            self._record_audit(
                user.username,
                user.role,
                permission,
                target,
                False,
                f"Platform RBAC denied: role '{user.role}' lacks '{permission}'",
            )
            raise AuthorizationError(
                f"Tu choi quyen (Platform RBAC): vai tro '{user.role}' khong co quyen '{permission}'."
            )

    def get_devices(self, user: UserAccount) -> list[dict[str, Any]]:
        with self._lock:
            self._require_permission(user, PERM_TELEMETRY_READ, "devices")
            topic = "devices/+/telemetry"
            if not self.acl.authorize_subscribe(user.role, topic):
                self._record_audit(
                    user.username,
                    user.role,
                    f"SUBSCRIBE {topic}",
                    "broker",
                    False,
                    "Broker ACL denied subscribe",
                )
                raise AuthorizationError("Tu choi quyen (Broker ACL): khong duoc doc telemetry.")
            return [dev.to_dict() for dev in self._devices.values()]

    def control_device(
        self, user: UserAccount, device_id: str, payload: dict[str, Any]
    ) -> dict[str, Any]:
        topic = f"devices/{device_id}/control"
        with self._lock:
            self._require_permission(user, PERM_DEVICE_CONTROL, topic)

            if not self.acl.authorize_publish(user.role, topic):
                self._record_audit(
                    user.username,
                    user.role,
                    f"PUBLISH {topic}",
                    device_id,
                    False,
                    f"Broker ACL denied publish for role '{user.role}'",
                )
                raise AuthorizationError(
                    f"Tu choi quyen (Broker ACL): vai tro '{user.role}' khong duoc publish toi '{topic}'."
                )

            device = self._devices.get(device_id)
            if device is None:
                raise KeyError(f"Khong tim thay thiet bi '{device_id}'.")

            if "led" in payload:
                device.led = bool(payload["led"])
            if "fan_speed" in payload:
                speed = int(payload["fan_speed"])
                if not 0 <= speed <= 100:
                    raise ValueError("fan_speed phai nam trong khoang 0..100.")
                device.fan_speed = speed

            device.last_updated = time.time()
            device.last_command_by = user.username
            self._record_audit(
                user.username,
                user.role,
                f"PUBLISH {topic}",
                device_id,
                True,
                f"Applied command: led={device.led}, fan_speed={device.fan_speed}%",
            )
            return device.to_dict()

    def get_audit_logs(self, user: UserAccount) -> list[dict[str, Any]]:
        with self._lock:
            self._require_permission(user, PERM_AUDIT_READ, "audit")
            return list(self._audit_logs)

    def step_telemetry(self) -> None:
        """Advance simulated sensor telemetry."""
        with self._lock:
            self._tick_count += 1
            for dev in self._devices.values():
                cooling = 0.03 * dev.fan_speed
                base_temp = 27.5 + 1.5 * math.sin(self._tick_count / 5.0) - cooling
                base_hum = 62.0 + 3.0 * math.cos(self._tick_count / 7.0)
                dev.temperature = max(18.0, min(40.0, base_temp))
                dev.humidity = max(30.0, min(90.0, base_hum))
                dev.last_updated = time.time()
