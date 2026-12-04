# Bài 2: Điều khiển tự động dựa trên dữ liệu cảm biến

## Mục tiêu

ESP32 đọc nhiệt độ và ánh sáng, tự động điều khiển quạt/đèn theo ngưỡng có vùng trễ, đồng thời publish trạng thái thực tế lên ThingsBoard qua MQTT.

## Kết nối

| Linh kiện | Chân ESP32 |
|---|---|
| DHT22 (SDA) | GPIO15 |
| Quang trở (AO) | GPIO34 |
| LED mô phỏng quạt | GPIO18 |
| LED | GPIO19 |

Trong mô phỏng Wokwi, LED xanh `FAN` đại diện cho quạt và LED đỏ đại diện cho đèn. Quạt thật không được nối trực tiếp vào GPIO: cần transistor/MOSFET, diode bảo vệ và nguồn phù hợp.

## Quy tắc điều khiển

| Thiết bị | Bật | Tắt | Trong vùng giữa |
|---|---|---|---|
| Quạt | Nhiệt độ > 35°C | Nhiệt độ < 30°C | Giữ nguyên trạng thái |
| Đèn | Ánh sáng < 300 | Ánh sáng > 500 | Giữ nguyên trạng thái |

Ánh sáng được quy đổi từ ADC 0..4095 sang thang 0..1000. Nếu cảm biến cho giá trị giảm khi sáng hơn, đổi `LIGHT_INVERT` thành `true` trong `include/config.h`.

## Chạy và kiểm thử

1. Mở thiết bị `ESP32_01` trên ThingsBoard và dán access token vào `MQTT_ACCESS_TOKEN` trong `include/config.h`.
2. Build firmware bằng PlatformIO, sau đó chạy mô phỏng với `diagram.json`/`wokwi.toml` hoặc nạp lên ESP32.
3. Mở Serial Monitor ở 115200 baud. Trong Wokwi, điều chỉnh nhiệt độ DHT22 và mức sáng của photoresistor để kiểm tra:
   - Trên 35°C: LED `FAN` sáng; dưới 30°C: tắt. Thử nhiệt độ 32°C để xác nhận quạt giữ trạng thái trước đó.
   - Ánh sáng dưới 300: LED sáng; trên 500: tắt. Thử giá trị 400 để xác nhận đèn giữ trạng thái trước đó.
4. Trên ThingsBoard Dashboard, thêm telemetry `temperature`, `humidity`, `light`, `fan`, `led`. `fan` và `led` là trạng thái boolean, được publish ngay khi đổi trạng thái và định kỳ mỗi 5 giây.

Firmware dùng `millis()` cho lấy mẫu cảm biến mỗi 2 giây, publish định kỳ và thử kết nối lại; không dùng `delay()` nên MQTT tiếp tục được xử lý trong vòng lặp.

## Cấu trúc

- `include/config.h`: Wi-Fi, MQTT, chân GPIO và ngưỡng điều khiển.
- `src/main.cpp`: đọc cảm biến, điều khiển GPIO, publish telemetry và kết nối lại MQTT.
- `diagram.json`, `wokwi.toml`: mô phỏng Wokwi.
- `platformio.ini`: cấu hình PlatformIO và thư viện.
