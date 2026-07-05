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

## Benchmarks

Ran on: `<HW/OS placeholder — fill after first Linux run>`. Two cores isolated,
`bench_end_to_end` with 1M synthetic events, min time 2s.

| Config              | P50 latency | P99 latency | Throughput (msg/s) | Cache miss rate |
|---------------------|-------------|-------------|--------------------|-----------------|
| baseline            | `<ns>`      | `<ns>`      | `<n>`              | `<%>`           |
| + OrderPool         | `<ns>`      | `<ns>`      | `<n>`              | `<%>`           |
| + cache-line pad    | `<ns>`      | `<ns>`      | `<n>`              | `<%>`           |
| + mmap reader       | `<ns>`      | `<ns>`      | `<n>`              | `<%>`           |

Reproduce: `./scripts/run_benchmarks.sh` — writes `benchmarks/reports/*.json`.
Table cells are the only intentional placeholders in this repo — every
other implementation is complete.

### Reproducible benchmarks (Docker)

Linux tooling (`perf`, `valgrind`) runs inside the container. From the repo
root on macOS or Linux:

```
docker compose -f docker/compose.yml build
docker compose -f docker/compose.yml run --rm bench
```

Results appear in `benchmarks/reports/`.

### Real ITCH data

```
scripts/fetch_itch_sample.sh 01302019
./build/apps/replay_itch \
    --file tests/fixtures/01302019.NASDAQ_ITCH50 \
    --symbol AAPL \
    --audit /tmp/aapl.audit \
    --snapshot /tmp/aapl.snap
```

Sample files are ~5-8 GB. They are gitignored; do not commit them.

### Profiling

Inside the Docker image:

```
docker compose -f docker/compose.yml run --rm bench bash scripts/profile.sh
```

Produces `benchmarks/reports/perf_stat.txt`, `perf.data`, `flamegraph.svg`,
and `callgrind.out`. The flamegraph step requires
[FlameGraph](https://github.com/brendangregg/FlameGraph) scripts on `PATH`;
add them to the Dockerfile if the SVG is missing.

Rough Apple Silicon smoke numbers (unoptimized, single Release build,
no core pinning) for context:
- `bm_end_to_end/1000000`: ~102 ns/event, ~9.8M msg/sec
- `bm_ring_two_threads`: ~18M events/sec
- `bm_add_delete`: ~163 ns/pair
- `bm_execute_top`: ~40 ns/op
