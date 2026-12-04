#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <sys/time.h>
#include <time.h>

#define USE_SIMULATION 1          // 1 = dữ liệu giả lập, 0 = DHT22 + LDR thật

const char* WIFI_SSID   = "YOUR_WIFI_SSID";
const char* WIFI_PASS   = "YOUR_WIFI_PASSWORD";
const char* MQTT_HOST   = "demo.thingsboard.io";   // hoặc IP server ThingsBoard của lớp
const uint16_t MQTT_PORT = 1883;
const char* TB_TOKEN    = "YOUR_DEVICE_ACCESS_TOKEN";
const char* DEVICE_ID   = "ESP32_01";
const char* FW_VERSION  = "lab5-e2e-1.0";

// Chân phần cứng
const int PIN_LED  = 26;   // Đèn
const int PIN_FAN  = 27;   // Quạt (hoặc LED mô phỏng quạt / relay)
const int PIN_DHT  = 4;    // DHT22
const int PIN_LDR  = 34;   // LDR (ADC1, chỉ input)

// Ngưỡng (Bài 2)
const float FAN_ON_T   = 35.0;   // T > 35  -> bật quạt
const float FAN_OFF_T  = 30.0;   // T < 30  -> tắt quạt
const int   LIGHT_ON   = 300;    // L < 300 -> bật đèn
const int   LIGHT_OFF  = 500;    // L > 500 -> tắt đèn

// Chu kỳ (ms)
const uint32_t SENSOR_INTERVAL    = 1000;   // đọc cảm biến + chạy luật tự động
const uint32_t TELEMETRY_INTERVAL = 5000;   // publish định kỳ (Bài 1)
const uint32_t WIFI_RETRY_MIN     = 5000;
const uint32_t WIFI_RETRY_MAX     = 30000;
const uint32_t MQTT_RETRY_MIN     = 1000;
const uint32_t MQTT_RETRY_MAX     = 30000;

// Tuỳ chọn: đang MANUAL mà mất kết nối quá lâu -> tự chuyển AUTO để an toàn
#define OFFLINE_FAILSAFE_AUTO   0          // 1 = bật
const uint32_t FAILSAFE_AFTER_MS = 60000;

// Đệm dữ liệu khi offline (5 phút với chu kỳ 5 s)
const int OFFLINE_BUF_SIZE = 60;

// MQTT topic ThingsBoard
const char* TOPIC_TELEMETRY  = "v1/devices/me/telemetry";
const char* TOPIC_ATTRIBUTES = "v1/devices/me/attributes";
const char* TOPIC_RPC_REQ    = "v1/devices/me/rpc/request/+";
const char* RPC_REQ_PREFIX   = "v1/devices/me/rpc/request/";
const char* RPC_RESP_PREFIX  = "v1/devices/me/rpc/response/";

// ============================ BIẾN TOÀN CỤC =================================
#if !USE_SIMULATION
#include <DHT.h>
DHT dht(PIN_DHT, DHT22);
#endif

WiFiClient   net;
PubSubClient mqtt(net);

enum ControlMode { MODE_AUTO = 0, MODE_MANUAL = 1 };
ControlMode controlMode = MODE_AUTO;

bool fanOn = false;
bool ledOn = false;

float temperature = NAN, humidity = NAN;
int   lightLevel  = -1;
bool  sensorOk    = true;
uint8_t sensorFailCount = 0;

// Giá trị ghi đè qua Serial để kiểm thử (NAN / -1 = không ghi đè)
float overrideT = NAN, overrideH = NAN;
int   overrideL = -1;

// Trạng thái kết nối
bool     wifiWasUp = false, mqttWasUp = false;
bool     simWifiOff = false, simMqttOff = false;  // mô phỏng sự cố
uint32_t lastWifiAttempt = 0, wifiRetryDelay = WIFI_RETRY_MIN;
uint32_t lastMqttAttempt = 0, mqttRetryDelay = MQTT_RETRY_MIN;
uint32_t offlineSince = 0;           // millis() lúc bắt đầu mất MQTT (0 = đang online)
uint32_t lastOfflineDurationMs = 0;
uint32_t reconnectCount = 0;
bool     timeSynced = false;

