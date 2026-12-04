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
    float tempOn = 32.0f;   // bật quạt khi nhiệt độ > tempOn
    float tempOff = 30.0f;  // tắt quạt khi nhiệt độ < tempOff
    int luxOn = 300;        // bật đèn khi ánh sáng < luxOn
    int luxOff = 500;       // tắt đèn khi ánh sáng > luxOff
    bool scheduleEnabled = false;
    uint16_t startMin = 18 * 60;  // phút trong ngày
    uint16_t endMin = 22 * 60;
};

DHT dht(config::DHT_PIN, DHT22);
WiFiClient network;
PubSubClient mqtt(network);
Preferences prefs;
Settings settings;

float temperature = NAN;
float humidity = NAN;
int light = -1;
bool fanOn = false;
bool lightOn = false;
bool statePending = true;  // có thay đổi chưa gửi lên nền tảng

uint32_t lastSensorAt = 0;
uint32_t lastPublishAt = 0;
uint32_t lastWifiAttemptAt = 0;
uint32_t lastMqttAttemptAt = 0;
uint32_t mqttBackoffMs = config::MQTT_RETRY_MIN_MS;
bool mqttAttempted = false;
uint32_t reconnectCount = 0;
bool everConnected = false;

// ---------- Tiện ích ----------
const char* modeName(Mode m) { return m == Mode::Auto ? "AUTO" : "MANUAL"; }

String formatTime(uint16_t minutes) {
    char buf[6];
    snprintf(buf, sizeof(buf), "%02u:%02u", minutes / 60, minutes % 60);
    return String(buf);
}

// "HH:MM" -> phút trong ngày, -1 nếu sai định dạng.
int parseTime(const char* text) {
    int h = 0, m = 0;
    if (text == nullptr || sscanf(text, "%d:%d", &h, &m) != 2) return -1;
    if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return h * 60 + m;
}

bool getMinutesOfDay(int& minutes) {
    struct tm info;
    if (!getLocalTime(&info, 0)) return false;  // chưa đồng bộ NTP
    minutes = info.tm_hour * 60 + info.tm_min;
    return true;
}

const char* alertLevel() {
    if (isnan(temperature)) return "NORMAL";
    if (temperature > config::CRITICAL_TEMP_C) return "CRITICAL";
    if (temperature >= config::WARNING_TEMP_C) return "WARNING";
    return "NORMAL";
}

// ---------- Lưu cấu hình (NVS) ----------
void saveSettings() {
    prefs.putUChar("mode", static_cast<uint8_t>(settings.mode));
    prefs.putFloat("tOn", settings.tempOn);
    prefs.putFloat("tOff", settings.tempOff);
    prefs.putInt("lOn", settings.luxOn);
    prefs.putInt("lOff", settings.luxOff);
    prefs.putBool("schEn", settings.scheduleEnabled);
    prefs.putUShort("start", settings.startMin);
    prefs.putUShort("end", settings.endMin);
}

void loadSettings() {
    settings.mode = prefs.getUChar("mode", 0) == 1 ? Mode::Manual : Mode::Auto;
    settings.tempOn = prefs.getFloat("tOn", settings.tempOn);
    settings.tempOff = prefs.getFloat("tOff", settings.tempOff);
    settings.luxOn = prefs.getInt("lOn", settings.luxOn);
    settings.luxOff = prefs.getInt("lOff", settings.luxOff);
    settings.scheduleEnabled = prefs.getBool("schEn", settings.scheduleEnabled);
    settings.startMin = prefs.getUShort("start", settings.startMin);
    settings.endMin = prefs.getUShort("end", settings.endMin);
}

bool settingsValid(const Settings& s) {
    return s.tempOff < s.tempOn && s.tempOn <= 80.0f && s.tempOff >= 0.0f &&
           s.luxOn < s.luxOff && s.luxOn >= 0 && s.luxOff <= 1000 &&
           s.startMin < 24 * 60 && s.endMin < 24 * 60;
}

// ---------- Thiết bị chấp hành ----------
void writeOutput(uint8_t pin, bool on) {
    digitalWrite(pin, on ? config::RELAY_ACTIVE_LEVEL : !config::RELAY_ACTIVE_LEVEL);
}

void setFan(bool on) {
    if (fanOn == on) return;
    fanOn = on;
    writeOutput(config::FAN_PIN, on);
    statePending = true;
    Serial.printf("Quat: %s\n", on ? "BAT" : "TAT");
}

void setLight(bool on) {
    if (lightOn == on) return;
    lightOn = on;
    writeOutput(config::LIGHT_PIN, on);
    statePending = true;
    Serial.printf("Den: %s\n", on ? "BAT" : "TAT");
}

