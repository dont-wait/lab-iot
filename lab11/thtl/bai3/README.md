# Bài 3: Giám sát trạng thái Online/Offline

## Mục tiêu

ESP32 gửi heartbeat định kỳ 10 giây; Dashboard không giữ trạng thái ONLINE vô thời hạn khi thiết bị ngừng gửi dữ liệu. Firmware dùng MQTT Last Will and Testament (LWT) để Broker phát bản tin OFFLINE khi phát hiện client mất kết nối.

## Cấu hình và chạy Wokwi

1. Mở thư mục này bằng Wokwi/PlatformIO, build và chạy:

   ```sh
   pio run
   ```

2. Trên Serial Monitor (115200 baud), kiểm tra log `Ket noi Broker thanh cong` và heartbeat `ONLINE` mỗi 10 giây.

Wokwi Wi-Fi thường dùng `Wokwi-GUEST`, mật khẩu rỗng. Không cần thiết bị thật hoặc Access Token để biên dịch. `config.h` mặc định dùng Broker ThingsBoard; nếu Platform/Broker yêu cầu xác thực, cần cấu hình thông tin do Platform cấp (có thể đặt trong `secrets.h`). Mô phỏng chỉ kết nối thành công khi Broker chấp nhận cấu hình xác thực đó.

## Nội dung MQTT

- Topic telemetry ThingsBoard: `v1/devices/me/telemetry`.
- Khi MQTT kết nối thành công, firmware gửi ngay:

  ```json
  {"device_id":"ESP32_01","status":"ONLINE","heartbeat":true}
  ```

- Sau đó gửi lại mỗi 10 giây.
- MQTT CONNECT đăng ký LWT QoS 1, retain false, cùng topic với payload `status: OFFLINE`. Broker gửi LWT khi phát hiện mất kết nối bất ngờ; LWT không phải thông báo tức thời khi Wi-Fi vừa rớt.
- Khi thiết bị kết nối lại, heartbeat ONLINE mới được gửi ngay. Dữ liệu telemetry cũ không bị xóa, nên cần dùng tuổi dữ liệu để quyết định trạng thái hiện tại.

## Cấu hình ThingsBoard: timeout 30 giây

Trên ThingsBoard, mở **Device profiles**, chọn profile của `ESP32_01`, rồi đặt **Device state / Inactivity timeout** thành `30 seconds` (tên mục có thể khác đôi chút giữa các phiên bản). Lưu profile và bảo đảm thiết bị dùng profile này. Đây là cơ chế nền tảng phát hiện thiết bị không hoạt động, kể cả khi không có LWT; LWT là đường cập nhật OFFLINE bổ sung khi Broker hỗ trợ.

Nếu phiên bản/gói ThingsBoard đang dùng không có inactivity timeout hoặc không hỗ trợ LWT, không thể chỉ tạo một rule xử lý khi nhận telemetry để phát hiện im lặng: rule đó không được kích hoạt nếu không có message. Khi ấy cần dùng Device State/Inactivity event hoặc một scheduler/timer của nền tảng để phát trạng thái OFFLINE sau 30 giây.

## Dashboard

Tạo widget telemetry cho khóa `status` và hiển thị thời điểm nhận dữ liệu gần nhất (Last update time). Trong widget, bật hiển thị thời gian tương đối hoặc cấu hình stale/timeout sau 30 giây nếu loại widget có tùy chọn này.

- Chỉ coi thiết bị ONLINE khi heartbeat gần nhất có `status=ONLINE` **và** tuổi dữ liệu nhỏ hơn 30 giây.
- Khi quá 30 giây không có heartbeat, hiển thị OFFLINE/STALE; không hiển thị ONLINE chỉ vì giá trị telemetry cuối cùng vẫn là `ONLINE`.
- Có thể hiển thị khóa `heartbeat` để lọc các bản tin heartbeat khỏi telemetry khác.

## Kiểm thử

| Kịch bản | Thao tác | Kết quả mong đợi |
|---|---|---|
| Kết nối bình thường | Chạy mô phỏng | ONLINE xuất hiện; `last update` tiến triển khoảng 10 giây/lần |
| Mất mạng | Tắt Wi-Fi trong lúc chạy hoặc ngắt mô phỏng đột ngột | Khi Broker phát hiện disconnect, LWT OFFLINE được ghi nhận; nếu LWT không tới, Device State/Inactivity chuyển OFFLINE sau tối đa khoảng 30 giây |
| Kết nối lại | Bật Wi-Fi/chạy lại mô phỏng | Firmware gửi ONLINE ngay sau MQTT CONNECT; heartbeat tiếp tục mỗi 10 giây |
| Chống dữ liệu cũ | Để thiết bị mất kết nối quá 30 giây | Dashboard không còn báo ONLINE dù telemetry cuối cùng vẫn được lưu |

Khi chỉ bấm Stop trong Wokwi, Broker có thể nhận FIN ngay và phát LWT nhanh; khi mất Wi-Fi thực tế, thời gian phát LWT phụ thuộc vào lúc Broker phát hiện mất kết nối. Mốc 30 giây của Dashboard là ngưỡng inactivity, không phải cam kết LWT chính xác.
