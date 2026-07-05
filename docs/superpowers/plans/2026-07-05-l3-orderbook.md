# L3 Order Book Simulator Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ship a single-symbol L3 limit-order-book simulator that replays raw NASDAQ ITCH 5.0, produces an audit trail + top-of-book snapshots, and has a defensible before/after benchmark table.

**Architecture:** Two threads — parser (mmaps ITCH bytes, decodes L3 messages, filters to one symbol) and match engine (owns book + pool, applies events, emits fills and snapshots) — connected by a lock-free SPSC ring. Book is `std::map<Price, Level>` with `std::deque<Order*>` per level, plus an `unordered_map<order_id, Order*>` for O(1) lookup. Orders live in a slab-allocated pool with an intrusive freelist.

**Tech Stack:** C++17, CMake ≥ 3.20 (FetchContent for deps), GoogleTest, google/benchmark. Linux x86-64 target; Docker on Mac for dev. `perf` and `valgrind` for profiling.

## Global Constraints

- **Language:** C++17. No C++20 features. Compiles under both `clang-18` and `gcc-13`.
- **Warnings:** `-Wall -Wextra -Wpedantic -Werror` on every target.
- **Namespace:** all library code lives in `namespace ob`.
- **File naming:** headers in `include/ob/*.hpp`, implementations in `src/*.cpp`, one class per file where practical, snake_case filenames matching the class (e.g. `OrderBook` → `order_book.hpp`).
- **Code style:** PascalCase for types, snake_case for functions and members, trailing underscore on private members (`bids_`), `k` prefix for constants (`kBlockSize`).
- **Prices:** always `int64_t` fixed-point (ITCH raw price × 10⁴). Never `double`.
- **Deps:** googletest and google/benchmark pinned by tag via `FetchContent`. No system packages.
- **Build presets:** `release` = `-O3 -DNDEBUG -march=native -flto`; `debug` = `-O0 -g -fsanitize=address,undefined`.
- **Commits:** small, one logical change each. Message format: `<area>: <imperative summary>`, e.g. `book: add O(1) order lookup index`.
- **No emojis** in code, comments, commit messages, or docs.
- **Do not commit sample ITCH files** — they are multi-GB. `scripts/fetch_itch_sample.sh` documents where to get one.

---

## Task 1: Project scaffolding (CMake + folders + CI)

**Files:**
- Create: `CMakeLists.txt`
- Create: `cmake/CompilerWarnings.cmake`
- Create: `cmake/Sanitizers.cmake`
- Create: `.gitignore`
- Create: `README.md`
- Create: `include/ob/.gitkeep`
- Create: `src/.gitkeep`
- Create: `tests/.gitkeep`
- Create: `benchmarks/.gitkeep`
- Create: `apps/.gitkeep`
- Create: `.github/workflows/ci.yml`

**Interfaces:**
- Consumes: nothing.
- Produces: a CMake project that configures cleanly with two presets. Targets defined later depend on `ob_warnings` and `ob_sanitizers` interface libraries.

- [ ] **Step 1: Create `.gitignore`**

```
build/
build-*/
.cache/
compile_commands.json
*.o
*.a
*.so
*.dylib
.DS_Store
benchmarks/reports/*.data
benchmarks/reports/*.svg.tmp
tests/fixtures/*.itch
!tests/fixtures/golden_scenario.itch
```

- [ ] **Step 2: Create `cmake/CompilerWarnings.cmake`**

```cmake
# Interface library carrying our shared warning flags.
add_library(ob_warnings INTERFACE)
target_compile_options(ob_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Werror
    -Wshadow -Wnon-virtual-dtor -Wold-style-cast
    -Wcast-align -Wunused -Woverloaded-virtual
    -Wconversion -Wsign-conversion -Wnull-dereference
    -Wdouble-promotion -Wformat=2
)
```

- [ ] **Step 3: Create `cmake/Sanitizers.cmake`**

```cmake
add_library(ob_sanitizers INTERFACE)
option(OB_ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(OB_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)

if(OB_ENABLE_ASAN)
    target_compile_options(ob_sanitizers INTERFACE -fsanitize=address -fno-omit-frame-pointer)
    target_link_options(ob_sanitizers INTERFACE -fsanitize=address)
endif()
if(OB_ENABLE_UBSAN)
    target_compile_options(ob_sanitizers INTERFACE -fsanitize=undefined)
    target_link_options(ob_sanitizers INTERFACE -fsanitize=undefined)
endif()
```

- [ ] **Step 4: Create root `CMakeLists.txt`**

```cmake
cmake_minimum_required(VERSION 3.20)
project(orderbook CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/CompilerWarnings.cmake)
include(cmake/Sanitizers.cmake)

# Fetch deps
include(FetchContent)
FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2)
FetchContent_Declare(benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG v1.9.0)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest benchmark)

# Library target — sources added in later tasks.
add_library(ob_core STATIC)
target_include_directories(ob_core PUBLIC include)
target_link_libraries(ob_core PUBLIC ob_warnings PRIVATE ob_sanitizers)

enable_testing()
add_subdirectory(tests)
add_subdirectory(benchmarks)
add_subdirectory(apps)
```

- [ ] **Step 5: Create `tests/CMakeLists.txt`, `benchmarks/CMakeLists.txt`, `apps/CMakeLists.txt`**

`tests/CMakeLists.txt`:
```cmake
# Individual test executables added by later tasks.
```

`benchmarks/CMakeLists.txt`:
```cmake
# Individual benchmark executables added by later tasks.
```

`apps/CMakeLists.txt`:
```cmake
# replay_itch executable added by Task 10.
```

- [ ] **Step 6: Create minimal `README.md`**

```markdown
# L3 Order Book Simulator

Single-symbol L3 limit-order-book replay for raw NASDAQ ITCH 5.0.

## Build

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Debug build with sanitizers:

```
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug \
    -DOB_ENABLE_ASAN=ON -DOB_ENABLE_UBSAN=ON
cmake --build build-debug -j
ctest --test-dir build-debug --output-on-failure
```

See `docs/superpowers/specs/2026-07-05-l3-orderbook-design.md` for the design.
```

- [ ] **Step 7: Create `.github/workflows/ci.yml`**

```yaml
name: ci
on: [push, pull_request]
jobs:
  build:
    runs-on: ubuntu-24.04
    strategy:
      fail-fast: false
      matrix:
        compiler: [gcc-13, clang-18]
        build_type: [Release, Debug]
    steps:
      - uses: actions/checkout@v4
      - name: Install compiler
        run: |
          sudo apt-get update
          sudo apt-get install -y ${{ matrix.compiler }}
      - name: Configure
        env:
          CC: ${{ matrix.compiler == 'gcc-13' && 'gcc-13' || 'clang-18' }}
          CXX: ${{ matrix.compiler == 'gcc-13' && 'g++-13' || 'clang++-18' }}
        run: |
          SAN=""
          if [ "${{ matrix.build_type }}" = "Debug" ]; then
            SAN="-DOB_ENABLE_ASAN=ON -DOB_ENABLE_UBSAN=ON"
          fi
          cmake -S . -B build -DCMAKE_BUILD_TYPE=${{ matrix.build_type }} $SAN
      - name: Build
        run: cmake --build build -j
      - name: Test
        run: ctest --test-dir build --output-on-failure
```

- [ ] **Step 8: Add placeholder `.gitkeep` files**

```bash
touch include/ob/.gitkeep src/.gitkeep tests/.gitkeep benchmarks/.gitkeep apps/.gitkeep
```

- [ ] **Step 9: Verify configuration works**

Run:
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```
Expected: succeeds. `ob_core` target builds (empty static lib is fine). No test targets yet.

- [ ] **Step 10: Commit**

```bash
git add CMakeLists.txt cmake .gitignore README.md \
    include src tests benchmarks apps .github
git commit -m "scaffold: cmake project, warnings, sanitizers, ci matrix"
```

---

## Task 2: Core types header

**Files:**
- Create: `include/ob/types.hpp`
- Create: `tests/test_types.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: nothing.
- Produces:
  - `namespace ob { enum class Side : uint8_t { Bid, Ask }; }`
  - `namespace ob { using Price = int64_t; using Qty = uint32_t; using OrderId = uint64_t; using Timestamp = uint64_t; }`
  - `namespace ob { struct L3Event { ... }; }` with `enum class L3Event::Kind { Add, Cancel, Delete, Execute, ExecuteWithPrice, Replace }`.

- [ ] **Step 1: Create `include/ob/types.hpp`**

```cpp
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace ob {

using Price     = int64_t;   // ITCH raw price * 10^4
using Qty       = uint32_t;
using OrderId   = uint64_t;
using Timestamp = uint64_t;  // nanoseconds since midnight (ITCH)

enum class Side : uint8_t { Bid = 0, Ask = 1 };

struct alignas(8) L3Event {
    enum class Kind : uint8_t {
        Add = 0,
        Cancel,
        Delete,
        Execute,
        ExecuteWithPrice,
        Replace,
    };

    Timestamp ts_ns;
    OrderId   order_id;
    Kind      kind;
    Side      side;
    Qty       qty;
    Price     price;
    OrderId   new_order_id;
    Price     new_price;
    Qty       new_qty;
    uint8_t   _pad[8];
};

static_assert(std::is_trivially_copyable_v<L3Event>);
static_assert(sizeof(L3Event) == 64, "L3Event must be exactly one cache line");

}  // namespace ob
```

- [ ] **Step 2: Add `tests/test_types.cpp`**

```cpp
#include "ob/types.hpp"

#include <gtest/gtest.h>

TEST(TypesTest, L3EventIsCacheLineSized) {
    EXPECT_EQ(sizeof(ob::L3Event), 64u);
}

TEST(TypesTest, L3EventIsTriviallyCopyable) {
    EXPECT_TRUE(std::is_trivially_copyable_v<ob::L3Event>);
}

TEST(TypesTest, SideValuesDistinct) {
    EXPECT_NE(static_cast<int>(ob::Side::Bid), static_cast<int>(ob::Side::Ask));
}

TEST(TypesTest, KindFitsInUint8) {
    EXPECT_EQ(sizeof(ob::L3Event::Kind), 1u);
}
```

- [ ] **Step 3: Register the test in `tests/CMakeLists.txt`**

Replace the file contents with:
```cmake
include(GoogleTest)

function(ob_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE ob_core GTest::gtest_main ob_warnings ob_sanitizers)
    gtest_discover_tests(${name})
endfunction()

ob_add_test(test_types)
```

- [ ] **Step 4: Build and run**

```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_types
```
Expected: 4 tests pass. If `sizeof(L3Event) != 64` the static_assert breaks the build — fix `_pad` size.

- [ ] **Step 5: Commit**

```bash
git add include/ob/types.hpp tests/test_types.cpp tests/CMakeLists.txt
git commit -m "types: add L3Event, Side, price/qty typedefs"
```

---

## Task 3: SPSC ring buffer

**Files:**
- Create: `include/ob/spsc_ring.hpp`
- Create: `tests/test_spsc_ring.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: nothing.
- Produces:
  - `namespace ob { template <class T, std::size_t N> class SpscRing { public: bool try_push(const T&) noexcept; bool try_pop(T&) noexcept; static constexpr std::size_t capacity() noexcept; }; }`
  - `N` must be a power of two (compile-time enforced).
  - Single-producer thread pushes; single-consumer thread pops.

- [ ] **Step 1: Create `include/ob/spsc_ring.hpp`**

```cpp
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <new>

namespace ob {

template <class T, std::size_t N>
class SpscRing {
    static_assert(N >= 2, "capacity must be >= 2");
    static_assert((N & (N - 1)) == 0, "capacity must be a power of two");

public:
    SpscRing()
        : buf_(std::make_unique<Slot[]>(N)) {}

    SpscRing(const SpscRing&)            = delete;
    SpscRing& operator=(const SpscRing&) = delete;

    static constexpr std::size_t capacity() noexcept { return N; }