// Bộ đếm phục vụ báo cáo
uint32_t stateSeq = 0;               // tăng mỗi lần trạng thái chấp hành/mode đổi
uint32_t autoActionsOffline = 0;     // số lần luật tự động tác động khi offline
uint32_t rpcCount = 0, rpcRejected = 0;
const char* lastChangeSrc = "boot";
bool     stateDirty = true;          // cần publish trạng thái

uint32_t lastSensorMs = 0, lastTelemetryMs = 0;

// Bộ đệm offline (ring buffer)
struct Sample {
  uint64_t ts;      // epoch ms
  float t, h;
  int16_t l;
  bool fan, led;
  uint8_t mode;
};
Sample offlineBuf[OFFLINE_BUF_SIZE];
int bufHead = 0, bufCount = 0;
uint32_t bufDropped = 0;

// ============================ TIỆN ÍCH ======================================
uint64_t epochMs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (uint64_t)tv.tv_sec * 1000ULL + tv.tv_usec / 1000;
}

bool checkTimeSynced() {
  if (!timeSynced) {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    if (tv.tv_sec > 1700000000) {   // > 11/2023 => NTP đã đồng bộ
      timeSynced = true;
      Serial.println(F("[TIME] NTP synced"));
    }
  }
  return timeSynced;
}

const char* modeStr() { return controlMode == MODE_AUTO ? "AUTO" : "MANUAL"; }
bool isOnline() { return mqtt.connected(); }

bool publishJson(const char* topic, JsonDocument& doc) {
  if (!mqtt.connected()) return false;
  char buf[768];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  return mqtt.publish(topic, (const uint8_t*)buf, n, false);
}

// ============================ CHẤP HÀNH =====================================
void setFan(bool on, const char* src) {
  if (fanOn == on) return;
  fanOn = on;
  digitalWrite(PIN_FAN, on ? HIGH : LOW);
  lastChangeSrc = src;
  stateSeq++;
  stateDirty = true;
  if (!isOnline() && strcmp(src, "auto") == 0) autoActionsOffline++;
  Serial.printf("[ACT] FAN -> %s (src=%s, online=%d)\n", on ? "ON" : "OFF", src, isOnline());
}

void setLed(bool on, const char* src) {
  if (ledOn == on) return;
  ledOn = on;
  digitalWrite(PIN_LED, on ? HIGH : LOW);
  lastChangeSrc = src;
  stateSeq++;
  stateDirty = true;
  if (!isOnline() && strcmp(src, "auto") == 0) autoActionsOffline++;
  Serial.printf("[ACT] LED -> %s (src=%s, online=%d)\n", on ? "ON" : "OFF", src, isOnline());
}

void runAutoRules();   // khai báo trước

void setMode(ControlMode m, const char* src) {
  if (controlMode == m) return;
  controlMode = m;
  lastChangeSrc = src;
  stateSeq++;
  stateDirty = true;
  Serial.printf("[MODE] -> %s (src=%s)\n", modeStr(), src);
  if (m == MODE_AUTO) runAutoRules();   // áp dụng luật ngay khi về AUTO
}

// ============================ CẢM BIẾN ======================================
void readSensors() {
  float t, h; int l;
#if USE_SIMULATION
  // Sóng tam giác: T 26→38→26 °C chu kỳ 240 s; L 100→700 chu kỳ 180 s
  uint32_t s = millis() / 1000;
  float pT = (s % 240) / 240.0f;
  t = 26.0f + 12.0f * (pT < 0.5f ? pT * 2 : (1 - pT) * 2);
  h = 60.0f + 10.0f * sinf(s / 30.0f);
  float pL = (s % 180) / 180.0f;
  l = 100 + (int)(600 * (pL < 0.5f ? pL * 2 : (1 - pL) * 2));
#else
  t = dht.readTemperature();
  h = dht.readHumidity();
  // LDR mắc phân áp: sáng hơn -> ADC lớn hơn (đảo nếu mạch ngược). Quy về 0..1000
  l = map(analogRead(PIN_LDR), 0, 4095, 0, 1000);
#endif
  if (!isnan(overrideT)) t = overrideT;
  if (!isnan(overrideH)) h = overrideH;
  if (overrideL >= 0)    l = overrideL;

  if (isnan(t) || isnan(h)) {
    if (++sensorFailCount >= 3) sensorOk = false;   // giữ giá trị cũ
  } else {
    sensorFailCount = 0;
    sensorOk = true;
    temperature = t;
    humidity = h;
  }
  lightLevel = l;
}

