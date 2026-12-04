#pragma once

#include <cstddef>
#include <cstdint>

// Bộ đệm vòng cố định trong RAM; không phụ thuộc Arduino để kiểm thử được trên máy tính.
namespace offline {
struct Record {
    uint32_t seq = 0;         // số thứ tự tăng dần, dùng để xác nhận
    uint64_t ts = 0;          // epoch ms nếu đã đồng bộ NTP, 0 nếu chưa
    uint32_t capturedMs = 0;  // millis() lúc đọc; dùng tính tuổi bản ghi khi gửi
    float temperature = 0;
    float humidity = 0;
    int16_t light = 0;
};

template <size_t Capacity>
class RingBuffer {
public:
    static_assert(Capacity > 0, "Capacity phai > 0");

    // Thêm bản ghi mới. Khi đầy, loại bản ghi cũ nhất; trả về true nếu có bản ghi bị loại.
    bool push(const Record& record) {
        bool droppedOld = false;
        if (count_ == Capacity) {
            head_ = (head_ + 1) % Capacity;
            count_--;
            dropped_++;
            droppedOld = true;
        }
        data_[(head_ + count_) % Capacity] = record;
        count_++;
        return droppedOld;
    }

    size_t size() const { return count_; }
    bool empty() const { return count_ == 0; }
    uint32_t dropped() const { return dropped_; }
    static constexpr size_t capacity() { return Capacity; }

    // index 0 = bản ghi cũ nhất (gửi trước)
    const Record& at(size_t index) const { return data_[(head_ + index) % Capacity]; }

    // Chỉ xóa sau khi có xác nhận: bỏ mọi bản ghi từ đầu hàng có seq <= ackSeq. Trả về số bản ghi đã xóa.
    size_t acknowledge(uint32_t ackSeq) {
        size_t removed = 0;
        while (count_ > 0 && data_[head_].seq <= ackSeq) {
            head_ = (head_ + 1) % Capacity;
            count_--;
            removed++;
        }
        return removed;
    }

private:
    Record data_[Capacity];
    size_t head_ = 0;
    size_t count_ = 0;
    uint32_t dropped_ = 0;
};
}  // namespace offline
