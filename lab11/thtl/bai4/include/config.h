#pragma once

#include <Arduino.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Sao chep include/secrets.example.h thanh include/secrets.h va dien token ThingsBoard."
#endif

namespace config {
constexpr char MQTT_HOST[] = "demo.thingsboard.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char DEVICE_ID[] = "ESP32_LAB11_BAI4";
constexpr char MQTT_TELEMETRY_TOPIC[] = "v1/devices/me/telemetry";
constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t LDR_PIN = 34;
constexpr uint8_t FAN_PIN = 18;  // LED xanh mô phỏng quạt
constexpr uint8_t LED_PIN = 19;  // LED đỏ mô phỏng đèn
constexpr bool LIGHT_INVERT = true;  // Module LDR Wokwi: sáng hơn -> ADC nhỏ hơn
constexpr uint32_t SENSOR_INTERVAL_MS = 2000;
constexpr uint32_t PUBLISH_INTERVAL_MS = 5000;
constexpr uint32_t RECONNECT_INTERVAL_MS = 5000;
constexpr uint32_t AUTH_RETRY_INTERVAL_MS = 30000;
constexpr uint32_t DEMO_INTERVAL_MS = 6000;
}  // namespace config
