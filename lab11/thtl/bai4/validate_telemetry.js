// Nội dung node Validate and sanitize. Chạy build_rule_chain.py sau khi sửa.
// Cùng miền với include/sensor_logic.h; chỉ nhận bản tin đầy đủ của bài này.
function valid(value, min, max) {
    return typeof value === 'number' && isFinite(value) && value >= min && value <= max;
}
var errors = [];
var limits = {temperature: [-40, 80], humidity: [0, 100], light: [0, 1000]};
for (var key in limits) {
    var ok = valid(msg[key], limits[key][0], limits[key][1]);
    // Tôn trọng lỗi do firmware phát hiện, kể cả khi có một giá trị cũ hợp lệ.
    if (msg[key + '_valid'] === false) ok = false;
    msg[key + '_valid'] = ok;
    if (!ok) {
        errors.push(key);
        delete msg[key];
    }
}
if (msg.sensor_status === 'SENSOR_ERROR' && errors.length === 0) errors.push('device_reported_error');
msg.sensor_status = errors.length ? 'SENSOR_ERROR' : 'OK';
msg.sensor_error = errors.length ? errors.join(',') : 'NONE';
// fan/led là trạng thái do thiết bị báo; server không tự tạo phản hồi phần cứng.
metadata.sensorError = msg.sensor_error;
return {msg: msg, metadata: metadata, msgType: msgType};
