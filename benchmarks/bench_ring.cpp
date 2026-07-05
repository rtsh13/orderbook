#include "ob/spsc_ring.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <benchmark/benchmark.h>
#include <memory>
#include <thread>

static void bm_ring_push_pop_serial(benchmark::State& state) {
    ob::SpscRing<ob::L3Event, 1024> ring;
    ob::L3Event ev{};
    for (auto _ : state) {
        ring.try_push(ev);
        ring.try_pop(ev);
        benchmark::DoNotOptimize(ev);
    }
}
BENCHMARK(bm_ring_push_pop_serial);

static void bm_ring_two_threads(benchmark::State& state) {
    constexpr int kBatch = 4096;
    auto ring = std::make_unique<ob::SpscRing<ob::L3Event, 1024>>();
    std::atomic<bool> stop{false};
    std::thread consumer([&] {
        ob::L3Event ev{};
        while (!stop.load(std::memory_order_acquire)) {
            ring->try_pop(ev);
            benchmark::DoNotOptimize(ev);
        }
    });
    ob::L3Event ev{};
    for (auto _ : state) {
        for (int i = 0; i < kBatch; ++i) {
            while (!ring->try_push(ev)) { /* spin */ }
        }
    }
    state.SetItemsProcessed(state.iterations() * kBatch);
    stop.store(true, std::memory_order_release);
    consumer.join();
}
BENCHMARK(bm_ring_two_threads);

BENCHMARK_MAIN();
