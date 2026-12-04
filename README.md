# Bài tập IoT

> Kho lưu trữ các bài thực hành IoT sử dụng Arduino/ESP32, PlatformIO và mô phỏng Wokwi.

## Thành viên

| STT | MSSV | Họ và tên |
|---:|:---:|---|
| 1 | 2001230753 | Nguyễn Tấn Sang |
| 2 | 2001230692 | Võ Đức Phúc |
| 3 | 2001230244 | Phạm Đình Minh Hiếu |
| 4 | 2001230963 | Phan Khắc Duy Thức |
| 5 | 2001230778 | Hứa Quang Tâm |
| 6 | 2001230893 | Tô Trương Trường Thành |

## Nội dung các bài

### Lab 1

#### Bài trên lớp (`lab1/bttl`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab1/bttl/bai1) | Mô phỏng đèn giao thông với ba LED đỏ, vàng, xanh; mỗi đèn sáng theo khoảng thời gian định trước. | Arduino Uno |
| [Bài 2](lab1/bttl/bai2) | Điều khiển LED bằng nút nhấn: nhấn nút bật đèn, nhả nút tắt đèn. | Arduino Uno |
| [Bài 3](lab1/bttl/bai3) | Điều khiển LED bằng nút nhấn có chống dội phím; mỗi lần nhấn hợp lệ sẽ đảo trạng thái LED. | Arduino Uno |
| [Bài 4](lab1/bttl/bai4) | Đọc nhiệt độ và độ ẩm từ DHT22, hiển thị trên Serial Monitor và nhấp nháy LED khi nhiệt độ vượt 30°C. | Arduino Uno |
| [Bài 5](lab1/bttl/bai5) | Hiển thị thời gian hoạt động của board theo giây trên LCD 16x2 giao tiếp I2C. | Arduino Uno |

#### Bài về nhà (`lab1/btvn`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab1/btvn/bai1) | Đọc DHT22, hiển thị nhiệt độ và độ ẩm trên LCD; nhấn nút để xem nhiệt độ Fahrenheit trong 5 giây; LED cảnh báo khi độ ẩm trên 80%. | ESP32 |
| [Bài 2](lab1/btvn/bai2) | Xây dựng đồng hồ bấm giờ trên LCD với nút A để bắt đầu/tạm dừng và nút B để đặt lại. | ESP32 |
| [Bài 03](lab1/btvn/bai03) | Menu ba trang trên LCD: xem nhiệt độ, xem độ ẩm và xem trạng thái hệ thống; chuyển trang bằng nút nhấn. | ESP32 |

### Lab 2

#### Bài trên lớp (`lab2/bttl`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab2/bttl/bai1) | Điều khiển hai LED nhấp nháy độc lập với các chu kỳ thời gian khác nhau. | ESP32 |
| [Bài 2](lab2/bttl/bai2) | Nhấn nút để bật/tắt đồng thời hai LED, có chống dội phím. | ESP32 |
| [Bài 3](lab2/bttl/bai3) | LED heartbeat nhấp nháy định kỳ và ghi uptime của hệ thống ra Serial Monitor. | ESP32 |
| [Bài 4](lab2/bttl/bai4) | Đọc DHT theo tác vụ FreeRTOS chạy trên core riêng, đồng thời xử lý nút nhấn và LED ở vòng lặp chính. | ESP32 |
| [Bài 5](lab2/bttl/bai5) | Kết hợp LED nhấp nháy theo thời gian, LED đổi trạng thái bằng nút nhấn và thống kê số lần chạy của `loop()`. | ESP32 |

#### Bài về nhà (`lab2/btvn`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 6](lab2/btvn/bai6) | Mô phỏng đèn giao thông với máy trạng thái: đỏ 5 giây, xanh 4 giây, vàng 2 giây. | ESP32 |
| [Bài 7](lab2/btvn/bai7) | Đọc nhiệt độ DHT bằng FreeRTOS và queue; bật còi 2 kHz nhấp nháy khi nhiệt độ vượt 30°C. | ESP32 |
| [Bài 8](lab2/btvn/bai8) | Điều chỉnh độ sáng LED bằng PWM qua nút nhấn theo 5 mức, đồng thời cho LED nguồn nhấp nháy chu kỳ 1,5 giây. | ESP32 |

### Lab 3

