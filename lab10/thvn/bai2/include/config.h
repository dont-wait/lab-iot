#pragma once

#include <Arduino.h>

namespace config {
constexpr char WIFI_SSID[] = "Wokwi-GUEST";
constexpr char WIFI_PASSWORD[] = "";

// ThingsBoard: Devices > chọn thiết bị > Copy access token. Không đưa token thật lên Git.
constexpr char MQTT_HOST[] = "demo.thingsboard.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char MQTT_ACCESS_TOKEN[] = "REPLACE_WITH_DEVICE_ACCESS_TOKEN";

constexpr char TOPIC_TELEMETRY[] = "v1/devices/me/telemetry";
constexpr char TOPIC_ATTRIBUTES[] = "v1/devices/me/attributes";
constexpr char TOPIC_RPC_REQUEST_SUB[] = "v1/devices/me/rpc/request/+";
constexpr char TOPIC_RPC_REQUEST_PREFIX[] = "v1/devices/me/rpc/request/";
constexpr char TOPIC_RPC_RESPONSE_PREFIX[] = "v1/devices/me/rpc/response/";

constexpr char DEVICE_ID[] = "ESP32_01";

constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t FAN_PIN = 26;
constexpr uint8_t ACTIVE_LEVEL = HIGH;

// Múi giờ Việt Nam (UTC+7).
constexpr long GMT_OFFSET_SEC = 7 * 3600;
constexpr char NTP_SERVER_1[] = "pool.ntp.org";
constexpr char NTP_SERVER_2[] = "time.google.com";

constexpr float THRESHOLD_HYSTERESIS_C = 1.0f;  // tắt quạt khi T < ngưỡng - 1°C
constexpr float THRESHOLD_MIN_C = 10.0f;
constexpr float THRESHOLD_MAX_C = 60.0f;

constexpr uint32_t SENSOR_INTERVAL_MS = 2000;
constexpr uint32_t PUBLISH_INTERVAL_MS = 5000;
constexpr uint32_t WIFI_RETRY_MS = 5000;
constexpr uint32_t MQTT_RETRY_MIN_MS = 2000;
constexpr uint32_t MQTT_RETRY_MAX_MS = 30000;
}  // namespace config
