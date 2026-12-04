Lab 11 - Bài 2: Kiểm tra tính hợp lệ của bản tin JSON điều khiển

Nền tảng: firmware Lab 10 Bài 3 (Manual/Auto). Mọi lệnh đi qua một hàm duy nhất validateAndExecute(); lệnh sai thì giữ nguyên trạng thái và gửi phản hồi lỗi.

Định dạng lệnh hợp lệ
json
{"device_id":"ESP32_01","mode":"AUTO"}
{"device_id":"ESP32_01","device":"fan","action":"ON"}
device_id phải là chuỗi và đúng mã thiết bị.
Phải có đúng một trong hai trường mode hoặc action.
mode: MANUAL hoặc AUTO. action: ON hoặc OFF. device: fan hoặc lamp.
Chỉ nhận chữ HOA cho mode và action. Bản tin dài tối đa 256 ký tự.
Lệnh action bị từ chối khi đang ở chế độ AUTO.
Phản hồi (telemetry)
json
{"device_id":"ESP32_01","cmd_status":"ERROR","cmd_code":"E_BAD_MODE",
 "cmd_msg":"mode chi nhan MANUAL hoac AUTO","cmd_src":"serial",
 "mode":"MANUAL","auto_mode":false,"fan":"OFF","lamp":"OFF"}

Phản hồi luôn kèm trạng thái thực tế để thấy thiết bị không đổi khi có lỗi.

Kịch bản kiểm thử
#	Lệnh gửi	Mã kết quả mong đợi	Trạng thái
1	{"device_id":"ESP32_01","mode":"AUTO"}	OK	đổi sang AUTO
2	Lệnh đúng, đang ở AUTO: {"device_id":"ESP32_01","device":"fan","action":"ON"}	E_REJECTED_AUTO	không đổi
3	{"device_id":"ESP32_01","device":"fan","action":"ON"} (MANUAL)	OK	quạt bật
4	{"device_id":"ESP32_01","mode":"AUTO" (thiếu })	E_JSON	không đổi
5	abc	E_JSON	không đổi
6	[1,2]	E_NOT_OBJECT	không đổi
7	{"mode":"AUTO"}	E_NO_DEVICE_ID	không đổi
8	{"device_id":123,"mode":"AUTO"}	E_TYPE_DEVICE_ID	không đổi
9	{"device_id":"ESP32_99","mode":"AUTO"}	E_WRONG_DEVICE	không đổi
10	{"device_id":"ESP32_01"}	E_UNKNOWN_CMD	không đổi
11	{"device_id":"ESP32_01","mode":1}	E_TYPE_MODE	không đổi
12	{"device_id":"ESP32_01","mode":"TURBO"}	E_BAD_MODE	không đổi
13	{"device_id":"ESP32_01","device":"fan","action":"MAYBE"}	E_BAD_ACTION	không đổi
14	{"device_id":"ESP32_01","device":"tv","action":"ON"}	E_BAD_DEVICE	không đổi
15	{"device_id":"ESP32_01","action":"ON"}	E_NO_DEVICE	không đổi

Cột "Kết quả thực tế": điền sau khi chạy (Serial Monitor hiện [CMD][serial] ERR E_...). Hàm kiểm tra đã được thử riêng trên máy tính với 21 trường hợp (kể cả bản tin rỗng và quá dài), tất cả đúng mã lỗi và trạng thái không đổi khi lỗi.

Cách gửi lệnh để test
Serial Monitor (Wokwi hoặc pio device monitor): gõ JSON rồi Enter.
Dashboard: 3 Switch cũ (setMode, setFan, setLamp) cũng đi qua hàm kiểm tra.
RPC control: gửi params là một đối tượng JSON hoặc một chuỗi chứa JSON.