#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "config.h"

namespace {
enum DeviceIndex : uint8_t { LAMP, FAN, DEHUMIDIFIER, DEVICE_COUNT };

struct Actuator {
    const char* key;     // khóa trong JSON telemetry
    const char* method;  // tên lệnh RPC điều khiển độc lập
    uint8_t pin;
    bool on;
};

Actuator devices[DEVICE_COUNT] = {
    {"lamp", "setLamp", config::LAMP_PIN, false},
    {"fan", "setFan", config::FAN_PIN, false},
    {"dehumidifier", "setDehumidifier", config::DEHUMIDIFIER_PIN, false},
};

enum class Mode : uint8_t { Auto, Manual };

DHT dht(config::DHT_PIN, DHT22);
WiFiClient network;
PubSubClient mqtt(network);

Mode mode = Mode::Auto;
float temperature = NAN;
float humidity = NAN;
int lux = -1;
bool statePending = true;

uint32_t lastSensorAt = 0;
uint32_t lastPublishAt = 0;
uint32_t lastWifiAttemptAt = 0;
uint32_t lastMqttAttemptAt = 0;
uint32_t mqttBackoffMs = config::MQTT_RETRY_MIN_MS;
bool mqttAttempted = false;

const char* modeName() { return mode == Mode::Auto ? "AUTO" : "MANUAL"; }

void setDevice(DeviceIndex index, bool on) {
    Actuator& d = devices[index];
    if (d.on == on) return;
    d.on = on;
    digitalWrite(d.pin, on ? config::ACTIVE_LEVEL : !config::ACTIVE_LEVEL);
    statePending = true;
    Serial.printf("%s: %s\n", d.key, on ? "BAT" : "TAT");
}

// Auto mode: mỗi thiết bị theo một cảm biến riêng, giữ nguyên trạng thái trong vùng trễ.
void runAutoRules() {
    if (!isnan(temperature)) {
        if (temperature > config::FAN_ON_TEMP_C) setDevice(FAN, true);
        else if (temperature < config::FAN_OFF_TEMP_C) setDevice(FAN, false);
    }
    if (lux >= 0) {
        if (lux < config::LAMP_ON_LUX) setDevice(LAMP, true);
        else if (lux > config::LAMP_OFF_LUX) setDevice(LAMP, false);
    }
    if (!isnan(humidity)) {
        if (humidity > config::DEHUM_ON_PERCENT) setDevice(DEHUMIDIFIER, true);
        else if (humidity < config::DEHUM_OFF_PERCENT) setDevice(DEHUMIDIFIER, false);
    }
}

void readSensors() {
    const float t = dht.readTemperature();
    const float h = dht.readHumidity();
    if (!isnan(t)) temperature = t;
    if (!isnan(h)) humidity = h;
    const int raw = map(analogRead(config::LDR_PIN), 0, 4095, 0, 1000);
    lux = config::LIGHT_INVERT ? 1000 - raw : raw;
    if (mode == Mode::Auto) runAutoRules();
}

// ---------- Gửi dữ liệu ----------
bool publishJson(const char* topic, JsonDocument& doc) {
    char payload[384];
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    return mqtt.publish(topic, reinterpret_cast<const uint8_t*>(payload), length);
}

void fillState(JsonDocument& doc) {
    doc["device_id"] = config::DEVICE_ID;
    doc["mode"] = modeName();
    for (const Actuator& d : devices) doc[d.key] = d.on;
}

void publishTelemetry() {
    JsonDocument doc;
    fillState(doc);
    if (!isnan(temperature)) doc["temperature"] = serialized(String(temperature, 1));
    if (!isnan(humidity)) doc["humidity"] = serialized(String(humidity, 1));
    if (lux >= 0) doc["lux"] = lux;
    doc["rssi"] = WiFi.RSSI();
    if (publishJson(config::TOPIC_TELEMETRY, doc)) {
        statePending = false;
        Serial.println("Telemetry da gui.");
    }
}

void publishStateAttributes() {
    JsonDocument doc;
    fillState(doc);
    publishJson(config::TOPIC_ATTRIBUTES, doc);
}

// ---------- Nhận lệnh (ThingsBoard RPC) ----------
// {"method":"setFan","params":true}   {"method":"setMode","params":"MANUAL"}
bool paramAsBool(JsonVariantConst p) {
    if (p.is<const char*>()) {
        const String s = String(p.as<const char*>());
        return s.equalsIgnoreCase("ON") || s.equalsIgnoreCase("TRUE") || s == "1";
    }
    return p.as<bool>();
}

void reply(const String& requestId, bool ok, const char* error) {
    if (requestId.length() == 0) return;
    JsonDocument doc;
    doc["ok"] = ok;
    if (error != nullptr) doc["error"] = error;
    fillState(doc);
    const String topic = String(config::TOPIC_RPC_RESPONSE_PREFIX) + requestId;
    publishJson(topic.c_str(), doc);
}

void handleCommand(const String& requestId, JsonVariantConst doc) {
    const char* method = doc["method"] | "";
    JsonVariantConst params = doc["params"];

    if (strcmp(method, "setMode") == 0) {
        const char* text = params.is<const char*>() ? params.as<const char*>() : (params["mode"] | "");
        if (strcasecmp(text, "AUTO") == 0) mode = Mode::Auto;
        else if (strcasecmp(text, "MANUAL") == 0) mode = Mode::Manual;
        else return reply(requestId, false, "mode phai la AUTO hoac MANUAL");
        statePending = true;
        publishStateAttributes();
        if (mode == Mode::Auto) runAutoRules();
        return reply(requestId, true, nullptr);
    }

    for (uint8_t i = 0; i < DEVICE_COUNT; i++) {
        if (strcmp(method, devices[i].method) != 0) continue;
        // Mỗi thiết bị điều khiển độc lập; ở Auto lệnh thủ công bị từ chối.
        if (mode != Mode::Manual) return reply(requestId, false, "dang o che do AUTO");
        setDevice(static_cast<DeviceIndex>(i), paramAsBool(params));
        statePending = true;
        return reply(requestId, true, nullptr);
    }

    if (strcmp(method, "getState") == 0) {
        statePending = true;
        publishStateAttributes();
        return reply(requestId, true, nullptr);
    }
    reply(requestId, false, "lenh khong hop le");
}

void onMessage(char* topic, uint8_t* payload, unsigned int length) {
    const String topicText(topic);
    if (!topicText.startsWith(config::TOPIC_RPC_REQUEST_PREFIX)) return;
    const String requestId = topicText.substring(strlen(config::TOPIC_RPC_REQUEST_PREFIX));

    JsonDocument doc;
    if (deserializeJson(doc, payload, length)) return reply(requestId, false, "JSON khong hop le");
    Serial.printf("Nhan lenh: %.*s\n", static_cast<int>(length), reinterpret_cast<const char*>(payload));
    handleCommand(requestId, doc);
}

// ---------- Kết nối: không chặn, tự khôi phục, đồng bộ trạng thái ----------
void maintainConnection() {
    const uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED) {
        if (now - lastWifiAttemptAt >= config::WIFI_RETRY_MS) {
            lastWifiAttemptAt = now;
            Serial.println("Mat Wi-Fi, dang ket noi lai...");
            WiFi.reconnect();
        }
        return;
    }
    if (mqtt.connected()) return;
    if (mqttAttempted && now - lastMqttAttemptAt < mqttBackoffMs) return;
    mqttAttempted = true;
    lastMqttAttemptAt = now;

