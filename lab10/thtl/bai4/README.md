# Bài 4: Tích hợp cơ chế cảnh báo tự động trên IoT Platform

## Mục tiêu

Kết hợp Rule Engine với hệ thống giám sát: tạo cảnh báo theo mức nhiệt độ, gửi Email hoặc Telegram khi Critical, tránh gửi lặp khi mức không đổi, và Clear Alarm khi nhiệt độ về dưới 28°C.

## Yêu cầu và cách đáp ứng

| # | Yêu cầu của đề | Cách làm trong Rule Chain |
|---|---|---|
| 1 | Tái sử dụng Rule Chain Lab 9 hoặc tạo mới `Smart_Environment_Automation` | Chain mới `Smart_Environment_Alert_Lab10`, dựng trên các node của Lab 9 (`lab9/btvn/bai1`, `bai2`, `bai3`) |
| 2 | Warning khi 30–35°C, Critical khi > 35°C, dưới 30°C không tạo cảnh báo mới | Node `Classify level` (Switch Script); 30 và 35 đều thuộc Warning |
| 3 | Gửi Email hoặc Telegram khi Critical, tránh gửi lặp khi cảnh báo không đổi | Chỉ gửi ở nhánh `Critical New` (mức đổi sang Critical). Mức hiện tại lưu ở server attribute `alertLevel` |
| 4 | Clear Alarm khi nhiệt độ < 28°C, kiểm tra lịch sử cảnh báo trên Dashboard | Node `Clear Alarm`; xem lịch sử bằng widget Alarm table |

## Luồng xử lý

~~~mermaid
flowchart TD
    A[Message Type Switch] -->|Post telemetry| S[Save Timeseries]
    A -->|Post telemetry| V{temperature là số?}
    V -->|True| G[Get last alertLevel]
    G --> C{Classify level}
    C -->|Critical New| K[Keep temperature] --> CA[Create CRITICAL Alarm]
    CA -->|Created / Updated| SC[Set + Save alertLevel = CRITICAL]
    SC --> E[To Email → Send Email]
    SC --> T[Build Telegram → REST API Call]
    C -->|Warning New| WA[Create WARNING Alarm] --> SW[Set + Save alertLevel = WARNING]
    C -->|Clear| CL[Clear Alarm]
    CL -->|Cleared| SN[Set + Save alertLevel = NORMAL] --> EM[Email xác nhận ổn định]
    CL -->|False| SS[Set + Save NORMAL, không gửi]
    C -->|No Change| L[Log No Change]
~~~

## Quy tắc phân loại

Mức mới được so với `alertLevel` đã lưu (mặc định `NORMAL`). Chỉ khi **mức đổi** thì mới đi vào nhánh xử lý.

| Nhiệt độ T | Mức mới | Ghi chú |
|---|---|---|
| T > 35 | CRITICAL | Gửi Email/Telegram một lần khi vừa chuyển sang Critical |
| 30 ≤ T ≤ 35 | WARNING | Tạo hoặc cập nhật Alarm, không gửi |
| 28 ≤ T < 30 | giữ nguyên | Vùng đệm (hysteresis), chống nháy |
| T < 28 | NORMAL | Clear Alarm và gửi email xác nhận (nếu trước đó có Alarm) |

Tất cả các nhánh dùng chung một loại Alarm `Lab10TemperatureAlert` nên Warning ↔ Critical chỉ cập nhật mức độ của cùng một Alarm.

Khác với Lab 9 bài 1 (gửi email ở **mỗi** bản tin Critical), chain này chỉ gửi khi vừa vào Critical; nhiệt độ ở Critical nhiều bản tin liên tiếp chỉ gửi đúng một lần.

## Tệp trong bài

| Tệp | Công dụng |
|---|---|
| [rule_chain_lab10_bai4_export.json](rule_chain_lab10_bai4_export.json) | Rule Chain để import vào ThingsBoard (25 node) |
| [send_telemetry.py](send_telemetry.py) | Gửi chuỗi nhiệt độ kiểm thử, in hành động mong đợi; hỗ trợ `--dry-run` |

## Thiết lập trên ThingsBoard

1. **Rule chains → + → Import rule chain**, chọn `rule_chain_lab10_bai4_export.json`, rồi lưu.
2. Mở **Root Rule Chain**, thêm node **Rule chain** trỏ tới chain vừa import, nối từ **Message Type Switch** bằng quan hệ `Post telemetry`. Lưu.
   - Nếu Root đã có Save Timeseries riêng, chỉ giữ một đường lưu để tránh ghi lặp.
   - Gỡ đường dẫn tới các chain Lab 9 có tạo Alarm/email để không bị gửi trùng.
3. **Email:** mở `To Email - Critical` và `To Email - Cleared`, thay `sender@example.com` và `recipient@example.com`. Cấu hình SMTP hệ thống (hoặc SMTP riêng trong node `Send Email`).
4. **Telegram (tùy chọn):** thay `<BOT_TOKEN>` trong node `Send Telegram` và `<CHAT_ID>` trong `Build Telegram Message` (cách lấy xem `lab9/btvn/bai2`). Chỉ dùng một kênh thì xóa nhánh kia.
5. Kiểm tra từng node đã bật Debug (xem Events của node).
6. Dashboard: thêm widget **Alarm table** cho thiết bị để xem lịch sử cảnh báo (kể cả Cleared); có thể thêm widget Value hiển thị server attribute `alertLevel`.

Chain dùng node `Originator attributes` (`serverAttributeNames = alertLevel`) và `Save Attributes` (`SERVER_SCOPE`). Nếu phiên bản ThingsBoard khác làm một node không import được, tạo lại node đó thủ công theo mô tả trên.

## Kiểm thử

~~~bash
cd lab10/thtl/bai4
python send_telemetry.py --dry-run
python send_telemetry.py --url https://demo.thingsboard.io --token YOUR_DEVICE_ACCESS_TOKEN
~~~

Hoặc để thiết bị thật/Wokwi (Bài 1) gửi nhiệt độ và đổi giá trị trên cảm biến DHT22.

| Bước | T (°C) | Hành động mong đợi | Kết quả thực tế |
|---|---|---|---|
| 1 | 25 | No Change | |
| 2 | 31 | Warning New: tạo Alarm WARNING, không gửi | |
| 3 | 33 | No Change | |
| 4 | 36 | Critical New: Alarm lên CRITICAL, gửi Email/Telegram một lần | |
| 5 | 38 | No Change: không gửi lại | |
| 6 | 34 | Warning New: Alarm xuống WARNING, không gửi | |
| 7 | 29 | No Change (vùng đệm), Alarm giữ nguyên | |
| 8 | 27 | Clear: Alarm → CLEARED, gửi email xác nhận | |
| 9 | 25 | No Change: không gửi thêm | |

## Ghi chú

- Chưa import vào ThingsBoard và chưa chạy thử; cột "Kết quả thực tế" cần điền sau khi kiểm tra.
- `send_telemetry.py --dry-run` chỉ in kịch bản; logic phân loại trong script là bản Python của đoạn Switch Script, dùng để đối chiếu.
- Không đưa token Telegram, token thiết bị hay mật khẩu SMTP lên Git.
