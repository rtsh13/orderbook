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