#### Bài trên lớp (`lab3/bttl`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab3/bttl/bai1) | Quét các mạng Wi-Fi xung quanh và in SSID, cường độ tín hiệu RSSI, trạng thái mã hóa lên Serial Monitor. | ESP32 |
| [Bài 2](lab3/bttl/bai2) | Kết nối Wi-Fi, theo dõi sự kiện kết nối/ngắt kết nối và tự thử kết nối lại khi mất mạng. | ESP32 |
| [Bài 3](lab3/bttl/bai3) | Dùng WiFiManager kết nối mạng đã lưu hoặc mở captive portal để cấu hình Wi-Fi. | ESP32 |
| [Bài 4](lab3/bttl/bai4) | Kết nối Wi-Fi, đồng bộ thời gian với máy chủ NTP và in giờ Việt Nam lên Serial Monitor. | ESP32 |
| [Bài 5](lab3/bttl/bai5) | Hiển thị ngày giờ NTP trên LCD I2C và báo trạng thái Wi-Fi. | ESP32 |

#### Bài về nhà (`lab3/btvn`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab3/btvn/bai1) | Theo dõi Wi-Fi và ping Internet định kỳ; khởi động lại ESP32 sau ba lần kiểm tra liên tiếp thất bại. | ESP32 |
| [Bài 2](lab3/btvn/bai2) | Đồng bộ thời gian NTP, hiển thị thời gian trước/sau đồng bộ và tự đồng bộ lại định kỳ. | ESP32 |
| [Bài 3](lab3/btvn/bai3) | Đồng hồ LCD dùng WiFiManager, NTP và Preferences để lưu mốc thời gian gần nhất khi mất điện hoặc mạng. | ESP32 |

### Lab 4

#### Bài trên lớp (`lab4/bttl`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 3](lab4/bttl/bai3) | Gửi dữ liệu cảm biến dạng JSON bằng HTTP POST với Python `requests`; xem mã trạng thái và phản hồi trên Webhook.site. | Python |
| [Bài 4](lab4/bttl/bai4) | Gửi HTTP POST kèm API Key trong header và kiểm tra header nhận được trên Webhook.site. | Python |
| [Bài 5](lab4/bttl/bai5) | Bắt lỗi timeout và mất kết nối khi gửi HTTP POST bằng Python `requests`. | Python |

#### Bài về nhà (`lab4/btvn`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab4/btvn/bai1) | Tạo nhiệt độ, độ ẩm giả lập và gửi JSON lên Webhook.site định kỳ mỗi 10 giây. | Python |
| [Bài 2](lab4/btvn/bai2) | Tạo Flask endpoint `POST /api/sensor` và Python client gửi dữ liệu cảm biến JSON đến server nội bộ. | Python, Flask |
| [Bài 3](lab4/btvn/bai3) | Đọc DHT22 trên ESP32 và gửi dữ liệu cảm biến lên Webhook.site bằng HTTP POST. | ESP32 |

### Lab 6

#### Bài tập về nhà (`lab6/btvn`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab6/btvn/bai1) | Đọc DHT và quang trở, đóng gói nhiệt độ, độ ẩm, ánh sáng và RSSI thành JSON rồi publish MQTT mỗi 10 giây. | ESP32, MQTT |
| [Bài 2](lab6/btvn/bai2) | Giải mã JSON MQTT để điều khiển độc lập đèn và quạt theo target/action hoặc speed. | ESP32, MQTT |
| [Bài 3](lab6/btvn/bai3) | Nhận lệnh bật/tắt qua MQTT, cập nhật thiết bị và publish ACK trạng thái dạng JSON. | ESP32, MQTT |

### Lab 9

#### Bài thực hành trên lớp (`lab9/bttl`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 5](lab9/bttl/bai5) | Kiểm thử toàn diện chuỗi Rule Chain (End-to-End Testing): Bật Debug mode, gửi telemetry nhiệt độ bình thường đến đột biến 40°C, kiểm tra Alarms và Email cảnh báo. | ThingsBoard, Python |

#### Bài tập về nhà (`lab9/btvn`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 3](lab9/btvn/bai3) | Xây dựng logic tự động phục hồi và xóa cảnh báo (Clear Alarm): Tự động Clear Alarm khi nhiệt độ an toàn < 28°C và gửi email xác nhận trạng thái ổn định với cơ chế Hysteresis chống chập chờn. | ThingsBoard, Python |

### Lab 10

