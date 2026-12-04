// Biên dịch và chạy trên máy tính: g++ -std=c++17 -I../include test_offline_buffer.cpp -o test && ./test
#include <cstdio>
#include <cstdlib>

#include "offline_buffer.h"

static int failures = 0;
#define CHECK(cond)                                                  \
    do {                                                             \
        if (!(cond)) {                                               \
            std::printf("FAIL line %d: %s\n", __LINE__, #cond);      \
            failures++;                                              \
        }                                                            \
    } while (0)

static offline::Record make(uint32_t seq) {
    offline::Record r;
    r.seq = seq;
    return r;
}

int main() {
    offline::RingBuffer<20> buffer;
    CHECK(buffer.empty());

    for (uint32_t i = 1; i <= 20; i++) CHECK(!buffer.push(make(i)));
    CHECK(buffer.size() == 20 && buffer.dropped() == 0);

    // Đầy: bản ghi thứ 21 loại bản ghi cũ nhất (seq 1).
    CHECK(buffer.push(make(21)));
    CHECK(buffer.size() == 20 && buffer.dropped() == 1);
    CHECK(buffer.at(0).seq == 2 && buffer.at(19).seq == 21);

    // Thứ tự gửi: cũ -> mới.
    for (size_t i = 1; i < buffer.size(); i++) CHECK(buffer.at(i).seq == buffer.at(i - 1).seq + 1);

    // Chưa xác nhận thì không xóa: đọc không làm đổi kích thước.
    (void)buffer.at(0);
    CHECK(buffer.size() == 20);

    // Xác nhận một phần (5 bản ghi đầu: seq 2..6).
    CHECK(buffer.acknowledge(6) == 5);
    CHECK(buffer.size() == 15 && buffer.at(0).seq == 7);

    // Xác nhận lặp hoặc seq cũ: không xóa thêm.
    CHECK(buffer.acknowledge(6) == 0);
    CHECK(buffer.acknowledge(1) == 0);
    CHECK(buffer.size() == 15);

    // Xác nhận vượt quá: chỉ xóa phần đang có.
    CHECK(buffer.acknowledge(1000) == 15);
    CHECK(buffer.empty());

    // Dùng lại sau khi rỗng, vòng nhiều lần.
    for (uint32_t i = 100; i < 160; i++) buffer.push(make(i));
    CHECK(buffer.size() == 20 && buffer.at(0).seq == 140 && buffer.at(19).seq == 159);
    CHECK(buffer.dropped() == 1 + 40);

    std::printf(failures ? "%d loi\n" : "Tat ca kiem thu dat\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