// Luật tự động Bài 2 – có hysteresis, chạy cục bộ, không phụ thuộc mạng
void runAutoRules() {
  if (controlMode != MODE_AUTO) return;
  if (sensorOk && !isnan(temperature)) {
    if (temperature > FAN_ON_T && !fanOn)       setFan(true,  "auto");
    else if (temperature < FAN_OFF_T && fanOn)  setFan(false, "auto");
  }
  if (lightLevel >= 0) {
    if (lightLevel < LIGHT_ON && !ledOn)        setLed(true,  "auto");
    else if (lightLevel > LIGHT_OFF && ledOn)   setLed(false, "auto");
  }
}

// ============================ PUBLISH =======================================
void fillTelemetry(JsonDocument& d) {
  d["device_id"]   = DEVICE_ID;
  d["temperature"] = roundf(temperature * 10) / 10.0;
  d["humidity"]    = roundf(humidity * 10) / 10.0;
  d["light"]       = lightLevel;
  d["fan"]         = fanOn;
  d["led"]         = ledOn;
  d["mode"]        = modeStr();
  d["sensor_ok"]   = sensorOk;
}

void publishTelemetry() {
  JsonDocument d;
  fillTelemetry(d);
  d["rssi"]     = WiFi.RSSI();
  d["uptime_s"] = millis() / 1000;
  d["buf_pending"] = bufCount;
  publishJson(TOPIC_TELEMETRY, d);
}

// Trạng thái thực tế: telemetry (để vẽ lịch sử) + client attributes (để widget đọc)
void publishState(const char* reason) {
  JsonDocument d;
  d["device_id"]  = DEVICE_ID;
  d["fan"]        = fanOn;
  d["led"]        = ledOn;
  d["mode"]       = modeStr();
  d["change_src"] = lastChangeSrc;
  d["state_seq"]  = stateSeq;
  d["state_reason"] = reason;
  bool ok = publishJson(TOPIC_TELEMETRY, d);
  publishJson(TOPIC_ATTRIBUTES, d);
  if (ok) stateDirty = false;
}

void bufferSample() {
  if (!checkTimeSynced()) return;      // không có giờ chuẩn -> không gắn ts được
  Sample& s = offlineBuf[(bufHead + bufCount) % OFFLINE_BUF_SIZE];
  if (bufCount == OFFLINE_BUF_SIZE) {  // đầy -> ghi đè mẫu cũ nhất
    bufHead = (bufHead + 1) % OFFLINE_BUF_SIZE;
    bufDropped++;
  } else {
    bufCount++;
  }
  s.ts = epochMs(); s.t = temperature; s.h = humidity; s.l = lightLevel;
  s.fan = fanOn; s.led = ledOn; s.mode = (uint8_t)controlMode;
}

// Đẩy dữ liệu đệm, mỗi lần gọi tối đa 5 mẫu để không chặn loop()
void flushOfflineBuffer() {
  if (!mqtt.connected() || bufCount == 0) return;
  JsonDocument d;
  JsonArray arr = d.to<JsonArray>();
  int n = min(bufCount, 5);
  for (int i = 0; i < n; i++) {
    Sample& s = offlineBuf[(bufHead + i) % OFFLINE_BUF_SIZE];
    JsonObject o = arr.add<JsonObject>();
    o["ts"] = s.ts;
    JsonObject v = o["values"].to<JsonObject>();
    v["temperature"] = roundf(s.t * 10) / 10.0;
    v["humidity"]    = roundf(s.h * 10) / 10.0;
    v["light"]       = s.l;
    v["fan"]         = s.fan;
    v["led"]         = s.led;
    v["mode"]        = s.mode == MODE_AUTO ? "AUTO" : "MANUAL";
    v["offline"]     = true;
  }
  if (publishJson(TOPIC_TELEMETRY, d)) {
    bufHead = (bufHead + n) % OFFLINE_BUF_SIZE;
    bufCount -= n;
    if (bufCount == 0) Serial.println(F("[SYNC] Offline buffer flushed"));
  }
}

