# L3 Order Book Simulator — Design

**Date:** 2026-07-05
**Status:** Approved (brainstorming), pending implementation plan
**Language / target:** C++17, Linux x86-64 (Docker on Mac for dev)

## 1. Purpose

Build a single-symbol L3 limit-order-book simulator that replays raw NASDAQ ITCH 5.0
data through an in-memory matching engine and produces an auditable event trail plus
periodic top-of-book snapshots.

This is a **resume / portfolio project**. Success is measured by three properties, in order:

1. **Correctness** — book invariants hold across a full trading day of real ITCH data.
2. **A defensible perf story** — a before/after benchmark table showing which optimizations
   moved which metric, on documented hardware, reproducible by running one script.
3. **Code an interviewer can walk through** — small files, one responsibility each, no
   speculative abstraction, no dead code.

## 2. Scope

### In scope

- ITCH 5.0 binary parser for the L3 message subset: `A`, `F`, `E`, `C`, `X`, `D`, `U`.
  Plus `S` (system event) and `R` (stock directory, used at startup to resolve a symbol
  ticker to its `stock_locate` id).
- Single-symbol filtering at parse time (e.g., `--symbol AAPL`).
- L3 book built on `std::map<Price, Level>` (bid/ask) with `std::deque<Order*>` per level.
- Lock-free single-producer/single-consumer ring between the parser thread and the
  engine thread.
- Slab-allocated pool with an intrusive freelist for `Order` nodes.
- Audit sink (binary log of every applied event + resulting best bid/ask).
- Snapshot sink (top-N-level book snapshot every `--snap-interval`, default 1ms).
- CLI entry point: `replay_itch --file day.itch --symbol AAPL --audit out.audit --snapshot out.snap`.
- Test suite: unit + golden scenario + real-tape acceptance.
- Benchmark harness with a before/after table and committed perf/valgrind artifacts.

### Explicitly out of scope

- Self-trade prevention; iceberg / hidden orders beyond what ITCH `P`/`Q` messages expose.
- Strategy hook, PnL, live gateway.
- Multi-symbol routing.
- Cross-book invariants, market-wide state.
- Gap recovery — ITCH files are ordered and complete.
- Third thread for audit I/O — will be revisited only if the sink shows up as a bottleneck
  in the first benchmark run.
- Intrusive doubly-linked list per level — deliberately not used. Deque was chosen; its
  O(n_at_level) cancel cost will be made visible in the benchmark histogram rather than
  hidden behind a smarter structure.
- Windows support.

## 3. Architecture

Two threads, one lock-free ring between them.

```
 ┌──────────────┐   bytes    ┌──────────────┐   L3Event    ┌──────────────┐   fills / snaps
 │  ItchReader  ├───────────►│  ItchParser  ├─────────────►│ MatchEngine  ├───────────────►
 │  (mmap file) │            │  (Thread A)  │  SPSC ring   │  (Thread B)  │   audit + snap sinks
 └──────────────┘            └──────────────┘              └──────────────┘
```

### 3.1 Components

| Component        | Thread | Responsibility                                                                 |
|------------------|--------|--------------------------------------------------------------------------------|
| `ItchReader`     | A      | `mmap` the ITCH file; expose a byte cursor. No parsing, no allocation.         |
| `ItchParser`     | A      | Decode L3 message types; filter by `stock_locate`; push normalized `L3Event`s. |
| `SpscRing<T,N>`  | (link) | Bounded, power-of-two, cache-line-padded head/tail; acquire/release ordering.  |
| `MatchEngine`    | B      | Pop events, apply to book, emit fills and periodic snapshots.                  |
| `OrderBook`      | B      | The actual L3 structure (map + deque); enforces invariants.                    |
| `AuditSink` / `SnapshotSink` | B | Buffered binary appenders behind `IEventSink`. Inline on Thread B. |

### 3.2 Why this shape

- **Two threads, not one:** to honor the resume claim of a lock-free concurrent feed and
  to exercise a real SPSC primitive.
- **Two threads, not three:** the audit sink is inline on Thread B. Adding a third thread
  means a second queue, which doubles the concurrency surface for no measured benefit yet.
- **`mmap` reader:** removes buffered `read()` from the hot path and lets the OS handle
  prefetch. Also becomes one row in the before/after benchmark table.

## 4. Data model

### 4.1 Wire event

