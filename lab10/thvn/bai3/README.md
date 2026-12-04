# Bài 3 (về nhà): Mini Project – Smart Greenhouse (nhà kính thông minh)

## Chủ đề và mục tiêu

Hệ thống giám sát và điều khiển nhà kính: đo nhiệt độ, độ ẩm, ánh sáng; tự động bật quạt khi nóng và bật đèn quang hợp khi thiếu sáng hoặc theo lịch; cảnh báo đa cấp qua Email/Telegram; điều khiển hai chiều từ Dashboard bằng MQTT + JSON.

## Kiến trúc hệ thống

~~~text
 DHT22 ──┐                                    ┌──► Dashboard (Web / Mobile)
 LDR   ──┤                                    │      Gauge, Value, History chart,
         ├── ESP32 ◄──── MQTT (JSON) ────► ThingsBoard   Switch, Dropdown, Alarm table
 Quạt  ◄─┤   │  NVS     telemetry/attributes   │
 Đèn   ◄─┘   │  NTP     RPC (lệnh + phản hồi)  └──► Rule Chain ──► Email / Telegram
             └─ Auto/Manual, hysteresis, lịch
~~~

| Thành phần | Chân ESP32 | Ghi chú |
|---|---|---|
| DHT22 | GPIO15 | Nhiệt độ, độ ẩm |
| Quang trở (AO) | GPIO34 | Quy đổi thang 0..1000 |
| Quạt (LED/relay) | GPIO26 | Active-high, đổi trong `config.h` |
| Đèn quang hợp (LED/relay) | GPIO27 | Active-high |

## Giao thức MQTT + JSON (ThingsBoard)

Đăng nhập MQTT: host `demo.thingsboard.io:1883`, username = access token của thiết bị, không cần password.

| Chiều | Topic | Nội dung |
|---|---|---|
| ESP32 → Platform | `v1/devices/me/telemetry` | Dữ liệu cảm biến + trạng thái, mỗi 5 giây và ngay khi trạng thái thay đổi |
| ESP32 → Platform | `v1/devices/me/attributes` | Chế độ và cấu hình (ngưỡng, lịch) |
| Platform → ESP32 | `v1/devices/me/rpc/request/<id>` | Lệnh điều khiển |
| ESP32 → Platform | `v1/devices/me/rpc/response/<id>` | Phản hồi kết quả lệnh và trạng thái hiện tại |

Telemetry:

~~~json
{"device_id":"GREENHOUSE_01","mode":"AUTO","fan":true,"grow_light":false,"temperature":33.5,"humidity":62.0,"light":480,"alert_level":"WARNING","rssi":-58,"reconnects":0}
~~~

Lệnh (RPC):

| Lệnh | Ví dụ JSON | Ghi chú |
|---|---|---|
| `setMode` | `{"method":"setMode","params":"AUTO"}` hoặc `{"method":"setMode","params":{"device_id":"GREENHOUSE_01","mode":"MANUAL"}}` | Chọn AUTO/MANUAL, lưu vào NVS |
| `setFan` | `{"method":"setFan","params":true}` | Chỉ chạy ở MANUAL; ở AUTO bị từ chối |
| `setLight` | `{"method":"setLight","params":false}` | Chỉ chạy ở MANUAL |
| `setConfig` | `{"method":"setConfig","params":{"temp_on":32,"temp_off":30,"lux_on":300,"lux_off":500,"schedule_enabled":true,"start_time":"18:00","end_time":"22:00"}}` | Kiểm tra hợp lệ rồi mới áp dụng và lưu |
| `getState` | `{"method":"getState","params":{}}` | Yêu cầu gửi lại trạng thái |

## Logic điều khiển

- **Ưu tiên:** MANUAL (người dùng) > AUTO. Ở AUTO, lệnh bật/tắt thủ công bị từ chối kèm `"error":"dang o che do AUTO"`.
- **Quạt (AUTO):** bật khi nhiệt độ > `temp_on` (mặc định 32°C), tắt khi < `temp_off` (30°C), giữ nguyên trạng thái ở giữa (hysteresis chống nháy).
- **Đèn (AUTO):** nếu bật lịch và đã đồng bộ NTP (UTC+7) thì đèn theo khung `start_time`–`end_time` (hỗ trợ qua nửa đêm); ngược lại bật khi ánh sáng < 300, tắt khi > 500.
- **Cấu hình hợp lệ:** `temp_off < temp_on`, `lux_on < lux_off`, giờ dạng `HH:MM`. Cấu hình sai bị từ chối, không ghi đè cấu hình cũ.
- **Lưu qua khởi động lại:** chế độ và cấu hình lưu bằng Preferences (NVS).

## Khôi phục kết nối và đồng bộ trạng thái