// ============================ NHẬN LỆNH (RPC) ===============================
/*
 * Lệnh từ App (ThingsBoard RPC, topic v1/devices/me/rpc/request/{id}):
 *   {"method":"setMode","params":{"device_id":"ESP32_01","mode":"AUTO","req_id":12,"ts":1733270000000}}
 *   {"method":"setMode","params":true}        // Switch widget: true = AUTO, false = MANUAL
 *   {"method":"setFan","params":true}         // hoặc {"state":true,"req_id":..,"ts":..}
 *   {"method":"setLed","params":false}
 *   {"method":"setControl","params":{"device_id":"ESP32_01","fan":true,"led":false}}
 *   {"method":"getMode"} / {"method":"getFan"} / {"method":"getLed"} / {"method":"getState"}
 *   {"method":"ping","params":{"req_id":1,"ts":...}}
 */
bool parseBoolParam(JsonVariantConst p, const char* key, bool& out) {
  if (p.is<bool>())                 { out = p.as<bool>(); return true; }
  if (p.is<int>())                  { out = p.as<int>() != 0; return true; }
  if (p.is<const char*>()) {
    String s = p.as<const char*>(); s.toUpperCase();
    if (s == "ON" || s == "TRUE" || s == "1")   { out = true;  return true; }
    if (s == "OFF" || s == "FALSE" || s == "0") { out = false; return true; }
    return false;
  }
  if (p.is<JsonObjectConst>() && !p[key].isNull()) return parseBoolParam(p[key], "", out);
  return false;
}

