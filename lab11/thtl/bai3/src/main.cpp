#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "config.h"

#if __has_include("secrets.h")
#include "secrets.h"
#define HAS_SECRETS 1
#else
#define HAS_SECRETS 0
#endif

namespace {
WiFiClient network;
PubSubClient mqtt(network);

String clientId;
uint32_t lastAttemptAt = 0;
uint32_t retryIntervalMs = config::RECONNECT_INTERVAL_MS;
uint32_t lastHeartbeatAt = 0;
bool attempted = false;

void publishStatus(const char* status) {
    char payload[96];
    snprintf(payload, sizeof(payload),
             "{\"device_id\":\"%s\",\"status\":\"%s\",\"heartbeat\":true}",
             config::DEVICE_ID, status);
    if (mqtt.publish(config::MQTT_TELEMETRY_TOPIC, payload)) {
        Serial.printf("[HEARTBEAT] %s: %s\n", status, payload);
    } else {
        Serial.println("[HEARTBEAT] Publish that bai.");
    }
}

void maintainConnection() {
    const uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED) {
        if (now - lastAttemptAt >= config::RECONNECT_INTERVAL_MS) {
            lastAttemptAt = now;
            Serial.println("[WIFI] Mat Wi-Fi, dang ket noi lai...");
            WiFi.reconnect();
        }
        return;
    }
    if (mqtt.connected()) return;
    if (attempted && now - lastAttemptAt < retryIntervalMs) return;
    attempted = true;
    lastAttemptAt = now;

    const char* username = config::MQTT_USERNAME;
    const char* password = config::MQTT_PASSWORD;
#if HAS_SECRETS
    username = secrets::MQTT_USERNAME;
    password = secrets::MQTT_PASSWORD;
#endif
    if (username[0] == '\0') username = nullptr;
    if (password[0] == '\0') password = nullptr;
    constexpr char willPayload[] =
        "{\"device_id\":\"ESP32_01\",\"status\":\"OFFLINE\",\"heartbeat\":true}";
    if (mqtt.connect(clientId.c_str(), username, password,
                     config::MQTT_TELEMETRY_TOPIC, 1, false, willPayload)) {
        Serial.println("[MQTT] Ket noi Broker thanh cong.");
        retryIntervalMs = config::RECONNECT_INTERVAL_MS;
        publishStatus("ONLINE");
        // Bắt đầu chu kỳ 10 giây tính từ heartbeat ONLINE đầu tiên.
        lastHeartbeatAt = millis();
        return;
    }

    const int rc = mqtt.state();
    Serial.printf("[MQTT] Ket noi that bai, rc=%d\n", rc);
    retryIntervalMs = (rc == MQTT_CONNECT_BAD_CREDENTIALS ||
                       rc == MQTT_CONNECT_UNAUTHORIZED)
                          ? config::AUTH_RETRY_INTERVAL_MS
                          : config::RECONNECT_INTERVAL_MS;
}
}  // namespace

void setup() {
    Serial.begin(115200);
    clientId = String("esp32-") + config::DEVICE_ID;

    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    mqtt.setKeepAlive(15);
    mqtt.setBufferSize(256);

    Serial.printf("Device ID: %s\n", config::DEVICE_ID);
    Serial.printf("MQTT Broker: %s:%u\n", config::MQTT_HOST, config::MQTT_PORT);
    Serial.println("LWT: OFFLINE; heartbeat: 10 giay.");

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
#if HAS_SECRETS
    WiFi.begin(secrets::WIFI_SSID, secrets::WIFI_PASSWORD);
#else
    WiFi.begin(config::WIFI_SSID, config::WIFI_PASSWORD);
#endif
}

void loop() {
    maintainConnection();
    if (!mqtt.connected()) return;

    mqtt.loop();
    const uint32_t now = millis();
    if (now - lastHeartbeatAt >= config::HEARTBEAT_INTERVAL_MS) {
        lastHeartbeatAt = now;
        publishStatus("ONLINE");
    }
}
