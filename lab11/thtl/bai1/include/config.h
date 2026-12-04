#pragma once

#include <Arduino.h>

// Thông tin xác thực nằm riêng trong secrets.h (không được commit).
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Thieu include/secrets.h: sao chep include/secrets.example.h thanh include/secrets.h roi dien thong tin."
#endif

namespace config {
// Thông tin không bí mật: Broker, cổng, mã thiết bị.
constexpr char MQTT_HOST[] = "demo.thingsboard.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char DEVICE_ID[] = "ESP32_01";
constexpr char MQTT_TELEMETRY_TOPIC[] = "v1/devices/me/telemetry";

constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t LDR_PIN = 34;
constexpr bool LIGHT_INVERT = false;  // true nếu cảm biến ánh sáng cho giá trị ngược

constexpr uint32_t PUBLISH_INTERVAL_MS = 5000;
constexpr uint32_t RECONNECT_INTERVAL_MS = 5000;
// Sai thông tin xác thực thì thử lại thưa hơn để không dồn dập vào Broker.
constexpr uint32_t AUTH_RETRY_INTERVAL_MS = 30000;
}  // namespace config
