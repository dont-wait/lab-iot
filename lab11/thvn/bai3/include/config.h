#pragma once

#include <Arduino.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Thieu include/secrets.h: sao chep include/secrets.example.h thanh include/secrets.h roi dien thong tin."
#endif

// CA_CERT / CA_CERT_WRONG được tạo bằng tools/gen_ca_cert.sh.
#if __has_include("ca_cert.h")
#include "ca_cert.h"
#else
#error "Thieu include/ca_cert.h: chay tools/gen_ca_cert.sh de tao chung chi CA."
#endif

namespace config {
constexpr char MQTT_HOST[] = "demo.thingsboard.io";
constexpr uint16_t MQTT_PORT = 8883;  // MQTT qua TLS
constexpr char DEVICE_ID[] = "ESP32_01";

constexpr char TOPIC_TELEMETRY[] = "v1/devices/me/telemetry";
constexpr char TOPIC_ATTRIBUTES[] = "v1/devices/me/attributes";
constexpr char TOPIC_RPC_REQUEST_SUB[] = "v1/devices/me/rpc/request/+";
constexpr char TOPIC_RPC_REQUEST_PREFIX[] = "v1/devices/me/rpc/request/";
constexpr char TOPIC_RPC_RESPONSE_PREFIX[] = "v1/devices/me/rpc/response/";

constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t LDR_PIN = 34;
constexpr uint8_t LED_PIN = 2;
constexpr bool LIGHT_INVERT = false;

// Múi giờ Việt Nam; thời gian chỉ cần đúng để kiểm tra hạn của chứng chỉ.
constexpr long GMT_OFFSET_SEC = 7 * 3600;
constexpr char NTP_SERVER_1[] = "pool.ntp.org";
constexpr char NTP_SERVER_2[] = "time.google.com";

constexpr uint32_t PUBLISH_INTERVAL_MS = 5000;
constexpr uint32_t WIFI_RETRY_MS = 5000;
constexpr uint32_t MQTT_RETRY_MIN_MS = 5000;
constexpr uint32_t MQTT_RETRY_MAX_MS = 60000;
}  // namespace config
