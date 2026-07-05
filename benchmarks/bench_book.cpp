#include "ob/order_book.hpp"
#include "ob/order_pool.hpp"

#include <benchmark/benchmark.h>
#include <random>

static void bm_add_delete(benchmark::State& state) {
    ob::OrderPool pool;
    ob::OrderBook book;
    std::mt19937_64 rng(42);
    std::uniform_int_distribution<ob::Price> price_dist(9950'0000, 10050'0000);
    std::uniform_int_distribution<ob::Qty>   qty_dist(1, 500);

    ob::OrderId next_id = 1;
    for (int i = 0; i < 1000; ++i) {
        ob::Order* o = pool.alloc();
        o->id = next_id++; o->qty = qty_dist(rng); o->price = price_dist(rng);
        o->side = (i & 1) ? ob::Side::Bid : ob::Side::Ask; o->enqueue_ts = 0;
        book.add(o);
    }

    for (auto _ : state) {
        ob::Order* o = pool.alloc();
        o->id = next_id++; o->qty = qty_dist(rng); o->price = price_dist(rng);
        o->side = (next_id & 1) ? ob::Side::Bid : ob::Side::Ask; o->enqueue_ts = 0;
        book.add(o);
        benchmark::DoNotOptimize(book.best_bid());
        ob::Order* d = book.delete_order(o->id);
        pool.free(d);
    }
    state.SetItemsProcessed(state.iterations() * 2);
}
BENCHMARK(bm_add_delete);

static void bm_execute_top(benchmark::State& state) {
    ob::OrderPool pool;
    ob::OrderBook book;
    ob::OrderId next_id = 1;
    for (int i = 0; i < 10; ++i) {
        ob::Order* o = pool.alloc();
        o->id = next_id++; o->qty = 100; o->price = 10000'0000;
        o->side = ob::Side::Bid; o->enqueue_ts = 0;
        book.add(o);
    }
    ob::OrderId head = 1;

    for (auto _ : state) {
        ob::Order* evicted = book.execute(head, 100);
        benchmark::DoNotOptimize(evicted);
        if (evicted) pool.free(evicted);
        ob::Order* o = pool.alloc();
        o->id = next_id; o->qty = 100; o->price = 10000'0000;
        o->side = ob::Side::Bid; o->enqueue_ts = 0;
        book.add(o);
        head = next_id;
        ++next_id;
    }
}
BENCHMARK(bm_execute_top);

BENCHMARK_MAIN();
