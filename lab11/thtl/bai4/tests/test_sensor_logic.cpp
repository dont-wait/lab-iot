#include <cassert>
#include <iostream>
#include <limits>

#include "sensor_logic.h"

int main() {
    using sensor::Reading;
    using sensor::State;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    State state;
    assert(!state.fan && !state.led && state.errors);
    state = sensor::update({38, 60, 200}, state);
    assert(state.fan && state.led && !state.errors);

    // Từng cảm biến hỏng phải tắt được cả hai đầu ra đang ON.
    const Reading invalid[] = {
        {nan, 60, 200}, {inf, 60, 200}, {-inf, 60, 200}, {-40.1f, 60, 200}, {80.1f, 60, 200},
        {38, nan, 200}, {38, inf, 200}, {38, -0.1f, 200}, {38, 100.1f, 200},
        {38, 60, nan}, {38, 60, inf}, {38, 60, -inf}, {38, 60, -0.1f}, {38, 60, 1000.1f},
        {nan, nan, nan},
    };
    for (const auto& sample : invalid) {
        State on;
        on.fan = on.led = true;
        state = sensor::update(sample, on);
        assert(state.errors && !state.fan && !state.led);
        const State repeated = sensor::update(sample, state);
        assert(repeated.errors == state.errors && !repeated.fan && !repeated.led);
        state = sensor::update({38, 60, 200}, repeated);
        assert(!state.errors && state.fan && state.led);
    }

    // Hai đầu mút đều thuộc miền hợp lệ.
    assert(sensor::update({-40, 0, 0}, State{}).errors == 0);
    assert(sensor::update({80, 100, 1000}, State{}).errors == 0);
    assert(sensor::update({nan, 101, -1}, State{}).errors == 7);

    // Hysteresis giữ trạng thái trong vùng đệm và tại đúng ngưỡng.
    state = sensor::update({38, 60, 200}, State{});
    for (const auto& sample : {Reading{35, 60, 300}, Reading{30, 60, 500}, Reading{32, 60, 400}}) {
        state = sensor::update(sample, state);
        assert(state.fan && state.led);
    }
    state = sensor::update({29, 60, 501}, state);
    assert(!state.errors && !state.fan && !state.led);
    state = sensor::update({35, 60, 300}, state);
    assert(!state.fan && !state.led);
    state = sensor::update({35.1f, 60, 299}, state);
    assert(state.fan && state.led);

    // Sau lỗi, mẫu thuộc vùng đệm giữ OFF; chỉ bật khi vượt ngưỡng ON.
    state = sensor::update({38, nan, 200}, state);
    state = sensor::update({32, 60, 400}, state);
    assert(!state.errors && !state.fan && !state.led);
    std::cout << "PASS: firmware validation, safe outputs, repeated faults, recovery, hysteresis\n";
}