// Auto mode: quạt theo nhiệt độ (có trễ), đèn theo lịch nếu bật và đã có giờ,
// ngược lại theo ánh sáng (có trễ). Giữ nguyên trạng thái trong vùng giữa hai ngưỡng.
void runAutoRules() {
    if (!isnan(temperature)) {
        if (temperature > settings.tempOn) setFan(true);
        else if (temperature < settings.tempOff) setFan(false);
    }

    int now = 0;
    if (settings.scheduleEnabled && getMinutesOfDay(now)) {
        const bool inWindow = settings.startMin <= settings.endMin
                                  ? (now >= settings.startMin && now < settings.endMin)
                                  : (now >= settings.startMin || now < settings.endMin);
        setLight(inWindow);
    } else if (light >= 0) {
        if (light < settings.luxOn) setLight(true);
        else if (light > settings.luxOff) setLight(false);
    }
}

void readSensors() {
    const float t = dht.readTemperature();
    const float h = dht.readHumidity();
    if (!isnan(t)) temperature = t;
    if (!isnan(h)) humidity = h;
    const int raw = map(analogRead(config::LDR_PIN), 0, 4095, 0, 1000);
    light = config::LIGHT_INVERT ? 1000 - raw : raw;
    if (settings.mode == Mode::Auto) runAutoRules();
}

// ---------- MQTT: gửi dữ liệu ----------
bool publishJson(const char* topic, JsonDocument& doc) {
    char payload[448];
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    return mqtt.publish(topic, reinterpret_cast<const uint8_t*>(payload), length);
}

void fillState(JsonDocument& doc) {
    doc["device_id"] = config::DEVICE_ID;
    doc["mode"] = modeName(settings.mode);
    doc["fan"] = fanOn;
    doc["grow_light"] = lightOn;
}

void publishTelemetry() {
    JsonDocument doc;
    fillState(doc);
    if (!isnan(temperature)) doc["temperature"] = serialized(String(temperature, 1));
    if (!isnan(humidity)) doc["humidity"] = serialized(String(humidity, 1));
    if (light >= 0) doc["light"] = light;
    doc["alert_level"] = alertLevel();
    doc["rssi"] = WiFi.RSSI();
    doc["reconnects"] = reconnectCount;
    if (publishJson(config::TOPIC_TELEMETRY, doc)) {
        statePending = false;
        Serial.println("Telemetry da gui.");
    }
}

void publishSettingsAttributes() {
    JsonDocument doc;
    doc["mode"] = modeName(settings.mode);
    doc["temp_on"] = settings.tempOn;
    doc["temp_off"] = settings.tempOff;
    doc["lux_on"] = settings.luxOn;
    doc["lux_off"] = settings.luxOff;
    doc["schedule_enabled"] = settings.scheduleEnabled;
    doc["start_time"] = formatTime(settings.startMin);
    doc["end_time"] = formatTime(settings.endMin);
    publishJson(config::TOPIC_ATTRIBUTES, doc);
}

// ---------- MQTT: nhận lệnh (ThingsBoard RPC) ----------
// Lệnh mẫu: {"method":"setMode","params":"AUTO"} hoặc {"method":"setMode","params":{"device_id":"GREENHOUSE_01","mode":"AUTO"}}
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

void handleSetConfig(JsonVariantConst params, const String& requestId) {
    Settings next = settings;
    if (params["temp_on"].is<float>()) next.tempOn = params["temp_on"].as<float>();
    if (params["temp_off"].is<float>()) next.tempOff = params["temp_off"].as<float>();
    if (params["lux_on"].is<int>()) next.luxOn = params["lux_on"].as<int>();
    if (params["lux_off"].is<int>()) next.luxOff = params["lux_off"].as<int>();
    if (params["schedule_enabled"].is<bool>()) next.scheduleEnabled = params["schedule_enabled"].as<bool>();
    if (params["start_time"].is<const char*>()) {
        const int m = parseTime(params["start_time"].as<const char*>());
        if (m < 0) return reply(requestId, false, "start_time sai dinh dang HH:MM");
        next.startMin = static_cast<uint16_t>(m);
    }
    if (params["end_time"].is<const char*>()) {
        const int m = parseTime(params["end_time"].as<const char*>());
        if (m < 0) return reply(requestId, false, "end_time sai dinh dang HH:MM");
        next.endMin = static_cast<uint16_t>(m);
    }
    // Kiểm tra hợp lệ trước khi áp dụng.
    if (!settingsValid(next)) return reply(requestId, false, "cau hinh khong hop le");

    settings = next;
    saveSettings();
    publishSettingsAttributes();
    if (settings.mode == Mode::Auto) runAutoRules();
    reply(requestId, true, nullptr);
}

