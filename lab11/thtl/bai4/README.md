# Bài 4: Kiểm soát dữ liệu cảm biến bất thường

ESP32 đọc DHT22 và LDR, **kiểm tra dữ liệu trước khi chạy Auto**. Một cảm biến lỗi thì tắt cả hai LED mô phỏng quạt và đèn, gửi `sensor_status = SENSOR_ERROR` lên ThingsBoard. Khi cả ba giá trị hợp lệ trở lại, Auto tiếp tục hoạt động và Alarm được clear.

## 1. Phần tận dụng và cách đáp ứng đề

- `lab11/thtl/bai1`: cấu hình ESP32, MQTT, DHT22, LDR và tách thông tin xác thực.
- `lab10/thtl/bai2`: sơ đồ hai LED GPIO18/GPIO19 và luật Auto có vùng trễ.
- `lab10/thtl/bai4`: định dạng import Rule Chain, các node Create/Clear Alarm và script gửi telemetry bằng thư viện chuẩn Python.
- `lab9/btvn/bai2`: mẫu REST API Call gửi Telegram, dùng tùy chọn.

| Yêu cầu | Cách thực hiện |
|---|---|
| Kiểm tra miền hợp lệ trước điều khiển | `include/sensor_logic.h`: kiểm tra cả ba giá trị trước mọi luật Auto |
| NaN, độ ẩm sai, ánh sáng ngoài miền | Loại cả NaN, ±Infinity và số ngoài khoảng; server còn loại sai kiểu, null và thiếu khóa |
| Đưa thiết bị về trạng thái an toàn | Bất kỳ cảm biến lỗi → `fan=false`, `led=false`, GPIO18/GPIO19 LOW |
| SENSOR_ERROR và cảnh báo không lặp | Trạng thái gửi ngay khi thay đổi; một Alarm đang hoạt động cho mỗi đợt lỗi; thông báo chỉ qua nhánh `Created` |
| Giả lập lỗi và khôi phục | Lệnh Serial `0`–`9`, `d` chạy tự động; có Python nếu chưa có board |

## 2. Miền hợp lệ và luật điều khiển

| Giá trị | Miền hợp lệ, gồm cả hai đầu mút | Ý nghĩa |
|---|---|---|
| `temperature` | −40…80 °C | Miền đo DHT22 |
| `humidity` | 0…100 %RH | Độ ẩm tương đối |
| `light` | 0…1000 | Thang ADC chuẩn hóa của bài, **không phải lux** |

