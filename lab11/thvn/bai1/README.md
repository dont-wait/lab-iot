# Bài 1: Phân quyền giám sát và điều khiển thiết bị IoT

## Tổng quan

Hệ thống mô phỏng một **IoT Platform + Broker ACL** chạy hoàn toàn bằng thư viện chuẩn Python 3 (không cần cài thêm thư viện ngoài hay môi trường phụ trợ).

Quyền truy cập được kiểm tra ở **cả hai lớp phía backend (Platform RBAC + Broker ACL)**, không chỉ ẩn nút điều khiển trên Dashboard:
- **Platform RBAC (`IoTPlatform._require_permission`)**: kiểm tra vai trò của tài khoản từ session token trước khi xử lý API.
- **Broker ACL (`BrokerACL`)**: kiểm tra quyền `SUBSCRIBE` / `PUBLISH` theo topic (`devices/+/telemetry`, `devices/+/control`).

## Vai trò và tài khoản thực hành

| Tài khoản | Mật khẩu | Vai trò | Quyền Platform | Quyền Broker ACL |
|---|---|---|---|---|
| `admin` | `admin123` | `admin` (Quản trị) | `telemetry:read`, `device:control`, `audit:read` | Subscribe telemetry & Publish `devices/+/control` |
| `viewer` | `viewer123` | `viewer` (Chỉ giám sát) | `telemetry:read`, `audit:read` | Chỉ Subscribe telemetry; **bị từ chối** Publish `devices/+/control` |

## Cách chạy (không cần cài đặt thêm)

### 1. Chạy Web Dashboard & API Server

```bash
cd lab11/thvn/bai1
python server.py
```

Mở trình duyệt tại `http://127.0.0.1:8080`:
- Đăng nhập bằng tài khoản `admin` (`admin123`) để giám sát và điều khiển LED/Quạt.
- Đăng nhập bằng tài khoản `viewer` (`viewer123`) để giám sát telemetry, sau đó bấm nút **"Kiểm thử bỏ qua UI (POST /api/devices/ESP32_01/control)"** để xác nhận backend trả về `HTTP 403` và ghi nhận `DENIED` vào Audit Log.

### 2. Chạy kiểm thử tự động

```bash
cd lab11/thvn/bai1
python test_rbac.py
```

## Kết quả kiểm thử đã xác nhận

| Kịch bản | Tài khoản | Kết quả mong đợi | Kết quả thực tế |
|---|---|---|---|
| Kiểm tra Broker ACL theo topic | `admin` / `viewer` | `admin` publish được; `viewer` bị chặn | Đạt (`ok`) |
| Truy cập API không có token | Chưa đăng nhập | HTTP `401 Unauthorized` | Đạt (`ok`) |
| Giám sát & gửi lệnh điều khiển | `admin` | HTTP `200 OK`, cập nhật LED/Quạt | Đạt (`ok`) |
| Giám sát telemetry | `viewer` | HTTP `200 OK`, đọc được nhiệt độ/độ ẩm | Đạt (`ok`) |
| Gửi lệnh điều khiển trực tiếp API | `viewer` | HTTP `403 Forbidden`, trạng thái không đổi, ghi Audit Log `DENIED` | Đạt (`ok`) |

## Cấu trúc thư mục

- `rbac_core.py`: Logic xác thực PBKDF2, Platform RBAC, Broker ACL, mô phỏng thiết bị `ESP32_01` và Audit Log.
- `server.py`: HTTP Server + Dashboard HTML/CSS/JS tích hợp sẵn.
- `test_rbac.py`: Bộ kiểm thử tự động (`unittest`) xác nhận phân quyền hoạt động đúng.
