# Benchmark reports

`run_benchmarks.sh` writes one JSON per tag here. Each JSON is the raw
output of `google/benchmark --benchmark_out_format=json`.

The perf-story tags on this branch:

| Tag                    | What changed                                          |
|------------------------|-------------------------------------------------------|
| `bench-baseline`       | `new`/`delete` per order, no padding, `std::queue`    |
| `bench-plus-pool`      | + `OrderPool` (slab + freelist)                       |
| `bench-plus-padding`   | + `alignas(64)` on ring cursors + `L3Event`           |
| `bench-plus-mmap`      | + `mmap` reader (vs buffered `read()`)                |

To reproduce a single tag locally:

```
git checkout <tag>
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
taskset -c 2,3 ./build/benchmarks/bench_end_to_end --benchmark_min_time=2s
```

The tags themselves are created after implementation is otherwise complete.
Suggested workflow: identify the commits that introduced each change,
`git tag bench-plus-pool <sha>`, etc. For `bench-baseline`, temporarily
revert pool + mmap + padding on a throwaway branch, tag the revert commit,
then delete the branch.
