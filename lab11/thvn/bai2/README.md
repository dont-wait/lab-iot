# Bài 2 (về nhà): Lưu đệm và gửi lại dữ liệu khi mất kết nối (Offline Buffering)

## Yêu cầu và cách đáp ứng

| # | Yêu cầu của đề | Cách làm |
|---|---|---|
| 1 | Bộ đệm tối đa 20 bản ghi trong RAM, có timestamp (nếu đã đồng bộ giờ) hoặc số thứ tự | `offline::RingBuffer<20>` (`include/offline_buffer.h`); mỗi bản ghi có `seq` luôn có, `ts` (epoch ms) khi đã đồng bộ NTP |
| 2 | Mất MQTT vẫn đọc cảm biến và lưu; đầy thì loại bản ghi cũ nhất | `sampleOnce()` chạy mỗi 5 giây; `push()` loại bản ghi cũ nhất khi đầy, đếm `buf_dropped` |
| 3 | Khi nối lại, gửi theo thứ tự và đánh dấu dữ liệu lịch sử để không kích hoạt điều khiển/cảnh báo thời gian thực | Gửi cũ → mới, mỗi lần tối đa 5 bản ghi; lưu với `history: true` và đi thẳng vào Save Timeseries, không qua nhánh cảnh báo/điều khiển |
| 4 | Chỉ xóa sau khi có xác nhận ở mức ứng dụng | Gửi bằng RPC `uploadHistory`; chỉ `acknowledge(seq)` khi Platform trả `{"ack":<seq>}` sau khi đã lưu |
| 5 | Ghi nhận số bản ghi đã gửi, bị loại bỏ, giới hạn khi mất nguồn | Bộ đếm `hist_sent`, `hist_acked`, `buf_dropped` (xem bên dưới); giới hạn ở mục "Giới hạn" |

## Luồng hoạt động

~~~text
Online : đọc cảm biến ──► telemetry trực tiếp (history=false)
Offline: đọc cảm biến ──► RingBuffer<20>  (đầy: loại bản ghi cũ nhất, buf_dropped++)

Nối lại: RingBuffer (cũ → mới, tối đa 5 bản ghi/lần)
   ──RPC uploadHistory──► ThingsBoard Rule Chain: giải gói → Save Timeseries (history=true)
   ◄──────── {"ack": seq cuối, "count": n} (chỉ khi lưu thành công)
   chỉ lúc này mới xóa các bản ghi có seq ≤ ack khỏi bộ đệm
Không có ack sau 10 giây ──► giữ nguyên, gửi lại
~~~

Vì sao dùng RPC do thiết bị khởi tạo: MQTT QoS 1 chỉ xác nhận Broker đã nhận, chưa chắc dữ liệu đã được lưu; phản hồi RPC do Rule Chain tạo sau khi lưu thành công là xác nhận ở mức ứng dụng.

## Giao thức

Yêu cầu (thiết bị → Platform), topic `v1/devices/me/rpc/request/<id>`:

~~~json
{"method":"uploadHistory","params":{"device_id":"ESP32_01","records":[
  {"seq":12,"ts":1733270000000,"age_ms":52000,"temperature":28.5,"humidity":60.1,"light":512},
  {"seq":13,"age_ms":47000,"temperature":28.6,"humidity":60.0,"light":508}]}}
~~~

- `ts` có khi thiết bị đã đồng bộ NTP. Nếu chưa, bản ghi chỉ có `seq` và `age_ms` (tuổi tại lúc gửi); Platform tính `ts = giờ nhận − age_ms`.

Phản hồi (Platform → thiết bị), topic `v1/devices/me/rpc/response/<id>`: `{"ack":13,"count":2}`. Thiết bị chỉ chấp nhận khi `id` khớp yêu cầu đang chờ.

Dữ liệu lưu trên Platform: các khóa `temperature`, `humidity`, `light`, kèm `history = true` và `seq`; dữ liệu trực tiếp có `history = false`. Biểu đồ vẽ các điểm lịch sử đúng thời điểm thu thập.

## Cấu hình Platform (ThingsBoard)

1. **Rule chains → Import rule chain**, chọn `rule_chain_offline_history_export.json` (chain `Offline_History_Upload_Lab11`) và lưu.
2. Mở **Root Rule Chain**, thêm node **Rule chain** trỏ tới chain vừa import, nối từ **Message Type Switch** bằng quan hệ `RPC Request from Device`. Lưu.
3. Chain này chỉ lưu dữ liệu lịch sử rồi trả ack; dữ liệu trực tiếp vẫn đi theo đường cũ nên cảnh báo/điều khiển (Rule Chain Lab 10/11 Bài 4) **không** bị kích hoạt bởi dữ liệu lịch sử.
4. Nếu đã có rule nào đang trả lời RPC từ thiết bị (ví dụ mặc định của Root), kiểm tra không trả lời trùng cho `uploadHistory`.
5. Chưa cấu hình chain thì thiết bị không nhận ack: bản ghi **không bị xóa**, và gửi lại sau mỗi 10 giây (đúng thiết kế "không xác nhận thì không xóa").

## Cấu hình thiết bị

~~~bash
cd lab11/thvn/bai2
cp include/secrets.example.h include/secrets.h   # điền Wi-Fi và token (không commit)
~~~

