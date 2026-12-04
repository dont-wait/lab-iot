#pragma once

#include <Arduino.h>

namespace config {
constexpr char MQTT_HOST[] = "demo.thingsboard.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char DEVICE_ID[] = "ESP32_01";
constexpr char MQTT_TELEMETRY_TOPIC[] = "v1/devices/me/telemetry";

// Dùng Wokwi-GUEST trong mô phỏng; cập nhật nếu môi trường Wi-Fi khác.
constexpr char WIFI_SSID[] = "Wokwi-GUEST";
constexpr char WIFI_PASSWORD[] = "";

// Để trống nếu Broker cho phép kết nối ẩn danh.
// Nếu Platform yêu cầu xác thực, điền thông tin do chính Platform cấp.
constexpr char MQTT_USERNAME[] = "";
constexpr char MQTT_PASSWORD[] = "";

constexpr uint32_t HEARTBEAT_INTERVAL_MS = 10000;
constexpr uint32_t RECONNECT_INTERVAL_MS = 5000;
constexpr uint32_t AUTH_RETRY_INTERVAL_MS = 30000;
}  // namespace config
