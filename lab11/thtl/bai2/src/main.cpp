#include <Arduino.h>
/*
 * Lab 11 - Bai 2: Kiem tra tinh hop le cua ban tin JSON dieu khien
 * Nen tang: firmware Lab 10 Bai 3 (Manual/Auto)
 *
 * Mot cua duy nhat de xu ly lenh: validateAndExecute()
 * Lenh den tu: RPC cua ThingsBoard, ban tin MQTT tho, hoac Serial Monitor (de test).
 *
 * Dinh dang lenh hop le (device_id, mode, action, device: viet dung, chu HOA cho gia tri):
 *   Doi che do : {"device_id":"ESP32_01","mode":"AUTO"}        (MANUAL | AUTO)
 *   Dieu khien : {"device_id":"ESP32_01","device":"fan","action":"ON"}  (fan | lamp, ON | OFF)
 */
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "config.h"   // WIFI_SSID, WIFI_PASS, MQTT_HOST, MQTT_PORT, DEVICE_ID, ACCESS_TOKEN

const char* TOPIC_TELEMETRY = "v1/devices/me/telemetry";
const char* TOPIC_RPC_REQ   = "v1/devices/me/rpc/request/+";
const char* TOPIC_RPC_RESP  = "v1/devices/me/rpc/response/";

const int PIN_FAN   = 4;
const int PIN_LIGHT = 5;

const float TEMP_ON  = 35.0, TEMP_OFF = 30.0;
const int   LUX_ON   = 300,  LUX_OFF  = 500;

const size_t MAX_CMD_LEN = 256;           // gioi han do dai ban tin lenh

enum ControlMode { MODE_MANUAL, MODE_AUTO };
ControlMode controlMode = MODE_MANUAL;
bool fanState = false, lightState = false;

float temperature = 28, humidity = 60;
int   lux = 400;

WiFiClient espClient;
PubSubClient mqtt(espClient);

unsigned long tPublish = 0, tSensor = 0, tReconnect = 0;
const unsigned long PUBLISH_MS = 5000, SENSOR_MS = 1000, RECONNECT_MS = 5000;

// ---------- Tien ich ----------
const char* modeStr() { return controlMode == MODE_AUTO ? "AUTO" : "MANUAL"; }
void setFan(bool on)   { fanState = on;   digitalWrite(PIN_FAN, on);   }
void setLight(bool on) { lightState = on; digitalWrite(PIN_LIGHT, on); }

void publishState(const char* note = nullptr) {
  if (!mqtt.connected()) return;
  JsonDocument d;
  d["device_id"]   = DEVICE_ID;
  d["temperature"] = temperature;
  d["humidity"]    = humidity;
  d["light"]       = lux;
  d["fan"]         = fanState ? "ON" : "OFF";
  d["lamp"]        = lightState ? "ON" : "OFF";
  d["mode"]        = modeStr();
  d["auto_mode"]   = (controlMode == MODE_AUTO);
  if (note) d["info"] = note;
  char buf[320];
  serializeJson(d, buf, sizeof(buf));
  mqtt.publish(TOPIC_TELEMETRY, buf);
}

void runAutoRules() {
  bool changed = false;
  if (temperature > TEMP_ON  && !fanState)  { setFan(true);  changed = true; }
  if (temperature < TEMP_OFF &&  fanState)  { setFan(false); changed = true; }
  if (lux < LUX_ON  && !lightState)         { setLight(true);  changed = true; }
  if (lux > LUX_OFF &&  lightState)         { setLight(false); changed = true; }
  if (changed) publishState("auto_rule");
}

void applyMode(ControlMode m) {
  controlMode = m;
  Serial.printf("[MODE] -> %s\n", modeStr());
  if (controlMode == MODE_AUTO) runAutoRules();
}

// >>> validator
struct CmdResult { bool ok; const char* code; const char* msg; };
static CmdResult fail(const char* code, const char* msg) { return CmdResult{false, code, msg}; }
static CmdResult success(const char* msg)                { return CmdResult{true, "OK", msg}; }

