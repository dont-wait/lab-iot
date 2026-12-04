#pragma once

#include <cmath>
#include <cstdint>

// Không phụ thuộc Arduino để có thể kiểm thử đúng logic firmware trên máy tính.
namespace sensor {
constexpr float TEMPERATURE_MIN = -40.0f;  // DHT22
constexpr float TEMPERATURE_MAX = 80.0f;
constexpr float HUMIDITY_MIN = 0.0f;
constexpr float HUMIDITY_MAX = 100.0f;
constexpr float LIGHT_MIN = 0.0f;  // ADC chuẩn hóa, không phải lux
constexpr float LIGHT_MAX = 1000.0f;
constexpr float FAN_ON = 35.0f;
constexpr float FAN_OFF = 30.0f;
constexpr float LAMP_ON = 300.0f;
constexpr float LAMP_OFF = 500.0f;

enum Error : uint8_t { TEMPERATURE_ERROR = 1, HUMIDITY_ERROR = 2, LIGHT_ERROR = 4 };

struct Reading {
    float temperature;
    float humidity;
    float light;
};

struct State {
    bool fan = false;
    bool led = false;
    uint8_t errors = TEMPERATURE_ERROR | HUMIDITY_ERROR | LIGHT_ERROR;
};

inline bool inRange(float value, float minimum, float maximum) {
    return std::isfinite(value) && value >= minimum && value <= maximum;
}

inline State update(const Reading& reading, State previous) {
    State next = previous;
    next.errors = 0;
    if (!inRange(reading.temperature, TEMPERATURE_MIN, TEMPERATURE_MAX)) next.errors |= TEMPERATURE_ERROR;
    if (!inRange(reading.humidity, HUMIDITY_MIN, HUMIDITY_MAX)) next.errors |= HUMIDITY_ERROR;
    if (!inRange(reading.light, LIGHT_MIN, LIGHT_MAX)) next.errors |= LIGHT_ERROR;

    // Chính sách an toàn của bài: một cảm biến lỗi -> cả hai LED OFF.
    // Luôn kiểm tra trước khi áp dụng bất kỳ luật Auto nào; không dùng mẫu cũ.
    if (next.errors != 0) {
        next.fan = false;
        next.led = false;
        return next;
    }
    if (reading.temperature > FAN_ON) next.fan = true;
    else if (reading.temperature < FAN_OFF) next.fan = false;
    if (reading.light < LAMP_ON) next.led = true;
    else if (reading.light > LAMP_OFF) next.led = false;
    return next;
}
}  // namespace sensor
