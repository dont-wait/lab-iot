# Bài 2 (về nhà): Cơ chế lập lịch và cấu hình ngưỡng điều khiển từ xa

## Yêu cầu và cách đáp ứng

| Yêu cầu | Cách làm |
|---|---|
| Đồng bộ NTP, múi giờ Việt Nam UTC+7 | `configTime(7*3600, 0, "pool.ntp.org", "time.google.com")`; lịch chỉ chạy khi đã có giờ (`time_synced`) |
| Bật/tắt thiết bị theo khung giờ | Quạt chạy trong khoảng `start_time`–`end_time` (hỗ trợ qua nửa đêm, ví dụ 22:00–06:00) |
| Widget thay đổi ngưỡng cảm biến và lịch | RPC `setConfig` hoặc widget cập nhật shared attribute |
| Truyền cấu hình qua JSON | `{"temperature_threshold":35,"start_time":"18:00","end_time":"22:00"}` |
| Kiểm tra hợp lệ trước khi áp dụng | `applyConfig()` kiểm tra trên bản sao, sai thì từ chối và giữ cấu hình cũ |
| Thứ tự ưu tiên thủ công, cảm biến, lịch | Manual > Cảm biến > Lịch (xem bên dưới) |
| Lưu cấu hình qua khởi động lại | Preferences (NVS) |

## Thứ tự ưu tiên

1. **Manual (cao nhất):** ở `MANUAL` quạt chỉ đổi theo lệnh `setFan`; ngưỡng và lịch bị bỏ qua.
2. **Cảm biến:** ở `AUTO`, nhiệt độ > `temperature_threshold` thì bật quạt kể cả ngoài giờ lịch; chỉ tắt khi nhiệt độ < ngưỡng − 1°C (hysteresis).
3. **Lịch (thấp nhất):** nếu không bị cảm biến giữ, quạt bật trong khung giờ lịch và tắt ngoài khung giờ. Tắt `schedule_enabled` thì quạt chỉ theo cảm biến.

## Cấu hình hợp lệ

| Trường | Quy tắc |
|---|---|
| `temperature_threshold` | Số từ 10 đến 60 (°C) |
| `start_time`, `end_time` | Chuỗi `HH:MM` (00:00–23:59), hai giờ phải khác nhau |
| `schedule_enabled` | `true` hoặc `false` |

Chỉ cần gửi trường muốn đổi. Một trường sai thì cả cấu hình bị từ chối; không lưu dở dang.

## Giao thức (ThingsBoard MQTT)

| Chiều | Topic | Nội dung |
|---|---|---|
| ESP32 → Platform | `v1/devices/me/telemetry` | `temperature`, `humidity`, `fan`, `mode`, `time`, `time_synced` |
| ESP32 → Platform | `v1/devices/me/attributes` | Cấu hình hiện tại (`mode`, `temperature_threshold`, `schedule_enabled`, `start_time`, `end_time`) |
| Platform → ESP32 | `v1/devices/me/rpc/request/<id>` | `setConfig`, `setMode`, `setFan`, `getState` |
| Platform → ESP32 | `v1/devices/me/attributes` | Shared attribute từ widget (cùng khóa như `setConfig`) |
| ESP32 → Platform | `v1/devices/me/rpc/response/<id>` | `{"ok":true,...}` hoặc `{"ok":false,"error":"..."}` |

Lệnh mẫu:

~~~json
{"method":"setConfig","params":{"temperature_threshold":35,"start_time":"18:00","end_time":"22:00"}}
{"method":"setMode","params":"MANUAL"}
{"method":"setFan","params":true}
~~~

## Dashboard (ThingsBoard)

| Widget | Dữ liệu / lệnh |
|---|---|
| Gauge nhiệt độ, Value card `time`, `fan`, `mode` | Telemetry |
| Time-series chart | `temperature`, `humidity` |
| Widget đổi ngưỡng (Slider hoặc nhập số) | `setConfig` với `temperature_threshold`, hoặc *Update shared attribute* khóa `temperature_threshold` |
| Widget đổi lịch (nhập giờ) | `setConfig` với `start_time`, `end_time`, `schedule_enabled` |
| Switch quạt, Dropdown chế độ | `setFan`, `setMode` |

## Kiểm thử (điền kết quả sau khi chạy)

| # | Kịch bản | Kết quả mong đợi | Thực tế |
|---|---|---|---|
| 1 | Khởi động có Wi-Fi | `time_synced = true`, `time` đúng giờ Việt Nam (UTC+7) | |
| 2 | `setConfig` lịch 18:00–22:00, AUTO, nhiệt độ thấp | Quạt bật trong khung giờ, tắt ngoài khung giờ | |
| 3 | AUTO, ngoài giờ lịch, nhiệt độ > ngưỡng | Quạt bật (cảm biến ưu tiên hơn lịch) | |
| 4 | Giảm nhiệt độ xuống < ngưỡng − 1°C | Quạt tắt nếu ngoài giờ lịch | |
| 5 | MANUAL, bật/tắt quạt | Quạt đổi theo lệnh, bỏ qua lịch và ngưỡng | |
| 6 | AUTO, gửi `setFan` | Bị từ chối "dang o che do AUTO" | |
| 7 | `setConfig` sai: `"start_time":"25:00"`, `"temperature_threshold":99`, start = end | Bị từ chối, cấu hình cũ giữ nguyên | |
| 8 | Đổi ngưỡng bằng widget (shared attribute) | Ngưỡng cập nhật, attributes phản ánh giá trị mới | |
| 9 | Khởi động lại ESP32 | Giữ chế độ, ngưỡng và lịch đã lưu | |
| 10 | Mất Wi-Fi/MQTT | Lịch (nếu đã có giờ) và ngưỡng vẫn chạy cục bộ | |

## Cấu trúc

- `include/config.h`: Wi-Fi, MQTT, topic, chân, múi giờ, NTP, giới hạn ngưỡng.
- `src/main.cpp`: NTP, lịch, ngưỡng, kiểm tra hợp lệ, lưu NVS, RPC và shared attribute.
- `diagram.json`, `wokwi.toml`: Wokwi (DHT22, LED quạt + điện trở).
- `platformio.ini`: cấu hình build và thư viện.

## Ghi chú

- Chưa build hay chạy thử; điền `MQTT_ACCESS_TOKEN` trước khi dùng, không đưa token thật lên Git.
- Mất điện sau khi đã lưu lịch thì lịch chỉ chạy lại sau khi ESP32 đồng bộ NTP (không có RTC).
