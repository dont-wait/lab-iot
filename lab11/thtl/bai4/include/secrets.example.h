#pragma once
// Sao chép tệp này thành include/secrets.h rồi điền thông tin thật.
// secrets.h đã nằm trong .gitignore: KHÔNG commit và KHÔNG đính kèm vào bài nộp.

namespace secrets {
constexpr char WIFI_SSID[] = "Wokwi-GUEST";
constexpr char WIFI_PASSWORD[] = "";

// Cách 1 - Access Token: MQTT_USERNAME = token của thiết bị, MQTT_PASSWORD để rỗng.
// Cách 2 - MQTT Basic: điền username và password đã tạo cho thiết bị.
constexpr char MQTT_USERNAME[] = "REPLACE_WITH_DEVICE_ACCESS_TOKEN";
constexpr char MQTT_PASSWORD[] = "";
}  // namespace secrets