- Mất Wi-Fi: gọi `WiFi.reconnect()` mỗi 5 giây, không chặn `loop()`.
- Mất MQTT: thử lại với backoff 2s → 4s → … tối đa 30s.
- **Mất mạng vẫn chạy:** đọc cảm biến và luật AUTO chạy cục bộ, không phụ thuộc Platform.
- Khi nối lại: subscribe lại RPC, gửi lại attributes và telemetry đầy đủ để Dashboard đồng bộ với trạng thái thật; tăng bộ đếm `reconnects`.

## Dashboard (ThingsBoard)

| Widget | Dữ liệu | Việc cần làm |
|---|---|---|
| Gauge nhiệt độ, độ ẩm | `temperature`, `humidity` | Digital/Analog gauge |
| Value card ánh sáng, `alert_level`, `mode` | telemetry | Simple card |
| Time-series chart | `temperature`, `humidity`, `light` | Biểu đồ lịch sử |
| Switch Quạt / Đèn | RPC `setFan` / `setLight` | Widget *RPC Switch* (Control widget); chỉ có tác dụng ở MANUAL |
| Dropdown/Switch chế độ | RPC `setMode` | Giá trị `AUTO` / `MANUAL` |
| Cấu hình ngưỡng và lịch | RPC `setConfig` | Widget *Update multiple attributes* hoặc nút RPC với JSON mẫu ở trên |
| Alarm table | Alarms | Hiển thị cảnh báo đang hoạt động |

## Cảnh báo đa cấp và thông báo

Dùng lại Rule Chain `Smart_Environment_Alert` của Lab 9 (thư mục `lab9/btvn/bai1`, `bai2` và `bai3`):

| Mức | Điều kiện | Hành động |
|---|---|---|
| WARNING | 30°C ≤ nhiệt độ ≤ 35°C | Tạo alarm Warning (không tạo mới nếu đã có) |
| CRITICAL | nhiệt độ > 35°C | Nâng alarm lên Critical, gửi **Email** hoặc **Telegram** (Lab 9 btvn bài 2) |
| CLEARED | nhiệt độ < 28°C | Clear Alarm, gửi thông báo ổn định |

Firmware còn gửi sẵn `alert_level` trong telemetry để Dashboard hiển thị ngay cả khi chưa cấu hình Rule Chain.

## Kế hoạch kiểm thử (điền kết quả sau khi chạy)

| # | Kịch bản | Kết quả mong đợi | Kết quả thực tế |
|---|---|---|---|
| 1 | Khởi động, mở Dashboard | Hiện nhiệt độ, độ ẩm, ánh sáng; biểu đồ cập nhật mỗi 5 giây | |
| 2 | AUTO: tăng nhiệt độ > 32°C | Quạt bật, Dashboard hiện quạt bật ngay | |
| 3 | AUTO: giảm nhiệt độ < 30°C | Quạt tắt | |
| 4 | AUTO: giảm ánh sáng < 300, tăng > 500 | Đèn bật, rồi tắt | |
| 5 | Chuyển MANUAL, bật/tắt quạt và đèn từ Dashboard | Thiết bị đổi trạng thái, phản hồi `ok:true` | |
| 6 | AUTO, gửi `setFan` | Bị từ chối "dang o che do AUTO" | |
| 7 | `setConfig` sai (`temp_off≥temp_on`) | Bị từ chối, cấu hình cũ giữ nguyên | |
| 8 | Bật lịch 18:00–22:00 (UTC+7) | Đèn bật/tắt đúng khung giờ | |
| 9 | Nhiệt độ 31°C rồi 36°C | Alarm Warning rồi Critical, nhận Email/Telegram | |
| 10 | Nhiệt độ < 28°C | Alarm được Clear | |
| 11 | Ngắt Wi-Fi/MQTT Broker | AUTO vẫn chạy cục bộ | |
| 12 | Nối lại mạng | Tự kết nối, Dashboard đồng bộ trạng thái, `reconnects` tăng | |
| 13 | Khởi động lại ESP32 | Giữ chế độ và cấu hình đã lưu | |

## Cấu trúc

- `include/config.h`: Wi-Fi, MQTT, topic, chân, múi giờ, chu kỳ, ngưỡng cảnh báo.
- `src/main.cpp`: đọc cảm biến, luật AUTO, RPC, lưu NVS, khôi phục kết nối.
- `diagram.json`, `wokwi.toml`: mô phỏng Wokwi (DHT22, LDR, 2 LED + điện trở).
- `platformio.ini`: cấu hình build và thư viện.

## Ghi chú

- Mã nguồn chưa được build hay chạy thử; cột "Kết quả thực tế" cần điền sau khi chạy.
- Điền `MQTT_ACCESS_TOKEN` trong `config.h` trước khi dùng; không đưa token thật lên Git.
- Nếu giá trị ánh sáng bị ngược trên Wokwi, đặt `LIGHT_INVERT = true`.
