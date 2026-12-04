#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>

#include "config.h"

namespace {
DHT dht(config::DHT_PIN, DHT22);
WiFiClientSecure secureClient;
PubSubClient mqtt(secureClient);

#ifdef USE_WRONG_CA
const char* const kCaCert = CA_CERT_WRONG;  // kiểm thử: CA không phù hợp, kết nối phải bị từ chối
constexpr bool kWrongCa = true;
#else
const char* const kCaCert = CA_CERT;
constexpr bool kWrongCa = false;
#endif

bool ledOn = false;
uint32_t lastPublishAt = 0;
uint32_t lastWifiAttemptAt = 0;
uint32_t lastMqttAttemptAt = 0;
uint32_t mqttBackoffMs = config::MQTT_RETRY_MIN_MS;
bool mqttAttempted = false;
bool waitingForTimeLogged = false;

// Chứng chỉ có hạn dùng nên TLS cần giờ hệ thống đúng (NTP) trước khi kết nối.
bool timeIsValid() { return time(nullptr) > 1700000000; }

int readLight() {
    const int value = map(analogRead(config::LDR_PIN), 0, 4095, 0, 1000);
    return config::LIGHT_INVERT ? 1000 - value : value;
}

bool publishJson(const char* topic, JsonDocument& doc) {
    char payload[320];
    const size_t length = serializeJson(doc, payload, sizeof(payload));
    return mqtt.publish(topic, reinterpret_cast<const uint8_t*>(payload), length);
}

void publishTelemetry() {
    const float temperature = dht.readTemperature();
    const float humidity = dht.readHumidity();

    JsonDocument doc;
    doc["device_id"] = config::DEVICE_ID;
    if (!isnan(temperature)) doc["temperature"] = serialized(String(temperature, 1));
    if (!isnan(humidity)) doc["humidity"] = serialized(String(humidity, 1));
    doc["light"] = readLight();
    doc["led"] = ledOn;
    doc["tls"] = true;
    doc["rssi"] = WiFi.RSSI();
    if (publishJson(config::TOPIC_TELEMETRY, doc)) Serial.println("Telemetry (TLS) da gui.");
    else Serial.println("Publish that bai.");
}

// Lệnh kiểm tra Subscribe: {"method":"setLed","params":true} và {"method":"ping"}
void reply(const String& requestId, bool ok, const char* error) {
    JsonDocument doc;
    doc["ok"] = ok;
    if (error != nullptr) doc["error"] = error;
    doc["led"] = ledOn;
    doc["tls"] = true;
    const String topic = String(config::TOPIC_RPC_RESPONSE_PREFIX) + requestId;
    publishJson(topic.c_str(), doc);
}

void onMessage(char* topic, uint8_t* payload, unsigned int length) {
    const String topicText(topic);
    if (!topicText.startsWith(config::TOPIC_RPC_REQUEST_PREFIX)) return;
    const String requestId = topicText.substring(strlen(config::TOPIC_RPC_REQUEST_PREFIX));

    JsonDocument doc;
    if (deserializeJson(doc, payload, length)) return reply(requestId, false, "JSON khong hop le");
    const char* method = doc["method"] | "";
    Serial.printf("Nhan lenh qua TLS: %s\n", method);

    if (strcmp(method, "ping") == 0) return reply(requestId, true, nullptr);
    if (strcmp(method, "setLed") == 0) {
        JsonVariantConst p = doc["params"];
        if (!p.is<bool>()) return reply(requestId, false, "params phai la true/false");
        ledOn = p.as<bool>();
        digitalWrite(config::LED_PIN, ledOn ? HIGH : LOW);
        return reply(requestId, true, nullptr);
    }
    reply(requestId, false, "lenh khong hop le");
}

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

    if (!timeIsValid()) {
        if (!waitingForTimeLogged) {
            Serial.println("Cho dong bo thoi gian NTP truoc khi bat TLS...");
            waitingForTimeLogged = true;
        }
        return;
    }
    waitingForTimeLogged = false;
    if (mqttAttempted && now - lastMqttAttemptAt < mqttBackoffMs) return;
    mqttAttempted = true;
    lastMqttAttemptAt = now;

    const String clientId = String("esp32-") + config::DEVICE_ID;
    Serial.printf("Ket noi MQTT TLS toi %s:%u (CA %s)...\n", config::MQTT_HOST, config::MQTT_PORT,
                  kWrongCa ? "SAI (kiem thu)" : "hop le");
    if (mqtt.connect(clientId.c_str(), secrets::MQTT_ACCESS_TOKEN, nullptr)) {
        Serial.println("[TLS] Bat tay TLS va xac thuc thanh cong.");
        mqttBackoffMs = config::MQTT_RETRY_MIN_MS;
        mqtt.subscribe(config::TOPIC_RPC_REQUEST_SUB);
        JsonDocument attrs;
        attrs["tls"] = true;
        attrs["mqtt_port"] = config::MQTT_PORT;
        publishJson(config::TOPIC_ATTRIBUTES, attrs);
        publishTelemetry();
        return;
    }

    // Phân biệt lỗi TLS (chứng chỉ) với lỗi MQTT (xác thực).
    char tlsError[128] = "";
    const int tlsCode = secureClient.lastError(tlsError, sizeof(tlsError));
    if (tlsCode != 0) {
        Serial.printf("[TLS] BI TU CHOI: loi %d (%s)\n", tlsCode, tlsError);
        Serial.println("[TLS] Kiem tra CA, gio he thong (NTP) va ten mien Broker.");
    } else {
        Serial.printf("[MQTT] Ket noi that bai, rc=%d\n", mqtt.state());
    }
    mqttBackoffMs = min(mqttBackoffMs * 2, config::MQTT_RETRY_MAX_MS);
}
}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(config::LED_PIN, OUTPUT);
    digitalWrite(config::LED_PIN, LOW);
    dht.begin();
    analogReadResolution(12);

    // Xác minh máy chủ bằng CA; KHÔNG dùng setInsecure().
    secureClient.setCACert(kCaCert);
    secureClient.setTimeout(10);

    mqtt.setServer(config::MQTT_HOST, config::MQTT_PORT);
    mqtt.setBufferSize(512);
    mqtt.setCallback(onMessage);

    configTime(config::GMT_OFFSET_SEC, 0, config::NTP_SERVER_1, config::NTP_SERVER_2);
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
