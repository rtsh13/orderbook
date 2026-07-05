#include "ob/order_book.hpp"
#include "ob/order_pool.hpp"

#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

namespace {
ob::Order* make(ob::OrderPool& p, ob::OrderId id, ob::Side s, ob::Price px, ob::Qty q) {
    ob::Order* o = p.alloc();
    o->id = id; o->side = s; o->price = px; o->qty = q; o->enqueue_ts = 0;
    return o;
}
}  // namespace

TEST(OrderBookBasicTest, EmptyBookBest) {
    ob::OrderBook b;
    EXPECT_EQ(b.best_bid_qty(), 0u);
    EXPECT_EQ(b.best_ask_qty(), 0u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookBasicTest, SingleAddSetsBest) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid, 10000, 100));
    EXPECT_EQ(b.best_bid(), 10000);
    EXPECT_EQ(b.best_bid_qty(), 100u);
    EXPECT_EQ(b.best_ask_qty(), 0u);
    EXPECT_EQ(b.resident_orders(), 1u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookBasicTest, MultipleBidsBestIsHighest) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid,  9500, 50));
    b.add(make(p, 2, ob::Side::Bid, 10000, 100));
    b.add(make(p, 3, ob::Side::Bid,  9700, 25));
    EXPECT_EQ(b.best_bid(), 10000);
    EXPECT_EQ(b.best_bid_qty(), 100u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookBasicTest, MultipleAsksBestIsLowest) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Ask, 10500, 50));
    b.add(make(p, 2, ob::Side::Ask, 10100, 100));
    b.add(make(p, 3, ob::Side::Ask, 10300, 25));
    EXPECT_EQ(b.best_ask(), 10100);
    EXPECT_EQ(b.best_ask_qty(), 100u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookBasicTest, TwoOrdersAtSameLevelAggregate) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid, 10000, 100));
    b.add(make(p, 2, ob::Side::Bid, 10000, 250));
    EXPECT_EQ(b.best_bid_qty(), 350u);
    EXPECT_EQ(b.resident_orders(), 2u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookBasicTest, DeleteRemovesFromIndexAndLevel) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid, 10000, 100));
    b.add(make(p, 2, ob::Side::Bid, 10000, 250));
    ob::Order* removed = b.delete_order(2);
    ASSERT_NE(removed, nullptr);
    EXPECT_EQ(removed->id, 2u);
    EXPECT_EQ(b.best_bid_qty(), 100u);
    EXPECT_EQ(b.resident_orders(), 1u);
    EXPECT_EQ(b.find(2), nullptr);
    EXPECT_TRUE(b.check_invariants());
    p.free(removed);
}

TEST(OrderBookBasicTest, DeleteLastAtLevelRemovesLevel) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Ask, 10500, 100));
    ob::Order* removed = b.delete_order(1);
    ASSERT_NE(removed, nullptr);
    EXPECT_EQ(b.best_ask_qty(), 0u);
    EXPECT_EQ(b.resident_orders(), 0u);
    EXPECT_TRUE(b.check_invariants());
    p.free(removed);
}

TEST(OrderBookBasicTest, DeleteUnknownReturnsNullptr) {
    ob::OrderBook b;
    EXPECT_EQ(b.delete_order(999), nullptr);
}

TEST(OrderBookBasicTest, TopBidsInDescendingOrder) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid,  9500, 50));
    b.add(make(p, 2, ob::Side::Bid, 10000, 100));
    b.add(make(p, 3, ob::Side::Bid,  9700, 25));
    std::vector<ob::Price> seen;
    b.top_bids(10, [&](ob::Price px, std::uint64_t, std::uint32_t) { seen.push_back(px); });
    ASSERT_EQ(seen.size(), 3u);
    EXPECT_EQ(seen[0], 10000);
    EXPECT_EQ(seen[1],  9700);
    EXPECT_EQ(seen[2],  9500);
}
