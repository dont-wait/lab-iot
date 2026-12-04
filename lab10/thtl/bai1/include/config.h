#pragma once

#include <Arduino.h>

namespace config {
constexpr char WIFI_SSID[] = "Wokwi-GUEST";
constexpr char WIFI_PASSWORD[] = "";

// ThingsBoard: Devices > chọn thiết bị > Copy access token. Không đưa token thật lên Git.
constexpr char MQTT_HOST[] = "demo.thingsboard.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char MQTT_ACCESS_TOKEN[] = "REPLACE_WITH_DEVICE_ACCESS_TOKEN";
constexpr char MQTT_TELEMETRY_TOPIC[] = "v1/devices/me/telemetry";

constexpr char DEVICE_ID[] = "ESP32_01";

constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t LDR_PIN = 34;
// Đặt true nếu cảm biến ánh sáng cho giá trị ngược (sáng -> số nhỏ).
constexpr bool LIGHT_INVERT = false;

constexpr uint32_t PUBLISH_INTERVAL_MS = 5000;
constexpr uint32_t RECONNECT_INTERVAL_MS = 5000;
}  // namespace config
