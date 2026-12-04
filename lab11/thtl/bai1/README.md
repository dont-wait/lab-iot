# Bài 1: Cấu hình xác thực thiết bị khi kết nối MQTT

## Mục tiêu

Hiểu cơ chế xác thực và hạn chế kết nối trái phép: mỗi thiết bị có thông tin xác thực riêng, thông tin này không nằm trong mã nguồn nộp bài, và Broker từ chối thông tin sai.

## Bước 1: Rà soát thông tin kết nối trong firmware Lab 10

Rà soát `lab10/thtl/bai1` (firmware giám sát Lab 10):

| Thông tin | Giá trị Lab 10 | Nhận xét |
|---|---|---|
| Broker | `demo.thingsboard.io` | Không bí mật |
| Port | `1883` | MQTT không mã hóa; đường truyền chưa được bảo vệ (xử lý ở Bài 3 về nhà bằng TLS) |
| Client ID | `esp32-ESP32_01` | Dễ đoán, nhưng ThingsBoard xác thực bằng token nên không đủ để giả mạo |
| Xác thực | Access Token làm username, không có password | Token nằm thẳng trong `config.h` → dễ lộ khi commit |
| Wi-Fi | SSID và mật khẩu trong `config.h` | Cũng là thông tin nhạy cảm |

Các rủi ro cần xử lý: token và mật khẩu Wi-Fi nằm trong mã nguồn; mọi thiết bị có thể dùng chung một token.

## Bước 2: Thông tin xác thực riêng cho từng thiết bị

Trên ThingsBoard, mỗi thiết bị có một thông tin xác thực riêng:

1. Vào **Entities → Devices**, chọn thiết bị `ESP32_01` → **Manage credentials**.
2. Chọn một trong hai:
   - **Access token** (mặc định): nhấn *Generate* để tạo token mới riêng cho thiết bị, hoặc dùng token hiện có.
   - **MQTT Basic**: đặt *Client ID*, *User Name*, *Password* (Client ID phải trùng `clientId` trong firmware: `esp32-ESP32_01`).
3. Mỗi thiết bị khác dùng thông tin khác nhau; khi nghi lộ, tạo lại token là hết hiệu lực token cũ.

Nếu dùng Broker Mosquitto thay cho ThingsBoard, xem cách bật xác thực bằng `password_file` và ACL ở `lab5.1/btvn/bai2`.

## Bước 3: Tách thông tin xác thực ra tệp riêng

| Tệp | Vai trò | Commit? |
|---|---|---|
| `include/config.h` | Broker, cổng, mã thiết bị, chân, chu kỳ (không bí mật) | Có |
| `include/secrets.example.h` | Mẫu, chỉ có giá trị giả | Có |
| `include/secrets.h` | Wi-Fi, username/password hoặc token thật | **Không** (có trong `.gitignore`) |

Cách dùng:

~~~bash
cd lab11/thtl/bai1
cp include/secrets.example.h include/secrets.h   # rồi điền thông tin thật
~~~

- Nếu chưa có `secrets.h`, quá trình build dừng với thông báo hướng dẫn thay vì dùng giá trị mặc định.
- Firmware chỉ in Broker, cổng, Client ID và độ dài username, không in token hoặc mật khẩu.
- Khi nộp bài, nén thư mục **không** kèm `include/secrets.h`.

## Bước 4: Kiểm thử đúng và sai

Chuẩn bị Serial Monitor (115200 baud). Firmware phân biệt lỗi xác thực (`rc=4` hoặc `rc=5`) với lỗi mạng, và khi sai xác thực sẽ thử lại thưa hơn (30 giây) để không dồn dập vào Broker.

| # | Kịch bản | Cách làm | Kết quả mong đợi | Thực tế |
|---|---|---|---|---|
| 1 | Thông tin đúng | Điền đúng token vào `secrets.h` | `[AUTH] Xac thuc thanh cong`, Dashboard nhận dữ liệu | |
| 2 | Token sai | Sửa vài ký tự của token | `rc=5` (hoặc `rc=4`) "KHONG DUOC PHEP", không có dữ liệu mới, thử lại sau 30 giây | |
| 3 | Token rỗng | `MQTT_USERNAME[] = ""` | Bị từ chối, log lỗi xác thực | |
| 4 | MQTT Basic sai password | Đặt đúng username, sai password | Bị từ chối | |
| 5 | Khôi phục | Điền lại thông tin đúng, nạp lại firmware | Kết nối thành công, Dashboard tiếp tục cập nhật | |

Với mỗi kịch bản, chụp Serial Monitor và Dashboard (dữ liệu mới có hay không) để ghi vào báo cáo.

## Cấu trúc

- `include/config.h`: cấu hình không bí mật; kiểm tra có `secrets.h`.
- `include/secrets.example.h`: mẫu thông tin xác thực.
- `src/main.cpp`: kết nối, phân loại lỗi xác thực, publish telemetry.
- `diagram.json`, `wokwi.toml`, `platformio.ini`: Wokwi và PlatformIO.

## Ghi chú

- Mã nguồn chưa được build hay chạy thử; cột "Thực tế" cần điền sau khi kiểm thử.
- Nếu token từng bị commit lên Git (như trong `lab10/thtl/bai3`), cần tạo lại token trên Platform vì lịch sử Git vẫn giữ giá trị cũ.
