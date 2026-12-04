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

constexpr char DEVICE_ID[] = "GREENHOUSE_01";

constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t LDR_PIN = 34;
constexpr uint8_t FAN_PIN = 26;
constexpr uint8_t LIGHT_PIN = 27;
constexpr uint8_t RELAY_ACTIVE_LEVEL = HIGH;  // đổi thành LOW nếu relay active-low
constexpr bool LIGHT_INVERT = false;           // true nếu cảm biến ánh sáng cho giá trị ngược

// Múi giờ Việt Nam UTC+7 cho lịch đèn.
constexpr long GMT_OFFSET_SEC = 7 * 3600;
constexpr char NTP_SERVER[] = "pool.ntp.org";

constexpr uint32_t SENSOR_INTERVAL_MS = 2000;
constexpr uint32_t PUBLISH_INTERVAL_MS = 5000;
constexpr uint32_t WIFI_RETRY_MS = 5000;
constexpr uint32_t MQTT_RETRY_MIN_MS = 2000;
constexpr uint32_t MQTT_RETRY_MAX_MS = 30000;

// Ngưỡng cảnh báo cục bộ (khớp Rule Chain trên ThingsBoard).
constexpr float WARNING_TEMP_C = 30.0f;
constexpr float CRITICAL_TEMP_C = 35.0f;
}  // namespace config
