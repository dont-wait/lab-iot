#pragma once

#include <Arduino.h>

namespace config {
constexpr char WIFI_SSID[] = "Wokwi-GUEST";
constexpr char WIFI_PASSWORD[] = "";
constexpr uint8_t WIFI_CHANNEL = 6;  // Kênh AP Wokwi-GUEST.

// ThingsBoard: dán access token của thiết bị vào đây; không commit token thật.
constexpr char MQTT_HOST[] = "demo.thingsboard.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char MQTT_ACCESS_TOKEN[] = "REPLACE_WITH_DEVICE_ACCESS_TOKEN";
constexpr char MQTT_TELEMETRY_TOPIC[] = "v1/devices/me/telemetry";

constexpr char DEVICE_ID[] = "ESP32_01";

constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t LDR_PIN = 34;
constexpr uint8_t FAN_PIN = 18;  // LED mô phỏng quạt; dùng transistor nếu nối quạt thật.
constexpr uint8_t LED_PIN = 19;
// Đặt true nếu cảm biến ánh sáng cho giá trị ngược (sáng -> số nhỏ).
constexpr bool LIGHT_INVERT = false;

constexpr float FAN_ON_TEMPERATURE = 35.0;
constexpr float FAN_OFF_TEMPERATURE = 30.0;
constexpr int LED_ON_LIGHT = 300;
constexpr int LED_OFF_LIGHT = 500;

constexpr uint32_t SENSOR_INTERVAL_MS = 2000;
constexpr uint32_t PUBLISH_INTERVAL_MS = 5000;
constexpr uint32_t RECONNECT_INTERVAL_MS = 5000;
}  // namespace config
