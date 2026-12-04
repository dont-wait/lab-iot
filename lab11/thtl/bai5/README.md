# Bài 5: Kiểm thử bảo mật và độ tin cậy của hệ thống IoT

## Mục tiêu

Tích hợp Bài 1–4 vào hệ thống Lab 10, rồi kiểm thử các tình huống lỗi thực tế: xác thực sai, lệnh JSON không hợp lệ, mất kết nối, dữ liệu cảm biến lỗi. Ghi nhận kịch bản, kết quả mong đợi, kết quả thực tế và đề xuất cải tiến.

## Cách tích hợp

Firmware `src/main.cpp` xây trên hệ thống giám sát và điều khiển của Lab 10 (DHT22, quang trở, quạt, đèn, Auto/Manual) và gộp bốn chức năng:

| Bài | Chức năng | Trong mã nguồn |
|---|---|---|
| 1 | Xác thực tách khỏi mã nguồn, phân biệt lỗi xác thực | `secrets.h` (không commit), `[AUTH] BI TU CHOI`, thử lại sau 30 giây khi sai |
| 2 | Kiểm tra lệnh trước khi thực thi, phản hồi lỗi | `handleCommand()`: lỗi thì giữ nguyên trạng thái, trả mã lỗi qua RPC response và telemetry `cmd_status`, `cmd_error` |
| 3 | Online/Offline | Heartbeat `{"status":"ONLINE","heartbeat":true}` mỗi 10 giây, LWT `OFFLINE` (cùng định dạng `lab11/thtl/bai3`) |
| 4 | Dữ liệu cảm biến bất thường | `include/sensor_logic.h` (bản sao từ `lab11/thtl/bai4`): ngoài miền hoặc NaN thì cả quạt và đèn về OFF, `sensor_status = SENSOR_ERROR` |

Luôn chạy cục bộ: đọc cảm biến và luật Auto không phụ thuộc mạng. Khi nối lại, firmware gửi lại heartbeat ONLINE và toàn bộ trạng thái để Dashboard đồng bộ.

Lệnh điều khiển qua ThingsBoard RPC. Mọi lệnh phải có `params.device_id` đúng:

| Lệnh | Ví dụ `params` | Điều kiện |
|---|---|---|
| `setMode` | `{"device_id":"ESP32_01","mode":"MANUAL"}` | `mode` chỉ nhận `AUTO` hoặc `MANUAL` |
| `control` | `{"device_id":"ESP32_01","device":"fan","action":"ON"}` | `device` là `fan` hoặc `led`, `action` chỉ nhận `ON` hoặc `OFF`, và phải đang ở MANUAL |

Mã lỗi: `INVALID_JSON`, `BAD_REQUEST`, `MISSING_METHOD`, `BAD_PARAMS`, `MISSING_DEVICE_ID`, `BAD_TYPE_DEVICE_ID`, `WRONG_DEVICE_ID`, `MISSING_MODE`, `BAD_MODE`, `MISSING_DEVICE`, `UNKNOWN_DEVICE`, `MISSING_ACTION`, `BAD_ACTION`, `REJECTED_AUTO_MODE`, `UNKNOWN_METHOD` (cùng các biến thể `BAD_TYPE_*`).

## Chuẩn bị

~~~bash
cd lab11/thtl/bai5
cp include/secrets.example.h include/secrets.h   # điền Wi-Fi và token (không commit)
~~~

Nếu các bài 1–4 của nhóm dùng tên lệnh hoặc trường khác, sửa `handleCommand()` cho khớp; phần kiểm thử không đổi.

## Lệnh Serial (115200 baud)

| Lệnh | Tác dụng |
|---|---|
| `t 36`, `h 70`, `l 250` | Ghi đè nhiệt độ, độ ẩm, ánh sáng |
| `t nan`, `t inf`, `h 101`, `l -5` | Dữ liệu lỗi |
| `t off` hoặc `sim` | Bỏ ghi đè |
| `wifi off` / `wifi on` | Mô phỏng mất / có lại Wi-Fi |
| `mqtt off` / `mqtt on` | Mô phỏng mất / có lại kết nối Broker |
| `raw <json>` | Đưa chuỗi vào bộ xử lý lệnh (để thử JSON lỗi cú pháp) |
| `status` | In trạng thái và bộ đếm lệnh |

Lưu ý: `mqtt off` ngắt kết nối sạch nên Broker không phát LWT; để thấy LWT cần ngắt Wi-Fi hoặc dừng mô phỏng đột ngột.

## Công cụ kiểm thử

`security_tests.py` (chỉ dùng thư viện chuẩn Python) gồm hai nhóm:

~~~bash
python security_tests.py --host https://demo.thingsboard.io \
    --user EMAIL --password PASSWORD --device-uuid DEVICE_UUID --token DEVICE_ACCESS_TOKEN
~~~

- **Xác thực MQTT:** gửi gói CONNECT với token đúng, sai, rỗng và đọc mã CONNACK; kết quả ghi vào `security_results.csv` (file này không được commit).
- **Lệnh điều khiển:** 15 ca qua REST two-way RPC (hợp lệ, thiếu trường, sai kiểu, sai mã thiết bị, sai giá trị, lệnh tay khi AUTO).
- JSON sai cú pháp không đi qua REST được vì Platform từ chối; dùng `raw <json>` trên Serial, hoặc MQTT Explorer nếu dùng Broker tự quản (như Mosquitto).
- Script không in token hoặc mật khẩu.

## Kịch bản kiểm thử (điền kết quả sau khi chạy)

### A. Xác thực (Bài 1)