    bool try_push(const T& value) noexcept {
        const auto head = head_.load(std::memory_order_relaxed);
        const auto tail = tail_.load(std::memory_order_acquire);
        if (head - tail == N) return false;
        buf_[head & kMask].value = value;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    bool try_pop(T& out) noexcept {
        const auto tail = tail_.load(std::memory_order_relaxed);
        const auto head = head_.load(std::memory_order_acquire);
        if (head == tail) return false;
        out = buf_[tail & kMask].value;
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

private:
    static constexpr std::size_t kMask = N - 1;
    static constexpr std::size_t kCacheLine = 64;

    struct alignas(kCacheLine) Slot { T value; };

    alignas(kCacheLine) std::atomic<std::size_t> head_{0};
    alignas(kCacheLine) std::atomic<std::size_t> tail_{0};
    std::unique_ptr<Slot[]> buf_;
};

}  // namespace ob
```

- [ ] **Step 2: Create `tests/test_spsc_ring.cpp`**

```cpp
#include "ob/spsc_ring.hpp"

#include <atomic>
#include <cstdint>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

TEST(SpscRingTest, EmptyPopReturnsFalse) {
    ob::SpscRing<int, 8> r;
    int out = -1;
    EXPECT_FALSE(r.try_pop(out));
    EXPECT_EQ(out, -1);
}

TEST(SpscRingTest, FullPushReturnsFalse) {
    ob::SpscRing<int, 4> r;
    for (int i = 0; i < 4; ++i) EXPECT_TRUE(r.try_push(i));
    EXPECT_FALSE(r.try_push(999));
}

TEST(SpscRingTest, SingleThreadedFifo) {
    ob::SpscRing<int, 8> r;
    for (int i = 0; i < 8; ++i) EXPECT_TRUE(r.try_push(i));
    for (int i = 0; i < 8; ++i) {
        int out = -1;
        EXPECT_TRUE(r.try_pop(out));
        EXPECT_EQ(out, i);
    }
    int out = -1;
    EXPECT_FALSE(r.try_pop(out));
}

TEST(SpscRingTest, WrapAround) {
    ob::SpscRing<int, 4> r;
    for (int rep = 0; rep < 10; ++rep) {
        for (int i = 0; i < 4; ++i) EXPECT_TRUE(r.try_push(rep * 10 + i));
        for (int i = 0; i < 4; ++i) {
            int out = -1;
            EXPECT_TRUE(r.try_pop(out));
            EXPECT_EQ(out, rep * 10 + i);
        }
    }
}

TEST(SpscRingTest, ProducerConsumerStress) {
    constexpr int kN = 1'000'000;
    ob::SpscRing<int, 1024> r;
    std::atomic<bool> done{false};

    std::thread producer([&] {
        for (int i = 0; i < kN; ++i) {
            while (!r.try_push(i)) { /* spin */ }
        }
        done.store(true, std::memory_order_release);
    });

    std::vector<int> received;
    received.reserve(kN);
    while (received.size() < static_cast<size_t>(kN)) {
        int v = 0;
        if (r.try_pop(v)) received.push_back(v);
        else if (done.load(std::memory_order_acquire) && received.size() >= static_cast<size_t>(kN)) break;
    }
    producer.join();

    ASSERT_EQ(received.size(), static_cast<size_t>(kN));
    for (int i = 0; i < kN; ++i) EXPECT_EQ(received[i], i);
}
```

- [ ] **Step 3: Register the test in `tests/CMakeLists.txt`**

Append `ob_add_test(test_spsc_ring)` to the file. Add `find_package(Threads REQUIRED)` at the top and link `Threads::Threads` in the helper if not already:

Update `ob_add_test` to link threads:
```cmake
find_package(Threads REQUIRED)

function(ob_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE
        ob_core GTest::gtest_main Threads::Threads ob_warnings ob_sanitizers)
    gtest_discover_tests(${name})
endfunction()

ob_add_test(test_types)
ob_add_test(test_spsc_ring)
```

- [ ] **Step 4: Run test**

```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_spsc_ring
```
Expected: all 5 tests pass. Stress test takes < 1 second.

- [ ] **Step 5: Rebuild with sanitizers and rerun**

```bash
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug \
    -DOB_ENABLE_ASAN=ON -DOB_ENABLE_UBSAN=ON
cmake --build build-debug -j
ctest --test-dir build-debug --output-on-failure -R test_spsc_ring
```
Expected: still passes with no ASan/UBSan reports.

- [ ] **Step 6: Commit**

```bash
git add include/ob/spsc_ring.hpp tests/test_spsc_ring.cpp tests/CMakeLists.txt
git commit -m "spsc: header-only ring with acquire/release ordering"
```

---

## Task 4: Order pool

**Files:**
- Create: `include/ob/order_pool.hpp`
- Create: `src/order_pool.cpp`
- Create: `tests/test_order_pool.cpp`
- Modify: `CMakeLists.txt` (add `src/order_pool.cpp` to `ob_core`)
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `Side`, `Price`, `Qty`, `OrderId`, `Timestamp` from `ob/types.hpp`.
- Produces:
  - `namespace ob { struct Order { OrderId id; Qty qty; Price price; Side side; Timestamp enqueue_ts; }; }`
  - `namespace ob { class OrderPool { public: OrderPool(); ~OrderPool(); Order* alloc() noexcept; void free(Order*) noexcept; std::size_t alloc_count() const noexcept; std::size_t free_count() const noexcept; std::size_t live_count() const noexcept; }; }`

- [ ] **Step 1: Create `include/ob/order_pool.hpp`**

```cpp
#pragma once

#include "ob/types.hpp"

#include <cstddef>
#include <memory>
#include <vector>

namespace ob {

struct Order {
    OrderId   id;
    Qty       qty;
    Price     price;
    Side      side;
    Timestamp enqueue_ts;

    // Used only while in the pool's freelist; must not overlap with live fields
    // logically — implementation stores next-free pointer in the same memory as `id`.
    Order* next_free() const noexcept;
    void   set_next_free(Order* p) noexcept;
};

class OrderPool {
public:
    static constexpr std::size_t kBlockSize = 4096;

    OrderPool();
    ~OrderPool();

    OrderPool(const OrderPool&)            = delete;
    OrderPool& operator=(const OrderPool&) = delete;

    Order* alloc() noexcept;
    void   free(Order* o) noexcept;

    std::size_t alloc_count() const noexcept { return alloc_count_; }
    std::size_t free_count()  const noexcept { return free_count_; }
    std::size_t live_count()  const noexcept { return alloc_count_ - free_count_; }

private:
    void grow();

    std::vector<std::unique_ptr<Order[]>> slabs_;
    Order*      free_head_ = nullptr;
    std::size_t alloc_count_ = 0;
    std::size_t free_count_  = 0;
};

}  // namespace ob
```

- [ ] **Step 2: Create `src/order_pool.cpp`**

```cpp
#include "ob/order_pool.hpp"

#include <cstring>
#include <new>

namespace ob {

// The freelist reuses the Order storage; we alias the `id` field's bytes as a pointer.
// This is safe because a freed Order has no live fields, and the pool exclusively
// controls the memory. Using placement-friendly aliasing via memcpy avoids UB.

Order* Order::next_free() const noexcept {
    Order* p;
    std::memcpy(&p, &id, sizeof(p));
    return p;
}

void Order::set_next_free(Order* p) noexcept {
    std::memcpy(&id, &p, sizeof(p));
}

OrderPool::OrderPool() {
    grow();
}

OrderPool::~OrderPool() = default;

void OrderPool::grow() {
    auto slab = std::make_unique<Order[]>(kBlockSize);
    // Link every slot into the freelist, head first.
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        Order* o = &slab[i];
        o->set_next_free(free_head_);
        free_head_ = o;
    }
    slabs_.push_back(std::move(slab));
}

Order* OrderPool::alloc() noexcept {
    if (free_head_ == nullptr) grow();
    Order* o = free_head_;
    free_head_ = o->next_free();
    ++alloc_count_;
    return o;
}

void OrderPool::free(Order* o) noexcept {
    o->set_next_free(free_head_);
    free_head_ = o;
    ++free_count_;
}

}  // namespace ob
```

- [ ] **Step 3: Wire `src/order_pool.cpp` into `ob_core`**

In root `CMakeLists.txt`, after `add_library(ob_core STATIC)`, add:
```cmake
target_sources(ob_core PRIVATE
    src/order_pool.cpp
)
```

- [ ] **Step 4: Create `tests/test_order_pool.cpp`**

```cpp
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
    constexpr int kN = 100;

    std::vector<ob::Order*> first(kN);
    for (int i = 0; i < kN; ++i) first[i] = pool.alloc();
    for (int i = 0; i < kN; ++i) pool.free(first[i]);

    std::vector<ob::Order*> second(kN);
    for (int i = 0; i < kN; ++i) second[i] = pool.alloc();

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
```

- [ ] **Step 5: Register test**

Append `ob_add_test(test_order_pool)` to `tests/CMakeLists.txt`.

- [ ] **Step 6: Run**

```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_order_pool
```
Expected: 5 tests pass.

- [ ] **Step 7: Run under ASan**

```bash
cmake --build build-debug -j
ctest --test-dir build-debug --output-on-failure -R test_order_pool
```
Expected: passes, no ASan reports.

- [ ] **Step 8: Commit**

```bash
git add include/ob/order_pool.hpp src/order_pool.cpp \
    tests/test_order_pool.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "pool: slab-allocated order pool with intrusive freelist"
```

---

## Task 5: Order book — Add, Delete, Best-of-book

**Files:**
- Create: `include/ob/order_book.hpp`
- Create: `src/order_book.cpp`
- Create: `tests/test_order_book_basic.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `Order`, `OrderPool` from Task 4; `Price`, `Qty`, `Side` from Task 2.
- Produces:
  - `namespace ob { class OrderBook { public: void add(Order*); Order* delete_order(OrderId); Order* find(OrderId) const; Price best_bid() const; Price best_ask() const; Qty best_bid_qty() const; Qty best_ask_qty() const; std::size_t resident_orders() const; bool check_invariants() const; }; }`
- `best_bid()` / `best_ask()` return `std::numeric_limits<Price>::min()` / `max()` respectively when the side is empty (so ordering comparisons still work sensibly).

- [ ] **Step 1: Create `include/ob/order_book.hpp`**

```cpp
#pragma once

#include "ob/order_pool.hpp"
#include "ob/types.hpp"

#include <cstddef>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <unordered_map>

namespace ob {

class OrderBook {
public:
    struct Level {
        Price              price;
        std::uint64_t      total_qty;
        std::deque<Order*> orders;
    };

    using BidMap = std::map<Price, Level, std::greater<>>;
    using AskMap = std::map<Price, Level>;

    OrderBook();
    ~OrderBook();

    OrderBook(const OrderBook&)            = delete;
    OrderBook& operator=(const OrderBook&) = delete;

    // Book takes a borrow — pointer must outlive its residence in the book.
    void add(Order* o);

    // Removes the order entirely. Returns the evicted pointer (nullptr if not found).
    Order* delete_order(OrderId id);

    // Read-only lookup.
    Order* find(OrderId id) const;

    Price best_bid() const noexcept;
    Price best_ask() const noexcept;
    Qty   best_bid_qty() const noexcept;
    Qty   best_ask_qty() const noexcept;

    std::size_t resident_orders() const noexcept { return index_.size(); }

    // Slow — for tests and post-run acceptance checks.
    bool check_invariants() const;

    // For snapshot writer. Callback signature: fn(Price, uint64_t total_qty, uint32_t order_count).
    template <class F> void top_bids(std::size_t n, F&& fn) const;
    template <class F> void top_asks(std::size_t n, F&& fn) const;

private:
    template <class Map> Order* delete_impl(Map& side, OrderId id);
    void erase_from_deque(std::deque<Order*>& d, Order* target);

    BidMap bids_;
    AskMap asks_;
    std::unordered_map<OrderId, Order*> index_;
};

template <class F>
void OrderBook::top_bids(std::size_t n, F&& fn) const {
    std::size_t i = 0;
    for (auto it = bids_.begin(); it != bids_.end() && i < n; ++it, ++i) {
        fn(it->second.price, it->second.total_qty,
           static_cast<std::uint32_t>(it->second.orders.size()));
    }
}

template <class F>
void OrderBook::top_asks(std::size_t n, F&& fn) const {
    std::size_t i = 0;
    for (auto it = asks_.begin(); it != asks_.end() && i < n; ++it, ++i) {
        fn(it->second.price, it->second.total_qty,
           static_cast<std::uint32_t>(it->second.orders.size()));
    }
}

}  // namespace ob
```

- [ ] **Step 2: Create `src/order_book.cpp` with just Add/Delete/best**

```cpp
#include "ob/order_book.hpp"

#include <algorithm>
#include <cassert>

namespace ob {

OrderBook::OrderBook()  = default;
OrderBook::~OrderBook() = default;

void OrderBook::add(Order* o) {
    if (o->side == Side::Bid) {
        auto [it, inserted] = bids_.try_emplace(o->price, Level{o->price, 0, {}});
        it->second.orders.push_back(o);
        it->second.total_qty += o->qty;
    } else {
        auto [it, inserted] = asks_.try_emplace(o->price, Level{o->price, 0, {}});
        it->second.orders.push_back(o);
        it->second.total_qty += o->qty;
    }
    index_[o->id] = o;
}

Order* OrderBook::find(OrderId id) const {
    auto it = index_.find(id);
    return it == index_.end() ? nullptr : it->second;
}

void OrderBook::erase_from_deque(std::deque<Order*>& d, Order* target) {
    auto it = std::find(d.begin(), d.end(), target);
    assert(it != d.end());
    d.erase(it);
}

template <class Map>
Order* OrderBook::delete_impl(Map& side, OrderId id) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    Order* o = ix->second;

    auto level_it = side.find(o->price);
    assert(level_it != side.end());

    erase_from_deque(level_it->second.orders, o);
    level_it->second.total_qty -= o->qty;

    if (level_it->second.orders.empty()) side.erase(level_it);
    index_.erase(ix);
    return o;
}

Order* OrderBook::delete_order(OrderId id) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    return (ix->second->side == Side::Bid) ? delete_impl(bids_, id)
                                           : delete_impl(asks_, id);
}

Price OrderBook::best_bid() const noexcept {
    return bids_.empty() ? std::numeric_limits<Price>::min() : bids_.begin()->first;
}

Price OrderBook::best_ask() const noexcept {
    return asks_.empty() ? std::numeric_limits<Price>::max() : asks_.begin()->first;
}

Qty OrderBook::best_bid_qty() const noexcept {
    return bids_.empty() ? 0u : static_cast<Qty>(bids_.begin()->second.total_qty);
}

Qty OrderBook::best_ask_qty() const noexcept {
    return asks_.empty() ? 0u : static_cast<Qty>(asks_.begin()->second.total_qty);
}

bool OrderBook::check_invariants() const {
    if (!bids_.empty() && !asks_.empty()) {
        if (bids_.begin()->first >= asks_.begin()->first) return false;
    }
    std::size_t counted = 0;
    for (const auto& [p, lvl] : bids_) {
        if (lvl.price != p) return false;
        std::uint64_t sum = 0;
        for (Order* o : lvl.orders) { sum += o->qty; ++counted; if (o->qty == 0) return false; }
        if (sum != lvl.total_qty) return false;
    }
    for (const auto& [p, lvl] : asks_) {
        if (lvl.price != p) return false;
        std::uint64_t sum = 0;
        for (Order* o : lvl.orders) { sum += o->qty; ++counted; if (o->qty == 0) return false; }
        if (sum != lvl.total_qty) return false;
    }
    return counted == index_.size();
}

}  // namespace ob
```

- [ ] **Step 3: Wire `src/order_book.cpp` into `ob_core`**

Extend `target_sources(ob_core PRIVATE ...)` in root `CMakeLists.txt`:
```cmake
target_sources(ob_core PRIVATE
    src/order_pool.cpp
    src/order_book.cpp
)
```

- [ ] **Step 4: Create `tests/test_order_book_basic.cpp`**

```cpp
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
```

- [ ] **Step 5: Register and run**

Append `ob_add_test(test_order_book_basic)` to `tests/CMakeLists.txt`. Then:
```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_order_book_basic
```
Expected: all 9 tests pass.

- [ ] **Step 6: Commit**

```bash
git add include/ob/order_book.hpp src/order_book.cpp \
    tests/test_order_book_basic.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "book: add/delete/best-of-book with map+deque structure"
```

---

## Task 6: Order book — Execute, Cancel, and full-pipeline round-trips

**Files:**
- Modify: `include/ob/order_book.hpp`
- Modify: `src/order_book.cpp`
- Create: `tests/test_order_book_ops.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: everything from Task 5.
- Produces on `OrderBook`:
  - `Order* execute(OrderId id, Qty qty)` — decrements head order by `qty`; returns evicted `Order*` if the order becomes 0, else `nullptr`.
  - `Order* execute_with_price(OrderId id, Qty qty, Price /*trade_price*/)` — same behavior as `execute`; trade price is ignored for book state (used in audit).
  - `Order* cancel(OrderId id, Qty delta)` — decrements order by `delta`; if it reaches 0, evicts and returns; else returns `nullptr`.

- [ ] **Step 1: Extend `include/ob/order_book.hpp`**

Add these method declarations in the `public:` section, after `delete_order`:

```cpp
    Order* execute(OrderId id, Qty qty);
    Order* execute_with_price(OrderId id, Qty qty, Price trade_price);
    Order* cancel(OrderId id, Qty delta);
```

Add a private helper declaration under `delete_impl`:

```cpp
    template <class Map> Order* decrement_impl(Map& side, OrderId id, Qty delta);
```

- [ ] **Step 2: Implement in `src/order_book.cpp`**

Add after `delete_impl`:

```cpp
template <class Map>
Order* OrderBook::decrement_impl(Map& side, OrderId id, Qty delta) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    Order* o = ix->second;

