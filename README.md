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
