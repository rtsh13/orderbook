#include "fixtures/golden_scenario_builder.hpp"
#include "ob/itch_parser.hpp"
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"

#include <atomic>
#include <benchmark/benchmark.h>
#include <memory>
#include <random>
#include <thread>
#include <vector>

namespace {

class NullAudit : public ob::IAuditSink {
public:
    void write(const ob::AuditRecord&) override {}
    void flush() override {}
};

std::vector<std::uint8_t> synth_tape(std::size_t n_events) {
    using ob::test::ItchBuilder;
    ItchBuilder b;
    b.R(7, "AAPL");
    std::mt19937_64 rng(1);
    std::uniform_int_distribution<std::uint32_t> price_dist(9950'0000, 10050'0000);
    std::uniform_int_distribution<std::uint32_t> qty_dist(1, 500);
    std::uniform_int_distribution<int> side_dist(0, 1);

    std::vector<std::uint64_t> live;
    std::uint64_t next_id = 1;
    std::uint64_t ts = 1;
    for (std::size_t i = 0; i < n_events; ++i) {
        int r = static_cast<int>(rng() % 10);
        if (r < 4 || live.empty()) {
            char side = side_dist(rng) ? 'B' : 'S';
            b.A(7, ts++, next_id, side, qty_dist(rng), "AAPL", price_dist(rng));
            live.push_back(next_id++);
        } else if (r < 8) {
            std::size_t idx = rng() % live.size();
            b.D(7, ts++, live[idx]);
            live[idx] = live.back(); live.pop_back();
        } else {
            std::size_t idx = rng() % live.size();
            b.E(7, ts++, live[idx], qty_dist(rng));
        }
    }
    return b.bytes();
}

}  // namespace

static void bm_end_to_end(benchmark::State& state) {
    const auto tape = synth_tape(static_cast<std::size_t>(state.range(0)));
    for (auto _ : state) {
        auto ring = std::make_unique<ob::EventRing>();
        NullAudit audit;
        ob::MatchEngine engine(*ring, audit, nullptr, 1'000'000, 10);
        std::atomic<bool> stop{false}, done{false};
        std::thread parser_thread([&] {
            ob::ItchParser p(tape.data(), tape.data() + tape.size(),
                             "AAPL", *ring);
            p.run(stop);
            done.store(true, std::memory_order_release);
        });
        engine.run(done);
        parser_thread.join();
        benchmark::DoNotOptimize(engine.applied());
    }
    state.SetItemsProcessed(state.iterations() * state.range(0));
}
BENCHMARK(bm_end_to_end)->Arg(100'000)->Arg(1'000'000);

BENCHMARK_MAIN();