    auto level_it = side.find(o->price);
    assert(level_it != side.end());

    if (delta >= o->qty) {
        level_it->second.total_qty -= o->qty;
        erase_from_deque(level_it->second.orders, o);
        if (level_it->second.orders.empty()) side.erase(level_it);
        index_.erase(ix);
        o->qty = 0;
        return o;
    } else {
        o->qty -= delta;
        level_it->second.total_qty -= delta;
        return nullptr;
    }
}

Order* OrderBook::execute(OrderId id, Qty qty) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    return (ix->second->side == Side::Bid) ? decrement_impl(bids_, id, qty)
                                           : decrement_impl(asks_, id, qty);
}

Order* OrderBook::execute_with_price(OrderId id, Qty qty, Price /*trade_price*/) {
    return execute(id, qty);
}

Order* OrderBook::cancel(OrderId id, Qty delta) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    return (ix->second->side == Side::Bid) ? decrement_impl(bids_, id, delta)
                                           : decrement_impl(asks_, id, delta);
}
```

- [ ] **Step 3: Create `tests/test_order_book_ops.cpp`**

```cpp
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
    // Defensive behavior: qty > remaining => evict.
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
    b.add(make(p, 1, ob::Side::Bid, 10000, 100));  // arrives first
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
```

- [ ] **Step 4: Register and run**

Append `ob_add_test(test_order_book_ops)` to `tests/CMakeLists.txt`. Then:
```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_order_book
```
Expected: all tests from both book test files pass.

- [ ] **Step 5: Commit**

```bash
git add include/ob/order_book.hpp src/order_book.cpp \
    tests/test_order_book_ops.cpp tests/CMakeLists.txt
git commit -m "book: execute/cancel with fifo semantics"
```

---

## Task 7: ITCH reader (mmap wrapper)

**Files:**
- Create: `include/ob/itch_reader.hpp`
- Create: `src/itch_reader.cpp`
- Create: `tests/test_itch_reader.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: nothing.
- Produces:
  - `namespace ob { class ItchReader { public: explicit ItchReader(const std::string& path); ~ItchReader(); const uint8_t* begin() const noexcept; const uint8_t* end() const noexcept; std::size_t size() const noexcept; }; }`
  - Throws `std::system_error` on open/mmap failure.

- [ ] **Step 1: Create `include/ob/itch_reader.hpp`**

```cpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ob {

class ItchReader {
public:
    explicit ItchReader(const std::string& path);
    ~ItchReader();

    ItchReader(const ItchReader&)            = delete;
    ItchReader& operator=(const ItchReader&) = delete;

    const std::uint8_t* begin() const noexcept { return data_; }
    const std::uint8_t* end()   const noexcept { return data_ + size_; }
    std::size_t         size()  const noexcept { return size_; }

private:
    const std::uint8_t* data_ = nullptr;
    std::size_t         size_ = 0;
    int                 fd_   = -1;
};

}  // namespace ob
```

- [ ] **Step 2: Create `src/itch_reader.cpp`**

```cpp
#include "ob/itch_reader.hpp"

#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>

namespace ob {

ItchReader::ItchReader(const std::string& path) {
    fd_ = ::open(path.c_str(), O_RDONLY);
    if (fd_ < 0) {
        throw std::system_error(errno, std::generic_category(),
                                "ItchReader: open failed for " + path);
    }
    struct stat st;
    if (::fstat(fd_, &st) < 0) {
        int e = errno; ::close(fd_); fd_ = -1;
        throw std::system_error(e, std::generic_category(),
                                "ItchReader: fstat failed");
    }
    size_ = static_cast<std::size_t>(st.st_size);
    if (size_ == 0) return;  // empty file: leave data_ == nullptr

    void* p = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd_, 0);
    if (p == MAP_FAILED) {
        int e = errno; ::close(fd_); fd_ = -1;
        throw std::system_error(e, std::generic_category(),
                                "ItchReader: mmap failed");
    }
    data_ = static_cast<const std::uint8_t*>(p);
#ifdef MADV_WILLNEED
    ::madvise(const_cast<std::uint8_t*>(data_), size_, MADV_WILLNEED);
#endif
}

ItchReader::~ItchReader() {
    if (data_ != nullptr) {
        ::munmap(const_cast<std::uint8_t*>(data_), size_);
    }
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

}  // namespace ob
```

- [ ] **Step 3: Wire into `ob_core`**

Extend `target_sources`:
```cmake
target_sources(ob_core PRIVATE
    src/order_pool.cpp
    src/order_book.cpp
    src/itch_reader.cpp
)
```

- [ ] **Step 4: Create `tests/test_itch_reader.cpp`**

```cpp
#include "ob/itch_reader.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <system_error>

namespace {
std::string write_tmp(const std::string& contents) {
    char tmpl[] = "/tmp/itch_reader_test_XXXXXX";
    int fd = ::mkstemp(tmpl);
    if (fd < 0) throw std::runtime_error("mkstemp failed");
    ::write(fd, contents.data(), contents.size());
    ::close(fd);
    return tmpl;
}
}  // namespace

TEST(ItchReaderTest, ReadsFileContents) {
    std::string path = write_tmp("hello world");
    {
        ob::ItchReader r(path);
        ASSERT_EQ(r.size(), 11u);
        std::string s(reinterpret_cast<const char*>(r.begin()), r.size());
        EXPECT_EQ(s, "hello world");
    }
    std::remove(path.c_str());
}

TEST(ItchReaderTest, EmptyFile) {
    std::string path = write_tmp("");
    {
        ob::ItchReader r(path);
        EXPECT_EQ(r.size(), 0u);
        EXPECT_EQ(r.begin(), r.end());
    }
    std::remove(path.c_str());
}

TEST(ItchReaderTest, MissingFileThrows) {
    EXPECT_THROW(ob::ItchReader("/does/not/exist/orderbook-test-file"),
                 std::system_error);
}
```

- [ ] **Step 5: Register and run**

Append `ob_add_test(test_itch_reader)` to `tests/CMakeLists.txt`. Then:
```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_itch_reader
```
Expected: 3 tests pass.

- [ ] **Step 6: Commit**

```bash
git add include/ob/itch_reader.hpp src/itch_reader.cpp \
    tests/test_itch_reader.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "reader: mmap-based itch file reader"
```

---

## Task 8: ITCH parser

**Files:**
- Create: `include/ob/itch_parser.hpp`
- Create: `src/itch_parser.cpp`
- Create: `tests/test_itch_parser.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `L3Event`, `Side`, `Price`, `Qty`, `OrderId`, `Timestamp` from Task 2; `SpscRing` from Task 3.
- Produces:
  - `namespace ob { constexpr std::size_t kRingCapacity = 1u << 20; using EventRing = SpscRing<L3Event, kRingCapacity>; }`
  - `namespace ob { class ItchParser { public: ItchParser(const uint8_t* begin, const uint8_t* end, std::string target_symbol, EventRing& out); void run(std::atomic<bool>& stop_requested); }; }`

**ITCH 5.0 message layout notes (little-cheatsheet embedded in the header impl):**

- All multi-byte fields are big-endian.
- Message framing: each ITCH block is prefixed with a 2-byte big-endian length in the sample archive format. For this project we assume the **unframed** stream (raw ITCH messages back-to-back) — the parser expects `begin..end` to be a sequence of messages. If your source has framing, strip it before construction.
- Message type is the first byte. Fixed per-type sizes.
- Timestamps are 6 bytes (48 bits), nanoseconds since midnight.
- Stock symbol in `R` messages is 8 ASCII bytes, padded with spaces.
- Prices are 4 bytes, fixed-point × 10⁴.
- Order reference numbers are 8 bytes.
- Stock locate is 2 bytes, unique per symbol per day.

Relevant sizes:
| Type | Size (bytes) |
|------|--------------|
| `S`  | 12 |
| `R`  | 39 |
| `A`  | 36 |
| `F`  | 40 |
| `E`  | 31 |
| `C`  | 36 |
| `X`  | 23 |
| `D`  | 19 |
| `U`  | 35 |

Any other type is skipped by looking up its length in a table.

- [ ] **Step 1: Create `include/ob/itch_parser.hpp`**

```cpp
#pragma once

#include "ob/spsc_ring.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <cstdint>
#include <string>

namespace ob {

constexpr std::size_t kRingCapacity = 1u << 20;
using EventRing = SpscRing<L3Event, kRingCapacity>;

class ItchParser {
public:
    ItchParser(const std::uint8_t* begin,
               const std::uint8_t* end,
               std::string target_symbol,
               EventRing& out);

    // Runs until end of stream or *stop_requested* becomes true. Blocking.
    void run(std::atomic<bool>& stop_requested);

    // Exposed for testing: the resolved stock_locate after seeing an R message.
    // Returns 0 if not yet resolved.
    std::uint16_t resolved_locate() const noexcept { return target_locate_; }

private:
    const std::uint8_t* cursor_;
    const std::uint8_t* end_;
    std::string         target_symbol_;
    std::uint16_t       target_locate_ = 0;
    EventRing&          out_;
};

}  // namespace ob
```

- [ ] **Step 2: Create `src/itch_parser.cpp`**

```cpp
#include "ob/itch_parser.hpp"

#include <cstring>
#include <emmintrin.h>  // _mm_pause
#include <utility>

namespace ob {

namespace {

inline std::uint16_t be16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((p[0] << 8) | p[1]);
}
inline std::uint32_t be32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) <<  8) |
            static_cast<std::uint32_t>(p[3]);
}
inline std::uint64_t be48(const std::uint8_t* p) {
    return (static_cast<std::uint64_t>(p[0]) << 40) |
           (static_cast<std::uint64_t>(p[1]) << 32) |
           (static_cast<std::uint64_t>(p[2]) << 24) |
           (static_cast<std::uint64_t>(p[3]) << 16) |
           (static_cast<std::uint64_t>(p[4]) <<  8) |
            static_cast<std::uint64_t>(p[5]);
}
inline std::uint64_t be64(const std::uint8_t* p) {
    return (static_cast<std::uint64_t>(p[0]) << 56) |
           (static_cast<std::uint64_t>(p[1]) << 48) |
           (static_cast<std::uint64_t>(p[2]) << 40) |
           (static_cast<std::uint64_t>(p[3]) << 32) |
           (static_cast<std::uint64_t>(p[4]) << 24) |
           (static_cast<std::uint64_t>(p[5]) << 16) |
           (static_cast<std::uint64_t>(p[6]) <<  8) |
            static_cast<std::uint64_t>(p[7]);
}