    const String clientId = String("esp32-") + config::DEVICE_ID;
    if (mqtt.connect(clientId.c_str(), config::MQTT_ACCESS_TOKEN, nullptr)) {
        Serial.println("Da ket noi ThingsBoard MQTT.");
        mqttBackoffMs = config::MQTT_RETRY_MIN_MS;
        mqtt.subscribe(config::TOPIC_RPC_REQUEST_SUB);
        // App mở sau vẫn thấy trạng thái thật của từng thiết bị.
        publishStateAttributes();
        publishTelemetry();
    } else {
        Serial.printf("MQTT that bai, rc=%d\n", mqtt.state());
        mqttBackoffMs = min(mqttBackoffMs * 2, config::MQTT_RETRY_MAX_MS);
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    for (const Actuator& d : devices) {
        pinMode(d.pin, OUTPUT);
        digitalWrite(d.pin, !config::ACTIVE_LEVEL);
    }
    dht.begin();
    analogReadResolution(12);

    mqtt.setBufferSize(512);
    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    mqtt.setCallback(onMessage);

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(config::WIFI_SSID, config::WIFI_PASSWORD);
}

void loop() {
    maintainConnection();
    if (mqtt.connected()) mqtt.loop();

    const uint32_t now = millis();
    if (now - lastSensorAt >= config::SENSOR_INTERVAL_MS) {
        lastSensorAt = now;
        readSensors();  // Auto vẫn chạy cục bộ khi mất mạng
    }
    if (mqtt.connected() && (statePending || now - lastPublishAt >= config::PUBLISH_INTERVAL_MS)) {
        lastPublishAt = now;
        publishTelemetry();
    }
}