void handleRpc(const char* reqId, JsonDocument& req, uint64_t tRecvEpoch, uint32_t tRecvUs) {
  rpcCount++;
  const char* method = req["method"] | "";
  JsonVariantConst p = req["params"];

  JsonDocument resp;
  bool ok = true;
  const char* err = nullptr;
  bool rawValueResponse = false;   // các lệnh get* trả về giá trị trần cho widget

  // Kiểm tra device_id (nếu có)
  if (p.is<JsonObjectConst>() && !p["device_id"].isNull() &&
      strcmp(p["device_id"] | "", DEVICE_ID) != 0) {
    ok = false; err = "WRONG_DEVICE_ID";
  }
  else if (!strcmp(method, "setMode")) {
    const char* m = nullptr;
    if (p.is<bool>())                  m = p.as<bool>() ? "AUTO" : "MANUAL";
    else if (p.is<const char*>())      m = p.as<const char*>();
    else if (p.is<JsonObjectConst>())  m = p["mode"].as<const char*>();
    if (m && !strcasecmp(m, "AUTO"))        setMode(MODE_AUTO, "rpc");
    else if (m && !strcasecmp(m, "MANUAL")) setMode(MODE_MANUAL, "rpc");
    else { ok = false; err = "BAD_MODE"; }
  }
  else if (!strcmp(method, "setFan") || !strcmp(method, "setLed") || !strcmp(method, "setControl")) {
    if (controlMode == MODE_AUTO) {
      ok = false; err = "REJECTED_AUTO_MODE";   // Bài 3: AUTO từ chối lệnh thủ công
      rpcRejected++;
    } else {
      bool v;
      if (!strcmp(method, "setFan")) {
        if (parseBoolParam(p, "state", v)) setFan(v, "rpc"); else { ok = false; err = "BAD_PARAM"; }
      } else if (!strcmp(method, "setLed")) {
        if (parseBoolParam(p, "state", v)) setLed(v, "rpc"); else { ok = false; err = "BAD_PARAM"; }
      } else {
        bool any = false;
        if (parseBoolParam(p["fan"], "", v)) { setFan(v, "rpc"); any = true; }
        if (parseBoolParam(p["led"], "", v)) { setLed(v, "rpc"); any = true; }
        if (!any) { ok = false; err = "BAD_PARAM"; }
      }
    }
  }
  else if (!strcmp(method, "getMode")) { rawValueResponse = true; resp.set(controlMode == MODE_AUTO); }
  else if (!strcmp(method, "getFan"))  { rawValueResponse = true; resp.set(fanOn); }
  else if (!strcmp(method, "getLed"))  { rawValueResponse = true; resp.set(ledOn); }
  else if (!strcmp(method, "getState") || !strcmp(method, "ping")) { /* chỉ trả trạng thái */ }
  else { ok = false; err = "UNKNOWN_METHOD"; }

  uint32_t procUs = micros() - tRecvUs;

  if (!rawValueResponse) {
    resp["ok"]        = ok;
    if (err) resp["error"] = err;
    resp["device_id"] = DEVICE_ID;
    resp["mode"]      = modeStr();
    resp["fan"]       = fanOn;
    resp["led"]       = ledOn;
    resp["state_seq"] = stateSeq;
    if (p.is<JsonObjectConst>() && !p["req_id"].isNull()) resp["req_id"] = p["req_id"];
    if (timeSynced) resp["t_dev_recv"] = tRecvEpoch;   // epoch ms lúc thiết bị nhận lệnh
    resp["proc_us"] = procUs;                          // thời gian xử lý trên ESP32
  }

  // 1) Trả lời RPC trước để giảm độ trễ xác nhận
  char topic[64];
  snprintf(topic, sizeof(topic), "%s%s", RPC_RESP_PREFIX, reqId);
  publishJson(topic, resp);

  // 2) Ghi nhận latency chặng App -> thiết bị (nếu lệnh có ts và đồng hồ đã đồng bộ)
  if (p.is<JsonObjectConst>() && !p["ts"].isNull() && timeSynced) {
    int64_t uplink = (int64_t)tRecvEpoch - p["ts"].as<int64_t>();
    JsonDocument t;
    t["ack_req_id"]      = p["req_id"];
    t["ack_method"]      = method;
    t["ack_ok"]          = ok;
    t["lat_app_to_dev_ms"] = uplink;     // cần đồng hồ PC & ESP32 cùng đồng bộ NTP
    t["proc_us"]         = procUs;
    publishJson(TOPIC_TELEMETRY, t);
  }

  // 3) Trạng thái thực tế (nếu có thay đổi)
  if (stateDirty) publishState("rpc");

  Serial.printf("[RPC] id=%s method=%s ok=%d err=%s proc=%luus\n",
                reqId, method, ok, err ? err : "-", (unsigned long)procUs);
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  uint32_t tRecvUs = micros();
  uint64_t tRecvEpoch = epochMs();

  // PubSubClient dùng chung 1 buffer cho nhận & gửi -> copy trước khi publish
  char topicCopy[96];
  strlcpy(topicCopy, topic, sizeof(topicCopy));
  JsonDocument req;
  DeserializationError e = deserializeJson(req, (const char*)payload, length); // const => copy chuỗi
  if (e) { Serial.printf("[MQTT] JSON error: %s\n", e.c_str()); return; }

  size_t pre = strlen(RPC_REQ_PREFIX);
  if (!strncmp(topicCopy, RPC_REQ_PREFIX, pre)) {
    handleRpc(topicCopy + pre, req, tRecvEpoch, tRecvUs);
  }
}

// ============================ KẾT NỐI (không chặn) ==========================
void onMqttConnected() {
  reconnectCount++;
  mqtt.subscribe(TOPIC_RPC_REQ, 1);

  // Thuộc tính tĩnh + thông tin phiên kết nối
  JsonDocument a;
  a["device_id"]        = DEVICE_ID;
  a["fw_version"]       = FW_VERSION;
  a["ip"]               = WiFi.localIP().toString();
  a["reconnect_count"]  = reconnectCount;
  a["last_offline_s"]   = lastOfflineDurationMs / 1000;
  a["auto_actions_offline"] = autoActionsOffline;
  a["buf_dropped"]      = bufDropped;
  publishJson(TOPIC_ATTRIBUTES, a);

  // ĐỒNG BỘ: trạng thái thực tế của thiết bị là nguồn sự thật (source of truth)
  publishState(reconnectCount == 1 ? "boot" : "resync");
  publishTelemetry();

  // Event phục vụ báo cáo kiểm thử
  if (reconnectCount > 1) {
    JsonDocument ev;
    ev["event"]            = "reconnected";
    ev["offline_ms"]       = lastOfflineDurationMs;
    ev["auto_actions_offline"] = autoActionsOffline;
    ev["buffered_samples"] = bufCount;
    publishJson(TOPIC_TELEMETRY, ev);
  }
  autoActionsOffline = 0;
  Serial.printf("[MQTT] Connected (#%lu), offline %lu ms, buffered %d\n",
                (unsigned long)reconnectCount, (unsigned long)lastOfflineDurationMs, bufCount);
}