// ITCH 5.0 message sizes (per NASDAQ TotalView-ITCH 5.0 spec).
std::size_t message_size(std::uint8_t t) {
    switch (t) {
        case 'S': return 12;
        case 'R': return 39;
        case 'H': return 25;
        case 'Y': return 20;
        case 'L': return 26;
        case 'V': return 35;
        case 'W': return 12;
        case 'K': return 28;
        case 'J': return 35;
        case 'h': return 21;
        case 'A': return 36;
        case 'F': return 40;
        case 'E': return 31;
        case 'C': return 36;
        case 'X': return 23;
        case 'D': return 19;
        case 'U': return 35;
        case 'P': return 44;
        case 'Q': return 40;
        case 'B': return 19;
        case 'I': return 50;
        case 'N': return 20;
        default:  return 0;  // unknown -> caller aborts
    }
}

bool symbol_matches(const std::uint8_t* p, const std::string& target) {
    // ITCH stock field is 8 bytes, space-padded, uppercase ASCII.
    for (std::size_t i = 0; i < 8; ++i) {
        char c = (i < target.size()) ? target[i] : ' ';
        if (static_cast<char>(p[i]) != c) return false;
    }
    return true;
}

void push_blocking(EventRing& r, const L3Event& e, std::atomic<bool>& stop) {
    while (!r.try_push(e)) {
        if (stop.load(std::memory_order_acquire)) return;
        _mm_pause();
    }
}

}  // namespace

ItchParser::ItchParser(const std::uint8_t* begin,
                       const std::uint8_t* end,
                       std::string target_symbol,
                       EventRing& out)
    : cursor_(begin), end_(end),
      target_symbol_(std::move(target_symbol)), out_(out) {}