```cpp
struct alignas(8) L3Event {
    uint64_t ts_ns;         // ITCH nanosecond timestamp
    uint64_t order_id;      // ITCH order reference number
    enum class Kind : uint8_t {
        Add, Cancel, Delete, Execute, ExecuteWithPrice, Replace
    } kind;
    Side     side;          // Bid or Ask (only valid on Add/Replace)
    uint32_t qty;           // shares (delta for Cancel/Execute, absolute for Add)
    int64_t  price;         // fixed-point: ITCH price × 10^4
    uint64_t new_order_id;  // Replace only (ITCH 'U' assigns a new ref)
    int64_t  new_price;     // Replace only
    uint32_t new_qty;       // Replace only
    uint8_t  _pad[8];       // explicit trailing pad
};
static_assert(sizeof(L3Event) == 64);
```

The struct is naturally aligned and sized to exactly one 64 B cache line. The ring
buffer stores `alignas(64) std::array<L3Event, N>`, so each slot begins on a cache-line
boundary and a push/pop is a single-line copy.

### 4.2 Order node

```cpp
struct Order {
    uint64_t id;
    uint32_t qty;         // remaining
    int64_t  price;
    Side     side;
    uint64_t enqueue_ts;  // for audit
};
```

Lives in `OrderPool`. Never heap-allocated at steady state.

### 4.3 Book

```cpp
class OrderBook {
    struct Level {
        int64_t  price;
        uint64_t total_qty;
        std::deque<Order*> orders;   // FIFO — price-time priority
    };

    std::map<int64_t, Level, std::greater<>> bids_;  // best = begin
    std::map<int64_t, Level>                 asks_;  // best = begin

    // O(1) lookup by order id. Side is read via order->side when needed.
    std::unordered_map<uint64_t, Order*> index_;
};
```

### 4.4 Operation costs

| ITCH msg | Book op                                        | Cost                              |
|----------|------------------------------------------------|-----------------------------------|
| `A`,`F`  | insert at back of level's deque                | O(log L) level find + O(1) push   |
| `E`,`C`  | decrement head order qty; if 0, pop_front      | O(1) via `index_` + O(1) pop      |
| `X`      | partial cancel: decrement mid-queue order qty  | O(n_at_level) for find            |
| `D`      | full delete: erase from deque                  | O(n_at_level) for find            |
| `U`      | delete + add (new order id + price)            | delete + add                      |

**Note on the O(n) cost:** on liquid single-name (AAPL), a level averages a handful of
resident orders, so this is small in absolute terms. The benchmark reports per-message-type
histograms so the cost is visible in the artifact, not averaged away.

### 4.5 Prices

Stored as `int64_t` (raw ITCH price × 10^4). Comparison is plain integer `<`, which the
CPU already lowers to `cmp` + conditional-move — no branch, no FP compare stall. The
resume language "branch-free price comparison" is reworded to "integer fixed-point
comparison, avoiding floating-point compare stalls."

## 5. Concurrency

### 5.1 SPSC ring

```cpp
template <class T, size_t N>  // N must be power of two
class SpscRing {
    static_assert((N & (N - 1)) == 0);
    alignas(64) std::atomic<size_t> head_{0};   // producer
    alignas(64) std::atomic<size_t> tail_{0};   // consumer
    alignas(64) std::array<T, N> buf_;

public:
    bool try_push(const T& e) noexcept;
    bool try_pop(T& out) noexcept;
};
```

- **Cache-line padded head/tail:** prevents producer/consumer false sharing.
- **Acquire/release, not seq-cst:** minimum correct ordering for SPSC; documented as an
  intentional choice.
- **Monotonic 64-bit indices with `& (N-1)` masking:** avoids the empty-vs-full ambiguity
  of a naive-mod ring; wrap in ~584 years at 1 GHz push rate.
- **Back-pressure:** on `try_push` returning false, the parser spins with `_mm_pause()`
  and a small back-off. Documented: parser is expected to be faster than engine on real
  tapes; we prefer to wait, not drop.

**Capacity:** `N = 1 << 20` (1M slots × 64 B = 64 MiB). Tunable after first benchmark run.

### 5.2 Order pool

```cpp
class OrderPool {
    static constexpr size_t kBlock = 4096;
    std::vector<std::unique_ptr<Order[]>> slabs_;
    Order* free_head_ = nullptr;   // intrusive freelist

public:
    Order* alloc() noexcept;
    void   free(Order* o) noexcept;
};
```

- **Single-threaded:** lives on Thread B only. Parser never touches `Order*`. No atomics,
  no locks.
