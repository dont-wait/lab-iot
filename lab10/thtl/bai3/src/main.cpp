#include <Arduino.h>
/*
 * Lab 10 - Bai 3: Chuyen doi che do dieu khien Manual/Auto
 * Board : ESP32 | Thu vien: PubSubClient, ArduinoJson (v7)
 * Cam bien gia lap (nhiet do, do am, anh sang) - thay bang cam bien that neu co.
 */
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ====== CAU HINH ======
const char* WIFI_SSID   = "3TL";
const char* WIFI_PASS   = "117163181";
const char* MQTT_HOST   = "thingsboard.cloud";   // hoac IP server cua ban
const int   MQTT_PORT   = 1883;
const char* DEVICE_ID   = "ESP32_01";
const char* ACCESS_TOKEN = "Q15X5PHXCQaoqmrRkbtP";

// Topic theo chuan ThingsBoard
const char* TOPIC_TELEMETRY = "v1/devices/me/telemetry";
const char* TOPIC_ATTRIBUTE = "v1/devices/me/attributes";
const char* TOPIC_RPC_REQ   = "v1/devices/me/rpc/request/+";
const char* TOPIC_RPC_RESP  = "v1/devices/me/rpc/response/";

// ====== CHAN ======
const int PIN_FAN   = 4;
const int PIN_LIGHT = 5;

// ====== NGUONG (Bai 2) ======
const float TEMP_ON  = 35.0, TEMP_OFF  = 30.0;
const int   LUX_ON   = 300,  LUX_OFF   = 500;   // lux < 300 bat den, > 500 tat den

// ====== TRANG THAI ======
enum ControlMode { MODE_MANUAL, MODE_AUTO };
ControlMode controlMode = MODE_MANUAL;   // bien quan ly che do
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

// Gui trang thai thuc te (telemetry + attribute de widget Switch doc duoc)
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
  d["auto_mode"]   = (controlMode == MODE_AUTO);   // cho widget Switch
  if (note) d["info"] = note;
  char buf[320];
  serializeJson(d, buf);
  mqtt.publish(TOPIC_TELEMETRY, buf);

  JsonDocument a;                                   // attribute
  a["mode"] = modeStr(); a["fan"] = fanState; a["lamp"] = lightState;
  serializeJson(a, buf);
  mqtt.publish(TOPIC_ATTRIBUTE, buf);
}

// ---------- Logic Auto (co tre/hysteresis) ----------
void runAutoRules() {
  bool changed = false;
  if (temperature > TEMP_ON  && !fanState)  { setFan(true);  changed = true; }
  if (temperature < TEMP_OFF &&  fanState)  { setFan(false); changed = true; }
  if (lux < LUX_ON  && !lightState)         { setLight(true);  changed = true; }
  if (lux > LUX_OFF &&  lightState)         { setLight(false); changed = true; }
  if (changed) publishState("auto_rule");   // chi publish khi co thay doi
}

// ---------- Xu ly lenh ----------
bool applyMode(const char* m) {
  if (strcasecmp(m, "AUTO") == 0)        controlMode = MODE_AUTO;
  else if (strcasecmp(m, "MANUAL") == 0) controlMode = MODE_MANUAL;
  else return false;
  Serial.printf("[MODE] -> %s\n", modeStr());
  if (controlMode == MODE_AUTO) runAutoRules();
  publishState("mode_changed");
  return true;
}

// Tra ve false neu bi tu choi (dang o Auto)
bool applyManual(const char* dev, bool on) {
  if (controlMode == MODE_AUTO) {
    Serial.println("[REJECT] Dang o AUTO, tu choi lenh thu cong");
    publishState("rejected_in_auto");
    return false;
  }
  if (strcmp(dev, "fan") == 0)       setFan(on);
  else if (strcmp(dev, "lamp") == 0) setLight(on);
  else return false;
  Serial.printf("[MANUAL] %s -> %s\n", dev, on ? "ON" : "OFF");
  publishState("manual_cmd");
  return true;
}

bool paramToBool(JsonVariant v) {
  if (v.is<bool>()) return v.as<bool>();
  if (v.is<int>())  return v.as<int>() != 0;
  const char* s = v | "OFF";
  return strcasecmp(s, "ON") == 0 || strcasecmp(s, "true") == 0;
}

void onMessage(char* topic, byte* payload, unsigned int len) {
  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) { Serial.println("JSON loi"); return; }

  bool ok = false;
  String t(topic);

  if (doc["method"].is<const char*>()) {            // dang RPC cua ThingsBoard
    String method = doc["method"].as<String>();
    JsonVariant p = doc["params"];
    if (method == "setMode") {
      const char* m = p.is<const char*>() ? p.as<const char*>()
                                          : (paramToBool(p) ? "AUTO" : "MANUAL");
      ok = applyMode(m);
    } else if (method == "setFan")  ok = applyManual("fan",  paramToBool(p));
    else if (method == "setLamp")   ok = applyManual("lamp", paramToBool(p));
  } else {                                          // dang JSON phang theo de bai
    const char* id = doc["device_id"] | "";
    if (*id && strcmp(id, DEVICE_ID) != 0) return;  // khong phai thiet bi nay
    if (doc["mode"].is<const char*>()) ok = applyMode(doc["mode"]);
    else if (doc["device"].is<const char*>())
      ok = applyManual(doc["device"], paramToBool(doc["state"]));
  }

  // Phan hoi RPC neu co request id
  int idx = t.lastIndexOf('/');
  if (t.indexOf("rpc/request") >= 0 && idx > 0) {
    String resp = String(TOPIC_RPC_RESP) + t.substring(idx + 1);
    mqtt.publish(resp.c_str(), ok ? "{\"result\":\"OK\"}" : "{\"result\":\"REJECTED\"}");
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

// ---------- Cam bien gia lap ----------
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

  unsigned long now = millis();
  if (now - tSensor >= SENSOR_MS) {
    tSensor = now;
    readSensors();
    if (controlMode == MODE_AUTO) runAutoRules();   // Auto van chay ke ca khi mat mang
  }
  if (now - tPublish >= PUBLISH_MS) {
    tPublish = now;
    publishState();
  }
}
