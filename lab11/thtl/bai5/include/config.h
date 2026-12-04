#pragma once

#include <Arduino.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Sao chep include/secrets.example.h thanh include/secrets.h va dien thong tin."
#endif

namespace config {
constexpr char MQTT_HOST[] = "demo.thingsboard.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char DEVICE_ID[] = "ESP32_01";

constexpr char TOPIC_TELEMETRY[] = "v1/devices/me/telemetry";
constexpr char TOPIC_RPC_REQUEST_SUB[] = "v1/devices/me/rpc/request/+";
constexpr char TOPIC_RPC_REQUEST_PREFIX[] = "v1/devices/me/rpc/request/";
constexpr char TOPIC_RPC_RESPONSE_PREFIX[] = "v1/devices/me/rpc/response/";

constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t LDR_PIN = 34;
constexpr uint8_t FAN_PIN = 18;
constexpr uint8_t LED_PIN = 19;
constexpr bool LIGHT_INVERT = false;  // true nếu LDR cho giá trị ngược (Wokwi: sáng -> ADC nhỏ)

constexpr uint32_t SENSOR_INTERVAL_MS = 2000;
constexpr uint32_t PUBLISH_INTERVAL_MS = 5000;
constexpr uint32_t HEARTBEAT_INTERVAL_MS = 10000;
constexpr uint32_t WIFI_RETRY_MS = 5000;
constexpr uint32_t MQTT_RETRY_MS = 5000;
constexpr uint32_t AUTH_RETRY_MS = 30000;  // sai xác thực -> thử thưa hơn
}  // namespace config
