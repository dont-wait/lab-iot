#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "config.h"
#include "sensor_logic.h"

namespace {
DHT dht(config::DHT_PIN, DHT22);
WiFiClient network;
PubSubClient mqtt(network);
sensor::Reading reading{NAN, NAN, NAN};
sensor::State state;
uint32_t lastSensorAt = 0, lastPublishAt = 0, lastAttemptAt = 0;
uint32_t retryIntervalMs = config::RECONNECT_INTERVAL_MS;
bool hasReading = false, pendingPublish = false;
char simulation = '0';
// Các mẫu lỗi lặp liên tiếp để kiểm tra chống gửi lại thông báo.
const char DEMO[] = "12213314567819";
bool demoRunning = false;
size_t demoStep = 0;
uint32_t lastDemoAt = 0;

const char* errorReason() {
    switch (state.errors) {
        case 0: return "NONE";
        case sensor::TEMPERATURE_ERROR: return "temperature";
        case sensor::HUMIDITY_ERROR: return "humidity";
        case sensor::LIGHT_ERROR: return "light";
        default: return "multiple_sensors";
    }
}

sensor::Reading readSensors() {
    if (simulation != '0') {
        sensor::Reading sample{38.0f, 60.0f, 200.0f};
        switch (simulation) {
            case '2': sample.temperature = NAN; break;
            case '3': sample.humidity = -1.0f; break;
            case '4': sample.humidity = 101.0f; break;
            case '5': sample.light = -1.0f; break;
            case '6': sample.light = 1001.0f; break;
            case '7': sample.temperature = 81.0f; break;
            case '8': sample.light = INFINITY; break;
            case '9': sample = {25.0f, 60.0f, 800.0f}; break;
        }
        return sample;
    }
    const int value = map(analogRead(config::LDR_PIN), 0, 4095, 0, 1000);
    return {dht.readTemperature(), dht.readHumidity(),
            static_cast<float>(config::LIGHT_INVERT ? 1000 - value : value)};
}

void updateSensorsAndOutputs() {
    const sensor::State previous = state;
    reading = readSensors();
    state = sensor::update(reading, previous);
    digitalWrite(config::FAN_PIN, state.fan ? HIGH : LOW);
    digitalWrite(config::LED_PIN, state.led ? HIGH : LOW);
    if (!hasReading || previous.errors != state.errors || previous.fan != state.fan || previous.led != state.led) {
        pendingPublish = true;
        Serial.printf("[STATE] %s reason=%s fan=%s led=%s\n",
                      state.errors ? "SENSOR_ERROR" : "OK", errorReason(),
                      state.fan ? "ON" : "OFF", state.led ? "ON" : "OFF");
    }
    hasReading = true;
}

void publishTelemetry() {
    if (!mqtt.connected() || !hasReading) return;
    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    // Không gửi NaN/Infinity/null hoặc số ngoài miền vào các khóa dùng điều khiển.
    if (!(state.errors & sensor::TEMPERATURE_ERROR)) doc["temperature"] = reading.temperature;
    if (!(state.errors & sensor::HUMIDITY_ERROR)) doc["humidity"] = reading.humidity;
    if (!(state.errors & sensor::LIGHT_ERROR)) doc["light"] = reading.light;
    doc["temperature_valid"] = !(state.errors & sensor::TEMPERATURE_ERROR);
    doc["humidity_valid"] = !(state.errors & sensor::HUMIDITY_ERROR);
    doc["light_valid"] = !(state.errors & sensor::LIGHT_ERROR);
    doc["sensor_status"] = state.errors ? "SENSOR_ERROR" : "OK";
    doc["sensor_error"] = errorReason();
    doc["fan"] = state.fan;
    doc["led"] = state.led;
    doc["simulation"] = String(simulation);

    char payload[640];
    if (measureJson(doc) >= sizeof(payload)) {
        Serial.println("[ERROR] Payload qua lon");
        return;
    }
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    if (mqtt.publish(config::MQTT_TELEMETRY_TOPIC, reinterpret_cast<const uint8_t*>(payload), length)) {
        pendingPublish = false;
        lastPublishAt = millis();
        Serial.printf("[MQTT] %s\n", payload);
    } else {
        Serial.println("[MQTT] Publish that bai, se thu lai theo chu ky");
        pendingPublish = false;
        lastPublishAt = millis();
    }
}

void maintainConnection() {
    const uint32_t now = millis();
    if (now - lastAttemptAt < retryIntervalMs) return;
    if (WiFi.status() != WL_CONNECTED) {
        lastAttemptAt = now;
        WiFi.reconnect();
        return;
    }
    if (mqtt.connected()) return;
    lastAttemptAt = now;
    const String clientId = String("esp32-") + config::DEVICE_ID;
    const char* password = strlen(secrets::MQTT_PASSWORD) ? secrets::MQTT_PASSWORD : nullptr;
    if (mqtt.connect(clientId.c_str(), secrets::MQTT_USERNAME, password)) {
        retryIntervalMs = config::RECONNECT_INTERVAL_MS;
        pendingPublish = true;  // Đồng bộ trạng thái hiện tại sau khi nối lại.
        Serial.println("[MQTT] Connected");
    } else {
        const int rc = mqtt.state();
        retryIntervalMs = (rc == MQTT_CONNECT_BAD_CREDENTIALS || rc == MQTT_CONNECT_UNAUTHORIZED)
                              ? config::AUTH_RETRY_INTERVAL_MS : config::RECONNECT_INTERVAL_MS;
        Serial.printf("[MQTT] rc=%d, thu lai sau %lu ms\n", rc, static_cast<unsigned long>(retryIntervalMs));
    }
}

void handleSerial() {
    while (Serial.available()) {
        const char command = Serial.read();
        if (command == 'd') {
            demoRunning = true;
            demoStep = 0;
            lastDemoAt = millis() - config::DEMO_INTERVAL_MS;
        } else if (command >= '0' && command <= '9') {
            demoRunning = false;
            simulation = command;
            updateSensorsAndOutputs();
            lastSensorAt = millis();
        }
    }
    const uint32_t now = millis();
    if (demoRunning && now - lastDemoAt >= config::DEMO_INTERVAL_MS) {
        lastDemoAt = now;
        simulation = DEMO[demoStep++];
        Serial.printf("[DEMO] buoc=%u mode=%c\n", static_cast<unsigned>(demoStep), simulation);
        updateSensorsAndOutputs();
        lastSensorAt = now;
        if (demoStep == sizeof(DEMO) - 1) demoRunning = false;
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(config::FAN_PIN, OUTPUT);
    pinMode(config::LED_PIN, OUTPUT);
    digitalWrite(config::FAN_PIN, LOW);
    digitalWrite(config::LED_PIN, LOW);
    dht.begin();
    analogReadResolution(12);
    Serial.println("0:cam bien | 1:ON | 2:NaN | 3:H=-1 | 4:H=101 | 5:L=-1 | 6:L=1001 | 7:T=81 | 8:Inf | 9:OFF | d:demo");
    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    mqtt.setBufferSize(768);
    mqtt.setSocketTimeout(1);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(secrets::WIFI_SSID, secrets::WIFI_PASSWORD);
}

void loop() {
    handleSerial();
    const uint32_t now = millis();
    // Đọc và ép trạng thái an toàn kể cả khi không có kết nối Platform.
    if (!hasReading || now - lastSensorAt >= config::SENSOR_INTERVAL_MS) {
        lastSensorAt = now;
        updateSensorsAndOutputs();
    }
    maintainConnection();
    if (mqtt.connected()) mqtt.loop();
    if (pendingPublish || millis() - lastPublishAt >= config::PUBLISH_INTERVAL_MS) publishTelemetry();
    delay(1);
}