// Kiem tra toan bo ban tin; chi khi hop le moi thay doi trang thai thiet bi.
CmdResult validateAndExecute(const char* payload, size_t len) {
  // 1. Do dai
  if (payload == nullptr || len == 0 || len > MAX_CMD_LEN)
    return fail("E_LENGTH", "ban tin rong hoac qua dai");

  // 2. Cu phap JSON
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, len);
  if (err) return fail("E_JSON", "JSON sai cu phap");
  if (!doc.is<JsonObject>()) return fail("E_NOT_OBJECT", "ban tin phai la doi tuong JSON");

  // 3. device_id: ton tai, dung kieu, dung ma thiet bi
  JsonVariant vId = doc["device_id"];
  if (vId.isNull())                 return fail("E_NO_DEVICE_ID", "thieu truong device_id");
  if (!vId.is<const char*>())       return fail("E_TYPE_DEVICE_ID", "device_id phai la chuoi");
  if (strcmp(vId.as<const char*>(), DEVICE_ID) != 0)
                                    return fail("E_WRONG_DEVICE", "sai ma thiet bi");

  // 4. Xac dinh loai lenh: phai co dung mot trong hai truong mode / action
  bool hasMode   = !doc["mode"].isNull();
  bool hasAction = !doc["action"].isNull();
  if (hasMode == hasAction)
    return fail("E_UNKNOWN_CMD", "can dung mot trong hai truong: mode hoac action");

  // 5a. Lenh doi che do
  if (hasMode) {
    if (!doc["mode"].is<const char*>()) return fail("E_TYPE_MODE", "mode phai la chuoi");
    const char* m = doc["mode"];
    if      (strcmp(m, "AUTO") == 0)   applyMode(MODE_AUTO);
    else if (strcmp(m, "MANUAL") == 0) applyMode(MODE_MANUAL);
    else return fail("E_BAD_MODE", "mode chi nhan MANUAL hoac AUTO");
    return success("da doi che do");
  }

  // 5b. Lenh dieu khien thiet bi
  if (doc["device"].isNull())            return fail("E_NO_DEVICE", "thieu truong device");
  if (!doc["device"].is<const char*>())  return fail("E_TYPE_DEVICE", "device phai la chuoi");
  if (!doc["action"].is<const char*>())  return fail("E_TYPE_ACTION", "action phai la chuoi");
  const char* dev = doc["device"];
  const char* act = doc["action"];
  if (strcmp(dev, "fan") != 0 && strcmp(dev, "lamp") != 0)
    return fail("E_BAD_DEVICE", "device chi nhan fan hoac lamp");
  if (strcmp(act, "ON") != 0 && strcmp(act, "OFF") != 0)
    return fail("E_BAD_ACTION", "action chi nhan ON hoac OFF");

  // 6. Hop le ve dinh dang, kiem tra tiep co phu hop che do hien tai khong
  if (controlMode == MODE_AUTO)
    return fail("E_REJECTED_AUTO", "dang o AUTO, khong nhan lenh thu cong");

  bool on = (strcmp(act, "ON") == 0);
  if (strcmp(dev, "fan") == 0) setFan(on); else setLight(on);
  return success("da thuc thi lenh thu cong");
}
// <<< validator

// Gui ket qua xu ly lenh len Platform (kem trang thai thuc te, de thay trang thai khong doi khi loi)
void report(const CmdResult& r, const char* src) {
  Serial.printf("[CMD][%s] %s %s - %s\n", src, r.ok ? "OK " : "ERR", r.code, r.msg);
  if (!mqtt.connected()) return;
  JsonDocument d;
  d["device_id"]  = DEVICE_ID;
  d["cmd_status"] = r.ok ? "OK" : "ERROR";
  d["cmd_code"]   = r.code;
  d["cmd_msg"]    = r.msg;
  d["cmd_src"]    = src;
  d["mode"]       = modeStr();
  d["auto_mode"]  = (controlMode == MODE_AUTO);
  d["fan"]        = fanState ? "ON" : "OFF";
  d["lamp"]       = lightState ? "ON" : "OFF";
  char buf[384];
  serializeJson(d, buf, sizeof(buf));
  mqtt.publish(TOPIC_TELEMETRY, buf);
}

bool paramToBool(JsonVariant v) {
  if (v.is<bool>()) return v.as<bool>();
  if (v.is<int>())  return v.as<int>() != 0;
  const char* s = v | "OFF";
  return strcasecmp(s, "ON") == 0 || strcasecmp(s, "true") == 0;
}

