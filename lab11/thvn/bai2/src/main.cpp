#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"
#include "offline_buffer.h"

namespace {
using Buffer = offline::RingBuffer<config::BUFFER_CAPACITY>;

struct InFlight {
    bool active = false;
    uint32_t requestId = 0;
    uint32_t lastSeq = 0;
    size_t count = 0;
    uint32_t sentAt = 0;
};

DHT dht(config::DHT_PIN, DHT22);
WiFiClient network;
PubSubClient mqtt(network);
Buffer buffer;
InFlight inflight;
String clientId;

uint32_t nextSeq = 1;
uint32_t nextRequestId = 1;

// Thống kê để ghi nhận kết quả kiểm thử.
uint32_t liveSamples = 0;
uint32_t invalidSamples = 0;
uint32_t bufferedSamples = 0;
uint32_t historySent = 0;   // số bản ghi đã truyền đi (tính cả gửi lại)
uint32_t historyAcked = 0;  // số bản ghi đã được Platform xác nhận và xóa
uint32_t uploadTimeouts = 0;

bool overrideActive = false;
float overrideTemperature = NAN;
bool simWifiOff = false;
bool simMqttOff = false;

uint32_t lastSampleAt = 0, lastStatsAt = 0;
uint32_t lastWifiAttemptAt = 0, lastMqttAttemptAt = 0, mqttRetryMs = config::MQTT_RETRY_MS;
bool mqttAttempted = false;

bool timeIsValid() { return time(nullptr) > 1700000000; }
uint64_t epochMs() { return timeIsValid() ? static_cast<uint64_t>(time(nullptr)) * 1000ULL : 0ULL; }

bool publishJson(const char* topic, JsonDocument& doc) {
    char payload[900];
    if (measureJson(doc) >= sizeof(payload)) {
        Serial.println("[ERROR] Payload qua lon");
        return false;
    }
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    return mqtt.publish(topic, reinterpret_cast<const uint8_t*>(payload), length);
}

void publishStats() {
    if (!mqtt.connected()) return;
    JsonDocument doc;
    doc["buf_count"] = buffer.size();
    doc["buf_capacity"] = Buffer::capacity();
    doc["buf_dropped"] = buffer.dropped();
    doc["hist_sent"] = historySent;
    doc["hist_acked"] = historyAcked;
    doc["upload_timeouts"] = uploadTimeouts;
    publishJson(config::TOPIC_ATTRIBUTES, doc);
}

void printStatus() {
    Serial.printf("[STATUS] WiFi=%d MQTT=%d | buffer=%u/%u dropped=%lu | live=%lu buffered=%lu invalid=%lu | sent=%lu acked=%lu timeout=%lu | inflight=%d\n",
                  WiFi.status() == WL_CONNECTED, mqtt.connected(), static_cast<unsigned>(buffer.size()),
                  static_cast<unsigned>(Buffer::capacity()), static_cast<unsigned long>(buffer.dropped()),
                  static_cast<unsigned long>(liveSamples), static_cast<unsigned long>(bufferedSamples),
                  static_cast<unsigned long>(invalidSamples), static_cast<unsigned long>(historySent),
                  static_cast<unsigned long>(historyAcked), static_cast<unsigned long>(uploadTimeouts), inflight.active);
}

int readLight() {
    const int value = map(analogRead(config::LDR_PIN), 0, 4095, 0, 1000);
    return config::LIGHT_INVERT ? 1000 - value : value;
}

// Đọc cảm biến. Mẫu lỗi (NaN) bị bỏ, không đưa vào bộ đệm.
bool takeSample(offline::Record& record) {
    const float temperature = overrideActive ? overrideTemperature : dht.readTemperature();
    const float humidity = dht.readHumidity();
    if (isnan(temperature) || isnan(humidity)) {
        invalidSamples++;
        Serial.println("[SENSOR] Mau khong hop le, bo qua.");
        return false;
    }
    record.seq = nextSeq++;
    record.ts = epochMs();
    record.capturedMs = millis();
    record.temperature = temperature;
    record.humidity = humidity;
    record.light = static_cast<int16_t>(readLight());
    return true;
}

void publishLive(const offline::Record& record) {
    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    doc["temperature"] = serialized(String(record.temperature, 1));
    doc["humidity"] = serialized(String(record.humidity, 1));
    doc["light"] = record.light;
    doc["seq"] = record.seq;
    doc["history"] = false;  // dữ liệu trực tiếp
    if (publishJson(config::TOPIC_TELEMETRY, doc)) liveSamples++;
}

void sampleOnce() {
    offline::Record record;
    if (!takeSample(record)) return;
    if (mqtt.connected()) {
        publishLive(record);
    } else {
        // Mất MQTT: vẫn đọc và lưu; đầy thì loại bản ghi cũ nhất.
        const bool dropped = buffer.push(record);
        bufferedSamples++;
        Serial.printf("[BUFFER] Luu seq=%lu (%u/%u)%s\n", static_cast<unsigned long>(record.seq),
                      static_cast<unsigned>(buffer.size()), static_cast<unsigned>(Buffer::capacity()),
                      dropped ? " - da loai ban ghi cu nhat" : "");
    }
}

// Gửi tối đa BATCH_SIZE bản ghi cũ nhất qua RPC "uploadHistory". Bản ghi chỉ bị xóa khi
// Platform trả lời {"ack": <seq cuối>} sau khi đã lưu dữ liệu (xác nhận mức ứng dụng).
void uploadHistory() {
    if (!mqtt.connected() || buffer.empty() || inflight.active) return;

    const size_t count = min(buffer.size(), config::BATCH_SIZE);
    JsonDocument doc;
    doc["method"] = "uploadHistory";
    JsonObject params = doc["params"].to<JsonObject>();
    params["device_id"] = config::DEVICE_ID;
    JsonArray records = params["records"].to<JsonArray>();
    const uint32_t now = millis();
    for (size_t i = 0; i < count; i++) {
        const offline::Record& r = buffer.at(i);
        JsonObject item = records.add<JsonObject>();
        item["seq"] = r.seq;
        if (r.ts > 0) item["ts"] = r.ts;
        item["age_ms"] = now - r.capturedMs;  // Platform tính ts = giờ nhận - age_ms khi thiết bị chưa có giờ
        item["temperature"] = serialized(String(r.temperature, 1));
        item["humidity"] = serialized(String(r.humidity, 1));
        item["light"] = r.light;
    }

    const uint32_t requestId = nextRequestId++;
    const String topic = String(config::TOPIC_RPC_REQUEST_PREFIX) + String(requestId);
    if (!publishJson(topic.c_str(), doc)) {
        Serial.println("[UPLOAD] Publish that bai, se thu lai.");
        return;
    }
    inflight.active = true;
    inflight.requestId = requestId;
    inflight.lastSeq = buffer.at(count - 1).seq;
    inflight.count = count;
    inflight.sentAt = now;
    historySent += count;
    Serial.printf("[UPLOAD] Gui %u ban ghi (den seq=%lu), cho xac nhan #%lu\n", static_cast<unsigned>(count),
                  static_cast<unsigned long>(inflight.lastSeq), static_cast<unsigned long>(requestId));
}

void onMessage(char* topic, uint8_t* payload, unsigned int length) {
    const String topicText(topic);
    if (!topicText.startsWith(config::TOPIC_RPC_RESPONSE_PREFIX)) return;
    const uint32_t requestId = topicText.substring(strlen(config::TOPIC_RPC_RESPONSE_PREFIX)).toInt();

    JsonDocument doc;
    if (deserializeJson(doc, payload, length) || !doc["ack"].is<uint32_t>()) {
        Serial.println("[ACK] Phan hoi khong hop le, bo qua (khong xoa ban ghi).");
        return;
    }
    if (!inflight.active || requestId != inflight.requestId) {
        Serial.println("[ACK] Phan hoi khong khop yeu cau dang cho, bo qua.");
        return;
    }
    const uint32_t ack = doc["ack"].as<uint32_t>();
    const size_t removed = buffer.acknowledge(ack);  // chỉ xóa đến seq đã được xác nhận
    historyAcked += removed;
    inflight.active = false;
    Serial.printf("[ACK] Platform xac nhan den seq=%lu, da xoa %u ban ghi, con %u\n",
                  static_cast<unsigned long>(ack), static_cast<unsigned>(removed), static_cast<unsigned>(buffer.size()));
    publishStats();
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

    const char* password = strlen(secrets::MQTT_PASSWORD) ? secrets::MQTT_PASSWORD : nullptr;
    if (mqtt.connect(clientId.c_str(), secrets::MQTT_USERNAME, password)) {
        mqttRetryMs = config::MQTT_RETRY_MS;
        inflight.active = false;  // phản hồi của lần gửi dở bị mất; gửi lại, an toàn vì chưa xóa
        mqtt.subscribe(config::TOPIC_RPC_RESPONSE_SUB);
        Serial.printf("[MQTT] Da ket noi, con %u ban ghi lich su can gui.\n", static_cast<unsigned>(buffer.size()));
        publishStats();
        return;
    }
    const int rc = mqtt.state();
    if (rc == MQTT_CONNECT_BAD_CREDENTIALS || rc == MQTT_CONNECT_UNAUTHORIZED) {
        mqttRetryMs = config::AUTH_RETRY_MS;
        Serial.printf("[AUTH] Bi tu choi rc=%d, thu lai sau %lu giay\n", rc, static_cast<unsigned long>(mqttRetryMs / 1000));
    } else {
        mqttRetryMs = config::MQTT_RETRY_MS;
        Serial.printf("[MQTT] That bai rc=%d\n", rc);
    }
}

void handleSerialLine(String line) {
    line.trim();
    line.toLowerCase();
    if (line == "mqtt off") { simMqttOff = true; mqtt.disconnect(); }
    else if (line == "mqtt on") { simMqttOff = false; mqttAttempted = false; }
    else if (line == "wifi off") { simWifiOff = true; mqtt.disconnect(); WiFi.disconnect(); }
    else if (line == "wifi on") { simWifiOff = false; WiFi.reconnect(); }
    else if (line.startsWith("t ")) { overrideActive = line.substring(2) != "off"; overrideTemperature = line.substring(2).toFloat(); }
    else if (line.startsWith("fill ")) {  // tạo nhanh n bản ghi giả để thử tràn bộ đệm
        const int n = line.substring(5).toInt();
        for (int i = 0; i < n; i++) {
            offline::Record r;
            r.seq = nextSeq++;
            r.ts = epochMs();
            r.capturedMs = millis();
            r.temperature = 20.0f + (r.seq % 20);
            r.humidity = 50.0f;
            r.light = 500;
            buffer.push(r);
            bufferedSamples++;
        }
    } else if (line != "status") {
        Serial.println("Lenh: mqtt on|off, wifi on|off, t <so|off>, fill <n>, status");
    }
    printStatus();
}

void handleSerial() {
    static String text;
    while (Serial.available()) {
        const char c = Serial.read();
        if (c == '\n') { handleSerialLine(text); text = ""; }
        else if (c != '\r' && text.length() < 80) text += c;
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    dht.begin();
    analogReadResolution(12);
    clientId = String("esp32-") + config::DEVICE_ID;

    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    mqtt.setBufferSize(1024);
    mqtt.setKeepAlive(15);
    mqtt.setSocketTimeout(2);
    mqtt.setCallback(onMessage);

    configTime(config::GMT_OFFSET_SEC, 0, config::NTP_SERVER_1, config::NTP_SERVER_2);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(secrets::WIFI_SSID, secrets::WIFI_PASSWORD);
    Serial.printf("Bo dem RAM: %u ban ghi, lo gui %u. Mat nguon se mat du lieu chua gui.\n",
                  static_cast<unsigned>(Buffer::capacity()), static_cast<unsigned>(config::BATCH_SIZE));
}

void loop() {
    handleSerial();
    maintainConnection();
    if (mqtt.connected()) mqtt.loop();

    const uint32_t now = millis();
    if (now - lastSampleAt >= config::SAMPLE_INTERVAL_MS) {
        lastSampleAt = now;
        sampleOnce();  // luôn đọc cảm biến, online hay offline
    }

    if (inflight.active && now - inflight.sentAt >= config::ACK_TIMEOUT_MS) {
        inflight.active = false;  // không có xác nhận: giữ nguyên bản ghi, gửi lại
        uploadTimeouts++;
        Serial.println("[UPLOAD] Het thoi gian cho xac nhan, se gui lai.");
    }
    uploadHistory();

    if (mqtt.connected() && now - lastStatsAt >= config::STATS_INTERVAL_MS) {
        lastStatsAt = now;
        publishStats();
    }
}