Lệnh Serial (115200 baud): `mqtt off` / `mqtt on`, `wifi off` / `wifi on`, `t <số>` (ghi đè nhiệt độ, `t off` để bỏ), `fill <n>` (tạo nhanh n bản ghi giả để thử tràn bộ đệm), `status`.

## Kiểm thử

Kiểm thử logic bộ đệm trên máy tính (không cần ESP32):

~~~bash
cd lab11/thvn/bai2/tests
g++ -std=c++17 -I../include test_offline_buffer.cpp -o test && ./test
~~~

Kiểm thử trên hệ thống (điền kết quả sau khi chạy):

| # | Kịch bản | Cách làm | Kết quả mong đợi | Thực tế |
|---|---|---|---|---|
| 1 | Online bình thường | Chạy 1 phút | Telemetry `history=false` mỗi 5 giây, bộ đệm trống | |
| 2 | Mất MQTT, ít dữ liệu | `mqtt off`, đợi 30 giây | Bộ đệm tăng khoảng 6 bản ghi, Serial in `[BUFFER] Luu seq=...` | |
| 3 | Nối lại, gửi đúng thứ tự | `mqtt on` | `[UPLOAD]` rồi `[ACK]`, biểu đồ có điểm lịch sử đúng thời điểm, `buf_count` về 0 | |
| 4 | Dữ liệu lịch sử không kích hoạt cảnh báo | Đặt `t 40` lúc offline rồi nối lại | Dữ liệu 40°C được lưu `history=true` nhưng không tạo Alarm/lệnh điều khiển | |
| 5 | Tràn bộ đệm | `mqtt off`, `fill 30` | Chỉ giữ 20 bản ghi mới nhất, `buf_dropped = 10` | |
| 6 | Gửi lô và ack từng phần | Sau kịch bản 5, `mqtt on` | 4 lô × 5 bản ghi, mỗi lô ack rồi mới xóa | |
| 7 | Không có ack | Tắt chain trên Platform rồi `mqtt on` | Bản ghi giữ nguyên, `upload_timeouts` tăng, gửi lại | |
| 8 | Mất kết nối giữa lúc gửi | Ngắt mạng ngay sau `[UPLOAD]` | Chưa có ack nên không xóa; nối lại gửi lại, không mất bản ghi | |
| 9 | Mất nguồn khi còn dữ liệu | Reset ESP32 khi `buf_count > 0` | Dữ liệu chưa gửi mất, `seq` bắt đầu lại từ 1 (giới hạn của RAM) | |

### Bảng ghi nhận

| Chỉ số | Giá trị | Nguồn |
|---|---|---|
| Số bản ghi đã gửi (kể cả gửi lại) | | `hist_sent` |
| Số bản ghi được xác nhận và xóa | | `hist_acked` |
| Số bản ghi bị loại do đầy | | `buf_dropped` |
| Số lần hết hạn chờ ack | | `upload_timeouts` |

## Giới hạn

- **Mất nguồn là mất dữ liệu chưa gửi:** bộ đệm nằm trong RAM; khởi động lại thì trống và `seq` bắt đầu lại. Lưu vào flash/NVS hoặc LittleFS sẽ giải quyết, nhưng cần quản lý hao mòn flash (không nằm trong yêu cầu).
- **Dung lượng:** 20 bản ghi, mỗi 5 giây một bản ghi nên chỉ phủ khoảng 100 giây mất kết nối. Mất lâu hơn thì mất các bản ghi cũ nhất. Mỗi bản ghi chiếm khoảng 40 byte, tổng khoảng 800 byte RAM.
- **Mất xác nhận, gửi lại:** nếu ack bị mất sau khi Platform đã lưu, thiết bị gửi lại lô đó. Khi bản ghi có `ts` thì Save Timeseries ghi đè cùng thời điểm (không trùng); khi thiết bị chưa có giờ thì thời điểm tính từ `age_ms` có thể lệch vài giây nên có thể có điểm trùng gần nhau.
- **Giờ thiết bị:** khi chưa đồng bộ NTP, dữ liệu lịch sử chỉ có tuổi tương đối; độ chính xác phụ thuộc thiết bị không khởi động lại giữa chừng.
- **Giới hạn kích thước gói:** mỗi lô tối đa 5 bản ghi (vừa bộ đệm MQTT 1024 byte).

## Cấu trúc

- `include/offline_buffer.h`: bộ đệm vòng, không phụ thuộc Arduino.
- `src/main.cpp`: đọc cảm biến, đệm, gửi lô, chờ ack, kết nối lại.
- `rule_chain_offline_history_export.json`: Rule Chain nhận `uploadHistory`, lưu và trả ack.
- `tests/test_offline_buffer.cpp`: kiểm thử bộ đệm trên máy tính.
- `include/config.h`, `include/secrets.example.h`, `diagram.json`, `wokwi.toml`, `platformio.ini`.

## Ghi chú

- Firmware chưa build hay chạy thử; Rule Chain chưa import vào ThingsBoard. Kiểm thử bộ đệm trên máy tính đã chạy đạt.
- Tên trường cấu hình node (đặc biệt `RPC Call Reply` và Save Timeseries) có thể khác giữa phiên bản ThingsBoard; nếu import lỗi, tạo lại node theo mô tả.