void handleConnectivity(uint32_t now) {
  bool wifiUp = (WiFi.status() == WL_CONNECTED);

  // ---- Wi-Fi ----
  if (!wifiUp) {
    if (wifiWasUp) { Serial.println(F("[WIFI] Lost")); wifiWasUp = false; }
    if (!simWifiOff && now - lastWifiAttempt >= wifiRetryDelay) {
      Serial.printf("[WIFI] Reconnect try (next in %lu ms)\n", (unsigned long)wifiRetryDelay);
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);      // không chặn, kết quả xem ở vòng sau
      lastWifiAttempt = now;
      wifiRetryDelay = min(wifiRetryDelay * 2, WIFI_RETRY_MAX);
    }
  } else if (!wifiWasUp) {
    wifiWasUp = true;
    wifiRetryDelay = WIFI_RETRY_MIN;
    Serial.printf("[WIFI] Connected, IP=%s RSSI=%d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    configTime(0, 0, "pool.ntp.org", "time.google.com");   // đồng bộ NTP (không chặn)
    mqttRetryDelay = MQTT_RETRY_MIN;
    lastMqttAttempt = now - MQTT_RETRY_MIN;                // thử MQTT ngay
  }

  // ---- MQTT ----
  bool mqttUp = mqtt.connected();
  if (!mqttUp) {
    if (mqttWasUp) {
      mqttWasUp = false;
      offlineSince = now ? now : 1;
      Serial.println(F("[MQTT] Lost -> chạy AUTO cục bộ, đệm dữ liệu"));
    }
    if (wifiUp && !simMqttOff && now - lastMqttAttempt >= mqttRetryDelay) {
      lastMqttAttempt = now;
      String cid = String(DEVICE_ID) + "-" + String((uint32_t)ESP.getEfuseMac(), HEX);
      // connect() có thể chặn tối đa ~socketTimeout (2 s) khi broker không phản hồi
      if (mqtt.connect(cid.c_str(), TB_TOKEN, nullptr)) {
        mqttWasUp = true;
        mqttRetryDelay = MQTT_RETRY_MIN;
        lastOfflineDurationMs = offlineSince ? (millis() - offlineSince) : 0;
        offlineSince = 0;
        onMqttConnected();
      } else {
        Serial.printf("[MQTT] Connect fail rc=%d (next in %lu ms)\n", mqtt.state(), (unsigned long)mqttRetryDelay);
        mqttRetryDelay = min(mqttRetryDelay * 2, MQTT_RETRY_MAX);
      }
    }
  }

#if OFFLINE_FAILSAFE_AUTO
  if (offlineSince && controlMode == MODE_MANUAL && now - offlineSince > FAILSAFE_AFTER_MS) {
    setMode(MODE_AUTO, "offline_failsafe");
  }
#endif
}

// ============================ LỆNH SERIAL (kiểm thử) ========================
/*
 *  t 36.5 | h 70 | l 250   : ghi đè nhiệt độ / độ ẩm / ánh sáng
 *  sim                      : bỏ ghi đè, quay lại dữ liệu giả lập/cảm biến
 *  wifi off | wifi on       : mô phỏng mất / có lại Wi-Fi
 *  mqtt off | mqtt on       : mô phỏng mất / có lại kết nối broker
 *  mode auto | mode manual  : đổi chế độ tại chỗ
 *  fan on|off, led on|off   : điều khiển tay (chỉ MANUAL)
 *  status                   : in trạng thái
 */
void printStatus() {
  Serial.printf("[STATUS] T=%.1f H=%.1f L=%d | FAN=%d LED=%d MODE=%s | WiFi=%d MQTT=%d | buf=%d seq=%lu\n",
                temperature, humidity, lightLevel, fanOn, ledOn, modeStr(),
                WiFi.status() == WL_CONNECTED, mqtt.connected(), bufCount, (unsigned long)stateSeq);
}

