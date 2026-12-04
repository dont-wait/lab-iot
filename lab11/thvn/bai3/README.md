# Bài 3 (về nhà): Thiết lập kết nối MQTT bảo mật bằng TLS

## 1. Xác thực MQTT khác gì mã hóa TLS

| | Xác thực MQTT | TLS |
|---|---|---|
| Trả lời câu hỏi | "Thiết bị này là ai, có được phép không?" | "Dữ liệu trên đường truyền có bị nghe lén hoặc sửa không, và đang nói chuyện đúng máy chủ không?" |
| Cơ chế | Username/password hoặc Access Token (Bài 1 trên lớp) | Mã hóa kênh truyền, thiết bị kiểm tra chứng chỉ của Broker bằng CA |
| Nếu chỉ có xác thực, không TLS (cổng 1883) | Token và dữ liệu đi dạng văn bản thuần, người trên đường truyền đọc được và có thể lấy token | |
| Nếu có TLS nhưng không kiểm tra CA (`setInsecure()`) | Đường truyền mã hóa nhưng vẫn bị tấn công kẻ đứng giữa (giả mạo Broker) | |

Cần cả hai: xác thực để biết **ai** kết nối, TLS **kèm kiểm tra CA** để bảo vệ **đường truyền** và đảm bảo đúng Broker.

## 2. Cấu hình trong mã nguồn

| Yêu cầu | Cách làm |
|---|---|
| Broker hỗ trợ MQTT qua TLS, cổng 8883 | `demo.thingsboard.io:8883` (`config::MQTT_PORT`) |
| `WiFiClientSecure` | `PubSubClient mqtt(secureClient)` |
| CA tin cậy | `secureClient.setCACert(kCaCert)`, chứng chỉ trong `include/ca_cert.h` |
| Đồng bộ thời gian để kiểm tra chứng chỉ | `configTime()` với NTP; chỉ kết nối MQTT khi `time(nullptr)` đã hợp lệ |
| Không dùng `setInsecure()` | Không gọi ở bất kỳ đâu trong mã |
| Phân biệt lỗi TLS và lỗi MQTT | `secureClient.lastError()` khác 0 là lỗi TLS; ngược lại in `mqtt.state()` |

### Tạo chứng chỉ CA

Chứng chỉ CA là dữ liệu công khai nhưng phải lấy đúng cho Broker của bạn, nên được tạo bằng script (cần `openssl` và mạng):

~~~bash
cd lab11/thvn/bai3
tools/gen_ca_cert.sh                   # CA_CERT = Broker; CA_CERT_WRONG = một máy chủ khác
tools/gen_ca_cert.sh broker.example.com 8883 www.wikipedia.org 443   # tùy Broker khác
~~~

Script lấy chứng chỉ **cuối chuỗi** mà máy chủ gửi về (thường là CA trung gian hoặc root) và ghi `include/ca_cert.h`, kèm chú thích subject/issuer/hạn dùng để kiểm tra bằng mắt. Cách chắc chắn hơn: tải chứng chỉ root từ trang của nhà cung cấp CA rồi dán vào `CA_CERT`. Nếu Broker đổi nhà cung cấp CA hoặc chứng chỉ hết hạn thì phải tạo lại.

### Cấu hình thông tin

~~~bash
cp include/secrets.example.h include/secrets.h   # điền Wi-Fi và access token (không commit)
~~~

## 3. Kiểm thử

| # | Kịch bản | Cách làm | Kết quả mong đợi | Thực tế |
|---|---|---|---|---|
| 1 | CA hợp lệ | `pio run -e esp32dev -t upload` | `[TLS] Bat tay TLS va xac thuc thanh cong` | |
| 2 | CA không phù hợp | `pio run -e esp32dev_wrong_ca -t upload` (dùng `CA_CERT_WRONG`) | `[TLS] BI TU CHOI` (lỗi xác minh chứng chỉ), không có dữ liệu lên Platform | |
| 3 | Giờ hệ thống sai | Chặn NTP hoặc đặt giờ sai | Không kết nối; log chờ NTP hoặc lỗi chứng chỉ hết hạn/chưa hiệu lực | |
| 4 | Publish sau khi chuyển TLS | Quan sát Dashboard | Telemetry (`tls: true`) cập nhật mỗi 5 giây | |
| 5 | Subscribe sau khi chuyển TLS | Gửi RPC `{"method":"setLed","params":true}` và `{"method":"ping"}` từ Dashboard hoặc REST | LED GPIO2 đổi, phản hồi `{"ok":true,...}` | |
| 6 | So sánh với cổng 1883 | Bắt gói bằng Wireshark ở cổng 1883 và 8883 | 1883 thấy token/payload rõ; 8883 chỉ thấy dữ liệu đã mã hóa | |

Với mỗi kịch bản, chụp Serial Monitor; kịch bản 4 và 5 chụp thêm Dashboard.

## 4. Hạn chế cần biết

- **Thời gian:** nếu NTP lỗi, thiết bị không kết nối được (cố ý, vì không có giờ đúng thì không kiểm tra được hạn chứng chỉ). Không "sửa" bằng cách bỏ kiểm tra.
- **Hạn của chứng chỉ:** CA hoặc chứng chỉ hết hạn/đổi thì firmware cũ ngừng kết nối; cần quy trình cập nhật CA (ví dụ OTA).
- **Bộ nhớ và tốc độ:** TLS tốn thêm RAM và thời gian bắt tay; nên giữ `setBufferSize` vừa phải.
- **Phạm vi:** bài này chỉ xác minh máy chủ (một chiều). Xác thực hai chiều bằng chứng chỉ thiết bị (mTLS) không nằm trong yêu cầu.
- **Wokwi:** có thể chạy TLS qua cổng mạng của Wokwi, nhưng kết quả có thể khác phần cứng thật; nên kiểm thử cuối cùng trên ESP32 thật.

## Cấu trúc

- `include/config.h`: Broker, cổng 8883, topic, chân, NTP; kiểm tra có `secrets.h` và `ca_cert.h`.
- `include/secrets.example.h`: mẫu thông tin xác thực (`secrets.h` không được commit).
- `include/ca_cert.h`: tạo bằng `tools/gen_ca_cert.sh` (chứng chỉ công khai, có thể commit sau khi tạo).
- `src/main.cpp`: TLS, đồng bộ NTP, publish/subscribe, phân loại lỗi.
- `tools/gen_ca_cert.sh`: lấy chứng chỉ CA.
- `platformio.ini`: hai môi trường `esp32dev` và `esp32dev_wrong_ca`.

## Ghi chú

- Chưa build hay chạy thử; `ca_cert.h` chưa được tạo vì môi trường soạn thảo không có mạng, cần chạy `tools/gen_ca_cert.sh` trước khi build.
- Cột "Thực tế" cần điền sau khi kiểm thử.
