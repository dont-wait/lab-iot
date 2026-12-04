#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "config.h"
#include "sensor_logic.h"

// Bài 5: hệ thống tích hợp Lab 11 trên nền Lab 10.
//   Bài 1: xác thực tách khỏi mã nguồn, phân loại lỗi xác thực.
//   Bài 2: kiểm tra lệnh JSON trước khi thực thi, phản hồi lỗi.
//   Bài 3: Heartbeat 10 giây và LWT.
//   Bài 4: kiểm tra miền hợp lệ của cảm biến, về trạng thái an toàn.

namespace {
enum class Mode : uint8_t { Auto, Manual };

struct Override {
    bool active = false;
    float value = NAN;
};

DHT dht(config::DHT_PIN, DHT22);
WiFiClient network;
PubSubClient mqtt(network);

Mode mode = Mode::Auto;
sensor::Reading reading{NAN, NAN, NAN};
sensor::State state;
bool hasReading = false;
bool statePending = true;
Override overrideT, overrideH, overrideL;  // ghi đè qua Serial để kiểm thử
bool simWifiOff = false;
bool simMqttOff = false;

uint32_t lastSensorAt = 0, lastPublishAt = 0, lastHeartbeatAt = 0;
uint32_t lastWifiAttemptAt = 0, lastMqttAttemptAt = 0, mqttRetryMs = config::MQTT_RETRY_MS;
bool mqttAttempted = false;
bool everConnected = false;
uint32_t reconnectCount = 0, authFailures = 0;
uint32_t acceptedCommands = 0, rejectedCommands = 0;
String clientId;

const char* modeName() { return mode == Mode::Auto ? "AUTO" : "MANUAL"; }

const char* errorReason() {
    switch (state.errors) {
        case 0: return "NONE";
        case sensor::TEMPERATURE_ERROR: return "temperature";
        case sensor::HUMIDITY_ERROR: return "humidity";
        case sensor::LIGHT_ERROR: return "light";
        default: return "multiple_sensors";
    }
}

// ---------- Cảm biến và đầu ra (Bài 4) ----------
sensor::Reading readSensors() {
    const int raw = map(analogRead(config::LDR_PIN), 0, 4095, 0, 1000);
    const float light = static_cast<float>(config::LIGHT_INVERT ? 1000 - raw : raw);
    return {overrideT.active ? overrideT.value : dht.readTemperature(),
            overrideH.active ? overrideH.value : dht.readHumidity(),
            overrideL.active ? overrideL.value : light};
}

void applyOutputs() {
    digitalWrite(config::FAN_PIN, state.fan ? HIGH : LOW);
    digitalWrite(config::LED_PIN, state.led ? HIGH : LOW);
}

// Chạy cục bộ, không phụ thuộc mạng. Dữ liệu lỗi thì không dùng để điều khiển.
void updateSensors() {
    const sensor::State previous = state;
    reading = readSensors();
    const sensor::State next = sensor::update(reading, previous);
    if (mode == Mode::Auto) {
        state = next;  // áp dụng luật Auto hoặc trạng thái an toàn khi lỗi
    } else {
        state.errors = next.errors;  // Manual: giữ đầu ra theo lệnh tay, vẫn báo lỗi cảm biến
    }
    applyOutputs();
    if (!hasReading || previous.errors != state.errors || previous.fan != state.fan || previous.led != state.led) {
        statePending = true;
        Serial.printf("[STATE] %s reason=%s mode=%s fan=%s led=%s\n", state.errors ? "SENSOR_ERROR" : "OK",
                      errorReason(), modeName(), state.fan ? "ON" : "OFF", state.led ? "ON" : "OFF");
    }
    hasReading = true;
}

// ---------- Gửi dữ liệu ----------
bool publishJson(const char* topic, JsonDocument& doc) {
    char payload[512];
    if (measureJson(doc) >= sizeof(payload)) return false;
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    return mqtt.publish(topic, reinterpret_cast<const uint8_t*>(payload), length);
}

void fillState(JsonDocument& doc) {
    doc["device_id"] = config::DEVICE_ID;
    doc["mode"] = modeName();
    doc["fan"] = state.fan;
    doc["led"] = state.led;
}

void publishTelemetry() {
    if (!mqtt.connected() || !hasReading) return;
    JsonDocument doc;
    fillState(doc);
    // Không gửi NaN/ngoài miền vào các khóa dùng cho điều khiển và cảnh báo.
    if (!(state.errors & sensor::TEMPERATURE_ERROR)) doc["temperature"] = reading.temperature;
    if (!(state.errors & sensor::HUMIDITY_ERROR)) doc["humidity"] = reading.humidity;
    if (!(state.errors & sensor::LIGHT_ERROR)) doc["light"] = reading.light;
    doc["sensor_status"] = state.errors ? "SENSOR_ERROR" : "OK";
    doc["sensor_error"] = errorReason();
    doc["rejected_commands"] = rejectedCommands;
    doc["reconnects"] = reconnectCount;
    doc["rssi"] = WiFi.RSSI();
    if (publishJson(config::TOPIC_TELEMETRY, doc)) {
        statePending = false;
        lastPublishAt = millis();
    }
}

void publishHeartbeat(const char* status) {  // Bài 3: cùng định dạng với lab11/thtl/bai3
    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    doc["status"] = status;
    doc["heartbeat"] = true;
    publishJson(config::TOPIC_TELEMETRY, doc);
}

void publishCommandStatus(const char* method, const char* error) {
    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    doc["cmd_method"] = method;
    doc["cmd_status"] = error ? "REJECTED" : "ACCEPTED";
    doc["cmd_error"] = error ? error : "NONE";
    publishJson(config::TOPIC_TELEMETRY, doc);
}

// ---------- Kiểm tra và thực thi lệnh (Bài 2) ----------
// Trả về mã lỗi, hoặc nullptr nếu hợp lệ và đã thực thi. Lỗi thì không đổi trạng thái.
const char* handleCommand(JsonVariantConst doc, const char*& method) {
    if (!doc.is<JsonObjectConst>()) return "BAD_REQUEST";
    if (doc["method"].isNull()) return "MISSING_METHOD";
    if (!doc["method"].is<const char*>()) return "BAD_TYPE_METHOD";
    method = doc["method"].as<const char*>();

    JsonVariantConst params = doc["params"];
    if (!params.is<JsonObjectConst>()) return "BAD_PARAMS";
    if (params["device_id"].isNull()) return "MISSING_DEVICE_ID";
    if (!params["device_id"].is<const char*>()) return "BAD_TYPE_DEVICE_ID";
    if (strcmp(params["device_id"].as<const char*>(), config::DEVICE_ID) != 0) return "WRONG_DEVICE_ID";

    if (strcmp(method, "setMode") == 0) {
        if (params["mode"].isNull()) return "MISSING_MODE";
        if (!params["mode"].is<const char*>()) return "BAD_TYPE_MODE";
        const char* value = params["mode"].as<const char*>();
        if (strcmp(value, "AUTO") == 0) mode = Mode::Auto;
        else if (strcmp(value, "MANUAL") == 0) mode = Mode::Manual;
        else return "BAD_MODE";
        statePending = true;
        if (mode == Mode::Auto) updateSensors();
        return nullptr;
    }

    if (strcmp(method, "control") == 0) {
        if (params["device"].isNull()) return "MISSING_DEVICE";
        if (!params["device"].is<const char*>()) return "BAD_TYPE_DEVICE";
        if (params["action"].isNull()) return "MISSING_ACTION";
        if (!params["action"].is<const char*>()) return "BAD_TYPE_ACTION";
        const char* device = params["device"].as<const char*>();
        const char* action = params["action"].as<const char*>();
        const bool isFan = strcmp(device, "fan") == 0;
        if (!isFan && strcmp(device, "led") != 0) return "UNKNOWN_DEVICE";
        const bool on = strcmp(action, "ON") == 0;
        if (!on && strcmp(action, "OFF") != 0) return "BAD_ACTION";
        if (mode != Mode::Manual) return "REJECTED_AUTO_MODE";
        (isFan ? state.fan : state.led) = on;
        applyOutputs();
        statePending = true;
        return nullptr;
    }
    return "UNKNOWN_METHOD";
}

void processRpc(const String& requestId, const uint8_t* payload, size_t length) {
    JsonDocument doc;
    const char* method = "";
    const char* error = nullptr;
    if (deserializeJson(doc, payload, length)) error = "INVALID_JSON";
    else error = handleCommand(doc, method);

    if (error) rejectedCommands++;
    else acceptedCommands++;
    Serial.printf("[CMD] method=%s -> %s\n", method[0] ? method : "(none)", error ? error : "ACCEPTED");

    JsonDocument reply;
    reply["ok"] = (error == nullptr);
    if (error) reply["error"] = error;
    fillState(reply);
    if (requestId.length() > 0) {
        const String topic = String(config::TOPIC_RPC_RESPONSE_PREFIX) + requestId;
        publishJson(topic.c_str(), reply);
    }
    publishCommandStatus(method, error);  // topic trạng thái: phản hồi lỗi lên Platform
}

void onMessage(char* topic, uint8_t* payload, unsigned int length) {
    const String topicText(topic);
    if (!topicText.startsWith(config::TOPIC_RPC_REQUEST_PREFIX)) return;
    processRpc(topicText.substring(strlen(config::TOPIC_RPC_REQUEST_PREFIX)), payload, length);
}

// ---------- Kết nối (Bài 1 và Bài 3) ----------
void printConnectionInfo() {
    Serial.println("--- Ket noi MQTT ---");
    Serial.printf("Broker: %s:%u | Client ID: %s\n", config::MQTT_HOST, config::MQTT_PORT, clientId.c_str());
    Serial.printf("Username: *** (%u ky tu) | Password: %s\n",
                  static_cast<unsigned>(strlen(secrets::MQTT_USERNAME)),
                  strlen(secrets::MQTT_PASSWORD) ? "*** " : "(khong dung)");
}

void maintainConnection() {
    const uint32_t now = millis();
    if (simWifiOff) return;
    if (WiFi.status() != WL_CONNECTED) {
        if (now - lastWifiAttemptAt >= config::WIFI_RETRY_MS) {
            lastWifiAttemptAt = now;
            Serial.println("[WIFI] Mat Wi-Fi, dang ket noi lai...");
            WiFi.reconnect();
        }
        return;
    }
    if (mqtt.connected() || simMqttOff) return;
    if (mqttAttempted && now - lastMqttAttemptAt < mqttRetryMs) return;
    mqttAttempted = true;
    lastMqttAttemptAt = now;

    char will[96];
    snprintf(will, sizeof(will), "{\"device_id\":\"%s\",\"status\":\"OFFLINE\",\"heartbeat\":true}", config::DEVICE_ID);
    const char* password = strlen(secrets::MQTT_PASSWORD) ? secrets::MQTT_PASSWORD : nullptr;
    if (mqtt.connect(clientId.c_str(), secrets::MQTT_USERNAME, password, config::TOPIC_TELEMETRY, 1, false, will)) {
        if (everConnected) reconnectCount++;
        everConnected = true;
        authFailures = 0;
        mqttRetryMs = config::MQTT_RETRY_MS;
        mqtt.subscribe(config::TOPIC_RPC_REQUEST_SUB);
        publishHeartbeat("ONLINE");
        lastHeartbeatAt = millis();
        statePending = true;  // đồng bộ trạng thái thực tế sau khi nối lại
        Serial.printf("[MQTT] Ket noi thanh cong (lan nối lại: %lu)\n", static_cast<unsigned long>(reconnectCount));
        return;
    }
    const int rc = mqtt.state();
    if (rc == MQTT_CONNECT_BAD_CREDENTIALS || rc == MQTT_CONNECT_UNAUTHORIZED) {
        authFailures++;
        mqttRetryMs = config::AUTH_RETRY_MS;
        Serial.printf("[AUTH] BI TU CHOI rc=%d (lan %lu), thu lai sau %lu giay\n", rc,
                      static_cast<unsigned long>(authFailures), static_cast<unsigned long>(mqttRetryMs / 1000));
    } else {
        mqttRetryMs = config::MQTT_RETRY_MS;
        Serial.printf("[MQTT] That bai rc=%d\n", rc);
    }
}

// ---------- Lệnh Serial để kiểm thử ----------
void printStatus() {
    Serial.printf("[STATUS] mode=%s fan=%d led=%d sensor=%s(%s) | WiFi=%d MQTT=%d | cmd ok=%lu reject=%lu | reconnect=%lu\n",
                  modeName(), state.fan, state.led, state.errors ? "ERROR" : "OK", errorReason(),
                  WiFi.status() == WL_CONNECTED, mqtt.connected(), static_cast<unsigned long>(acceptedCommands),
                  static_cast<unsigned long>(rejectedCommands), static_cast<unsigned long>(reconnectCount));
}

void setOverride(Override& target, const String& text) {
    if (text == "off") { target.active = false; return; }
    target.active = true;
    target.value = text.equalsIgnoreCase("nan") ? NAN : (text.equalsIgnoreCase("inf") ? INFINITY : text.toFloat());
}

void handleSerialLine(String line) {
    line.trim();
    if (line.length() == 0) return;
    String lower = line;
    lower.toLowerCase();
    if (lower.startsWith("t ")) setOverride(overrideT, lower.substring(2));
    else if (lower.startsWith("h ")) setOverride(overrideH, lower.substring(2));
    else if (lower.startsWith("l ")) setOverride(overrideL, lower.substring(2));
    else if (lower == "sim") overrideT = overrideH = overrideL = Override();
    else if (lower == "wifi off") { simWifiOff = true; mqtt.disconnect(); WiFi.disconnect(); }
    else if (lower == "wifi on") { simWifiOff = false; WiFi.reconnect(); }
    else if (lower == "mqtt off") { simMqttOff = true; mqtt.disconnect(); }
    else if (lower == "mqtt on") { simMqttOff = false; mqttAttempted = false; }
    else if (lower.startsWith("raw ")) {  // đưa nguyên chuỗi vào bộ xử lý lệnh, mô phỏng JSON lỗi
        const String body = line.substring(4);
        processRpc("serial", reinterpret_cast<const uint8_t*>(body.c_str()), body.length());
    } else if (lower != "status") {
        Serial.println("Lenh: t|h|l <so|nan|inf|off>, sim, wifi on|off, mqtt on|off, raw <json>, status");
    }
    updateSensors();
    printStatus();
}

void handleSerial() {
    static String buffer;
    while (Serial.available()) {
        const char c = Serial.read();
        if (c == '\n') { handleSerialLine(buffer); buffer = ""; }
        else if (c != '\r' && buffer.length() < 400) buffer += c;
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(config::FAN_PIN, OUTPUT);
    pinMode(config::LED_PIN, OUTPUT);
    applyOutputs();
    dht.begin();
    analogReadResolution(12);

    clientId = String("esp32-") + config::DEVICE_ID;
    printConnectionInfo();
    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    mqtt.setBufferSize(768);
    mqtt.setKeepAlive(15);
    mqtt.setSocketTimeout(2);
    mqtt.setCallback(onMessage);

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(secrets::WIFI_SSID, secrets::WIFI_PASSWORD);
}

void loop() {
    handleSerial();
    maintainConnection();
    if (mqtt.connected()) mqtt.loop();

    const uint32_t now = millis();
    if (!hasReading || now - lastSensorAt >= config::SENSOR_INTERVAL_MS) {
        lastSensorAt = now;
        updateSensors();  // luôn chạy, kể cả khi mất mạng
    }
    if (mqtt.connected()) {
        if (now - lastHeartbeatAt >= config::HEARTBEAT_INTERVAL_MS) {
            lastHeartbeatAt = now;
            publishHeartbeat("ONLINE");
        }
        if (statePending || now - lastPublishAt >= config::PUBLISH_INTERVAL_MS) publishTelemetry();
    }
}
