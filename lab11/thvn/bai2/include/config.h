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
constexpr char TOPIC_ATTRIBUTES[] = "v1/devices/me/attributes";
// Yêu cầu từ thiết bị lên Platform (RPC do thiết bị khởi tạo) và phản hồi tương ứng.
constexpr char TOPIC_RPC_REQUEST_PREFIX[] = "v1/devices/me/rpc/request/";
constexpr char TOPIC_RPC_RESPONSE_SUB[] = "v1/devices/me/rpc/response/+";
constexpr char TOPIC_RPC_RESPONSE_PREFIX[] = "v1/devices/me/rpc/response/";

constexpr uint8_t DHT_PIN = 15;
constexpr uint8_t LDR_PIN = 34;
constexpr bool LIGHT_INVERT = false;

constexpr size_t BUFFER_CAPACITY = 20;  // theo đề: tối đa 20 bản ghi trong RAM
constexpr size_t BATCH_SIZE = 5;        // số bản ghi lịch sử mỗi lần gửi
constexpr uint32_t ACK_TIMEOUT_MS = 10000;

constexpr long GMT_OFFSET_SEC = 7 * 3600;
constexpr char NTP_SERVER_1[] = "pool.ntp.org";
constexpr char NTP_SERVER_2[] = "time.google.com";

constexpr uint32_t SAMPLE_INTERVAL_MS = 5000;
constexpr uint32_t STATS_INTERVAL_MS = 10000;
constexpr uint32_t WIFI_RETRY_MS = 5000;
constexpr uint32_t MQTT_RETRY_MS = 5000;
constexpr uint32_t AUTH_RETRY_MS = 30000;
}  // namespace config