- **Slab-allocated:** one `new[]` per 4096 orders; steady state hits zero general-allocator
  calls on the hot path.
- **Freelist reuse:** `Delete` / full-`Execute` returns nodes; `Add` pops. Cache lines are
  reused, which shows up as a lower miss rate in `perf stat`.

### 5.3 RAII / lifecycle

- `MatchEngine` owns the `OrderPool` and `OrderBook` by value.
- `OrderBook` owns no memory directly; `Order*` are borrowed from the pool.
- On `Delete` or full-`Execute`, the engine returns the pointer to the pool.
- On engine destruction, the pool destroys its slabs.
- Verified by `valgrind --tool=memcheck` on the golden scenario — zero leaks required.

## 6. Output format

### 6.1 Audit log (binary, append-only)

One fixed-size record per applied event:

```cpp
struct AuditRecord {
    uint64_t exchange_ts_ns;
    uint64_t applied_ts_ns;
    L3Event  event;               // the applied event
    int64_t  best_bid;
    int64_t  best_ask;
    uint32_t best_bid_qty;
    uint32_t best_ask_qty;
};
```

### 6.2 Snapshot log (binary, append-only)

Emitted every `--snap-interval` (default 1 ms of exchange time). Top-N levels per side
(default N = 10):

```cpp
struct SnapshotHeader { uint64_t ts_ns; uint16_t n_bid; uint16_t n_ask; };
struct LevelEntry     { int64_t price; uint64_t qty; uint32_t order_count; };
```

## 7. Testing

Three tiers, all mandatory.

### 7.1 Unit tests (GoogleTest)

- `OrderBook` invariants: `best_bid < best_ask`; no negative qty;
  `index_.size() == Σ level.orders.size()`; no resident zero-qty orders.
- Per-message-type round trips: `Add`→`Delete` restores empty book;
  `Add`→partial `Execute` decrements top order; `Replace` = `Delete` + `Add`.
- `SpscRing`: full/empty return codes; single-threaded FIFO order; 1-producer-1-consumer
  stress test of 10M ints with strict ordering assertion on the consumer.
- `OrderPool`: alloc/free round trip; slab growth; freelist reuse produces the same
  pointer set after alloc-N / free-N / alloc-N.
- `ItchParser`: hand-crafted byte buffers per message type; assert every decoded field.

### 7.2 Golden scenario

- A ~30-message hand-authored ITCH byte sequence, committed as
  `tests/fixtures/golden_scenario.itch`, covering every implemented message type.
- Expected book state after each event is a committed text fixture.
- Replay through the full pipeline; assert intermediate state matches at every step.
- This is the reference exhibit for "how do you know your book is right?"

### 7.3 Real-tape acceptance

- Replay one filtered AAPL trading day (~5–8M messages) end-to-end.
- Invariants asserted on every event; final book has non-negative depth;
  `index_` and deque counts stay consistent; no order leaks
  (`pool.alloc_count - pool.free_count == resident_orders`).
- Sample ITCH data is fetched by `scripts/fetch_itch_sample.sh` (NASDAQ public archive).
  The file itself is too large to commit.

## 8. Benchmarks

The perf story is the resume artifact. It must be reproducible with one command.

### 8.1 Harness

- `google/benchmark`.
- Runs pinned to two isolated cores via `taskset -c 2,3`; `isolcpus` if available on the
  box; `nice -n -20` otherwise.
- Corpus: one filtered AAPL day loaded into RAM (`mmap` + `MADV_WILLNEED`) so we don't
  measure disk.
- Warm-up: 100k messages before the timed region so pool, book, and TLB are hot.

### 8.2 Reported metrics

- **Per-event latency histogram:** P50 / P99 / P99.9 / max, broken down by message kind
  (`Add`, `Execute`, `Delete`, `Cancel`, `Replace`).
- **Throughput:** sustained messages/sec.
- **Ring depth:** sampled every 10 ms — min, max, mean over the run. Diagnoses whether
  parser or engine is the bottleneck.

### 8.3 Before/after table (README)

Four rows, one column per metric:

| Config                                                | P50 / P99 / max | Throughput | Cache miss rate |
|-------------------------------------------------------|-----------------|------------|-----------------|
| Baseline: `new`/`delete`, no padding, `std::queue`    | …               | …          | …               |
| + `OrderPool`                                         | …               | …          | …               |
| + cache-line padding (event, ring cursors)            | …               | …          | …               |
| + `mmap` reader (vs. buffered `read()`)               | …               | …          | …               |

