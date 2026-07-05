#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"
#include "ob/spsc_ring.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <gtest/gtest.h>
#include <memory>
#include <thread>
#include <vector>

namespace {

class InMemoryAudit : public ob::IAuditSink {
public:
    void write(const ob::AuditRecord& r) override { records.push_back(r); }
    void flush() override {}
    std::vector<ob::AuditRecord> records;
};

ob::L3Event add_ev(ob::OrderId id, ob::Side s, ob::Price px, ob::Qty q, ob::Timestamp ts) {
    ob::L3Event e{};
    e.kind = ob::L3Event::Kind::Add;
    e.order_id = id; e.side = s; e.price = px; e.qty = q; e.ts_ns = ts;
    return e;
}
ob::L3Event exec_ev(ob::OrderId id, ob::Qty q, ob::Timestamp ts) {
    ob::L3Event e{};
    e.kind = ob::L3Event::Kind::Execute;
    e.order_id = id; e.qty = q; e.ts_ns = ts;
    return e;
}
ob::L3Event del_ev(ob::OrderId id, ob::Timestamp ts) {
    ob::L3Event e{};
    e.kind = ob::L3Event::Kind::Delete;
    e.order_id = id; e.ts_ns = ts;
    return e;
}

}  // namespace

TEST(MatchEngineTest, AppliesAddAndEmitsAudit) {
    auto ring = std::make_unique<ob::EventRing>();
    InMemoryAudit audit;
    ob::MatchEngine engine(*ring, audit, /*snap*/ nullptr,
                           /*snap_interval*/ 1'000'000, /*depth*/ 10);

    std::atomic<bool> done{false};
    std::thread t([&] { engine.run(done); });

    ASSERT_TRUE(ring->try_push(add_ev(1, ob::Side::Bid, 10000, 100, 1)));
    ASSERT_TRUE(ring->try_push(add_ev(2, ob::Side::Ask, 10100, 200, 2)));
    ASSERT_TRUE(ring->try_push(exec_ev(1, 40, 3)));
    ASSERT_TRUE(ring->try_push(del_ev(2, 4)));

    while (engine.applied() < 4) std::this_thread::yield();
    done.store(true, std::memory_order_release);
    t.join();

    EXPECT_EQ(audit.records.size(), 4u);
    EXPECT_EQ(engine.book().best_bid_qty(), 60u);
    EXPECT_EQ(engine.book().best_ask_qty(), 0u);
    EXPECT_TRUE(engine.book().check_invariants());
    EXPECT_EQ(engine.pool().live_count(), 1u);
}

TEST(MatchEngineTest, NoLeaksAfterFullDelete) {
    auto ring = std::make_unique<ob::EventRing>();
    InMemoryAudit audit;
    ob::MatchEngine engine(*ring, audit, nullptr, 1'000'000, 10);

    std::atomic<bool> done{false};
    std::thread t([&] { engine.run(done); });

    ASSERT_TRUE(ring->try_push(add_ev(1, ob::Side::Bid, 10000, 100, 1)));
    ASSERT_TRUE(ring->try_push(del_ev(1, 2)));

    while (engine.applied() < 2) std::this_thread::yield();
    done.store(true, std::memory_order_release);
    t.join();

    EXPECT_EQ(engine.pool().live_count(), 0u);
}
