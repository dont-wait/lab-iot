#pragma once
// Sao chép thành include/secrets.h rồi điền thông tin thật.
// Không commit include/secrets.h.

namespace secrets {
constexpr char WIFI_SSID[] = "Wokwi-GUEST";
constexpr char WIFI_PASSWORD[] = "";

// ThingsBoard Access Token làm MQTT username; password để rỗng.
constexpr char MQTT_USERNAME[] = "REPLACE_WITH_DEVICE_ACCESS_TOKEN";
constexpr char MQTT_PASSWORD[] = "";
}  // namespace secrets
