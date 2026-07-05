#include "ob/order_pool.hpp"

#include <gtest/gtest.h>
#include <set>
#include <vector>

TEST(OrderPoolTest, AllocReturnsNonNull) {
    ob::OrderPool pool;
    ob::Order* o = pool.alloc();
    ASSERT_NE(o, nullptr);
}

TEST(OrderPoolTest, AllocFreeRoundTrip) {
    ob::OrderPool pool;
    ob::Order* a = pool.alloc();
    ob::Order* b = pool.alloc();
    pool.free(a);
    pool.free(b);
    EXPECT_EQ(pool.live_count(), 0u);
    EXPECT_EQ(pool.alloc_count(), 2u);
    EXPECT_EQ(pool.free_count(), 2u);
}

TEST(OrderPoolTest, FreelistReuseYieldsSamePointerSet) {
    ob::OrderPool pool;
    constexpr std::size_t kN = 100;

    std::vector<ob::Order*> first(kN);
    for (std::size_t i = 0; i < kN; ++i) first[i] = pool.alloc();
    for (std::size_t i = 0; i < kN; ++i) pool.free(first[i]);

    std::vector<ob::Order*> second(kN);
    for (std::size_t i = 0; i < kN; ++i) second[i] = pool.alloc();

    std::set<ob::Order*> a(first.begin(), first.end());
    std::set<ob::Order*> b(second.begin(), second.end());
    EXPECT_EQ(a, b);
}

TEST(OrderPoolTest, SlabGrowth) {
    ob::OrderPool pool;
    constexpr std::size_t kOverAllocation = ob::OrderPool::kBlockSize + 100;
    std::vector<ob::Order*> orders;
    orders.reserve(kOverAllocation);
    for (std::size_t i = 0; i < kOverAllocation; ++i) {
        ob::Order* o = pool.alloc();
        ASSERT_NE(o, nullptr);
        orders.push_back(o);
    }
    EXPECT_EQ(pool.live_count(), kOverAllocation);
    for (auto* o : orders) pool.free(o);
    EXPECT_EQ(pool.live_count(), 0u);
}

TEST(OrderPoolTest, FieldsWritableAfterAlloc) {
    ob::OrderPool pool;
    ob::Order* o = pool.alloc();
    o->id         = 42;
    o->qty        = 100;
    o->price      = 15000;
    o->side       = ob::Side::Bid;
    o->enqueue_ts = 1'234'567'890;
    EXPECT_EQ(o->id, 42u);
    EXPECT_EQ(o->qty, 100u);
    EXPECT_EQ(o->price, 15000);
    EXPECT_EQ(o->side, ob::Side::Bid);
    EXPECT_EQ(o->enqueue_ts, 1'234'567'890u);
    pool.free(o);
}