Each row corresponds to a single code change on a labeled git tag so an interviewer
can diff it.

### 8.4 Profiling artifacts

Committed under `benchmarks/reports/`:

- `perf stat` — cycles, instructions, IPC, cache-references / misses, branch misses.
- `perf record` → flamegraph (SVG) of the engine thread.
- `valgrind --tool=callgrind` on a short run for instruction-level counts.
- `valgrind --tool=memcheck` on the golden scenario — must show zero leaks and zero
  uninitialized reads.

## 9. Build & repo layout

### 9.1 Layout

```
orderbook/
├── CMakeLists.txt
├── README.md
├── cmake/
├── include/ob/
│   ├── types.hpp            # Price, Qty, Side, L3Event
│   ├── spsc_ring.hpp        # header-only template
│   ├── order_pool.hpp
│   ├── order_book.hpp
│   ├── itch_reader.hpp
│   ├── itch_parser.hpp
│   ├── match_engine.hpp
│   └── sinks.hpp            # IEventSink, FileAuditSink, FileSnapshotSink
├── src/
│   ├── order_book.cpp
│   ├── itch_reader.cpp
│   ├── itch_parser.cpp
│   ├── match_engine.cpp
│   └── sinks.cpp
├── apps/
│   └── replay_itch.cpp
├── tests/
│   ├── test_order_book.cpp
│   ├── test_spsc_ring.cpp
│   ├── test_order_pool.cpp
│   ├── test_itch_parser.cpp
│   ├── test_golden_scenario.cpp
│   └── fixtures/
│       └── golden_scenario.itch
├── benchmarks/
│   ├── bench_book.cpp
│   ├── bench_ring.cpp
│   ├── bench_end_to_end.cpp
│   └── reports/
├── docker/
│   └── Dockerfile
├── scripts/
│   ├── run_benchmarks.sh
│   └── fetch_itch_sample.sh
└── docs/superpowers/specs/
    └── 2026-07-05-l3-orderbook-design.md
```

### 9.2 Build

- **CMake ≥ 3.20**, C++17, `-Wall -Wextra -Wpedantic -Werror`.
- **Two presets:**
  - `release`: `-O3 -DNDEBUG -march=native -flto`.
  - `debug`: `-O0 -g -fsanitize=address,undefined`.
- **Dependencies via `FetchContent`:** `googletest`, `google/benchmark`. No system
  packages required beyond a compiler.
- **CI (GitHub Actions):** matrix of `{clang-18, gcc-13} × {debug, release}`.
  Debug builds run tests under ASan+UBSan; release build runs tests + a short benchmark
  smoke test.

### 9.3 Docker workflow

- `docker/Dockerfile` builds an image with clang, `perf`, `valgrind`, and
  `linux-tools-generic`.
- `docker compose run bench scripts/run_benchmarks.sh` produces the benchmark reports,
  written to a mounted volume.
- On Mac: develop and run unit tests natively. Enter the container only for `perf` and
  `valgrind`.

## 10. Definition of done

1. ITCH 5.0 parser handles `A`, `F`, `E`, `C`, `X`, `D`, `U`, `S`, `R` correctly on the
   golden scenario and the real-tape run.
2. `OrderBook` invariants hold across the full AAPL day; zero pool leaks.
3. All three test tiers pass under both clang-18 and gcc-13, debug and release.
4. Benchmark harness runs end-to-end via one script; the four-row before/after table is
   populated in `README.md`; flamegraph, `perf stat`, and callgrind dumps are committed
   under `benchmarks/reports/`.
5. `replay_itch --file day.itch --symbol AAPL --audit out.audit --snapshot out.snap`
   completes on a real ITCH file and produces valid audit + snapshot logs.

## 11. Resume-line reconciliation

Adjustments to the original bullets so the write-up matches what's actually built:

- "std::deque for order queues" — kept as-is (deque, not intrusive list).
- "branch-free price comparison" — reworded to "integer fixed-point prices, avoiding
  floating-point compare stalls."
- "lock-free concurrent feed ingestion via std::atomic" — kept; realized as an SPSC ring
  with acquire/release ordering.
- "custom memory pooling to eliminate allocator overhead" — kept; realized as a
  slab-allocated intrusive-freelist `OrderPool`.
- "Profiled with perf and Valgrind" — kept; run inside the provided Docker image.
