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

# 2. perf record + flamegraph (requires FlameGraph scripts on PATH)
perf record -F 999 --call-graph dwarf -o "$OUT/perf.data" -- $BENCH $ARGS
if command -v stackcollapse-perf.pl >/dev/null && command -v flamegraph.pl >/dev/null; then
    perf script -i "$OUT/perf.data" \
        | stackcollapse-perf.pl \
        | flamegraph.pl > "$OUT/flamegraph.svg"
    echo "Wrote $OUT/flamegraph.svg"
else
    echo "Skipping flamegraph (FlameGraph scripts not on PATH)."
fi

# 3. callgrind (shorter run so runtime is sane).
valgrind --tool=callgrind --callgrind-out-file="$OUT/callgrind.out" -- \
    $BENCH --benchmark_min_time=0.2s --benchmark_filter=bm_end_to_end/100000

echo "Profiling artifacts in $OUT/"
