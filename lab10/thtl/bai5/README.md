# Bài 5: Kiểm thử toàn diện hệ thống IoT (End-to-End Testing)

## Mục tiêu

Đánh giá khả năng vận hành và độ tin cậy của hệ thống tích hợp: tích hợp Bài 1–4, mô phỏng sự cố mạng, kiểm tra tự khôi phục, và đo thời gian phản hồi từ App đến thiết bị.

## Thành phần

| Tệp | Công dụng |
|---|---|
| `ESP32_Bai5_E2E.ino` | Firmware tổng hợp: telemetry, luật tự động, Manual/Auto, RPC, tự kết nối lại, bộ đệm offline, lệnh Serial để mô phỏng sự cố |
| `do_latency_rpc.py` | Gửi chuỗi lệnh `setFan` qua ThingsBoard REST (two-way RPC), đo RTT, ghi CSV |
| `requirements.txt` | `requests`, `ruff` (kiểm tra mã Python) |
| `ruff.toml` | Cấu hình ruff |

## Yêu cầu và cách đáp ứng

| # | Yêu cầu của đề | Trong mã nguồn |
|---|---|---|
| 1 | Tích hợp chức năng Bài 1–4: gửi dữ liệu, nhận lệnh, phản hồi trạng thái, chuyển chế độ, cảnh báo | Telemetry mỗi 5 giây (Bài 1), luật có trễ (Bài 2), `setMode` và từ chối lệnh tay ở AUTO (Bài 3). Cảnh báo dùng Rule Chain của Bài 4 trên telemetry `temperature` |
| 2 | Mô phỏng mất Wi-Fi hoặc MQTT Broker; điều khiển tự động cục bộ vẫn hoạt động | Lệnh Serial `wifi off`, `mqtt off`; `runAutoRules()` chạy trong `loop()` bất kể mạng, đếm `auto_actions_offline` |
| 3 | Tự kết nối lại và đồng bộ trạng thái thực tế lên Platform | Backoff Wi-Fi 5→30 giây, MQTT 1→30 giây; khi nối lại gửi attributes, `publishState("resync")` và xả bộ đệm offline |
| 4 | Đo thời gian phản hồi; ghi kết quả; đề xuất tối ưu | `do_latency_rpc.py` (RTT, uplink, downlink); xem các bảng bên dưới |

## Chuẩn bị

Trong `ESP32_Bai5_E2E.ino` thay `WIFI_SSID`, `WIFI_PASS`, `TB_TOKEN` (access token thiết bị) và kiểm tra `MQTT_HOST`. Mặc định `USE_SIMULATION = 1` (nhiệt độ 26→38→26°C chu kỳ 240 giây, ánh sáng 100→700 chu kỳ 180 giây). Đặt `0` để dùng DHT22 và quang trở thật.

| Linh kiện | Chân |
|---|---|
| Đèn (LED) | GPIO26 |
| Quạt (LED/relay) | GPIO27 |
| DHT22 (chế độ thật) | GPIO4 |
| Quang trở (chế độ thật) | GPIO34 |

Thư viện: PubSubClient, ArduinoJson 7, và DHT sensor library nếu dùng cảm biến thật. Với Arduino IDE, thư mục chứa sketch phải trùng tên file (`ESP32_Bai5_E2E/ESP32_Bai5_E2E.ino`). Đừng đưa token và mật khẩu Wi-Fi thật lên Git.

## Lệnh Serial để kiểm thử (115200 baud)

| Lệnh | Tác dụng |
|---|---|
| `t 36.5`, `h 70`, `l 250` | Ghi đè nhiệt độ, độ ẩm, ánh sáng |
| `sim` | Bỏ ghi đè |
| `wifi off` / `wifi on` | Mô phỏng mất / có lại Wi-Fi |
| `mqtt off` / `mqtt on` | Mô phỏng mất / có lại Broker |
| `mode auto` / `mode manual` | Đổi chế độ tại chỗ |
| `fan on|off`, `led on|off` | Điều khiển tay (chỉ ở MANUAL) |
| `status` | In trạng thái |

## Lệnh RPC

| Lệnh | Ví dụ | Ghi chú |
|---|---|---|
| `setMode` | `{"method":"setMode","params":{"device_id":"ESP32_01","mode":"AUTO"}}`, `"params":true` (Switch) | AUTO, MANUAL |
| `setFan`, `setLed` | `{"method":"setFan","params":true}` hoặc `{"state":true,"req_id":1,"ts":...}` | Chỉ ở MANUAL; AUTO trả `REJECTED_AUTO_MODE` |
| `setControl` | `{"method":"setControl","params":{"fan":true,"led":false}}` | Điều khiển cả hai |
| `getMode`, `getFan`, `getLed` | | Trả về giá trị trần cho widget |
| `getState`, `ping` | | Trả về trạng thái |

Phản hồi có `ok`, `error` (`WRONG_DEVICE_ID`, `BAD_MODE`, `BAD_PARAM`, `UNKNOWN_METHOD`, `REJECTED_AUTO_MODE`), `mode`, `fan`, `led`, `state_seq`, `proc_us` và `t_dev_recv` (khi đã đồng bộ NTP).