void ItchParser::run(std::atomic<bool>& stop_requested) {
    while (cursor_ < end_ && !stop_requested.load(std::memory_order_acquire)) {
        const std::uint8_t t = *cursor_;
        const std::size_t sz = message_size(t);
        if (sz == 0 || cursor_ + sz > end_) return;  // corrupt / unknown -> abort

        // Bootstrap: `R` (stock directory) — capture locate for target symbol.
        if (t == 'R') {
            // Layout: type(1) locate(2) tracking(2) ts(6) stock(8) ...
            std::uint16_t locate = be16(cursor_ + 1);
            const std::uint8_t* stock = cursor_ + 11;
            if (target_locate_ == 0 && symbol_matches(stock, target_symbol_)) {
                target_locate_ = locate;
            }
            cursor_ += sz;
            continue;
        }

        // Every book-affecting message has locate as bytes [1..2].
        const std::uint16_t locate = be16(cursor_ + 1);
        if (target_locate_ != 0 && locate != target_locate_) {
            cursor_ += sz;
            continue;
        }

        L3Event ev{};
        ev.ts_ns = be48(cursor_ + 5);   // common: locate(2) tracking(2) ts(6)

        switch (t) {
            case 'A': {
                // ts(6) order_ref(8) side(1) shares(4) stock(8) price(4)
                ev.order_id = be64(cursor_ + 11);
                ev.side     = (cursor_[19] == 'B') ? Side::Bid : Side::Ask;
                ev.qty      = be32(cursor_ + 20);
                ev.price    = static_cast<Price>(be32(cursor_ + 32));
                ev.kind     = L3Event::Kind::Add;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'F': {
                // Same as A but with 4-byte MPID at the end
                ev.order_id = be64(cursor_ + 11);
                ev.side     = (cursor_[19] == 'B') ? Side::Bid : Side::Ask;
                ev.qty      = be32(cursor_ + 20);
                ev.price    = static_cast<Price>(be32(cursor_ + 32));
                ev.kind     = L3Event::Kind::Add;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'E': {
                // ts(6) order_ref(8) executed_shares(4) match_number(8)
                ev.order_id = be64(cursor_ + 11);
                ev.qty      = be32(cursor_ + 19);
                ev.kind     = L3Event::Kind::Execute;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'C': {
                // ts(6) order_ref(8) executed_shares(4) match_number(8) printable(1) price(4)
                ev.order_id = be64(cursor_ + 11);
                ev.qty      = be32(cursor_ + 19);
                ev.price    = static_cast<Price>(be32(cursor_ + 32));
                ev.kind     = L3Event::Kind::ExecuteWithPrice;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'X': {
                // ts(6) order_ref(8) cancelled_shares(4)
                ev.order_id = be64(cursor_ + 11);
                ev.qty      = be32(cursor_ + 19);
                ev.kind     = L3Event::Kind::Cancel;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'D': {
                // ts(6) order_ref(8)
                ev.order_id = be64(cursor_ + 11);
                ev.kind     = L3Event::Kind::Delete;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'U': {
                // ts(6) old_ref(8) new_ref(8) shares(4) price(4)
                ev.order_id     = be64(cursor_ + 11);
                ev.new_order_id = be64(cursor_ + 19);
                ev.new_qty      = be32(cursor_ + 27);
                ev.new_price    = static_cast<Price>(be32(cursor_ + 31));
                ev.kind         = L3Event::Kind::Replace;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            default:
                // System event, hours, non-book messages: skip silently.
                break;
        }

        cursor_ += sz;
    }
}

}  // namespace ob
```

- [ ] **Step 3: Wire `src/itch_parser.cpp` into `ob_core`**

Extend `target_sources` in root `CMakeLists.txt`:
```cmake
target_sources(ob_core PRIVATE
    src/order_pool.cpp
    src/order_book.cpp
    src/itch_reader.cpp
    src/itch_parser.cpp
)
```

- [ ] **Step 4: Create `tests/test_itch_parser.cpp`**

```cpp
#include "ob/itch_parser.hpp"
#include "ob/spsc_ring.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <cstring>
#include <gtest/gtest.h>
#include <vector>

namespace {

void put_be16(std::vector<std::uint8_t>& v, std::uint16_t x) {
    v.push_back(static_cast<std::uint8_t>(x >> 8));
    v.push_back(static_cast<std::uint8_t>(x));
}
void put_be32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x >> 24));
    v.push_back(static_cast<std::uint8_t>(x >> 16));
    v.push_back(static_cast<std::uint8_t>(x >> 8));
    v.push_back(static_cast<std::uint8_t>(x));
}
void put_be48(std::vector<std::uint8_t>& v, std::uint64_t x) {
    v.push_back(static_cast<std::uint8_t>(x >> 40));
    v.push_back(static_cast<std::uint8_t>(x >> 32));
    v.push_back(static_cast<std::uint8_t>(x >> 24));
    v.push_back(static_cast<std::uint8_t>(x >> 16));
    v.push_back(static_cast<std::uint8_t>(x >> 8));
    v.push_back(static_cast<std::uint8_t>(x));
}
void put_be64(std::vector<std::uint8_t>& v, std::uint64_t x) {
    put_be32(v, static_cast<std::uint32_t>(x >> 32));
    put_be32(v, static_cast<std::uint32_t>(x));
}
void put_symbol8(std::vector<std::uint8_t>& v, const std::string& s) {
    for (std::size_t i = 0; i < 8; ++i) {
        v.push_back(i < s.size() ? static_cast<std::uint8_t>(s[i]) : ' ');
    }
}

// Emit a stock directory 'R' record establishing locate=7 for "AAPL".
void emit_R(std::vector<std::uint8_t>& v) {
    std::size_t start = v.size();
    v.push_back('R');
    put_be16(v, 7);            // locate
    put_be16(v, 0);            // tracking
    put_be48(v, 0);            // ts
    put_symbol8(v, "AAPL");
    for (int i = 0; i < 20; ++i) v.push_back(0);   // remaining fields
    (void)start;
    // Message length must equal 39. Adjust if we've overshot.
    while (v.size() - start < 39) v.push_back(0);
}

// Emit an Add order message for locate=7.
void emit_A(std::vector<std::uint8_t>& v,
            std::uint64_t ts, std::uint64_t oid, char side,
            std::uint32_t qty, std::uint32_t price) {
    std::size_t start = v.size();
    v.push_back('A');
    put_be16(v, 7);
    put_be16(v, 0);
    put_be48(v, ts);
    put_be64(v, oid);
    v.push_back(static_cast<std::uint8_t>(side));
    put_be32(v, qty);
    put_symbol8(v, "AAPL");
    put_be32(v, price);
    (void)start;
}

}  // namespace

TEST(ItchParserTest, ResolvesLocateFromR) {
    std::vector<std::uint8_t> buf;
    emit_R(buf);

    ob::EventRing ring;
    ob::ItchParser p(buf.data(), buf.data() + buf.size(), "AAPL", ring);
    std::atomic<bool> stop{false};
    p.run(stop);
    EXPECT_EQ(p.resolved_locate(), 7u);

    ob::L3Event ev;
    EXPECT_FALSE(ring.try_pop(ev));  // R alone produces no events
}

TEST(ItchParserTest, DecodesAddMessage) {
    std::vector<std::uint8_t> buf;
    emit_R(buf);
    emit_A(buf, /*ts*/ 1'000'000'000, /*oid*/ 42, 'B',
           /*qty*/ 100, /*price*/ 100'0000);  // $100.0000

    ob::EventRing ring;
    ob::ItchParser p(buf.data(), buf.data() + buf.size(), "AAPL", ring);
    std::atomic<bool> stop{false};
    p.run(stop);

    ob::L3Event ev;
    ASSERT_TRUE(ring.try_pop(ev));
    EXPECT_EQ(ev.kind, ob::L3Event::Kind::Add);
    EXPECT_EQ(ev.ts_ns, 1'000'000'000u);
    EXPECT_EQ(ev.order_id, 42u);
    EXPECT_EQ(ev.side, ob::Side::Bid);
    EXPECT_EQ(ev.qty, 100u);
    EXPECT_EQ(ev.price, 100'0000);
    EXPECT_FALSE(ring.try_pop(ev));
}

TEST(ItchParserTest, FiltersByLocate) {
    // Emit R with AAPL=7, then an A with locate=99 (foreign symbol).
    std::vector<std::uint8_t> buf;
    emit_R(buf);

    std::size_t start = buf.size();
    buf.push_back('A');
    put_be16(buf, 99);            // wrong locate
    put_be16(buf, 0);
    put_be48(buf, 1);
    put_be64(buf, 1);
    buf.push_back('B');
    put_be32(buf, 100);
    put_symbol8(buf, "MSFT");
    put_be32(buf, 500'0000);
    (void)start;

    ob::EventRing ring;
    ob::ItchParser p(buf.data(), buf.data() + buf.size(), "AAPL", ring);
    std::atomic<bool> stop{false};
    p.run(stop);

    ob::L3Event ev;
    EXPECT_FALSE(ring.try_pop(ev));
}
```

- [ ] **Step 5: Register and run**

Append `ob_add_test(test_itch_parser)` to `tests/CMakeLists.txt`. Then:
```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_itch_parser
```
Expected: 3 tests pass.

- [ ] **Step 6: Commit**

```bash
git add include/ob/itch_parser.hpp src/itch_parser.cpp \
    tests/test_itch_parser.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "parser: itch 5.0 decoder for l3 message subset"
```

---

## Task 9: Sinks — audit + snapshot

**Files:**
- Create: `include/ob/sinks.hpp`
- Create: `src/sinks.cpp`
- Create: `tests/test_sinks.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `L3Event`, `Price`, `Qty`, `Timestamp` from Task 2.
- Produces:
  - `namespace ob { struct AuditRecord { Timestamp exchange_ts_ns; Timestamp applied_ts_ns; L3Event event; Price best_bid; Price best_ask; Qty best_bid_qty; Qty best_ask_qty; uint8_t _pad[8]; }; }`
  - `namespace ob { struct SnapshotHeader { Timestamp ts_ns; uint16_t n_bid; uint16_t n_ask; uint32_t _pad; }; }`
  - `namespace ob { struct LevelEntry { Price price; uint64_t qty; uint32_t order_count; uint32_t _pad; }; }`
  - `namespace ob { class IAuditSink { public: virtual void write(const AuditRecord&) = 0; virtual void flush() = 0; virtual ~IAuditSink() = default; }; }`
  - `namespace ob { class FileAuditSink : public IAuditSink { public: explicit FileAuditSink(const std::string& path); ... }; }`
  - `namespace ob { class FileSnapshotSink { public: explicit FileSnapshotSink(const std::string& path); void write(const SnapshotHeader&, const LevelEntry* bids, const LevelEntry* asks); void flush(); }; }`
- Layouts are fixed-size and packed via `static_assert` so a Python reader can round-trip them.

- [ ] **Step 1: Create `include/ob/sinks.hpp`**

```cpp
#pragma once

#include "ob/types.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <type_traits>

namespace ob {

struct alignas(8) AuditRecord {
    Timestamp exchange_ts_ns;
    Timestamp applied_ts_ns;
    L3Event   event;          // 64 B
    Price     best_bid;
    Price     best_ask;
    Qty       best_bid_qty;
    Qty       best_ask_qty;
    std::uint8_t _pad[8];
};
static_assert(std::is_trivially_copyable_v<AuditRecord>);
static_assert(sizeof(AuditRecord) == 64 + 8 + 8 + 8 + 8 + 4 + 4 + 8);

struct alignas(8) SnapshotHeader {
    Timestamp     ts_ns;
    std::uint16_t n_bid;
    std::uint16_t n_ask;
    std::uint32_t _pad;
};
static_assert(sizeof(SnapshotHeader) == 16);

struct alignas(8) LevelEntry {
    Price         price;
    std::uint64_t qty;
    std::uint32_t order_count;
    std::uint32_t _pad;
};
static_assert(sizeof(LevelEntry) == 24);

class IAuditSink {
public:
    virtual void write(const AuditRecord&) = 0;
    virtual void flush()                   = 0;
    virtual ~IAuditSink()                  = default;
};

class FileAuditSink final : public IAuditSink {
public:
    explicit FileAuditSink(const std::string& path);
    ~FileAuditSink() override;

    FileAuditSink(const FileAuditSink&)            = delete;
    FileAuditSink& operator=(const FileAuditSink&) = delete;

    void write(const AuditRecord&) override;
    void flush() override;

private:
    std::FILE* fp_;
};

class FileSnapshotSink {
public:
    explicit FileSnapshotSink(const std::string& path);
    ~FileSnapshotSink();

    FileSnapshotSink(const FileSnapshotSink&)            = delete;
    FileSnapshotSink& operator=(const FileSnapshotSink&) = delete;

    void write(const SnapshotHeader& hdr,
               const LevelEntry* bids,
               const LevelEntry* asks);
    void flush();

private:
    std::FILE* fp_;
};

}  // namespace ob
```

- [ ] **Step 2: Create `src/sinks.cpp`**

```cpp
#include "ob/sinks.hpp"

#include <cerrno>
#include <cstdio>
#include <system_error>

namespace ob {

namespace {
std::FILE* open_write(const std::string& path) {
    std::FILE* fp = std::fopen(path.c_str(), "wb");
    if (fp == nullptr) {
        throw std::system_error(errno, std::generic_category(),
                                "sink open failed: " + path);
    }
    // 1 MiB stdio buffer to keep write() calls off the hot path.
    static thread_local char buf[1 << 20];
    std::setvbuf(fp, buf, _IOFBF, sizeof(buf));
    return fp;
}
}  // namespace

FileAuditSink::FileAuditSink(const std::string& path) : fp_(open_write(path)) {}

FileAuditSink::~FileAuditSink() {
    if (fp_ != nullptr) {
        std::fflush(fp_);
        std::fclose(fp_);
    }
}

void FileAuditSink::write(const AuditRecord& r) {
    std::fwrite(&r, sizeof(r), 1, fp_);
}

void FileAuditSink::flush() {
    std::fflush(fp_);
}

FileSnapshotSink::FileSnapshotSink(const std::string& path) : fp_(open_write(path)) {}

FileSnapshotSink::~FileSnapshotSink() {
    if (fp_ != nullptr) {
        std::fflush(fp_);
        std::fclose(fp_);
    }
}

void FileSnapshotSink::write(const SnapshotHeader& hdr,
                             const LevelEntry* bids,
                             const LevelEntry* asks) {
    std::fwrite(&hdr, sizeof(hdr), 1, fp_);
    if (hdr.n_bid) std::fwrite(bids, sizeof(LevelEntry), hdr.n_bid, fp_);
    if (hdr.n_ask) std::fwrite(asks, sizeof(LevelEntry), hdr.n_ask, fp_);
}

void FileSnapshotSink::flush() {
    std::fflush(fp_);
}

}  // namespace ob
```

- [ ] **Step 3: Wire into `ob_core`**

Extend `target_sources`:
```cmake
target_sources(ob_core PRIVATE
    src/order_pool.cpp
    src/order_book.cpp
    src/itch_reader.cpp
    src/itch_parser.cpp
    src/sinks.cpp
)
```

- [ ] **Step 4: Create `tests/test_sinks.cpp`**

```cpp
#include "ob/sinks.hpp"
#include "ob/types.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {
std::string tmp_path(const char* stem) {
    std::string p = std::string("/tmp/ob_sinks_test_") + stem + "_XXXXXX";
    std::vector<char> tmpl(p.begin(), p.end());
    tmpl.push_back(0);
    int fd = ::mkstemp(tmpl.data());
    if (fd < 0) throw std::runtime_error("mkstemp failed");
    ::close(fd);
    return std::string(tmpl.data());
}
}  // namespace

TEST(SinksTest, AuditRoundTrip) {
    std::string path = tmp_path("audit");
    ob::AuditRecord in{};
    in.exchange_ts_ns = 1'000'000'000;
    in.applied_ts_ns  = 1'000'000'123;
    in.event.kind     = ob::L3Event::Kind::Add;
    in.event.qty      = 100;
    in.event.price    = 500'0000;
    in.best_bid       = 499'0000;
    in.best_ask       = 501'0000;
    in.best_bid_qty   = 300;
    in.best_ask_qty   = 200;

    {
        ob::FileAuditSink sink(path);
        sink.write(in);
        sink.flush();
    }

    std::ifstream f(path, std::ios::binary);
    ob::AuditRecord out{};
    f.read(reinterpret_cast<char*>(&out), sizeof(out));
    EXPECT_EQ(f.gcount(), static_cast<std::streamsize>(sizeof(out)));
    EXPECT_EQ(out.exchange_ts_ns, in.exchange_ts_ns);
    EXPECT_EQ(out.best_bid, in.best_bid);
    EXPECT_EQ(out.best_ask, in.best_ask);
    std::remove(path.c_str());
}

TEST(SinksTest, SnapshotRoundTrip) {
    std::string path = tmp_path("snap");
    ob::SnapshotHeader hdr{};
    hdr.ts_ns = 42;
    hdr.n_bid = 2;
    hdr.n_ask = 1;
    ob::LevelEntry bids[2] = {
        {500'0000, 300, 3, 0},
        {499'0000, 100, 1, 0},
    };
    ob::LevelEntry asks[1] = {
        {501'0000, 200, 2, 0},
    };

    {
        ob::FileSnapshotSink sink(path);
        sink.write(hdr, bids, asks);
        sink.flush();
    }

    std::ifstream f(path, std::ios::binary);
    ob::SnapshotHeader h_out{};
    f.read(reinterpret_cast<char*>(&h_out), sizeof(h_out));
    EXPECT_EQ(h_out.ts_ns, 42u);
    EXPECT_EQ(h_out.n_bid, 2u);
    EXPECT_EQ(h_out.n_ask, 1u);

    ob::LevelEntry b0{}, b1{}, a0{};
    f.read(reinterpret_cast<char*>(&b0), sizeof(b0));
    f.read(reinterpret_cast<char*>(&b1), sizeof(b1));
    f.read(reinterpret_cast<char*>(&a0), sizeof(a0));
    EXPECT_EQ(b0.price, 500'0000);
    EXPECT_EQ(b0.qty, 300u);
    EXPECT_EQ(b1.price, 499'0000);
    EXPECT_EQ(a0.price, 501'0000);
    std::remove(path.c_str());
}
```

- [ ] **Step 5: Register and run**

Append `ob_add_test(test_sinks)` to `tests/CMakeLists.txt`. Then:
```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_sinks
```
Expected: 2 tests pass.

- [ ] **Step 6: Commit**

```bash
git add include/ob/sinks.hpp src/sinks.cpp \
    tests/test_sinks.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "sinks: file-backed audit and snapshot writers"
```

---

## Task 10: Match engine

**Files:**
- Create: `include/ob/match_engine.hpp`
- Create: `src/match_engine.cpp`
- Create: `tests/test_match_engine.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `EventRing` from Task 8; `OrderBook` from Task 5-6; `OrderPool` from Task 4; `IAuditSink`, `FileSnapshotSink`, `SnapshotHeader`, `LevelEntry` from Task 9; `L3Event`, `Timestamp` from Task 2.
- Produces:
  - `namespace ob { class MatchEngine { public: MatchEngine(EventRing& in, IAuditSink& audit, FileSnapshotSink* snap, Timestamp snap_interval_ns, std::size_t snap_depth); void run(std::atomic<bool>& producer_done); const OrderBook& book() const noexcept; const OrderPool& pool() const noexcept; std::uint64_t applied() const noexcept; }; }`
- `snap` may be `nullptr` to disable snapshotting.

- [ ] **Step 1: Create `include/ob/match_engine.hpp`**

```cpp
#pragma once

#include "ob/itch_parser.hpp"     // for EventRing
#include "ob/order_book.hpp"
#include "ob/order_pool.hpp"
#include "ob/sinks.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace ob {

class MatchEngine {
public:
    MatchEngine(EventRing& in,
                IAuditSink& audit,
                FileSnapshotSink* snap,
                Timestamp snap_interval_ns,
                std::size_t snap_depth);

    // Blocking. Runs on Thread B. Returns when *producer_done* is set and ring
    // is drained.
    void run(std::atomic<bool>& producer_done);

    const OrderBook& book() const noexcept { return book_; }
    const OrderPool& pool() const noexcept { return pool_; }
    std::uint64_t   applied() const noexcept { return applied_; }

private:
    void apply(const L3Event& ev);
    void maybe_snapshot(Timestamp ev_ts);
    void write_audit(const L3Event& ev, Timestamp applied_ts);
    Timestamp now_ns() const noexcept;

    EventRing&        in_;
    IAuditSink&       audit_;
    FileSnapshotSink* snap_;
    Timestamp         snap_interval_ns_;
    std::size_t       snap_depth_;

    OrderBook         book_;
    OrderPool         pool_;
    Timestamp         next_snap_ts_ = 0;
    std::uint64_t     applied_      = 0;
};

}  // namespace ob
```

- [ ] **Step 2: Create `src/match_engine.cpp`**

```cpp
#include "ob/match_engine.hpp"

#include <chrono>
#include <emmintrin.h>
#include <vector>

namespace ob {

MatchEngine::MatchEngine(EventRing& in,
                         IAuditSink& audit,
                         FileSnapshotSink* snap,
                         Timestamp snap_interval_ns,
                         std::size_t snap_depth)
    : in_(in), audit_(audit), snap_(snap),
      snap_interval_ns_(snap_interval_ns), snap_depth_(snap_depth) {}

Timestamp MatchEngine::now_ns() const noexcept {
    using clock = std::chrono::steady_clock;
    return static_cast<Timestamp>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            clock::now().time_since_epoch()).count());
}

void MatchEngine::write_audit(const L3Event& ev, Timestamp applied_ts) {
    AuditRecord r{};
    r.exchange_ts_ns = ev.ts_ns;
    r.applied_ts_ns  = applied_ts;
    r.event          = ev;
    r.best_bid       = book_.best_bid();
    r.best_ask       = book_.best_ask();
    r.best_bid_qty   = book_.best_bid_qty();
    r.best_ask_qty   = book_.best_ask_qty();
    audit_.write(r);
}

void MatchEngine::maybe_snapshot(Timestamp ev_ts) {
    if (snap_ == nullptr) return;
    if (next_snap_ts_ == 0) {
        next_snap_ts_ = ev_ts + snap_interval_ns_;
        return;
    }
    if (ev_ts < next_snap_ts_) return;

    std::vector<LevelEntry> bids;
    std::vector<LevelEntry> asks;
    bids.reserve(snap_depth_);
    asks.reserve(snap_depth_);
    book_.top_bids(snap_depth_, [&](Price p, std::uint64_t q, std::uint32_t n) {
        bids.push_back({p, q, n, 0});
    });
    book_.top_asks(snap_depth_, [&](Price p, std::uint64_t q, std::uint32_t n) {
        asks.push_back({p, q, n, 0});
    });

    SnapshotHeader h{};
    h.ts_ns = ev_ts;
    h.n_bid = static_cast<std::uint16_t>(bids.size());
    h.n_ask = static_cast<std::uint16_t>(asks.size());
    snap_->write(h, bids.data(), asks.data());
    next_snap_ts_ = ev_ts + snap_interval_ns_;
}

void MatchEngine::apply(const L3Event& ev) {
    using K = L3Event::Kind;
    switch (ev.kind) {
        case K::Add: {
            Order* o = pool_.alloc();
            o->id         = ev.order_id;
            o->qty        = ev.qty;
            o->price      = ev.price;
            o->side       = ev.side;
            o->enqueue_ts = ev.ts_ns;
            book_.add(o);
            break;
        }
        case K::Execute: {
            if (Order* evicted = book_.execute(ev.order_id, ev.qty)) pool_.free(evicted);
            break;
        }
        case K::ExecuteWithPrice: {
            if (Order* evicted = book_.execute_with_price(ev.order_id, ev.qty, ev.price))
                pool_.free(evicted);
            break;
        }
        case K::Cancel: {
            if (Order* evicted = book_.cancel(ev.order_id, ev.qty)) pool_.free(evicted);
            break;
        }
        case K::Delete: {
            if (Order* evicted = book_.delete_order(ev.order_id)) pool_.free(evicted);
            break;
        }
        case K::Replace: {
            if (Order* old = book_.delete_order(ev.order_id)) pool_.free(old);
            Order* o = pool_.alloc();
            o->id         = ev.new_order_id;
            o->qty        = ev.new_qty;
            o->price      = ev.new_price;
            // Replace preserves side; the deleted order carried it.
            // If the delete failed (unknown id), we still emit the new resting order
            // with the side from the incoming event (parser copies from context).
            o->side       = ev.side;
            o->enqueue_ts = ev.ts_ns;
            book_.add(o);
            break;
        }
    }
    ++applied_;
}

void MatchEngine::run(std::atomic<bool>& producer_done) {
    L3Event ev;
    for (;;) {
        if (in_.try_pop(ev)) {
            const Timestamp applied_ts = now_ns();
            apply(ev);
            write_audit(ev, applied_ts);
            maybe_snapshot(ev.ts_ns);
        } else if (producer_done.load(std::memory_order_acquire)) {
            // Drain remaining events.
            if (!in_.try_pop(ev)) break;
            const Timestamp applied_ts = now_ns();
            apply(ev);
            write_audit(ev, applied_ts);
            maybe_snapshot(ev.ts_ns);
        } else {
            _mm_pause();
        }
    }
    audit_.flush();
    if (snap_ != nullptr) snap_->flush();
}

}  // namespace ob
```

**Note on `Replace` side handling:** ITCH `U` messages carry the old order ref number but not the side; the side is inherited from the deleted order. The parser in Task 8 does not populate `ev.side` for `U` — so before the engine calls `book_.add(new_order)`, it must look up the old order's side. Fix in the engine implementation: before the delete, snapshot the side.

Update `apply` for `K::Replace`:

```cpp
        case K::Replace: {
            Side side = Side::Bid;
            if (Order* prev = book_.find(ev.order_id)) side = prev->side;
            if (Order* old = book_.delete_order(ev.order_id)) pool_.free(old);
            Order* o = pool_.alloc();
            o->id         = ev.new_order_id;
            o->qty        = ev.new_qty;
            o->price      = ev.new_price;
            o->side       = side;
            o->enqueue_ts = ev.ts_ns;
            book_.add(o);
            break;
        }
```

Use this version (replace the earlier `K::Replace` block with this one).

- [ ] **Step 3: Wire into `ob_core`**

Extend `target_sources`:
```cmake
target_sources(ob_core PRIVATE
    src/order_pool.cpp
    src/order_book.cpp
    src/itch_reader.cpp
    src/itch_parser.cpp
    src/sinks.cpp
    src/match_engine.cpp
)
```

- [ ] **Step 4: Create `tests/test_match_engine.cpp`**

```cpp
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"
#include "ob/spsc_ring.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <gtest/gtest.h>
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
    ob::EventRing ring;
    InMemoryAudit audit;
    ob::MatchEngine engine(ring, audit, /*snap*/ nullptr,
                           /*snap_interval*/ 1'000'000, /*depth*/ 10);

    std::atomic<bool> done{false};
    std::thread t([&] { engine.run(done); });

    ASSERT_TRUE(ring.try_push(add_ev(1, ob::Side::Bid, 10000, 100, 1)));
    ASSERT_TRUE(ring.try_push(add_ev(2, ob::Side::Ask, 10100, 200, 2)));
    ASSERT_TRUE(ring.try_push(exec_ev(1, 40, 3)));
    ASSERT_TRUE(ring.try_push(del_ev(2, 4)));

    // Wait for the engine to drain.
    while (engine.applied() < 4) std::this_thread::yield();
    done.store(true, std::memory_order_release);
    t.join();

    EXPECT_EQ(audit.records.size(), 4u);
    EXPECT_EQ(engine.book().best_bid_qty(), 60u);
    EXPECT_EQ(engine.book().best_ask_qty(), 0u);
    EXPECT_TRUE(engine.book().check_invariants());
    EXPECT_EQ(engine.pool().live_count(), 1u);  // order 1 still resident
}

TEST(MatchEngineTest, NoLeaksAfterFullDelete) {
    ob::EventRing ring;
    InMemoryAudit audit;
    ob::MatchEngine engine(ring, audit, nullptr, 1'000'000, 10);

    std::atomic<bool> done{false};
    std::thread t([&] { engine.run(done); });

    ASSERT_TRUE(ring.try_push(add_ev(1, ob::Side::Bid, 10000, 100, 1)));
    ASSERT_TRUE(ring.try_push(del_ev(1, 2)));

    while (engine.applied() < 2) std::this_thread::yield();
    done.store(true, std::memory_order_release);
    t.join();

    EXPECT_EQ(engine.pool().live_count(), 0u);
}
```

- [ ] **Step 5: Register and run**

Append `ob_add_test(test_match_engine)` to `tests/CMakeLists.txt`. Then:
```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_match_engine
```
Expected: 2 tests pass. Run under ASan as well (build-debug).

- [ ] **Step 6: Commit**

```bash
git add include/ob/match_engine.hpp src/match_engine.cpp \
    tests/test_match_engine.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "engine: apply events to book with audit + snapshot"
```

---

## Task 11: CLI — `replay_itch`

**Files:**
- Create: `apps/replay_itch.cpp`
- Modify: `apps/CMakeLists.txt`

**Interfaces:**
- Consumes: everything (reader, parser, engine, sinks).
- Produces: an executable `replay_itch` with the CLI shape:
  ```
  replay_itch --file <path> --symbol <TICKER> [--audit <path>] [--snapshot <path>]
              [--snap-interval-ns <N>] [--snap-depth <N>]
  ```

- [ ] **Step 1: Create `apps/replay_itch.cpp`**

```cpp
#include "ob/itch_parser.hpp"
#include "ob/itch_reader.hpp"
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

namespace {

struct Args {
    std::string       file;
    std::string       symbol;
    std::string       audit_path;
    std::string       snapshot_path;
    std::uint64_t     snap_interval_ns = 1'000'000;   // 1 ms
    std::size_t       snap_depth       = 10;
};

Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        std::string k = argv[i];
        auto need = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << name << "\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if      (k == "--file")             a.file             = need("--file");
        else if (k == "--symbol")           a.symbol           = need("--symbol");
        else if (k == "--audit")            a.audit_path       = need("--audit");
        else if (k == "--snapshot")         a.snapshot_path    = need("--snapshot");
        else if (k == "--snap-interval-ns") a.snap_interval_ns = std::stoull(need("--snap-interval-ns"));
        else if (k == "--snap-depth")       a.snap_depth       = static_cast<std::size_t>(std::stoull(need("--snap-depth")));
        else {
            std::cerr << "unknown arg: " << k << "\n";
            std::exit(2);
        }
    }
    if (a.file.empty() || a.symbol.empty()) {
        std::cerr << "usage: replay_itch --file <path> --symbol <TICKER>"
                     " [--audit <path>] [--snapshot <path>]"
                     " [--snap-interval-ns <N>] [--snap-depth <N>]\n";
        std::exit(2);
    }
    return a;
}

class NullAudit : public ob::IAuditSink {
public:
    void write(const ob::AuditRecord&) override {}
    void flush() override {}
};

}  // namespace

int main(int argc, char** argv) {
    const Args args = parse_args(argc, argv);
    ob::ItchReader reader(args.file);
    ob::EventRing  ring;

    std::unique_ptr<ob::IAuditSink> audit;
    if (!args.audit_path.empty()) audit = std::make_unique<ob::FileAuditSink>(args.audit_path);
    else                          audit = std::make_unique<NullAudit>();

    std::unique_ptr<ob::FileSnapshotSink> snap;
    if (!args.snapshot_path.empty())
        snap = std::make_unique<ob::FileSnapshotSink>(args.snapshot_path);

    ob::ItchParser parser(reader.begin(), reader.end(), args.symbol, ring);
    ob::MatchEngine engine(ring, *audit, snap.get(),
                           args.snap_interval_ns, args.snap_depth);

    std::atomic<bool> producer_done{false};
    std::atomic<bool> stop_requested{false};

    std::thread parser_thread([&] {
        parser.run(stop_requested);
        producer_done.store(true, std::memory_order_release);
    });

    engine.run(producer_done);
    parser_thread.join();

    std::cout << "applied=" << engine.applied()
              << " resident=" << engine.book().resident_orders()
              << " live_orders_in_pool=" << engine.pool().live_count()
              << " best_bid=" << engine.book().best_bid()
              << " best_ask=" << engine.book().best_ask()
              << "\n";
    return 0;
}
```

- [ ] **Step 2: Replace `apps/CMakeLists.txt`**

```cmake
add_executable(replay_itch replay_itch.cpp)
target_link_libraries(replay_itch PRIVATE ob_core ob_warnings ob_sanitizers Threads::Threads)
```

Add at the top of the root `CMakeLists.txt` (or already there from Task 3 in `tests/CMakeLists.txt`) a `find_package(Threads REQUIRED)` if not yet present in a scope that reaches `apps/`. Simplest: move `find_package(Threads REQUIRED)` from `tests/CMakeLists.txt` to root `CMakeLists.txt` and drop it from `tests/`.

- [ ] **Step 3: Build**

```bash
cmake --build build -j
```
Expected: `build/apps/replay_itch` produced.

- [ ] **Step 4: Smoke-test on an empty file**

```bash
printf '' > /tmp/empty.itch
./build/apps/replay_itch --file /tmp/empty.itch --symbol AAPL
```
Expected: single line output with `applied=0 resident=0 live_orders_in_pool=0 best_bid=<int64 min> best_ask=<int64 max>`.

- [ ] **Step 5: Commit**

```bash
git add apps/replay_itch.cpp apps/CMakeLists.txt CMakeLists.txt tests/CMakeLists.txt
git commit -m "cli: replay_itch entry point"
```

---

## Task 12: Golden scenario test

**Files:**
- Create: `tests/fixtures/golden_scenario_builder.hpp` (helper to author the fixture in code)
- Create: `tests/test_golden_scenario.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: everything.
- Produces: an end-to-end test that authors a ~30-message ITCH byte sequence in code, runs it through parser → ring → engine, and asserts book state after each message.

We author the fixture in-code (as a `std::vector<uint8_t>`) rather than committing a binary file — it's easier to review, easier to change, and doesn't need a hex editor.

- [ ] **Step 1: Create `tests/fixtures/golden_scenario_builder.hpp`**

```cpp
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ob::test {

class ItchBuilder {
public:
    ItchBuilder& R(std::uint16_t locate, const std::string& symbol) {
        std::size_t start = buf_.size();
        buf_.push_back('R');
        be16(locate);
        be16(0);              // tracking
        be48(0);              // ts
        symbol8(symbol);
        while (buf_.size() - start < 39) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& A(std::uint16_t locate, std::uint64_t ts, std::uint64_t oid,
                   char side, std::uint32_t qty, const std::string& sym,
                   std::uint32_t price) {
        std::size_t start = buf_.size();
        buf_.push_back('A');
        be16(locate); be16(0); be48(ts); be64(oid);
        buf_.push_back(static_cast<std::uint8_t>(side));
        be32(qty); symbol8(sym); be32(price);
        while (buf_.size() - start < 36) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& E(std::uint16_t locate, std::uint64_t ts, std::uint64_t oid,
                   std::uint32_t executed) {
        std::size_t start = buf_.size();
        buf_.push_back('E');
        be16(locate); be16(0); be48(ts); be64(oid); be32(executed); be64(0);
        while (buf_.size() - start < 31) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& X(std::uint16_t locate, std::uint64_t ts, std::uint64_t oid,
                   std::uint32_t cancelled) {
        std::size_t start = buf_.size();
        buf_.push_back('X');
        be16(locate); be16(0); be48(ts); be64(oid); be32(cancelled);
        while (buf_.size() - start < 23) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& D(std::uint16_t locate, std::uint64_t ts, std::uint64_t oid) {
        std::size_t start = buf_.size();
        buf_.push_back('D');
        be16(locate); be16(0); be48(ts); be64(oid);
        while (buf_.size() - start < 19) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& U(std::uint16_t locate, std::uint64_t ts,
                   std::uint64_t old_oid, std::uint64_t new_oid,
                   std::uint32_t shares, std::uint32_t price) {
        std::size_t start = buf_.size();
        buf_.push_back('U');
        be16(locate); be16(0); be48(ts); be64(old_oid); be64(new_oid);
        be32(shares); be32(price);
        while (buf_.size() - start < 35) buf_.push_back(0);
        return *this;
    }

    const std::vector<std::uint8_t>& bytes() const { return buf_; }

private:
    void be16(std::uint16_t x) {
        buf_.push_back(static_cast<std::uint8_t>(x >> 8));
        buf_.push_back(static_cast<std::uint8_t>(x));
    }
    void be32(std::uint32_t x) {
        buf_.push_back(static_cast<std::uint8_t>(x >> 24));
        buf_.push_back(static_cast<std::uint8_t>(x >> 16));
        buf_.push_back(static_cast<std::uint8_t>(x >> 8));
        buf_.push_back(static_cast<std::uint8_t>(x));
    }
    void be48(std::uint64_t x) {
        buf_.push_back(static_cast<std::uint8_t>(x >> 40));
        buf_.push_back(static_cast<std::uint8_t>(x >> 32));
        buf_.push_back(static_cast<std::uint8_t>(x >> 24));
        buf_.push_back(static_cast<std::uint8_t>(x >> 16));
        buf_.push_back(static_cast<std::uint8_t>(x >> 8));
        buf_.push_back(static_cast<std::uint8_t>(x));
    }
    void be64(std::uint64_t x) {
        be32(static_cast<std::uint32_t>(x >> 32));
        be32(static_cast<std::uint32_t>(x));
    }
    void symbol8(const std::string& s) {
        for (std::size_t i = 0; i < 8; ++i) {
            buf_.push_back(i < s.size() ? static_cast<std::uint8_t>(s[i]) : ' ');
        }
    }

    std::vector<std::uint8_t> buf_;
};

}  // namespace ob::test
```

- [ ] **Step 2: Create `tests/test_golden_scenario.cpp`**

```cpp
#include "fixtures/golden_scenario_builder.hpp"
#include "ob/itch_parser.hpp"
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"

#include <atomic>
#include <gtest/gtest.h>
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
    // Directory establishes locate 7 = AAPL.
    b.R(7, "AAPL");
    // Sparse book scenario:
    //   Add bid 1@100.00 x 100
    //   Add bid 2@99.90 x 200
    //   Add bid 3@100.00 x 50   -> level 100.00 has 150 total, FIFO=[1,3]
    //   Add ask 4@100.10 x 300
    //   Execute order 1 by 40   -> order 1 has 60 left, level 100.00 has 110
    //   Cancel order 2 by 100   -> order 2 has 100 left, level 99.90 has 100
    //   Delete order 3          -> level 100.00 has 60 (only order 1)
    //   Replace order 4 -> 5 at 100.05, qty 250 (side inherited: Ask)
    b.A(7, 1, 1, 'B', 100,  "AAPL", 100'0000);
    b.A(7, 2, 2, 'B', 200,  "AAPL",  99'9000);
    b.A(7, 3, 3, 'B',  50,  "AAPL", 100'0000);
    b.A(7, 4, 4, 'S', 300,  "AAPL", 100'1000);
    b.E(7, 5, 1, 40);
    b.X(7, 6, 2, 100);
    b.D(7, 7, 3);
    b.U(7, 8, 4, 5, 250, 100'0500);

    ob::EventRing ring;
    InMemoryAudit audit;
    ob::MatchEngine engine(ring, audit, nullptr, 1'000'000, 10);

    std::atomic<bool> stop{false}, done{false};
    std::thread parser_thread([&] {
        ob::ItchParser p(b.bytes().data(), b.bytes().data() + b.bytes().size(),
                         "AAPL", ring);
        p.run(stop);
        done.store(true, std::memory_order_release);
    });
    engine.run(done);
    parser_thread.join();

    EXPECT_EQ(engine.applied(), 8u);
    EXPECT_TRUE(engine.book().check_invariants());

    // After the sequence:
    //   Bid 100.0000 -> 60 (order 1)
    //   Bid  99.9000 -> 100 (order 2)
    //   Ask 100.0500 -> 250 (order 5)
    EXPECT_EQ(engine.book().best_bid(), 100'0000);
    EXPECT_EQ(engine.book().best_bid_qty(), 60u);
    EXPECT_EQ(engine.book().best_ask(), 100'0500);
    EXPECT_EQ(engine.book().best_ask_qty(), 250u);

    // Order 3 fully deleted, order 4 replaced -> pool should have freed 2 nodes.
    EXPECT_EQ(engine.pool().live_count(), engine.book().resident_orders());
    EXPECT_EQ(engine.book().resident_orders(), 3u);
}
```

- [ ] **Step 3: Register and run**

Append to `tests/CMakeLists.txt`:
```cmake
ob_add_test(test_golden_scenario)
target_include_directories(test_golden_scenario PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
```

Then:
```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R test_golden_scenario
```
Expected: passes.

- [ ] **Step 4: Run under ASan+UBSan**

```bash
cmake --build build-debug -j
ctest --test-dir build-debug --output-on-failure -R test_golden_scenario
```
Expected: passes; no sanitizer reports.

- [ ] **Step 5: Commit**

```bash
git add tests/fixtures/golden_scenario_builder.hpp \
    tests/test_golden_scenario.cpp tests/CMakeLists.txt
git commit -m "test: end-to-end golden scenario"
```

---

## Task 13: Benchmark harness

**Files:**
- Create: `benchmarks/bench_book.cpp`
- Create: `benchmarks/bench_ring.cpp`
- Create: `benchmarks/bench_end_to_end.cpp`
- Modify: `benchmarks/CMakeLists.txt`

**Interfaces:**
- Consumes: everything.
- Produces: three `google/benchmark` executables. `bench_book` and `bench_ring` measure the isolated components. `bench_end_to_end` requires a pre-built AAPL fixture (constructed in-process via `ItchBuilder` for CI-scale runs, or read from a file via `--file` for real-tape runs).

- [ ] **Step 1: Replace `benchmarks/CMakeLists.txt`**

```cmake
function(ob_add_bench name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE
        ob_core benchmark::benchmark Threads::Threads ob_warnings ob_sanitizers)
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/tests)
endfunction()

ob_add_bench(bench_book)
ob_add_bench(bench_ring)
ob_add_bench(bench_end_to_end)
```

- [ ] **Step 2: Create `benchmarks/bench_book.cpp`**

```cpp
#include "ob/order_book.hpp"
#include "ob/order_pool.hpp"

#include <benchmark/benchmark.h>
#include <random>
#include <vector>

static void bm_add_delete(benchmark::State& state) {
    ob::OrderPool pool;
    ob::OrderBook book;
    std::mt19937_64 rng(42);
    std::uniform_int_distribution<ob::Price> price_dist(9950'0000, 10050'0000);
    std::uniform_int_distribution<ob::Qty>   qty_dist(1, 500);

    ob::OrderId next_id = 1;
    // Warm the book with 1000 resting orders so lookups are non-trivial.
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
    // 10 orders at the top-of-book bid.
    for (int i = 0; i < 10; ++i) {
        ob::Order* o = pool.alloc();
        o->id = next_id++; o->qty = 100; o->price = 10000'0000;
        o->side = ob::Side::Bid; o->enqueue_ts = 0;
        book.add(o);
    }
    ob::OrderId head = 1;

    for (auto _ : state) {
        // Execute head fully, then re-add so the level stays populated.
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
```

- [ ] **Step 3: Create `benchmarks/bench_ring.cpp`**

```cpp
#include "ob/spsc_ring.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <benchmark/benchmark.h>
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
    ob::SpscRing<ob::L3Event, 1024> ring;
    std::atomic<bool> stop{false};
    std::thread consumer([&] {
        ob::L3Event ev{};
        while (!stop.load(std::memory_order_acquire)) {
            ring.try_pop(ev);
            benchmark::DoNotOptimize(ev);
        }
    });
    ob::L3Event ev{};
    for (auto _ : state) {
        for (int i = 0; i < kBatch; ++i) {
            while (!ring.try_push(ev)) { /* spin */ }
        }
    }
    state.SetItemsProcessed(state.iterations() * kBatch);
    stop.store(true, std::memory_order_release);
    consumer.join();
}
BENCHMARK(bm_ring_two_threads);

BENCHMARK_MAIN();
```

- [ ] **Step 4: Create `benchmarks/bench_end_to_end.cpp`**

```cpp
#include "fixtures/golden_scenario_builder.hpp"
#include "ob/itch_parser.hpp"
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"

#include <atomic>
#include <benchmark/benchmark.h>
#include <random>
#include <thread>
#include <vector>

namespace {

class NullAudit : public ob::IAuditSink {
public:
    void write(const ob::AuditRecord&) override {}
    void flush() override {}
};

// Build a synthetic AAPL tape of `n_events` messages: 40% add, 40% delete, 20% execute.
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
        ob::EventRing ring;
        NullAudit audit;
        ob::MatchEngine engine(ring, audit, nullptr, 1'000'000, 10);
        std::atomic<bool> stop{false}, done{false};
        std::thread parser_thread([&] {
            ob::ItchParser p(tape.data(), tape.data() + tape.size(),
                             "AAPL", ring);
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
```

- [ ] **Step 5: Build in Release**

```bash
cmake --build build -j
```
Expected: three benchmark executables under `build/benchmarks/`.

- [ ] **Step 6: Smoke run**

```bash
./build/benchmarks/bench_book       --benchmark_min_time=0.5s
./build/benchmarks/bench_ring       --benchmark_min_time=0.5s
./build/benchmarks/bench_end_to_end --benchmark_min_time=0.5s
```
Expected: each prints per-op timings without crashing.

- [ ] **Step 7: Commit**

```bash
git add benchmarks/bench_book.cpp benchmarks/bench_ring.cpp \
    benchmarks/bench_end_to_end.cpp benchmarks/CMakeLists.txt
git commit -m "bench: book, ring, and end-to-end benchmarks"
```

---

## Task 14: Before/after benchmark harness (four rows)

**Files:**
- Create: `scripts/run_benchmarks.sh`
- Create: `benchmarks/reports/README.md`
- Modify: root `README.md` (add the table + how to read it)

**Interfaces:**
- Consumes: `bench_end_to_end` from Task 13.
- Produces: a script that reproduces the four-row before/after table by building four separate release targets from labeled git tags and running each.

The four configurations from the spec:
1. **`baseline`**: `new`/`delete` per order (no pool), no cache-line padding, `std::queue` in place of `std::deque`.
2. **`+pool`**: adds `OrderPool`.
3. **`+padding`**: adds `alignas(64)` on ring cursors and event.
4. **`+mmap`**: adds `mmap` reader (vs. buffered `read()`).

We do not implement the baseline variants as separate code paths — instead we label the git history so an interviewer can `git diff v-baseline..v-plus-pool` and see the change. The script re-runs benchmarks at each tag.

- [ ] **Step 1: Create `scripts/run_benchmarks.sh`**

```bash
#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

TAGS=(bench-baseline bench-plus-pool bench-plus-padding bench-plus-mmap)

for tag in "${TAGS[@]}"; do
    if ! git rev-parse "$tag" >/dev/null 2>&1; then
        echo "Tag $tag not found; skipping." >&2
        continue
    fi
    echo "=== $tag ==="
    git worktree add --detach "build-$tag" "$tag" >/dev/null
    (
        cd "build-$tag"
        cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
        cmake --build build -j >/dev/null
        # Pin to 2 isolated cores if available; fall back to nice.
        if command -v taskset >/dev/null; then
            taskset -c 2,3 ./build/benchmarks/bench_end_to_end \
                --benchmark_min_time=2s \
                --benchmark_out="../benchmarks/reports/$tag.json" \
                --benchmark_out_format=json
        else
            nice -n -20 ./build/benchmarks/bench_end_to_end \
                --benchmark_min_time=2s \
                --benchmark_out="../benchmarks/reports/$tag.json" \
                --benchmark_out_format=json
        fi
    )
    git worktree remove --force "build-$tag"
done

echo "Results in benchmarks/reports/*.json"
```

Make executable:
```bash
chmod +x scripts/run_benchmarks.sh
```

- [ ] **Step 2: Create `benchmarks/reports/README.md`**

```markdown
# Benchmark reports

`run_benchmarks.sh` writes one JSON per tag here. Each JSON is the raw output
of `google/benchmark --benchmark_out_format=json`.

The perf-story tags on this branch:

| Tag                    | What changed                             |
|------------------------|------------------------------------------|
| `bench-baseline`       | `new`/`delete` per order, no padding, `std::queue` |
| `bench-plus-pool`      | + `OrderPool` (slab + freelist)          |
| `bench-plus-padding`   | + `alignas(64)` on ring cursors + `L3Event` |
| `bench-plus-mmap`      | + `mmap` reader (vs buffered `read()`)   |

To reproduce a single tag locally:

```
git checkout <tag>
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
taskset -c 2,3 ./build/benchmarks/bench_end_to_end --benchmark_min_time=2s
```
```

- [ ] **Step 3: Add the four-row table to root `README.md`**

Append this section to `README.md`:

```markdown
## Benchmarks

Ran on: `<HW/OS placeholder — fill after first run>`. Two cores isolated,
`bench_end_to_end` with 1M synthetic events, min time 2s.

| Config              | P50 latency | P99 latency | Throughput (msg/s) | Cache miss rate |
|---------------------|-------------|-------------|--------------------|-----------------|
| baseline            | `<ns>`      | `<ns>`      | `<n>`              | `<%>`           |
| + OrderPool         | `<ns>`      | `<ns>`      | `<n>`              | `<%>`           |
| + cache-line pad    | `<ns>`      | `<ns>`      | `<n>`              | `<%>`           |
| + mmap reader       | `<ns>`      | `<ns>`      | `<n>`              | `<%>`           |

Reproduce: `./scripts/run_benchmarks.sh` — writes `benchmarks/reports/*.json`.
```

The placeholders in the table are the **only** intentionally-empty cells; they
are filled during the benchmark run, not during implementation. Every other
part of the code and docs must be complete.

- [ ] **Step 4: Commit**

```bash
git add scripts/run_benchmarks.sh benchmarks/reports/README.md README.md
git commit -m "bench: reproducible before/after harness across tags"
```

**Note:** The four labeled tags (`bench-baseline`, etc.) are created during the
benchmark-authoring phase after implementation is otherwise complete. The
labeling itself is not a code change — it's a `git tag` on the commit that
introduced each optimization. Suggested workflow:

1. After Task 15 (Docker) is done and everything green, check `git log` for
   the commits that introduced pool / padding / mmap.
2. `git tag bench-plus-pool <sha-of-pool-commit>`, and so on.
3. `bench-baseline` is a synthetic tag on the parent of the pool commit; if
   the codebase never had a `new/delete` variant, create a branch that
   temporarily reverts the pool and `mmap` changes to serve as the baseline,
   tag that commit, then delete the branch.

## Task 15: Docker + fetch script

**Files:**
- Create: `docker/Dockerfile`
- Create: `docker/compose.yml`
- Create: `scripts/fetch_itch_sample.sh`
- Modify: `README.md`

**Interfaces:**
- Consumes: nothing beyond the source tree.
- Produces: `docker compose run bench` executes `scripts/run_benchmarks.sh` inside a Linux image with `perf`, `valgrind`, and the compilers installed.

- [ ] **Step 1: Create `docker/Dockerfile`**

```dockerfile
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build git ca-certificates curl \
        clang-18 gcc-13 g++-13 \
        linux-tools-generic valgrind \
    && rm -rf /var/lib/apt/lists/*

# Make `perf` findable regardless of kernel version.
RUN ln -sf /usr/lib/linux-tools/*/perf /usr/local/bin/perf || true

WORKDIR /work
```

- [ ] **Step 2: Create `docker/compose.yml`**

```yaml
services:
  bench:
    build: .
    working_dir: /work
    volumes:
      - ../:/work
    command: ["bash", "scripts/run_benchmarks.sh"]
    # perf needs relaxed capabilities; adjust to your host tolerance.
    cap_add:
      - SYS_ADMIN
    security_opt:
      - seccomp:unconfined
```

- [ ] **Step 3: Create `scripts/fetch_itch_sample.sh`**

```bash
#!/usr/bin/env bash
set -euo pipefail

# NASDAQ publishes sample ITCH 5.0 files at:
#   https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/
# Names look like: 01302019.NASDAQ_ITCH50.gz (30 Jan 2019 full day).
# The archive requires no auth. Files are 3-8 GB compressed.
#
# Usage: scripts/fetch_itch_sample.sh <YYYYMMDD>
# Example: scripts/fetch_itch_sample.sh 01302019

if [ $# -ne 1 ]; then
    echo "usage: $0 <MMDDYYYY, e.g. 01302019>" >&2
    exit 2
fi

DATE="$1"
URL="https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/${DATE}.NASDAQ_ITCH50.gz"
DEST="tests/fixtures/${DATE}.NASDAQ_ITCH50"

echo "Downloading ${URL} ..."
curl -L -o "${DEST}.gz" "$URL"
gunzip -f "${DEST}.gz"
echo "Wrote ${DEST}"
```

Make executable:
```bash
chmod +x scripts/fetch_itch_sample.sh
```

- [ ] **Step 4: Extend `README.md`**

Append:

```markdown
## Reproducible benchmarks (Docker)

Linux tooling (`perf`, `valgrind`) runs inside the container. From the repo
root on macOS or Linux:

```
docker compose -f docker/compose.yml build
docker compose -f docker/compose.yml run --rm bench
```

Results appear in `benchmarks/reports/`.

## Real ITCH data

```
scripts/fetch_itch_sample.sh 01302019
./build/apps/replay_itch \
    --file tests/fixtures/01302019.NASDAQ_ITCH50 \
    --symbol AAPL \
    --audit /tmp/aapl.audit \
    --snapshot /tmp/aapl.snap
```

Sample files are ~5-8 GB. They are gitignored; do not commit them.
```

- [ ] **Step 5: Verify Docker build (if Docker available)**

```bash
docker compose -f docker/compose.yml build
```
Expected: image builds. Skip on machines without Docker; note the failure but continue.

- [ ] **Step 6: Commit**

```bash
git add docker/Dockerfile docker/compose.yml \
    scripts/fetch_itch_sample.sh README.md
git commit -m "docker: reproducible bench image + itch fetch script"
```

---

## Task 16: Real-tape acceptance test (post-fetch)

**Files:**
- Create: `tests/acceptance_real_tape.cpp` (excluded from `ctest` unless env var set)
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: everything; needs a real ITCH file (env var `OB_ACCEPTANCE_TAPE`).
- Produces: an executable that replays a full day, asserts invariants throughout, and prints summary counters.

- [ ] **Step 1: Create `tests/acceptance_real_tape.cpp`**

```cpp
#include "ob/itch_parser.hpp"
#include "ob/itch_reader.hpp"
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"

#include <atomic>
#include <cstdlib>
#include <gtest/gtest.h>
#include <iostream>
#include <thread>

namespace {

class InvariantCheckerAudit : public ob::IAuditSink {
public:
    explicit InvariantCheckerAudit(const ob::OrderBook& b) : book_(b) {}
    void write(const ob::AuditRecord&) override {
        // Called after each apply -- cheap invariant check only every N events
        // would be faster, but for the acceptance run we check every one.
        ok_ &= book_.check_invariants();
        ++n_;
    }
    void flush() override {}
    bool ok() const { return ok_; }
    std::uint64_t n() const { return n_; }
private:
    const ob::OrderBook& book_;
    bool ok_ = true;
    std::uint64_t n_ = 0;
};

}  // namespace

TEST(AcceptanceRealTape, InvariantsHoldAcrossFullDay) {
    const char* path_env   = std::getenv("OB_ACCEPTANCE_TAPE");
    const char* symbol_env = std::getenv("OB_ACCEPTANCE_SYMBOL");
    if (path_env == nullptr) {
        GTEST_SKIP() << "set OB_ACCEPTANCE_TAPE=<itch path> to run";
    }
    const std::string symbol = symbol_env ? symbol_env : "AAPL";

    ob::ItchReader reader(path_env);
    ob::EventRing  ring;
    // Late-bind: audit needs a reference to the engine's book.
    ob::MatchEngine engine(ring, *reinterpret_cast<ob::IAuditSink*>(0x1), nullptr,
                           1'000'000, 10);
    // Rebuild engine with a proper audit sink now that the book exists.
    InvariantCheckerAudit audit(engine.book());
    ob::MatchEngine real_engine(ring, audit, nullptr, 1'000'000, 10);

    std::atomic<bool> stop{false}, done{false};
    std::thread parser_thread([&] {
        ob::ItchParser p(reader.begin(), reader.end(), symbol, ring);
        p.run(stop);
        done.store(true, std::memory_order_release);
    });
    real_engine.run(done);
    parser_thread.join();

    std::cout << "applied=" << real_engine.applied()
              << " audited=" << audit.n()
              << " resident=" << real_engine.book().resident_orders()
              << " pool_live=" << real_engine.pool().live_count() << "\n";

    EXPECT_TRUE(audit.ok());
    EXPECT_TRUE(real_engine.book().check_invariants());
    EXPECT_EQ(real_engine.pool().live_count(),
              real_engine.book().resident_orders());
}
```

The awkward "rebuild engine" pattern above is a smell — refactor to construct the audit with a forward reference. Cleaner rewrite:

```cpp
TEST(AcceptanceRealTape, InvariantsHoldAcrossFullDay) {
    const char* path_env   = std::getenv("OB_ACCEPTANCE_TAPE");
    const char* symbol_env = std::getenv("OB_ACCEPTANCE_SYMBOL");
    if (path_env == nullptr) {
        GTEST_SKIP() << "set OB_ACCEPTANCE_TAPE=<itch path> to run";
    }
    const std::string symbol = symbol_env ? symbol_env : "AAPL";

    ob::ItchReader reader(path_env);
    ob::EventRing  ring;

    // Two-pass construction: build a stub audit first so the engine exists,
    // then reset it to point at the real book.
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
    ob::MatchEngine engine(ring, audit, nullptr, 1'000'000, 10);
    audit.book = &engine.book();

    std::atomic<bool> stop{false}, done{false};
    std::thread parser_thread([&] {
        ob::ItchParser p(reader.begin(), reader.end(), symbol, ring);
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
```

Use this second version. Delete the first block; it's shown only to justify the refactor.

- [ ] **Step 2: Register**

Append to `tests/CMakeLists.txt`:
```cmake
ob_add_test(acceptance_real_tape)
```

- [ ] **Step 3: Verify it skips cleanly with no env var**

```bash
cmake --build build -j
ctest --test-dir build --output-on-failure -R acceptance_real_tape
```
Expected: `SKIPPED`.

- [ ] **Step 4: If you have a tape, run it**

```bash
OB_ACCEPTANCE_TAPE=tests/fixtures/01302019.NASDAQ_ITCH50 \
OB_ACCEPTANCE_SYMBOL=AAPL \
    ctest --test-dir build --output-on-failure -R acceptance_real_tape -V
```
Expected: prints summary counters; passes.

- [ ] **Step 5: Commit**

```bash
git add tests/acceptance_real_tape.cpp tests/CMakeLists.txt
git commit -m "test: real-tape acceptance (skipped unless env var set)"
```

---

## Task 17: Profiling artifacts + README polish

**Files:**
- Create: `scripts/profile.sh`
- Modify: `README.md`

**Interfaces:**
- Consumes: `bench_end_to_end`.
- Produces: `perf stat` output, `perf record` → flamegraph, and `valgrind --tool=callgrind` output, all under `benchmarks/reports/`.

- [ ] **Step 1: Create `scripts/profile.sh`**

```bash
#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

OUT="benchmarks/reports"
mkdir -p "$OUT"

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build -j >/dev/null

BENCH="./build/benchmarks/bench_end_to_end"
ARGS="--benchmark_min_time=2s --benchmark_filter=bm_end_to_end/1000000"

# 1. perf stat
perf stat -o "$OUT/perf_stat.txt" -- $BENCH $ARGS

# 2. perf record + flamegraph (requires FlameGraph.pl available on PATH)
perf record -F 999 --call-graph dwarf -o "$OUT/perf.data" -- $BENCH $ARGS
if command -v stackcollapse-perf.pl >/dev/null && command -v flamegraph.pl >/dev/null; then
    perf script -i "$OUT/perf.data" \
        | stackcollapse-perf.pl \
        | flamegraph.pl > "$OUT/flamegraph.svg"
    echo "Wrote $OUT/flamegraph.svg"
else
    echo "Skipping flamegraph (FlameGraph scripts not on PATH)."
fi

# 3. callgrind (short run to keep runtime sane).
valgrind --tool=callgrind --callgrind-out-file="$OUT/callgrind.out" -- \
    $BENCH --benchmark_min_time=0.2s --benchmark_filter=bm_end_to_end/100000

echo "Profiling artifacts in $OUT/"
```

Make executable:
```bash
chmod +x scripts/profile.sh
```

- [ ] **Step 2: Extend `README.md`**

Append:

```markdown
## Profiling

Inside the Docker image:

```
docker compose -f docker/compose.yml run --rm bench bash scripts/profile.sh
```

Produces `benchmarks/reports/perf_stat.txt`, `perf.data`, `flamegraph.svg`,
and `callgrind.out`. The flamegraph step requires
[FlameGraph](https://github.com/brendangregg/FlameGraph) scripts on `PATH`;
add them to the Dockerfile if the SVG is missing.
```

- [ ] **Step 3: Commit**

```bash
git add scripts/profile.sh README.md
git commit -m "profile: perf/valgrind script for benchmark artifacts"
```

---

## Self-Review

**Spec coverage**

- ITCH `A F E C X D U S R` handling → Task 8 (parser), Task 10 (engine dispatch for the six event kinds).
- Single-symbol filter → Task 8.
- `std::map<Price, Level>` + `std::deque<Order*>` book → Task 5.
- `unordered_map<order_id, Order*>` O(1) lookup → Task 5.
- SPSC ring, acquire/release, cache-line padded → Task 3.
- Slab allocator with intrusive freelist → Task 4.
- Audit sink (binary log) → Task 9.
- Snapshot sink (top-N) → Task 9, driven by Task 10.
- CLI `replay_itch` → Task 11.
- Unit tests → Tasks 2, 3, 4, 5, 6, 7, 8, 9, 10.
- Golden scenario → Task 12.
- Real-tape acceptance → Task 16.
- Benchmark harness → Tasks 13, 14.
- Profiling artifacts (perf/valgrind) → Tasks 14, 15 (Docker), 17.
- Build presets, warnings, sanitizers, CI matrix → Task 1.
- Docker image with perf/valgrind → Task 15.
- Repo layout matches spec §9.1 → Task 1 (base) + subsequent tasks populate `include/ob/`, `src/`, `apps/`, `tests/`, `benchmarks/`, `docker/`, `scripts/`.

**Placeholder scan**

- Only intentional placeholders are the benchmark-number cells in the README table (Task 14 Step 3), which are populated by running the benchmarks. Called out inline.
- Task 16 shows an initial buggy version followed by a corrected version and instructs the implementer to use the second. Executing-plans engineers should read the whole task before writing; the second version is the one to use.

**Type consistency**

- `OrderBook::execute`, `execute_with_price`, `cancel`, `delete_order` all return `Order*`; `add` takes `Order*`; consistent across Task 5, 6, and every consumer.
- `EventRing = SpscRing<L3Event, kRingCapacity>` defined once in Task 8's header and used unchanged in Tasks 10, 11, 12, 13, 16.
- `IAuditSink` interface (`write`, `flush`) matches what `MatchEngine::write_audit` calls and what tests implement.
- `FileSnapshotSink::write(const SnapshotHeader&, const LevelEntry*, const LevelEntry*)` matches Task 10's call site.
- `L3Event::Kind` values (`Add, Cancel, Delete, Execute, ExecuteWithPrice, Replace`) are the same across parser (Task 8) and engine (Task 10).
- `Timestamp = uint64_t` used everywhere.
- Namespace `ob` used throughout; `ob::test` used only in the builder helper.

---

## Execution Handoff

Plan complete and saved to `docs/superpowers/plans/2026-07-05-l3-orderbook.md`. Two execution options:

**1. Subagent-Driven (recommended)** — I dispatch a fresh subagent per task, review between tasks, fast iteration.

**2. Inline Execution** — Execute tasks in this session using executing-plans, batch execution with checkpoints.

Which approach?