#### Bài thực hành trên lớp (`lab10/thtl`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab10/thtl/bai1) | Gửi nhiệt độ, độ ẩm, ánh sáng dạng JSON lên ThingsBoard bằng MQTT mỗi 5 giây; hiển thị Gauge, Value và History chart trên Dashboard. | ESP32, MQTT, ThingsBoard |
| [Bài 2](lab10/thtl/bai2) | Đọc DHT22 và quang trở, tự động bật/tắt quạt và đèn theo ngưỡng có vùng trễ, publish trạng thái thực tế lên ThingsBoard bằng `millis()`. | ESP32, MQTT, ThingsBoard |
| [Bài 3](lab10/thtl/bai3) | Chuyển đổi Manual/Auto qua RPC/JSON: Manual chạy lệnh tay, Auto theo cảm biến và từ chối lệnh tay, phản hồi trạng thái lên Dashboard. | ESP32, MQTT, ThingsBoard |
| [Bài 4](lab10/thtl/bai4) | Rule Chain cảnh báo Warning (30–35°C) và Critical (> 35°C), gửi Email/Telegram một lần khi đổi mức, Clear Alarm khi nhiệt độ < 28°C. | ThingsBoard, Python |
| [Bài 5](lab10/thtl/bai5) | Kiểm thử end-to-end: mô phỏng mất Wi-Fi/Broker, tự khôi phục và đồng bộ trạng thái, bộ đệm offline, đo RTT lệnh RPC bằng Python. | ESP32, MQTT, Python |

#### Bài thực hành về nhà (`lab10/thvn`)

| Bài | Nội dung | Nền tảng |
|---|---|---|
| [Bài 1](lab10/thvn/bai1) | Smart Home đa thiết bị: DHT22 và quang trở, ba thiết bị (đèn, quạt, máy hút ẩm) điều khiển độc lập qua MQTT/JSON, Manual/Auto và đồng bộ trạng thái. | ESP32, MQTT, ThingsBoard |
| [Bài 2](lab10/thvn/bai2) | Lập lịch NTP (UTC+7) và cấu hình ngưỡng/lịch từ xa bằng JSON, kiểm tra hợp lệ, ưu tiên Manual > Cảm biến > Lịch, lưu NVS. | ESP32, MQTT, ThingsBoard |
| [Bài 3](lab10/thvn/bai3) | Mini Project Smart Greenhouse: hai cảm biến, hai thiết bị, Manual/Auto, lịch NTP, cảnh báo đa cấp, tự khôi phục kết nối và đồng bộ trạng thái. | ESP32, MQTT, ThingsBoard |

## Cấu trúc thư mục

```text
.
├── lab1/
│   ├── bttl/       # Bài thực hành trên lớp
│   └── btvn/       # Bài tập về nhà
├── lab2/
│   ├── bttl/       # Bài thực hành trên lớp
│   └── btvn/       # Bài tập về nhà
├── lab3/
│   ├── bttl/       # Wi-Fi và NTP trên ESP32
│   └── btvn/       # Watchdog Internet và đồng hồ NTP
├── lab4/
│   ├── bttl/       # HTTP POST với Python requests
│   └── btvn/       # Gửi và nhận dữ liệu cảm biến qua HTTP
├── lab6/
│   └── btvn/       # Trao đổi JSON qua MQTT
├── lab9/
│   ├── bttl/       # Kiểm thử toàn diện Rule Chain và Debug mode
│   └── btvn/       # Tự động phục hồi, Clear Alarm và gửi email xác nhận
└── lab10/
    ├── thtl/       # Giám sát đa cảm biến lên ThingsBoard bằng MQTT
    └── thvn/       # Mini Project Smart Greenhouse
```

Mỗi thư mục bài thường gồm:

- `platformio.ini`: cấu hình board, framework và thư viện.
- `diagram.json`: sơ đồ linh kiện dùng trong Wokwi.
- `src/main.cpp` hoặc `sketch.ino`: mã nguồn chương trình.
- `wokwi.toml`: cấu hình mô phỏng Wokwi.

## Công cụ sử dụng

- [PlatformIO](https://platformio.org/)
- [Wokwi](https://wokwi.com/)
- Arduino Uno và ESP32 DevKit
- C++/Arduino Framework và Python

## Cách chạy một bài

Với bài Arduino/ESP32, di chuyển vào thư mục bài cần chạy, sau đó dùng PlatformIO:

```bash
pio run
pio run -t upload
pio device monitor
```

Các bài có `diagram.json` có thể mở trực tiếp bằng Wokwi để mô phỏng mạch và quan sát kết quả. Với bài Python, xem README trong thư mục bài để cài thư viện và chạy chương trình.
