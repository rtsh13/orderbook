#include "ob/order_book.hpp"
#include "ob/order_pool.hpp"

#include <gtest/gtest.h>

namespace {
ob::Order* make(ob::OrderPool& p, ob::OrderId id, ob::Side s, ob::Price px, ob::Qty q) {
    ob::Order* o = p.alloc();
    o->id = id; o->side = s; o->price = px; o->qty = q; o->enqueue_ts = 0;
    return o;
}
}  // namespace

TEST(OrderBookOpsTest, PartialExecuteReducesQty) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid, 10000, 100));
    ob::Order* evicted = b.execute(1, 40);
    EXPECT_EQ(evicted, nullptr);
    EXPECT_EQ(b.best_bid_qty(), 60u);
    EXPECT_EQ(b.find(1)->qty, 60u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookOpsTest, FullExecuteEvictsOrder) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid, 10000, 100));
    ob::Order* evicted = b.execute(1, 100);
    ASSERT_NE(evicted, nullptr);
    EXPECT_EQ(evicted->id, 1u);
    EXPECT_EQ(b.best_bid_qty(), 0u);
    EXPECT_EQ(b.resident_orders(), 0u);
    EXPECT_TRUE(b.check_invariants());
    p.free(evicted);
}

TEST(OrderBookOpsTest, OverExecuteTreatedAsFull) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid, 10000, 40));
    ob::Order* evicted = b.execute(1, 999);
    ASSERT_NE(evicted, nullptr);
    EXPECT_EQ(evicted->qty, 0u);
    EXPECT_TRUE(b.check_invariants());
    p.free(evicted);
}

TEST(OrderBookOpsTest, ExecuteWithPriceBehavesLikeExecute) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Ask, 10500, 200));
    ob::Order* evicted = b.execute_with_price(1, 50, 10499);
    EXPECT_EQ(evicted, nullptr);
    EXPECT_EQ(b.best_ask_qty(), 150u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookOpsTest, CancelReducesQty) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Ask, 10500, 200));
    ob::Order* evicted = b.cancel(1, 75);
    EXPECT_EQ(evicted, nullptr);
    EXPECT_EQ(b.best_ask_qty(), 125u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookOpsTest, CancelToZeroEvicts) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Ask, 10500, 200));
    ob::Order* evicted = b.cancel(1, 200);
    ASSERT_NE(evicted, nullptr);
    EXPECT_EQ(b.resident_orders(), 0u);
    EXPECT_TRUE(b.check_invariants());
    p.free(evicted);
}

TEST(OrderBookOpsTest, FIFOAtLevel_ExecuteHitsHead) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid, 10000, 100));
    b.add(make(p, 2, ob::Side::Bid, 10000, 250));

    ob::Order* evicted = b.execute(1, 100);
    ASSERT_NE(evicted, nullptr);
    EXPECT_EQ(evicted->id, 1u);
    EXPECT_EQ(b.best_bid_qty(), 250u);
    EXPECT_TRUE(b.check_invariants());
    p.free(evicted);
}

TEST(OrderBookOpsTest, ReplaceViaDeleteAndAdd) {
    ob::OrderPool p; ob::OrderBook b;
    b.add(make(p, 1, ob::Side::Bid, 10000, 100));
    ob::Order* evicted = b.delete_order(1);
    ASSERT_NE(evicted, nullptr);
    p.free(evicted);

    b.add(make(p, 2, ob::Side::Bid, 10100, 150));
    EXPECT_EQ(b.best_bid(), 10100);
    EXPECT_EQ(b.best_bid_qty(), 150u);
    EXPECT_TRUE(b.check_invariants());
}

TEST(OrderBookOpsTest, UnknownOpsAreNoOps) {
    ob::OrderBook b;
    EXPECT_EQ(b.execute(999, 10), nullptr);
    EXPECT_EQ(b.cancel(999, 10), nullptr);
    EXPECT_TRUE(b.check_invariants());
}