void handleCommand(const String& requestId, JsonVariantConst doc) {
    const char* method = doc["method"] | "";
    JsonVariantConst params = doc["params"];

    if (strcmp(method, "setMode") == 0) {
        const char* text = params.is<const char*>() ? params.as<const char*>()
                                                    : (params["mode"] | "");
        if (strcasecmp(text, "AUTO") == 0) settings.mode = Mode::Auto;
        else if (strcasecmp(text, "MANUAL") == 0) settings.mode = Mode::Manual;
        else return reply(requestId, false, "mode phai la AUTO hoac MANUAL");
        saveSettings();
        publishSettingsAttributes();
        if (settings.mode == Mode::Auto) runAutoRules();
        statePending = true;
        return reply(requestId, true, nullptr);
    }

    if (strcmp(method, "setFan") == 0 || strcmp(method, "setLight") == 0) {
        // Chế độ Auto từ chối lệnh thủ công để đảm bảo quy tắc cảm biến/lịch.
        if (settings.mode != Mode::Manual) return reply(requestId, false, "dang o che do AUTO");
        const bool on = paramAsBool(params);
        if (strcmp(method, "setFan") == 0) setFan(on);
        else setLight(on);
        statePending = true;
        return reply(requestId, true, nullptr);
    }

    if (strcmp(method, "setConfig") == 0) return handleSetConfig(params, requestId);

    if (strcmp(method, "getState") == 0) {
        statePending = true;
        publishSettingsAttributes();
        return reply(requestId, true, nullptr);
    }

    reply(requestId, false, "lenh khong hop le");
}

void onMessage(char* topic, uint8_t* payload, unsigned int length) {
    const String topicText(topic);
    const size_t prefixLen = strlen(config::TOPIC_RPC_REQUEST_PREFIX);
    if (!topicText.startsWith(config::TOPIC_RPC_REQUEST_PREFIX)) return;
    const String requestId = topicText.substring(prefixLen);

    JsonDocument doc;
    if (deserializeJson(doc, payload, length)) {
        Serial.println("JSON lenh khong hop le.");
        return reply(requestId, false, "JSON khong hop le");
    }
    Serial.printf("Nhan lenh: %.*s\n", static_cast<int>(length), reinterpret_cast<const char*>(payload));
    handleCommand(requestId, doc);
}

// ---------- Kết nối: không chặn, tự khôi phục, đồng bộ lại ----------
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
        if (everConnected) reconnectCount++;
        everConnected = true;
        mqtt.subscribe(config::TOPIC_RPC_REQUEST_SUB);
        // Đồng bộ trạng thái thực tế lên Platform ngay khi nối lại.
        publishSettingsAttributes();
        publishTelemetry();
    } else {
        Serial.printf("MQTT that bai, rc=%d, thu lai sau %lu ms\n", mqtt.state(),
                      static_cast<unsigned long>(mqttBackoffMs));
        mqttBackoffMs = min(mqttBackoffMs * 2, config::MQTT_RETRY_MAX_MS);
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(config::FAN_PIN, OUTPUT);
    pinMode(config::LIGHT_PIN, OUTPUT);
    writeOutput(config::FAN_PIN, false);
    writeOutput(config::LIGHT_PIN, false);
    dht.begin();
    analogReadResolution(12);

    prefs.begin("greenhouse", false);
    loadSettings();
    if (!settingsValid(settings)) settings = Settings();  // NVS hỏng -> về mặc định
    Serial.printf("Che do khi khoi dong: %s\n", modeName(settings.mode));

    mqtt.setBufferSize(512);
    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    mqtt.setCallback(onMessage);

    configTime(config::GMT_OFFSET_SEC, 0, config::NTP_SERVER);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(config::WIFI_SSID, config::WIFI_PASSWORD);
}

void loop() {
    maintainConnection();
    if (mqtt.connected()) mqtt.loop();

    const uint32_t now = millis();
    // Điều khiển tự động vẫn chạy cục bộ kể cả khi mất Wi-Fi/MQTT.
    if (now - lastSensorAt >= config::SENSOR_INTERVAL_MS) {
        lastSensorAt = now;
        readSensors();
    }

    if (mqtt.connected() &&
        (statePending || now - lastPublishAt >= config::PUBLISH_INTERVAL_MS)) {
        lastPublishAt = now;
        publishTelemetry();
    }
}
