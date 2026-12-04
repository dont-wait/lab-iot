# Bài 3: Xây dựng cơ chế chuyển đổi chế độ điều khiển Manual/Auto

## Mục tiêu

Cho phép người dùng chọn chế độ điều khiển (Manual hoặc Auto) từ ứng dụng di động qua ThingsBoard và MQTT.

## Yêu cầu và cách đáp ứng

| # | Yêu cầu của đề | Trong mã nguồn |
|---|---|---|
| 1 | Biến `controlMode` quản lý hai chế độ | `enum ControlMode { MODE_MANUAL, MODE_AUTO }`, mặc định `MODE_MANUAL` |
| 2 | Widget Switch hoặc Dropdown chọn chế độ | RPC `setMode` nhận chuỗi `"AUTO"`/`"MANUAL"` (Dropdown) hoặc `true`/`false` (Switch) |
| 3 | Kênh nhận lệnh MQTT với JSON, ví dụ `{"device_id":"ESP32_01","mode":"AUTO"}` | Subscribe `v1/devices/me/rpc/request/+`; ngoài RPC còn nhận JSON phẳng đúng mẫu của đề |
| 4 | Manual chỉ chạy lệnh thủ công; Auto theo cảm biến và quy tắc, từ chối lệnh thủ công | `applyManual()` từ chối khi đang AUTO; `runAutoRules()` chạy khi AUTO |
| 5 | Phản hồi chế độ và trạng thái thực tế lên Dashboard | `publishState()` gửi telemetry và attributes; trả lời RPC `OK` hoặc `REJECTED` |

## Sơ đồ

~~~text
Dashboard (Switch/Dropdown) ──RPC/JSON──► ThingsBoard ──MQTT──► ESP32
                                                                │ controlMode
   ◄────── telemetry + attributes (mode, fan, lamp) ────────────┤  MANUAL: chạy lệnh tay
                                                                └─ AUTO:   luật cảm biến, từ chối lệnh tay
~~~

| Thiết bị | Chân ESP32 |
|---|---|
| Quạt (LED) | GPIO4 |
| Đèn (LED) | GPIO5 |

Cảm biến nhiệt độ, độ ẩm, ánh sáng là **giá trị giả lập** (đi ngẫu nhiên mỗi giây); thay bằng cảm biến thật khi có phần cứng.

## Luật tự động (chế độ AUTO)

| Thiết bị | Bật | Tắt |
|---|---|---|
| Quạt | Nhiệt độ > 35°C | Nhiệt độ < 30°C |
| Đèn | Ánh sáng < 300 | Ánh sáng > 500 |

Vùng giữa hai ngưỡng giữ nguyên trạng thái. Khi chuyển sang AUTO, luật được áp dụng ngay. Luật AUTO vẫn chạy cục bộ khi mất kết nối.

## Giao thức

| Chiều | Topic | Nội dung |
|---|---|---|
| ESP32 → Platform | `v1/devices/me/telemetry` | `device_id`, `temperature`, `humidity`, `light`, `fan`, `lamp`, `mode`, `auto_mode` (cho widget Switch), `info` |
| ESP32 → Platform | `v1/devices/me/attributes` | `mode`, `fan`, `lamp` |
| Platform → ESP32 | `v1/devices/me/rpc/request/<id>` | Lệnh điều khiển |
| ESP32 → Platform | `v1/devices/me/rpc/response/<id>` | `{"result":"OK"}` hoặc `{"result":"REJECTED"}` |

Lệnh RPC:

| Lệnh | Ví dụ |
|---|---|
| `setMode` | `{"method":"setMode","params":"AUTO"}` hoặc `{"method":"setMode","params":true}` |
| `setFan` | `{"method":"setFan","params":true}` (chỉ ở MANUAL) |
| `setLamp` | `{"method":"setLamp","params":false}` (chỉ ở MANUAL) |

JSON phẳng theo đề (không qua RPC): `{"device_id":"ESP32_01","mode":"AUTO"}` và `{"device_id":"ESP32_01","device":"fan","state":true}`. Bản tin có `device_id` khác thiết bị này bị bỏ qua.

Trường `info` trong telemetry cho biết lý do gửi: `mode_changed`, `manual_cmd`, `auto_rule`, `rejected_in_auto`, `reconnected`.

## Dashboard (ThingsBoard)

| Widget | Dữ liệu / lệnh |
|---|---|
| Switch hoặc Dropdown chế độ | RPC `setMode` (Switch đọc trạng thái từ `auto_mode`) |
| Switch Quạt, Đèn | RPC `setFan`, `setLamp` |
| Value card chế độ | `mode` |
| Gauge và chart | `temperature`, `humidity`, `light` |

## Kiểm thử (điền kết quả sau khi chạy)

Thư mục có sẵn 6 ảnh chụp màn hình của lần chạy thực tế; có thể dẫn vào cột "Thực tế".

| # | Kịch bản | Kết quả mong đợi | Thực tế |
|---|---|---|---|
| 1 | Khởi động | Chế độ MANUAL, quạt và đèn tắt | |
| 2 | MANUAL: bật/tắt quạt và đèn bằng Switch | Thiết bị đổi, `info = manual_cmd`, RPC `OK` | |
| 3 | Chuyển sang AUTO | Dashboard hiện `AUTO`, luật áp dụng ngay | |
| 4 | AUTO: gửi `setFan` | RPC `REJECTED`, `info = rejected_in_auto`, thiết bị không đổi | |
| 5 | AUTO: nhiệt độ > 35 rồi < 30, ánh sáng < 300 rồi > 500 | Quạt và đèn tự bật/tắt | |
| 6 | Quay lại MANUAL | Lệnh tay chạy lại, luật cảm biến dừng | |
| 7 | Gửi JSON phẳng `{"device_id":"ESP32_01","mode":"AUTO"}` | Đổi chế độ thành công | |
| 8 | Ngắt rồi nối lại mạng | Tự kết nối, `info = reconnected`, trạng thái đồng bộ | |

## Cấu trúc

- `src/main.cpp`: toàn bộ firmware (cấu hình đặt ngay đầu file).
- `diagram.json`, `wokwi.toml`: Wokwi (ESP32 + 2 LED).
- `platformio.ini`: PubSubClient và ArduinoJson 7.

## Lưu ý

- **Thông tin đăng nhập trong mã nguồn:** `main.cpp` đang chứa tên và mật khẩu Wi-Fi và access token thiết bị thật. Nên thay bằng placeholder, và đổi token thiết bị trên ThingsBoard vì file đã được đẩy lên Git.
- Để chạy trên Wokwi, đặt `WIFI_SSID = "Wokwi-GUEST"` và mật khẩu rỗng.
- `MQTT_HOST` đang là `thingsboard.cloud`; các bài khác dùng `demo.thingsboard.io`. Dùng cùng một máy chủ cho cả nhóm.
- Mã chưa được build hay chạy thử trong bản review này.
