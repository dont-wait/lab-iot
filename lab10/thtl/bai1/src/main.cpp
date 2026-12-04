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

uint32_t lastPublishAt = 0;
uint32_t lastReconnectAt = 0;

// Trạng thái thiết bị chấp hành. Bài 1 chỉ giám sát nên luôn TẮT;
// các bài sau sẽ thay bằng trạng thái thật của LED/quạt.
bool fanOn = false;
bool ledOn = false;

int readLight() {
    const int raw = analogRead(config::LDR_PIN);  // 0..4095
    const int value = map(raw, 0, 4095, 0, 1000);  // quy đổi thang 0..1000 (giống ngưỡng 300/500 ở Bài 2)
    return config::LIGHT_INVERT ? 1000 - value : value;
}

void maintainConnection() {
    const uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED) {
        if (now - lastReconnectAt >= config::RECONNECT_INTERVAL_MS) {
            lastReconnectAt = now;
            Serial.println("Mat Wi-Fi, dang ket noi lai...");
            WiFi.reconnect();
        }
        return;
    }
    if (mqtt.connected()) return;
    if (now - lastReconnectAt < config::RECONNECT_INTERVAL_MS) return;
    lastReconnectAt = now;

    const String clientId = String("esp32-") + config::DEVICE_ID;
    // ThingsBoard: username = access token, không cần password.
    if (mqtt.connect(clientId.c_str(), config::MQTT_ACCESS_TOKEN, nullptr)) {
        Serial.println("Da ket noi ThingsBoard MQTT.");
    } else {
        Serial.printf("MQTT that bai, rc=%d\n", mqtt.state());
    }
}

void publishTelemetry() {
    const float temperature = dht.readTemperature();
    const float humidity = dht.readHumidity();

    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    // DHT lỗi thì bỏ trường đó, tránh đẩy giá trị null lên nền tảng.
    if (!isnan(temperature)) doc["temperature"] = serialized(String(temperature, 1));
    if (!isnan(humidity)) doc["humidity"] = serialized(String(humidity, 1));
    doc["light"] = readLight();
    doc["fan"] = fanOn;
    doc["led"] = ledOn;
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

    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(config::WIFI_SSID, config::WIFI_PASSWORD);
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
