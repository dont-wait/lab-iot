#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"

namespace {
enum class Mode : uint8_t { Auto, Manual };

struct Settings {
    Mode mode = Mode::Auto;
    float temperatureThreshold = 35.0f;
    bool scheduleEnabled = true;
    uint16_t startMin = 18 * 60;  // phút trong ngày, giờ Việt Nam
    uint16_t endMin = 22 * 60;
};

DHT dht(config::DHT_PIN, DHT22);
WiFiClient network;
PubSubClient mqtt(network);
Preferences prefs;
Settings settings;

float temperature = NAN;
float humidity = NAN;
bool fanOn = false;
bool sensorLatched = false;  // quạt đang bật vì vượt ngưỡng (có trễ)
bool statePending = true;

uint32_t lastSensorAt = 0;
uint32_t lastPublishAt = 0;
uint32_t lastWifiAttemptAt = 0;
uint32_t lastMqttAttemptAt = 0;
uint32_t mqttBackoffMs = config::MQTT_RETRY_MIN_MS;
bool mqttAttempted = false;

// ---------- Tiện ích ----------
const char* modeName(Mode m) { return m == Mode::Auto ? "AUTO" : "MANUAL"; }

String formatTime(uint16_t minutes) {
    char buf[6];
    snprintf(buf, sizeof(buf), "%02u:%02u", minutes / 60, minutes % 60);
    return String(buf);
}

// "HH:MM" -> phút trong ngày; -1 nếu sai định dạng hoặc ngoài phạm vi.
int parseTime(const char* text) {
    int h = 0, m = 0;
    char extra = 0;
    if (text == nullptr || sscanf(text, "%d:%d%c", &h, &m, &extra) != 2) return -1;
    if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return h * 60 + m;
}

bool getMinutesOfDay(int& minutes) {
    struct tm info;
    if (!getLocalTime(&info, 0)) return false;  // chưa đồng bộ NTP
    minutes = info.tm_hour * 60 + info.tm_min;
    return true;
}

bool inWindow(int now, uint16_t start, uint16_t end) {
    return start < end ? (now >= start && now < end) : (now >= start || now < end);  // hỗ trợ qua nửa đêm
}

// ---------- Lưu cấu hình (NVS) ----------
void saveSettings() {
    prefs.putUChar("mode", static_cast<uint8_t>(settings.mode));
    prefs.putFloat("thr", settings.temperatureThreshold);
    prefs.putBool("schEn", settings.scheduleEnabled);
    prefs.putUShort("start", settings.startMin);
    prefs.putUShort("end", settings.endMin);
}

void loadSettings() {
    settings.mode = prefs.getUChar("mode", 0) == 1 ? Mode::Manual : Mode::Auto;
    settings.temperatureThreshold = prefs.getFloat("thr", settings.temperatureThreshold);
    settings.scheduleEnabled = prefs.getBool("schEn", settings.scheduleEnabled);
    settings.startMin = prefs.getUShort("start", settings.startMin);
    settings.endMin = prefs.getUShort("end", settings.endMin);
}

bool settingsValid(const Settings& s) {
    return s.temperatureThreshold >= config::THRESHOLD_MIN_C &&
           s.temperatureThreshold <= config::THRESHOLD_MAX_C &&
           s.startMin < 24 * 60 && s.endMin < 24 * 60 && s.startMin != s.endMin;
}

// ---------- Điều khiển quạt ----------
void setFan(bool on) {
    if (fanOn == on) return;
    fanOn = on;
    digitalWrite(config::FAN_PIN, on ? config::ACTIVE_LEVEL : !config::ACTIVE_LEVEL);
    statePending = true;
    Serial.printf("Quat: %s\n", on ? "BAT" : "TAT");
}

// Thứ tự ưu tiên: Manual (người dùng) > Cảm biến (an toàn) > Lịch.
// Ở AUTO: vượt ngưỡng nhiệt độ thì bật quạt bất kể lịch; ngược lại quạt chạy theo khung giờ.
void applyAuto() {
    if (!isnan(temperature)) {
        if (temperature > settings.temperatureThreshold) sensorLatched = true;
        else if (temperature < settings.temperatureThreshold - config::THRESHOLD_HYSTERESIS_C) sensorLatched = false;
    }
    bool scheduled = false;
    int now = 0;
    if (settings.scheduleEnabled && getMinutesOfDay(now)) {
        scheduled = inWindow(now, settings.startMin, settings.endMin);
    }
    setFan(sensorLatched || scheduled);
}

void readSensors() {
    const float t = dht.readTemperature();
    const float h = dht.readHumidity();
    if (!isnan(t)) temperature = t;
    if (!isnan(h)) humidity = h;
    if (settings.mode == Mode::Auto) applyAuto();
}

// ---------- Gửi dữ liệu ----------
bool publishJson(const char* topic, JsonDocument& doc) {
    char payload[448];
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    return mqtt.publish(topic, reinterpret_cast<const uint8_t*>(payload), length);
}

void fillConfig(JsonDocument& doc) {
    doc["mode"] = modeName(settings.mode);
    doc["temperature_threshold"] = settings.temperatureThreshold;
    doc["schedule_enabled"] = settings.scheduleEnabled;
    doc["start_time"] = formatTime(settings.startMin);
    doc["end_time"] = formatTime(settings.endMin);
}

void publishConfigAttributes() {
    JsonDocument doc;
    fillConfig(doc);
    publishJson(config::TOPIC_ATTRIBUTES, doc);
}

void publishTelemetry() {
    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    doc["mode"] = modeName(settings.mode);
    doc["fan"] = fanOn;
    if (!isnan(temperature)) doc["temperature"] = serialized(String(temperature, 1));
    if (!isnan(humidity)) doc["humidity"] = serialized(String(humidity, 1));
    int now = 0;
    const bool synced = getMinutesOfDay(now);
    doc["time_synced"] = synced;
    if (synced) doc["time"] = formatTime(static_cast<uint16_t>(now));
    if (publishJson(config::TOPIC_TELEMETRY, doc)) {
        statePending = false;
        Serial.println("Telemetry da gui.");
    }
}

// ---------- Áp dụng cấu hình nhận từ App ----------
// Cấu hình mẫu: {"temperature_threshold":35,"start_time":"18:00","end_time":"22:00"}
// Trả về chuỗi lỗi, hoặc nullptr nếu hợp lệ và đã áp dụng (tất cả hoặc không gì cả).
const char* applyConfig(JsonVariantConst cfg) {
    Settings next = settings;
    if (!cfg["temperature_threshold"].isNull()) {
        if (!cfg["temperature_threshold"].is<float>()) return "temperature_threshold phai la so";
        next.temperatureThreshold = cfg["temperature_threshold"].as<float>();
    }
    if (!cfg["schedule_enabled"].isNull()) {
        if (!cfg["schedule_enabled"].is<bool>()) return "schedule_enabled phai la true/false";
        next.scheduleEnabled = cfg["schedule_enabled"].as<bool>();
    }
    if (!cfg["start_time"].isNull()) {
        const int m = cfg["start_time"].is<const char*>() ? parseTime(cfg["start_time"].as<const char*>()) : -1;
        if (m < 0) return "start_time phai co dang HH:MM";
        next.startMin = static_cast<uint16_t>(m);
    }
    if (!cfg["end_time"].isNull()) {
        const int m = cfg["end_time"].is<const char*>() ? parseTime(cfg["end_time"].as<const char*>()) : -1;
        if (m < 0) return "end_time phai co dang HH:MM";
        next.endMin = static_cast<uint16_t>(m);
    }
    // Kiểm tra hợp lệ trước khi áp dụng; cấu hình sai không ghi đè cấu hình cũ.
    if (!settingsValid(next)) return "cau hinh khong hop le (nguong 10..60, start != end)";

    settings = next;
    saveSettings();
    publishConfigAttributes();
    if (settings.mode == Mode::Auto) applyAuto();
    statePending = true;
    return nullptr;
}

bool paramAsBool(JsonVariantConst p) {
    if (p.is<const char*>()) {
        const String s = String(p.as<const char*>());
        return s.equalsIgnoreCase("ON") || s.equalsIgnoreCase("TRUE") || s == "1";
    }
    return p.as<bool>();
}

void reply(const String& requestId, const char* error) {
    if (requestId.length() == 0) return;
    JsonDocument doc;
    doc["ok"] = (error == nullptr);
    if (error != nullptr) doc["error"] = error;
    doc["fan"] = fanOn;
    fillConfig(doc);
    const String topic = String(config::TOPIC_RPC_RESPONSE_PREFIX) + requestId;
    publishJson(topic.c_str(), doc);
}

void handleRpc(const String& requestId, JsonVariantConst doc) {
    const char* method = doc["method"] | "";
    JsonVariantConst params = doc["params"];

    if (strcmp(method, "setConfig") == 0) return reply(requestId, applyConfig(params));

    if (strcmp(method, "setMode") == 0) {
        const char* text = params.is<const char*>() ? params.as<const char*>() : (params["mode"] | "");
        if (strcasecmp(text, "AUTO") == 0) settings.mode = Mode::Auto;
        else if (strcasecmp(text, "MANUAL") == 0) settings.mode = Mode::Manual;
        else return reply(requestId, "mode phai la AUTO hoac MANUAL");
        saveSettings();
        publishConfigAttributes();
        if (settings.mode == Mode::Auto) applyAuto();
        statePending = true;
        return reply(requestId, nullptr);
    }

    if (strcmp(method, "setFan") == 0) {
        if (settings.mode != Mode::Manual) return reply(requestId, "dang o che do AUTO");
        setFan(paramAsBool(params));
        statePending = true;
        return reply(requestId, nullptr);
    }

    if (strcmp(method, "getState") == 0) {
        publishConfigAttributes();
        statePending = true;
        return reply(requestId, nullptr);
    }
    reply(requestId, "lenh khong hop le");
}

void onMessage(char* topic, uint8_t* payload, unsigned int length) {
    const String topicText(topic);
    JsonDocument doc;
    if (deserializeJson(doc, payload, length)) {
        Serial.println("JSON khong hop le.");
        if (topicText.startsWith(config::TOPIC_RPC_REQUEST_PREFIX)) {
            reply(topicText.substring(strlen(config::TOPIC_RPC_REQUEST_PREFIX)), "JSON khong hop le");
        }
        return;
    }
    Serial.printf("Nhan [%s]: %.*s\n", topic, static_cast<int>(length), reinterpret_cast<const char*>(payload));

    if (topicText.startsWith(config::TOPIC_RPC_REQUEST_PREFIX)) {
        handleRpc(topicText.substring(strlen(config::TOPIC_RPC_REQUEST_PREFIX)), doc);
    } else if (topicText == config::TOPIC_ATTRIBUTES) {
        // Widget "Update shared attribute" gửi trực tiếp {"temperature_threshold":..}
        // (phản hồi lần đầu có thể bọc trong "shared").
        JsonVariantConst cfg = doc["shared"].isNull() ? doc.as<JsonVariantConst>() : doc["shared"];
        const char* error = applyConfig(cfg);
        if (error != nullptr) Serial.printf("Cau hinh bi tu choi: %s\n", error);
    }
}

// ---------- Kết nối ----------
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
        mqtt.subscribe(config::TOPIC_ATTRIBUTES);  // nhận shared attribute từ widget
        publishConfigAttributes();
        publishTelemetry();
    } else {
        Serial.printf("MQTT that bai, rc=%d\n", mqtt.state());
        mqttBackoffMs = min(mqttBackoffMs * 2, config::MQTT_RETRY_MAX_MS);
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(config::FAN_PIN, OUTPUT);
    digitalWrite(config::FAN_PIN, !config::ACTIVE_LEVEL);
    dht.begin();

    prefs.begin("schedule", false);
    loadSettings();
    if (!settingsValid(settings)) settings = Settings();  // NVS hỏng -> về mặc định
    Serial.printf("Cau hinh da luu: %s, nguong %.1f C, lich %s-%s (%s)\n", modeName(settings.mode),
                  settings.temperatureThreshold, formatTime(settings.startMin).c_str(),
                  formatTime(settings.endMin).c_str(), settings.scheduleEnabled ? "bat" : "tat");

    mqtt.setBufferSize(512);
    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    mqtt.setCallback(onMessage);

    configTime(config::GMT_OFFSET_SEC, 0, config::NTP_SERVER_1, config::NTP_SERVER_2);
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
        readSensors();  // lịch và ngưỡng vẫn chạy cục bộ khi mất mạng
    }
    if (mqtt.connected() && (statePending || now - lastPublishAt >= config::PUBLISH_INTERVAL_MS)) {
        lastPublishAt = now;
        publishTelemetry();
    }
}
