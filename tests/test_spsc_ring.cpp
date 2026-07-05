#include "ob/spsc_ring.hpp"

#include <atomic>
#include <cstdint>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

TEST(SpscRingTest, EmptyPopReturnsFalse) {
    ob::SpscRing<int, 8> r;
    int out = -1;
    EXPECT_FALSE(r.try_pop(out));
    EXPECT_EQ(out, -1);
}

TEST(SpscRingTest, FullPushReturnsFalse) {
    ob::SpscRing<int, 4> r;
    for (int i = 0; i < 4; ++i) EXPECT_TRUE(r.try_push(i));
    EXPECT_FALSE(r.try_push(999));
}

TEST(SpscRingTest, SingleThreadedFifo) {
    ob::SpscRing<int, 8> r;
    for (int i = 0; i < 8; ++i) EXPECT_TRUE(r.try_push(i));
    for (int i = 0; i < 8; ++i) {
        int out = -1;
        EXPECT_TRUE(r.try_pop(out));
        EXPECT_EQ(out, i);
    }
    int out = -1;
    EXPECT_FALSE(r.try_pop(out));
}

TEST(SpscRingTest, WrapAround) {
    ob::SpscRing<int, 4> r;
    for (int rep = 0; rep < 10; ++rep) {
        for (int i = 0; i < 4; ++i) EXPECT_TRUE(r.try_push(rep * 10 + i));
        for (int i = 0; i < 4; ++i) {
            int out = -1;
            EXPECT_TRUE(r.try_pop(out));
            EXPECT_EQ(out, rep * 10 + i);
        }
    }
}

TEST(SpscRingTest, ProducerConsumerStress) {
    constexpr int kN = 1'000'000;
    ob::SpscRing<int, 1024> r;
    std::atomic<bool> done{false};

    std::thread producer([&] {
        for (int i = 0; i < kN; ++i) {
            while (!r.try_push(i)) { /* spin */ }
        }
        done.store(true, std::memory_order_release);
    });

    std::vector<int> received;
    received.reserve(kN);
    while (received.size() < static_cast<size_t>(kN)) {
        int v = 0;
        if (r.try_pop(v)) received.push_back(v);
        else if (done.load(std::memory_order_acquire) && received.size() >= static_cast<size_t>(kN)) break;
    }
    producer.join();

    ASSERT_EQ(received.size(), static_cast<size_t>(kN));
    for (std::size_t i = 0; i < static_cast<std::size_t>(kN); ++i) {
        EXPECT_EQ(received[i], static_cast<int>(i));
    }
}
