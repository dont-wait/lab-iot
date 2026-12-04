# Bài 1: Tích hợp hệ thống giám sát đa cảm biến trên IoT Platform

## Mục tiêu

Gửi nhiệt độ, độ ẩm và ánh sáng từ ESP32 lên ThingsBoard bằng MQTT, hiển thị tập trung trên Web/Mobile App.

## Sơ đồ

~~~text
DHT22 ─┐
       ├─ ESP32 ──MQTT (JSON, 5 giây)──► ThingsBoard ──► Dashboard (Web / Mobile App)
LDR  ──┘            v1/devices/me/telemetry
~~~

| Linh kiện | Chân ESP32 |
|---|---|
| DHT22 (SDA) | GPIO15 |
| Quang trở (AO) | GPIO34 |

## Bản tin JSON (bước 2)

~~~json
{"device_id":"ESP32_01","temperature":28.0,"humidity":60.0,"light":512,"fan":false,"led":false,"rssi":-60}
~~~

- `device_id`: mã thiết bị.
- `fan`, `led`: trạng thái thiết bị chấp hành. Bài này chỉ giám sát nên luôn `false`; Bài 2 và 3 sẽ cập nhật giá trị thật.
- `light`: quy đổi ADC 0..4095 về thang 0..1000. Nếu giá trị bị ngược (sáng ra số nhỏ), đặt `LIGHT_INVERT = true` trong `include/config.h`.

## Các bước thực hiện

1. **Kết nối ESP32 và cảm biến (bước 1):** nối theo bảng trên, hoặc mô phỏng bằng Wokwi với `diagram.json`. Không có phần cứng thì có thể kéo thanh nhiệt độ/độ ẩm trong Wokwi làm dữ liệu giả lập.
2. **Tạo thiết bị trên ThingsBoard:** *Entities > Devices > +*, đặt tên `ESP32_01`, rồi *Copy access token*. Dán token vào `MQTT_ACCESS_TOKEN` trong `include/config.h`.
3. **Publish mỗi 5 giây (bước 3):** firmware dùng `millis()` với `PUBLISH_INTERVAL_MS = 5000`, publish lên topic `v1/devices/me/telemetry` (username = access token, không cần password). Mất kết nối thì tự kết nối lại sau 5 giây mà không chặn vòng lặp.
4. **Dashboard (bước 4):** *Dashboards > + > Create new dashboard*, đặt tên `Smart_Environment` (hoặc dùng lại dashboard cũ), thêm alias thiết bị `ESP32_01`, rồi thêm widget:

   | Widget | Loại | Khóa dữ liệu |
   |---|---|---|
   | Nhiệt độ | Gauge (Analog/Digital gauge), 0..60 °C | `temperature` |
   | Độ ẩm | Gauge, 0..100 % | `humidity` |
   | Ánh sáng | Value card (Simple card) | `light` |
   | Lịch sử | Time-series chart, 3 khóa `temperature`, `humidity`, `light` | cả ba |

5. **Kiểm tra Web/Mobile App (bước 5):** mở dashboard trên trình duyệt, sau đó mở ứng dụng ThingsBoard Mobile (hoặc dashboard bằng điện thoại), đăng nhập cùng tài khoản. Đổi nhiệt độ/độ ẩm trong Wokwi và xác nhận giá trị trên dashboard cập nhật sau tối đa khoảng 5 giây.

## Cấu trúc

- `include/config.h`: Wi-Fi, MQTT broker, access token, chân cảm biến, chu kỳ publish.
- `src/main.cpp`: đọc cảm biến, đóng gói JSON, publish và tự kết nối lại.
- `diagram.json`, `wokwi.toml`: mô phỏng Wokwi.
- `platformio.ini`: cấu hình build ESP32 và thư viện.

## Ghi chú

Mã nguồn chưa được build hay chạy thử. Sau khi chạy, bổ sung ảnh chụp dashboard (Web và Mobile) để nộp cùng bài.
