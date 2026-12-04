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

uint32_t lastSensorAt = 0;
uint32_t lastPublishAt = 0;
uint32_t lastReconnectAt = 0;
bool fanOn = false;
bool ledOn = false;
float temperature = NAN;
float humidity = NAN;
int light = 0;
bool hasSensorReadings = false;

int readLight() {
    const int raw = analogRead(config::LDR_PIN);
    const int value = map(raw, 0, 4095, 0, 1000);
    return config::LIGHT_INVERT ? 1000 - value : value;
}

void publishTelemetry() {
    if (!mqtt.connected()) return;

    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    if (!isnan(temperature)) doc["temperature"] = serialized(String(temperature, 1));
    if (!isnan(humidity)) doc["humidity"] = serialized(String(humidity, 1));
    doc["light"] = light;
    doc["fan"] = fanOn;
    doc["led"] = ledOn;
    doc["rssi"] = WiFi.RSSI();

    char payload[256];
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    if (mqtt.publish(config::MQTT_TELEMETRY_TOPIC,
                     reinterpret_cast<const uint8_t*>(payload), length)) {
        Serial.printf("Published: %s\n", payload);
    } else {
        Serial.println("Publish that bai.");
    }
}

void updateSensorsAndOutputs() {
    temperature = dht.readTemperature();
    humidity = dht.readHumidity();
    light = readLight();
    hasSensorReadings = true;

    const bool previousFan = fanOn;
    const bool previousLed = ledOn;

    // Vùng 30–35°C giữ trạng thái quạt hiện tại.
    if (!isnan(temperature)) {
        if (temperature > config::FAN_ON_TEMPERATURE) fanOn = true;
        else if (temperature < config::FAN_OFF_TEMPERATURE) fanOn = false;
    }
    // Vùng 300–500 giữ trạng thái đèn hiện tại.
    if (light < config::LED_ON_LIGHT) ledOn = true;
    else if (light > config::LED_OFF_LIGHT) ledOn = false;

    digitalWrite(config::FAN_PIN, fanOn ? HIGH : LOW);
    digitalWrite(config::LED_PIN, ledOn ? HIGH : LOW);

    if (fanOn != previousFan || ledOn != previousLed) {
        Serial.printf("Trang thai thay doi: fan=%s, led=%s\n",
                      fanOn ? "ON" : "OFF", ledOn ? "ON" : "OFF");
        // Gửi trạng thái thực tế ngay sau khi điều khiển, không chờ chu kỳ 5 giây.
        publishTelemetry();
    }
}

void maintainConnection() {
    const uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED) {
        if (now - lastReconnectAt >= config::RECONNECT_INTERVAL_MS) {
            lastReconnectAt = now;
            Serial.println("Wi-Fi chua ket noi, dang thu ket noi Wokwi-GUEST...");
            WiFi.begin(config::WIFI_SSID, config::WIFI_PASSWORD, config::WIFI_CHANNEL);
        }
        return;
    }
    if (mqtt.connected() || now - lastReconnectAt < config::RECONNECT_INTERVAL_MS) return;
    lastReconnectAt = now;

    const String clientId = String("esp32-") + config::DEVICE_ID;
    if (mqtt.connect(clientId.c_str(), config::MQTT_ACCESS_TOKEN, nullptr)) {
        Serial.printf("Da ket noi ThingsBoard MQTT; IP=%s\n",
                      WiFi.localIP().toString().c_str());
        // Đồng bộ lại telemetry khi kết nối lại.
        if (hasSensorReadings) publishTelemetry();
    } else {
        Serial.printf("MQTT that bai, rc=%d; kiem tra internet/DNS Wokwi, host=%s:%u\n",
                      mqtt.state(), config::MQTT_HOST, config::MQTT_PORT);
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    dht.begin();
    analogReadResolution(12);
    pinMode(config::FAN_PIN, OUTPUT);
    pinMode(config::LED_PIN, OUTPUT);
    digitalWrite(config::FAN_PIN, LOW);
    digitalWrite(config::LED_PIN, LOW);

    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(config::WIFI_SSID, config::WIFI_PASSWORD, config::WIFI_CHANNEL);
}

void loop() {
    maintainConnection();
    if (mqtt.connected()) mqtt.loop();

    const uint32_t now = millis();
    if (now - lastSensorAt >= config::SENSOR_INTERVAL_MS) {
        lastSensorAt = now;
        updateSensorsAndOutputs();
    }
    if (mqtt.connected() && now - lastPublishAt >= config::PUBLISH_INTERVAL_MS) {
        lastPublishAt = now;
        publishTelemetry();
    }
}
