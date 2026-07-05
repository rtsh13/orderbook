FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build git ca-certificates curl \
        clang-18 gcc-13 g++-13 \
        linux-tools-generic valgrind \
    && rm -rf /var/lib/apt/lists/*

RUN ln -sf /usr/lib/linux-tools/*/perf /usr/local/bin/perf || true

WORKDIR /work