| # | Kịch bản | Cách làm | Kết quả mong đợi | Thực tế | Đề xuất |
|---|---|---|---|---|---|
| A1 | Token đúng | Chạy bình thường | Kết nối, Dashboard nhận dữ liệu | | |
| A2 | Token sai | Sửa token trong `secrets.h` | `[AUTH] BI TU CHOI` (rc 4 hoặc 5), thử lại sau 30 giây, không có dữ liệu | | |
| A3 | Khôi phục | Điền lại token đúng | Kết nối lại, dữ liệu tiếp tục | | |
| A4 | Kiểm tra không lộ bí mật | Tìm token trong mã và log | Không có token trong mã commit; log chỉ in "***" | | |

### B. Lệnh JSON (Bài 2)

| # | Kịch bản | Cách làm | Kết quả mong đợi | Thực tế | Đề xuất |
|---|---|---|---|---|---|
| B1 | Lệnh đúng | `setMode MANUAL` rồi `control fan ON` | `ok:true`, quạt bật | | |
| B2 | JSON lỗi cú pháp | `raw {"method":` | `INVALID_JSON`, trạng thái giữ nguyên | | |
| B3 | Thiếu trường | Bỏ `device_id`, `action` | `MISSING_DEVICE_ID`, `MISSING_ACTION` | | |
| B4 | Sai mã thiết bị | `device_id = ESP32_99` | `WRONG_DEVICE_ID` | | |
| B5 | Sai giá trị và kiểu | `action = TOGGLE`, `mode = TURBO`, `action = true` | `BAD_ACTION`, `BAD_MODE`, `BAD_TYPE_ACTION` | | |
| B6 | Lệnh tay khi AUTO | `control` lúc đang AUTO | `REJECTED_AUTO_MODE`, đầu ra không đổi | | |
| B7 | Phản hồi lỗi lên Platform | Xem telemetry sau B2–B6 | `cmd_status = REJECTED`, `cmd_error` đúng; `rejected_commands` tăng | | |

### C. Kết nối và độ tin cậy (Bài 3)

| # | Kịch bản | Cách làm | Kết quả mong đợi | Thực tế | Đề xuất |
|---|---|---|---|---|---|
| C1 | Heartbeat | Quan sát 1 phút | `heartbeat` mỗi 10 giây | | |
| C2 | Mất Wi-Fi | `wifi off`, đợi hơn 30 giây | Dashboard chuyển OFFLINE/STALE, không còn báo ONLINE | | |
| C3 | Điều khiển cục bộ khi mất mạng | Đang mất mạng: `t 36` rồi `t 28`, `l 200` | Quạt và đèn vẫn đổi theo luật Auto | | |
| C4 | Kết nối lại, đồng bộ | `wifi on` | Tự kết nối, heartbeat ONLINE, Dashboard khớp trạng thái thực tế, `reconnects` tăng | | |
| C5 | Mất Broker | `mqtt off` rồi `mqtt on` | Tương tự C3 và C4 | | |

### D. Dữ liệu cảm biến lỗi (Bài 4)

| # | Kịch bản | Cách làm | Kết quả mong đợi | Thực tế | Đề xuất |
|---|---|---|---|---|---|
| D1 | NaN | `t nan` | Quạt và đèn OFF, `SENSOR_ERROR`, không có khóa `temperature` | | |
| D2 | Ngoài miền | `h 101`, `h -1`, `l 1001`, `t 81` | Tương tự D1, báo đúng cảm biến lỗi | | |
| D3 | Lỗi lặp | Giữ lỗi nhiều chu kỳ | Telemetry không báo trùng ồ ạt (cảnh báo do Rule Chain Bài 4 chống lặp) | | |
| D4 | Khôi phục | `sim` | Về `sensor_status = OK`, luật Auto chạy lại | | |
| D5 | Lỗi lúc mất mạng | `wifi off` rồi `t nan` | Vẫn về trạng thái an toàn; khi nối lại báo `SENSOR_ERROR` | | |
| D6 | MANUAL khi cảm biến lỗi | `setMode MANUAL`, `control fan ON`, `t nan` | Đầu ra giữ theo lệnh tay, vẫn báo lỗi | | |

## Đề xuất cải tiến (từ thiết kế, cần kiểm chứng bằng kết quả)

- **Chống phát lại lệnh:** thêm `req_id` hoặc timestamp vào lệnh và từ chối lệnh cũ; hiện lệnh hợp lệ được chấp nhận mỗi lần gửi.
- **Phân quyền ở Platform:** việc kiểm tra `device_id` trong thiết bị không thay thế phân quyền (Bài 1 về nhà), cần cả hai lớp.
- **Giới hạn tốc độ lệnh:** từ chối khi nhận quá nhiều lệnh liên tiếp để tránh flood.
- **Mã hóa đường truyền:** chuyển sang cổng 8883/TLS (`lab11/thvn/bai3`); cổng 1883 hiện gửi token dạng văn bản thuần.
- **Giữ dữ liệu khi mất mạng:** bộ đệm offline (`lab11/thvn/bai2`) để không mất lịch sử.
- **Failsafe MANUAL:** nếu mất mạng lâu và đang MANUAL, cân nhắc quay về AUTO hoặc trạng thái an toàn.
- **Heartbeat và LWT:** LWT không đảm bảo tức thời; luôn kết hợp timeout 30 giây trên Platform.

## Cấu trúc

- `src/main.cpp`, `include/config.h`, `include/sensor_logic.h`, `include/secrets.example.h`
- `security_tests.py`: kiểm thử xác thực và lệnh.
- `diagram.json`, `wokwi.toml`, `platformio.ini`.

## Ghi chú

- Chưa build hay chạy thử; các bảng kết quả cần điền sau khi kiểm thử, kèm ảnh chụp Serial, Dashboard và Alarms.
- Không đính kèm `include/secrets.h`, `security_results.csv` khi nộp bài.
