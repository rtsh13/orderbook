#include "ob/itch_parser.hpp"
#include "ob/itch_reader.hpp"
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"

#include <atomic>
#include <cstdlib>
#include <gtest/gtest.h>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

TEST(AcceptanceRealTape, InvariantsHoldAcrossFullDay) {
    const char* path_env   = std::getenv("OB_ACCEPTANCE_TAPE");
    const char* symbol_env = std::getenv("OB_ACCEPTANCE_SYMBOL");
    if (path_env == nullptr) {
        GTEST_SKIP() << "set OB_ACCEPTANCE_TAPE=<itch path> to run";
    }
    const std::string symbol = symbol_env ? symbol_env : "AAPL";

    ob::ItchReader reader(path_env);
    auto ring = std::make_unique<ob::EventRing>();

    class LateAudit : public ob::IAuditSink {
    public:
        const ob::OrderBook* book = nullptr;
        bool ok = true;
        std::uint64_t n = 0;
        void write(const ob::AuditRecord&) override {
            if (book) ok &= book->check_invariants();
            ++n;
        }
        void flush() override {}
    };

    LateAudit audit;
    ob::MatchEngine engine(*ring, audit, nullptr, 1'000'000, 10);
    audit.book = &engine.book();

    std::atomic<bool> stop{false}, done{false};
    std::thread parser_thread([&] {
        ob::ItchParser p(reader.begin(), reader.end(), symbol, *ring);
        p.run(stop);
        done.store(true, std::memory_order_release);
    });
    engine.run(done);
    parser_thread.join();

    std::cout << "applied=" << engine.applied()
              << " audited=" << audit.n
              << " resident=" << engine.book().resident_orders()
              << " pool_live=" << engine.pool().live_count() << "\n";

    EXPECT_TRUE(audit.ok);
    EXPECT_TRUE(engine.book().check_invariants());
    EXPECT_EQ(engine.pool().live_count(), engine.book().resident_orders());
}
