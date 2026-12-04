#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "config.h"

namespace {
DHT dht(config::DHT_PIN, DHT22);
WiFiClient network;
PubSubClient mqtt(network);

String clientId;
uint32_t lastPublishAt = 0;
uint32_t lastAttemptAt = 0;
uint32_t retryIntervalMs = 0;
uint32_t authFailures = 0;
bool attempted = false;

int readLight() {
    const int value = map(analogRead(config::LDR_PIN), 0, 4095, 0, 1000);
    return config::LIGHT_INVERT ? 1000 - value : value;
}

const char* describeState(int rc) {
    switch (rc) {
        case MQTT_CONNECTION_TIMEOUT: return "timeout";
        case MQTT_CONNECTION_LOST: return "mat ket noi";
        case MQTT_CONNECT_FAILED: return "khong mo duoc ket noi TCP";
        case MQTT_DISCONNECTED: return "da ngat";
        case MQTT_CONNECT_BAD_PROTOCOL: return "sai phien ban giao thuc";
        case MQTT_CONNECT_BAD_CLIENT_ID: return "Client ID bi tu choi";
        case MQTT_CONNECT_UNAVAILABLE: return "Broker khong san sang";
        case MQTT_CONNECT_BAD_CREDENTIALS: return "SAI USERNAME/PASSWORD";
        case MQTT_CONNECT_UNAUTHORIZED: return "KHONG DUOC PHEP (token/tai khoan khong hop le)";
        default: return "khong ro";
    }
}

// Chỉ in thông tin nhận dạng, không bao giờ in token hoặc mật khẩu.
void printConnectionInfo() {
    Serial.println("--- Thong tin ket noi MQTT ---");
    Serial.printf("Broker   : %s\n", config::MQTT_HOST);
    Serial.printf("Port     : %u\n", config::MQTT_PORT);
    Serial.printf("Client ID: %s\n", clientId.c_str());
    Serial.printf("Username : %s (%u ky tu, da an)\n", "***", static_cast<unsigned>(strlen(secrets::MQTT_USERNAME)));
    Serial.printf("Password : %s\n", strlen(secrets::MQTT_PASSWORD) > 0 ? "*** (da cau hinh)" : "(khong dung)");
    Serial.println("------------------------------");
}

void maintainConnection() {
    const uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED) {
        if (now - lastAttemptAt >= config::RECONNECT_INTERVAL_MS) {
            lastAttemptAt = now;
            Serial.println("Mat Wi-Fi, dang ket noi lai...");
            WiFi.reconnect();
        }
        return;
    }
    if (mqtt.connected()) return;
    if (attempted && now - lastAttemptAt < retryIntervalMs) return;
    attempted = true;
    lastAttemptAt = now;

    const char* password = strlen(secrets::MQTT_PASSWORD) > 0 ? secrets::MQTT_PASSWORD : nullptr;
    if (mqtt.connect(clientId.c_str(), secrets::MQTT_USERNAME, password)) {
        Serial.println("[AUTH] Xac thuc thanh cong, da ket noi Broker.");
        authFailures = 0;
        retryIntervalMs = config::RECONNECT_INTERVAL_MS;
        return;
    }

    const int rc = mqtt.state();
    Serial.printf("[AUTH] That bai, rc=%d (%s)\n", rc, describeState(rc));
    if (rc == MQTT_CONNECT_BAD_CREDENTIALS || rc == MQTT_CONNECT_UNAUTHORIZED) {
        authFailures++;
        retryIntervalMs = config::AUTH_RETRY_INTERVAL_MS;
        Serial.printf("[AUTH] Kiem tra lai include/secrets.h. Lan sai thu %lu, thu lai sau %lu giay.\n",
                      static_cast<unsigned long>(authFailures),
                      static_cast<unsigned long>(retryIntervalMs / 1000));
    } else {
        retryIntervalMs = config::RECONNECT_INTERVAL_MS;
    }
}

void publishTelemetry() {
    const float temperature = dht.readTemperature();
    const float humidity = dht.readHumidity();

    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    if (!isnan(temperature)) doc["temperature"] = serialized(String(temperature, 1));
    if (!isnan(humidity)) doc["humidity"] = serialized(String(humidity, 1));
    doc["light"] = readLight();
    doc["rssi"] = WiFi.RSSI();

    char payload[256];
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    if (mqtt.publish(config::MQTT_TELEMETRY_TOPIC, reinterpret_cast<const uint8_t*>(payload), length)) {
        Serial.printf("Published: %s\n", payload);
    } else {
        Serial.println("Publish that bai.");
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    dht.begin();
    analogReadResolution(12);

    clientId = String("esp32-") + config::DEVICE_ID;
    retryIntervalMs = config::RECONNECT_INTERVAL_MS;
    printConnectionInfo();

    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(secrets::WIFI_SSID, secrets::WIFI_PASSWORD);
}

void loop() {
    maintainConnection();
    if (mqtt.connected()) {
        mqtt.loop();
        const uint32_t now = millis();
        if (now - lastPublishAt >= config::PUBLISH_INTERVAL_MS) {
            lastPublishAt = now;
            publishTelemetry();
        }
    }
}