void handleSerial() {
  static char line[48];
  static uint8_t len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') { if (len < sizeof(line) - 1) line[len++] = c; continue; }
    line[len] = 0; len = 0;
    String cmd = String(line); cmd.trim(); cmd.toLowerCase();
    if (cmd.startsWith("t "))       overrideT = cmd.substring(2).toFloat();
    else if (cmd.startsWith("h "))  overrideH = cmd.substring(2).toFloat();
    else if (cmd.startsWith("l "))  overrideL = cmd.substring(2).toInt();
    else if (cmd == "sim")          { overrideT = NAN; overrideH = NAN; overrideL = -1; }
    else if (cmd == "wifi off")     { simWifiOff = true; mqtt.disconnect(); WiFi.disconnect(); Serial.println(F("[SIM] WiFi OFF")); }
    else if (cmd == "wifi on")      { simWifiOff = false; lastWifiAttempt = millis() - WIFI_RETRY_MAX; wifiRetryDelay = WIFI_RETRY_MIN; Serial.println(F("[SIM] WiFi ON")); }
    else if (cmd == "mqtt off")     { simMqttOff = true; mqtt.disconnect(); Serial.println(F("[SIM] MQTT OFF")); }
    else if (cmd == "mqtt on")      { simMqttOff = false; lastMqttAttempt = millis() - MQTT_RETRY_MAX; mqttRetryDelay = MQTT_RETRY_MIN; Serial.println(F("[SIM] MQTT ON")); }
    else if (cmd == "mode auto")    setMode(MODE_AUTO, "serial");
    else if (cmd == "mode manual")  setMode(MODE_MANUAL, "serial");
    else if (cmd == "fan on" || cmd == "fan off" || cmd == "led on" || cmd == "led off") {
      if (controlMode == MODE_AUTO) Serial.println(F("[SERIAL] Bị từ chối: đang AUTO"));
      else if (cmd.startsWith("fan")) setFan(cmd.endsWith("on"), "serial");
      else setLed(cmd.endsWith("on"), "serial");
    }
    else if (cmd == "status") { /* in bên dưới */ }
    else { Serial.println(F("Lệnh: t/h/l <v>, sim, wifi on|off, mqtt on|off, mode auto|manual, fan|led on|off, status")); }
    printStatus();
  }
}

// ============================ SETUP / LOOP ==================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_FAN, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  digitalWrite(PIN_FAN, LOW);
#if !USE_SIMULATION
  dht.begin();
  analogReadResolution(12);
#endif

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);         // tự quản lý reconnect bằng backoff
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  lastWifiAttempt = millis();

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(mqttCallback);
  mqtt.setBufferSize(1024);
  mqtt.setKeepAlive(15);                // phát hiện mất broker trong ~22 s
  mqtt.setSocketTimeout(2);             // giới hạn thời gian chặn khi connect

  readSensors();
  runAutoRules();
  Serial.printf("\n=== %s %s (SIM=%d) ===\n", DEVICE_ID, FW_VERSION, USE_SIMULATION);
}

void loop() {
  uint32_t now = millis();

  handleConnectivity(now);
  if (mqtt.connected()) mqtt.loop();    // nhận lệnh, giữ keep-alive
  handleSerial();

  // Đọc cảm biến + luật tự động: LUÔN chạy, bất kể online/offline
  if (now - lastSensorMs >= SENSOR_INTERVAL) {
    lastSensorMs = now;
    readSensors();
    runAutoRules();
  }

  // Trạng thái đổi -> publish ngay (Bài 2.4)
  if (stateDirty && mqtt.connected()) publishState("change");

  // Telemetry định kỳ 5 s (Bài 1.3) – offline thì đưa vào bộ đệm
  if (now - lastTelemetryMs >= TELEMETRY_INTERVAL) {
    lastTelemetryMs = now;
    checkTimeSynced();
    if (mqtt.connected()) publishTelemetry();
    else bufferSample();
  }

  // Đẩy dữ liệu đệm dần dần sau khi kết nối lại
  flushOfflineBuffer();
}