// ---------- Nhan lenh tu MQTT ----------
void onMessage(char* topic, byte* payload, unsigned int len) {
  String t(topic);
  int idx = t.lastIndexOf('/');
  bool isRpc = t.indexOf("rpc/request") >= 0 && idx > 0;
  String reqId = isRpc ? t.substring(idx + 1) : String("");

  CmdResult r = fail("E_INTERNAL", "chua xu ly");
  bool viaEnvelope = false;

  // Neu la RPC cua ThingsBoard ({"method":...,"params":...}) thi doi ve lenh chuan roi kiem tra
  if (len > 0 && len <= MAX_CMD_LEN) {
    JsonDocument env;
    if (!deserializeJson(env, payload, len) && env["method"].is<const char*>()) {
      viaEnvelope = true;
      String method = env["method"].as<String>();
      JsonVariant p = env["params"];
      JsonDocument cmd;
      char tmp[MAX_CMD_LEN + 1];

      if (method == "setMode") {                       // Switch Auto mode tren Dashboard
        cmd["device_id"] = DEVICE_ID;
        cmd["mode"] = p.is<const char*>() ? p.as<const char*>() : (paramToBool(p) ? "AUTO" : "MANUAL");
        r = validateAndExecute(tmp, serializeJson(cmd, tmp, sizeof(tmp)));
      } else if (method == "setFan" || method == "setLamp") {   // Switch quat / den
        cmd["device_id"] = DEVICE_ID;
        cmd["device"]    = (method == "setFan") ? "fan" : "lamp";
        cmd["action"]    = paramToBool(p) ? "ON" : "OFF";
        r = validateAndExecute(tmp, serializeJson(cmd, tmp, sizeof(tmp)));
      } else if (method == "control") {                // lenh JSON day du trong params
        if (p.is<const char*>()) {
          const char* s = p.as<const char*>();
          r = validateAndExecute(s, strlen(s));
        } else {
          r = validateAndExecute(tmp, serializeJson(p, tmp, sizeof(tmp)));
        }
      } else {
        r = fail("E_UNKNOWN_METHOD", "method RPC khong duoc ho tro");
      }
    }
  }
  if (!viaEnvelope) r = validateAndExecute((const char*)payload, len);   // ban tin tho

  report(r, isRpc ? "rpc" : "mqtt");

  if (isRpc) {
    String resp = String(TOPIC_RPC_RESP) + reqId;
    char buf[96];
    snprintf(buf, sizeof(buf), "{\"result\":\"%s\",\"code\":\"%s\"}", r.ok ? "OK" : "ERROR", r.code);
    mqtt.publish(resp.c_str(), buf);
  }
}

// ---------- Nhan lenh tu Serial Monitor (de test, ket thuc bang Enter) ----------
char   serBuf[MAX_CMD_LEN + 1];
size_t serLen = 0;
bool   serOverflow = false;

void readSerialCommands() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (serLen > 0 || serOverflow) {
        CmdResult r = serOverflow ? fail("E_LENGTH", "ban tin qua dai")
                                  : validateAndExecute(serBuf, serLen);
        report(r, "serial");
        serLen = 0; serOverflow = false;
      }
    } else if (serLen < MAX_CMD_LEN) {
      serBuf[serLen++] = c;
    } else {
      serOverflow = true;
    }
  }
}

// ---------- Ket noi (khong chan) ----------
void ensureConnection() {
  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - tReconnect >= RECONNECT_MS) { tReconnect = millis(); WiFi.reconnect(); }
    return;
  }
  if (!mqtt.connected() && millis() - tReconnect >= RECONNECT_MS) {
    tReconnect = millis();
    Serial.print("MQTT connecting...");
    if (mqtt.connect(DEVICE_ID, ACCESS_TOKEN, nullptr)) {
      Serial.println("OK");
      mqtt.subscribe(TOPIC_RPC_REQ);
      publishState("reconnected");
    } else Serial.printf("fail rc=%d\n", mqtt.state());
  }
}

void readSensors() {
  temperature += random(-5, 6) / 10.0;  temperature = constrain(temperature, 20, 45);
  humidity    += random(-5, 6) / 10.0;  humidity    = constrain(humidity, 30, 90);
  lux         += random(-30, 31);       lux         = constrain(lux, 0, 1000);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_FAN, OUTPUT); pinMode(PIN_LIGHT, OUTPUT);
  WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID, WIFI_PASS);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
}

void loop() {
  ensureConnection();
  if (mqtt.connected()) mqtt.loop();
  readSerialCommands();

  unsigned long now = millis();
  if (now - tSensor >= SENSOR_MS) {
    tSensor = now;
    readSensors();
    if (controlMode == MODE_AUTO) runAutoRules();
  }
  if (now - tPublish >= PUBLISH_MS) {
    tPublish = now;
    publishState();
  }
}
