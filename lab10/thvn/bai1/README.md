# Bài 1 (về nhà): Hệ thống nhà thông minh (Smart Home) điều khiển đa thiết bị

## Yêu cầu và cách đáp ứng

| Yêu cầu | Cách làm |
|---|---|
| ESP32 + tối thiểu 2 loại cảm biến | DHT22 (nhiệt độ, độ ẩm) và quang trở (ánh sáng) |
| Ba thiết bị chấp hành | Đèn (GPIO25), Quạt (GPIO26), Máy hút ẩm (GPIO27); mô phỏng bằng LED |
| Dashboard giám sát và điều khiển độc lập từng thiết bị qua MQTT/JSON | Mỗi thiết bị có một lệnh RPC riêng và một Switch riêng |
| Manual/Auto và đồng bộ trạng thái thực tế lên App khi có kết nối | `setMode`; khi nối MQTT, firmware gửi attributes và telemetry ngay |
| Kiểm thử điều khiển từ xa, tự động và chuyển chế độ | Bảng kiểm thử bên dưới |

## Sơ đồ

~~~text
DHT22 ─┐                              ┌─ Đèn         (GPIO25)
LDR  ──┴─ ESP32 ◄── MQTT + JSON ──► ThingsBoard ── Dashboard / Mobile App
          │  Auto/Manual              ├─ Quạt        (GPIO26)
          └───────────────────────────┴─ Hút ẩm      (GPIO27)
~~~

## Luật tự động (chế độ AUTO)

| Thiết bị | Cảm biến | Bật | Tắt |
|---|---|---|---|
| Đèn (`lamp`) | Ánh sáng 0..1000 | < 300 | > 500 |
| Quạt (`fan`) | Nhiệt độ | > 30°C | < 28°C |
| Máy hút ẩm (`dehumidifier`) | Độ ẩm | > 70% | < 60% |

Trong vùng giữa hai ngưỡng thiết bị giữ nguyên trạng thái. Ở chế độ MANUAL, luật cảm biến không chạy và mỗi thiết bị chỉ đổi theo lệnh của người dùng.

## Giao thức MQTT + JSON (ThingsBoard)

Đăng nhập MQTT: `demo.thingsboard.io:1883`, username = access token, không cần password.

| Chiều | Topic | Nội dung |
|---|---|---|
| ESP32 → Platform | `v1/devices/me/telemetry` | Cảm biến + trạng thái, mỗi 5 giây và ngay khi trạng thái thay đổi |
| ESP32 → Platform | `v1/devices/me/attributes` | Trạng thái chế độ và thiết bị (đồng bộ khi nối lại) |
| Platform → ESP32 | `v1/devices/me/rpc/request/<id>` | Lệnh điều khiển |
| ESP32 → Platform | `v1/devices/me/rpc/response/<id>` | Phản hồi kết quả |

Telemetry:

~~~json
{"device_id":"SMARTHOME_01","mode":"AUTO","lamp":false,"fan":true,"dehumidifier":false,"temperature":31.2,"humidity":58.0,"lux":620,"rssi":-60}
~~~

| Lệnh | JSON | Ghi chú |
|---|---|---|
| `setMode` | `{"method":"setMode","params":"MANUAL"}` | AUTO hoặc MANUAL |
| `setLamp` | `{"method":"setLamp","params":true}` | Chỉ ở MANUAL |
| `setFan` | `{"method":"setFan","params":false}` | Chỉ ở MANUAL |
| `setDehumidifier` | `{"method":"setDehumidifier","params":true}` | Chỉ ở MANUAL |
| `getState` | `{"method":"getState","params":{}}` | Yêu cầu gửi lại trạng thái |

Phản hồi mẫu: `{"ok":true,"device_id":"SMARTHOME_01","mode":"MANUAL","lamp":true,"fan":false,"dehumidifier":false}`. Ở AUTO gửi lệnh thiết bị sẽ nhận `{"ok":false,"error":"dang o che do AUTO"}`.

## Dashboard (ThingsBoard)

Tạo dashboard `SmartHome` với alias thiết bị `SMARTHOME_01`:

| Widget | Khóa / lệnh |
|---|---|
| Gauge nhiệt độ, độ ẩm | `temperature`, `humidity` |
| Value card ánh sáng, chế độ | `lux`, `mode` |
| Time-series chart | `temperature`, `humidity`, `lux` |
| 3 Switch riêng (RPC) | `setLamp`, `setFan`, `setDehumidifier` (Control widget kiểu *RPC Switch*, đọc trạng thái từ `lamp`/`fan`/`dehumidifier`) |
| Dropdown/Switch chế độ | `setMode` với `AUTO`/`MANUAL` |

## Kiểm thử (điền kết quả sau khi chạy)

| # | Kịch bản | Kết quả mong đợi | Thực tế |
|---|---|---|---|
| 1 | Khởi động, mở Dashboard/App | Hiện cảm biến và trạng thái ba thiết bị | |
| 2 | MANUAL: bật/tắt từng thiết bị bằng Switch | Chỉ thiết bị đó đổi, các thiết bị khác giữ nguyên | |
| 3 | AUTO: nhiệt độ > 30°C rồi < 28°C | Quạt bật rồi tắt | |
| 4 | AUTO: ánh sáng < 300 rồi > 500 | Đèn bật rồi tắt | |
| 5 | AUTO: độ ẩm > 70% rồi < 60% | Máy hút ẩm bật rồi tắt | |
| 6 | AUTO: gửi `setFan` | Bị từ chối "dang o che do AUTO" | |
| 7 | Chuyển AUTO ↔ MANUAL liên tục | Chế độ cập nhật trên Dashboard, luật tự chạy lại khi về AUTO | |
| 8 | Ngắt rồi nối lại mạng | Tự kết nối; Dashboard/App hiện đúng trạng thái thực tế | |

## Cấu trúc

- `include/config.h`: Wi-Fi, MQTT, topic, chân, ngưỡng, chu kỳ.
- `src/main.cpp`: cảm biến, luật AUTO, RPC, tự khôi phục kết nối.
- `diagram.json`, `wokwi.toml`: Wokwi (DHT22, LDR, 3 LED + điện trở).
- `platformio.ini`: cấu hình build và thư viện.

## Ghi chú

- Chưa build hay chạy thử; điền `MQTT_ACCESS_TOKEN` trước khi dùng, không đưa token thật lên Git.
- Nếu giá trị ánh sáng bị ngược trên Wokwi, đặt `LIGHT_INVERT = true`.