## Đo thời gian phản hồi

~~~bash
cd lab10/thtl/bai5
pip install -r requirements.txt
python do_latency_rpc.py --host https://demo.thingsboard.io --user EMAIL --password PASSWORD \
    --device-id DEVICE_UUID --n 30 --label wifi_normal
~~~

- `--device-id` là UUID của thiết bị trên ThingsBoard (khác `ESP32_01` trong firmware, dùng `--esp-id` cho tên này).
- Script chuyển thiết bị sang MANUAL, gửi `n` lệnh bật/tắt quạt xen kẽ, rồi trả về AUTO.
- Kết quả in ra RTT (min, avg, p50, p95, max), tỉ lệ lỗi/timeout, uplink và downlink ước lượng; ghi nối vào `latency_results.csv` theo `--label`.
- Uplink/downlink chỉ đáng tin khi đồng hồ PC và ESP32 đều đồng bộ NTP.
- Chạy lại với các nhãn khác nhau (ví dụ `wifi_normal`, `wifi_weak`, `after_reconnect`) để so sánh.
- Không đưa mật khẩu ThingsBoard vào lịch sử lệnh dùng chung.

## Bảng kiểm thử (điền kết quả sau khi chạy)

| # | Kịch bản | Cách thực hiện | Kết quả mong đợi | Thực tế |
|---|---|---|---|---|
| 1 | Tích hợp cơ bản | Chạy bình thường 2 phút | Telemetry đều mỗi 5 giây, Dashboard cập nhật | |
| 2 | Luật tự động | `t 36` rồi `t 29`; `l 250` rồi `l 600` | Quạt bật rồi tắt; đèn bật rồi tắt | |
| 3 | Chuyển chế độ | `setMode` MANUAL rồi AUTO | Dashboard hiện đúng chế độ | |
| 4 | Từ chối ở AUTO | AUTO, gửi `setFan` | `REJECTED_AUTO_MODE`, thiết bị không đổi | |
| 5 | Cảnh báo | `t 33` rồi `t 37` | Alarm Warning rồi Critical (Rule Chain Bài 4) | |
| 6 | Mất Wi-Fi | `wifi off`, đổi `t 36`, đợi 1 phút | Quạt vẫn bật theo luật cục bộ; `[MQTT] Lost` | |
| 7 | Mất Broker | `mqtt off`, đổi nhiệt độ | Luật vẫn chạy; telemetry được đệm | |
| 8 | Khôi phục | `wifi on` / `mqtt on` | Tự nối lại (backoff), `resync`, xả bộ đệm, `reconnect_count` tăng | |
| 9 | Đồng bộ trạng thái | Sau khi nối lại, so sánh Dashboard với thiết bị | Dashboard khớp trạng thái thật (`state_seq`) | |
| 10 | Đo phản hồi | `do_latency_rpc.py --n 30` | RTT và tỉ lệ lỗi theo bảng dưới | |

### Kết quả đo phản hồi

| Kịch bản (`--label`) | Số lệnh | Lỗi/timeout | RTT avg (ms) | RTT p95 (ms) | Uplink avg (ms) | Downlink avg (ms) |
|---|---|---|---|---|---|---|
| wifi_normal | | | | | | |
| wifi_weak | | | | | | |
| after_reconnect | | | | | | |

## Đề xuất tối ưu (rút ra từ mã nguồn, cần kiểm chứng bằng số liệu đo)

- Giảm `mqtt.connect()` chặn tối đa 2 giây khi Broker không phản hồi: đã đặt `setSocketTimeout(2)`; có thể chuyển sang tác vụ riêng nếu cần luật thời gian thực nghiêm ngặt.
- Tăng `OFFLINE_BUF_SIZE` hoặc lưu bộ đệm vào flash nếu cần giữ dữ liệu khi mất điện hoặc offline quá 5 phút (hiện chỉ có RAM, đầy thì ghi đè mẫu cũ).
- Bật `OFFLINE_FAILSAFE_AUTO` để thiết bị tự về AUTO khi đang MANUAL mà mất kết nối lâu.
- Tăng `setKeepAlive` hoặc giảm tần suất publish nếu mạng yếu; ngược lại giảm `TELEMETRY_INTERVAL` nếu cần dashboard mượt hơn.
- Dùng MQTT QoS 1 cho lệnh quan trọng (đã subscribe QoS 1 với RPC).
- Trong Bài 4, chỉ gửi cảnh báo khi đổi mức để tránh spam khi mạng nối lại và xả dữ liệu đệm.

## Ghi chú

- Chưa chạy thử; các bảng kết quả cần điền sau khi kiểm thử thực tế, kèm ảnh chụp Dashboard, Serial và Alarms.
- Dữ liệu đệm được gửi lại kèm `ts` gốc và trường `offline: true`, nên có thể làm biểu đồ lịch sử hiện các điểm bù.