Miền nhiệt độ tham khảo [thông số DHT22 của Adafruit](https://www.adafruit.com/product/385). Ánh sáng được quy đổi từ ADC 12 bit: `map(raw, 0, 4095, 0, 1000)`. Module LDR Wokwi cho điện áp nhỏ hơn khi sáng hơn, nên mặc định `LIGHT_INVERT=true`; xem [tài liệu module LDR](https://docs.wokwi.com/parts/wokwi-photoresistor-sensor).

Đổi miền cảm biến trong `include/sensor_logic.h`; nếu đổi, cập nhật cả `validate_telemetry.js` và `LIMITS` trong `send_telemetry.py`, rồi chạy `python build_rule_chain.py` để tạo lại file import.

Khi tất cả cảm biến hợp lệ:

- Quạt: nhiệt độ **>35°C** → ON; **<30°C** → OFF; khoảng 30–35°C giữ trạng thái.
- Đèn: ánh sáng **<300** → ON; **>500** → OFF; khoảng 300–500 giữ trạng thái.

Khi lỗi, cả hai đầu ra về OFF. Sau khôi phục, luật được tính lại từ OFF: nếu mẫu mới nằm trong vùng đệm thì giữ OFF, nếu vượt ngưỡng bật thì bật lại. Không sử dụng mẫu tốt cũ để tiếp tục điều khiển trong thời gian lỗi.

NaN/Infinity không phải số hợp lệ trong JSON. Firmware bỏ khóa cảm biến lỗi, gửi cờ `<sensor>_valid=false` và trạng thái lỗi. Các cảm biến còn tốt vẫn được lưu để quan sát. Ví dụ lỗi nhiệt độ:

```json
{
  "humidity": 60,
  "light": 200,
  "temperature_valid": false,
  "humidity_valid": true,
  "light_valid": true,
  "sensor_status": "SENSOR_ERROR",
  "sensor_error": "temperature",
  "fan": false,
  "led": false
}
```

## 3. Chạy ESP32 / Wokwi

Mạch đã có trong `diagram.json`:

| Linh kiện | Chân ESP32 |
|---|---|
| DHT22 SDA | GPIO15 |
| LDR AO | GPIO34 |
| LED xanh mô phỏng quạt | GPIO18, qua điện trở 220 Ω về GND |
| LED đỏ mô phỏng đèn | GPIO19, qua điện trở 220 Ω về GND |
| Nguồn DHT22, LDR | 3V3 và GND |

Từ thư mục gốc repository, chạy PowerShell:

```powershell
cd lab11/thtl/bai4
Copy-Item include/secrets.example.h include/secrets.h
```

Điền Access Token của thiết bị vào `MQTT_USERNAME` trong `include/secrets.h`; giữ `MQTT_PASSWORD` rỗng nếu dùng Access Token. Wi-Fi Wokwi mặc định là `Wokwi-GUEST`, mật khẩu rỗng. Nếu đã có `secrets.h` thì sửa trực tiếp, tránh chép đè thông tin đã điền. Tệp này được bỏ qua bởi `.gitignore` của bài.

Sửa `MQTT_HOST` trong `include/config.h` cho đúng server đang dùng, ví dụ `thingsboard.cloud`, `demo.thingsboard.io` hoặc địa chỉ máy chủ của bạn. Sau đó:

```powershell
pio run
```

Trong VS Code có extension Wokwi, mở `diagram.json` và chạy **Wokwi: Start Simulator**. Với board thật, dùng `pio run -t upload` và `pio device monitor` (115200 baud).

Nhập lệnh dưới đây vào Serial Monitor. Chế độ chọn được giữ nguyên cho đến lệnh tiếp theo; bản tin lặp giúp kiểm tra chống spam.

| Lệnh | Mẫu dữ liệu `(T, H, L)` | Kết quả mong đợi |
|---|---|---|
| `0` | Đọc DHT22 + LDR | Kiểm tra và Auto theo cảm biến |
| `1` | `(38, 60, 200)` | OK, cả hai LED ON |
| `2` | `(NaN, 60, 200)` | SENSOR_ERROR, cả hai OFF |
| `3` | `(38, -1, 200)` | SENSOR_ERROR, cả hai OFF |
| `4` | `(38, 101, 200)` | SENSOR_ERROR, cả hai OFF |
| `5` | `(38, 60, -1)` | SENSOR_ERROR, cả hai OFF |
| `6` | `(38, 60, 1001)` | SENSOR_ERROR, cả hai OFF |
| `7` | `(81, 60, 200)` | SENSOR_ERROR, cả hai OFF |
| `8` | `(38, 60, Infinity)` | SENSOR_ERROR, cả hai OFF |
| `9` | `(25, 60, 800)` | OK, cả hai OFF theo ngưỡng Auto |
| `d` | Chuỗi `1,2,2,1,3,3,1,4,5,6,7,8,1,9` | Mỗi bước 6 giây, kết thúc ở chế độ `9` |

Lệnh `0` trở về đọc cảm biến sau khi thử. Wokwi giới hạn thanh kéo cảm biến nên dùng các lệnh giả lập để tạo giá trị vượt miền. Logic kiểm tra và điều khiển dùng chung cho dữ liệu giả lập và dữ liệu thật.

Chu kỳ đọc cảm biến 2 giây, gửi telemetry 5 giây. Khi trạng thái lỗi hoặc đầu ra thay đổi, firmware gửi sớm; khi MQTT nối lại, gửi trạng thái hiện tại. Kiểm tra và điều khiển tại ESP32 vẫn chạy khi không kết nối Platform. Không lưu lịch sử lỗi offline: một đợt lỗi xuất hiện rồi hết hoàn toàn trong lúc mất mạng chỉ quan sát được tại thiết bị.

## 4. Cấu hình ThingsBoard

1. Vào **Rule chains → Import rule chain**, chọn `rule_chain_lab11_bai4_export.json`, lưu chain `Sensor_Validation_Lab11_Bai4`.
2. Tạo Device Profile riêng tên `Lab11_Bai4`, chọn **Default rule chain** là chain vừa import; giữ Transport mặc định cho MQTT/HTTP chuẩn. Cách gán chain theo profile có trong [tài liệu Device Profiles](https://thingsboard.io/docs/user-guide/device-profiles/).
3. Tạo thiết bị `ESP32_LAB11_BAI4` và gán profile đó. Lấy Access Token từ **Manage credentials**, điền vào firmware hoặc script Python. Nếu tận dụng thiết bị cũ thì chuyển thiết bị đó sang profile mới khi thử bài này.
4. Chỉ chạy một nguồn gửi cho token này mỗi lần: firmware hoặc Python. Hai nguồn cùng gửi có thể luân phiên gây tạo/xóa Alarm.
5. Mở thiết bị → **Latest telemetry** để xem `sensor_status`, `sensor_error`, ba cờ `*_valid`, `fan`, `led` và giá trị cảm biến hợp lệ.
6. Trên Dashboard, thêm Value widget cho trạng thái/cờ hợp lệ, LED indicator cho `fan`, `led`, và **Alarm table** cho thiết bị. Hiển thị cả Alarm đã clear để chụp lịch sử.

Luồng chính:

```mermaid
flowchart TD
    A[Post telemetry] --> V[Validate and sanitize]
    V --> S[Save sanitized telemetry]
    V --> F{SENSOR_ERROR?}
    F -->|True| C[Create SENSOR_ERROR - MAJOR]
    C -->|Created| N[Log thong bao mot lan]
    C -->|Updated| U[Ket thuc - khong gui lai]
    F -->|False| R[Clear SENSOR_ERROR]
    R -->|Cleared| L[Log khoi phuc]
    R -->|False| E[Khong co Alarm dang hoat dong]
```

Rule Chain kiểm tra lại miền và kiểu dữ liệu, bỏ giá trị lỗi trước khi lưu. Các bản tin ở đây phải chứa đủ ba cảm biến; firmware được phép thiếu khóa lỗi vì đã kèm cờ và SENSOR_ERROR. Không định tuyến bản tin rời như chỉ `{temperature: 25}` từ bài khác vào chain này, vì thiếu độ ẩm/ánh sáng cũng được coi là lỗi.

ThingsBoard có thể tiếp tục hiển thị giá trị tốt **cũ** ở Latest telemetry khi khóa lỗi bị bỏ qua. Luôn xem kèm `*_valid` và `sensor_status`; số cũ đó không được firmware dùng điều khiển. Rule Chain lưu trạng thái đầu ra thiết bị báo, không gửi lệnh đến GPIO; phần ép an toàn nằm trên ESP32.

### Tránh gửi lặp

Node [Create Alarm](https://thingsboard.io/docs/reference/rule-engine/nodes/action/create-alarm/) tạo Alarm khi chưa có Alarm đang hoạt động cùng loại trên cùng thiết bị; bản tin lỗi tiếp theo đi qua `Updated`. Chỉ nối **Created** tới nhánh thông báo. Lỗi chuyển từ nhiệt độ sang độ ẩm trong khi chưa có mẫu hợp lệ vẫn là **cùng một đợt lỗi**.

Khi dữ liệu hợp lệ trở lại, [Clear Alarm](https://thingsboard.io/docs/reference/rule-engine/nodes/action/clear-alarm/) đi qua `Cleared`; bản tin tốt tiếp theo đi qua `False`. Đợt lỗi sau khi đã clear sẽ tạo Alarm mới và được thông báo lại. Telemetry trạng thái vẫn gửi định kỳ để đồng bộ; cơ chế chống lặp áp dụng cho việc tạo Alarm/thông báo mới.

### Telegram tùy chọn

Mặc định Alarm xuất hiện trên Platform và nhánh `Created` ghi log một lần. Hai node `OPTIONAL - Build Telegram` và `OPTIONAL - Send Telegram` đã có sẵn, chưa nối đầu vào.

Để nhận Telegram, thay `<CHAT_ID>` và `<BOT_TOKEN>` trong hai node **trên ThingsBoard**, rồi nối **Create SENSOR_ERROR → Created → OPTIONAL - Build Telegram**. Cạnh Build → Success → Send đã có. Không nối `Updated` sang Telegram. Cách tạo bot/lấy chat ID xem `lab9/btvn/bai2/README.md`. Khi gọi Telegram lỗi, node log lỗi ghi nhận; bài này không tự retry thông báo Telegram. Không export/commit lại chain chứa token thật.

## 5. Thử bằng Python khi chưa có board

Không cần cài thư viện ngoài. Từ thư mục bài:

```powershell
python send_telemetry.py --dry-run
python send_telemetry.py --dry-run --raw
```

Gửi lên Platform sau khi cấu hình mục 4, thay host và token tương ứng:

```powershell
$env:TB_DEVICE_TOKEN = "YOUR_DEVICE_ACCESS_TOKEN"
python send_telemetry.py --url https://demo.thingsboard.io
```

Mặc định script mô phỏng ESP32: loại khóa lỗi và báo hai LED OFF. Để kiểm tra độc lập lớp bảo vệ của Rule Chain:

```powershell
python send_telemetry.py --url https://demo.thingsboard.io --raw
```

`--raw` cố ý gửi số ngoài miền và chuỗi `"NaN"`/`"Infinity"`, đồng thời báo trạng thái OK để chứng minh server tự kiểm tra. Đây là JSON hợp lệ; không gửi literal NaN/Infinity vốn có thể bị tầng HTTP/MQTT từ chối trước Rule Engine. Trong chế độ này, xem kết quả đã xử lý trên Platform, không lấy trường trạng thái của payload thô làm kết luận.

Python chỉ mô phỏng trạng thái, không điều khiển LED vật lý. Chuỗi 14 bước có **3 đợt lỗi, 3 lần clear**; các dòng `Created`/`Updated`/`Cleared` trên console là kết quả mong đợi, chưa phải phản hồi Alarm từ server. Mỗi request thành công in HTTP status.

## 6. Kịch bản kiểm tra và bằng chứng nộp bài

| Bước | Thao tác Serial | Kết quả mong đợi | Kết quả thực tế |
|---|---|---|---|
| 1 | `1` | Hai LED ON, trạng thái OK | |
| 2 | `2` | Hai LED OFF, SENSOR_ERROR, Alarm MAJOR mới | |
| 3 | Giữ `2` ít nhất 15 giây | Một Alarm đang hoạt động, không thông báo thêm | |
| 4 | `1` | OK, hai LED ON trở lại, Alarm đã clear | |
| 5 | `3` rồi `4` | Độ ẩm −1/101 bị loại, hai LED OFF, cùng một đợt lỗi | |
| 6 | `5` rồi `6` | Ánh sáng −1/1001 bị loại, không tạo Alarm trùng | |
| 7 | `7` rồi `8` | Nhiệt độ vượt miền và Infinity đều bị loại | |
| 8 | `1` rồi `9` | Khôi phục: ON rồi OFF theo ngưỡng Auto, clear Alarm | |
| 9 | `2` sau khôi phục | Alarm mới cho đợt lỗi mới | |

Chụp Serial Monitor và mạch ở bước 1/2/4; chụp Latest telemetry khi lỗi; chụp Alarm table có thời điểm phát sinh và clear. Nếu bật Telegram thì chụp một tin khi vào lỗi, cùng khoảng giữ lỗi không nhận thêm tin. Điền cột thực tế sau khi chạy trên hệ thống của bạn.

## 7. Tệp và tình trạng kiểm thử

| Tệp | Vai trò |
|---|---|
| `src/main.cpp` | Đọc cảm biến, giả lập Serial, điều khiển an toàn và publish MQTT |
| `include/sensor_logic.h` | Miền hợp lệ và logic Auto dùng trực tiếp trong firmware |
| `include/config.h`, `include/secrets.example.h` | Cấu hình và mẫu xác thực |
| `diagram.json`, `wokwi.toml`, `platformio.ini` | Mạch và cấu hình Wokwi/PlatformIO |
| `rule_chain_lab11_bai4_export.json` | File import ThingsBoard, 11 node |
| `validate_telemetry.js`, `build_rule_chain.py` | Mã node kiểm tra và công cụ tạo lại JSON, tái sử dụng mẫu Lab 9/10 |
| `send_telemetry.py` | Giả lập 14 bước bằng HTTP hoặc dry-run |
| `tests/` | Kiểm thử logic C++ và script JavaScript trong file import |

Đã chạy đạt tại máy:

- Biên dịch và chạy kiểm thử C++ với C++11: giá trị biên, NaN/±Infinity, lỗi nhiều cảm biến, cả hai đầu ra về OFF, lỗi lặp, khôi phục và vùng trễ.
- Kiểm thử JavaScript: miền/kiểu dữ liệu, thiếu khóa, cờ lỗi từ thiết bị; kiểm tra cấu trúc các cạnh thông báo và 28 payload Python (14 mặc định + 14 thô).
- Dry-run hai chế độ và kiểm tra cú pháp hai tệp Python.

Lệnh chạy lại từ thư mục bài, cần g++, Node.js và Python:

```powershell
New-Item -ItemType Directory -Force tests/.build | Out-Null
g++ -std=c++11 -Wall -Wextra -Werror -I include tests/test_sensor_logic.cpp -o tests/.build/test_sensor_logic.exe
./tests/.build/test_sensor_logic.exe
node tests/test_rule_chain.js
```

**Chưa build firmware ESP32**: PlatformIO cần ghi cache ngoài workspace; quyền chạy chưa được cấp trong phiên làm bài. Kiểm thử C++ tại máy chỉ xác nhận logic cảm biến/đầu ra, không xác nhận thư viện ESP32 hay mạch. Chưa chạy Wokwi, chưa import vào ThingsBoard và chưa gửi Telegram thật; các kết quả trên Platform cần xác minh bằng kịch bản mục 6.
