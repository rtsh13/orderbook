#include "fixtures/golden_scenario_builder.hpp"
#include "ob/itch_parser.hpp"
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"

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

}  // namespace

TEST(GoldenScenarioTest, EndToEnd) {
    using ob::test::ItchBuilder;
    ItchBuilder b;
    b.R(7, "AAPL");
    b.A(7, 1, 1, 'B', 100,  "AAPL", 100'0000);
    b.A(7, 2, 2, 'B', 200,  "AAPL",  99'9000);
    b.A(7, 3, 3, 'B',  50,  "AAPL", 100'0000);
    b.A(7, 4, 4, 'S', 300,  "AAPL", 100'1000);
    b.E(7, 5, 1, 40);
    b.X(7, 6, 2, 100);
    b.D(7, 7, 3);
    b.U(7, 8, 4, 5, 250, 100'0500);

    auto ring = std::make_unique<ob::EventRing>();
    InMemoryAudit audit;
    ob::MatchEngine engine(*ring, audit, nullptr, 1'000'000, 10);

    std::atomic<bool> stop{false}, done{false};
    std::thread parser_thread([&] {
        ob::ItchParser p(b.bytes().data(), b.bytes().data() + b.bytes().size(),
                         "AAPL", *ring);
        p.run(stop);
        done.store(true, std::memory_order_release);
    });
    engine.run(done);
    parser_thread.join();

    EXPECT_EQ(engine.applied(), 8u);
    EXPECT_TRUE(engine.book().check_invariants());

    EXPECT_EQ(engine.book().best_bid(), 100'0000);
    EXPECT_EQ(engine.book().best_bid_qty(), 60u);
    EXPECT_EQ(engine.book().best_ask(), 100'0500);
    EXPECT_EQ(engine.book().best_ask_qty(), 250u);

    EXPECT_EQ(engine.pool().live_count(), engine.book().resident_orders());
    EXPECT_EQ(engine.book().resident_orders(), 3u);
}
