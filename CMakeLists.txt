cmake_minimum_required(VERSION 3.20)
project(orderbook CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/CompilerWarnings.cmake)
include(cmake/Sanitizers.cmake)

find_package(Threads REQUIRED)

include(FetchContent)
FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2)
FetchContent_Declare(benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG v1.9.0)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest benchmark)

add_library(ob_core STATIC
    src/version.cpp
    src/order_pool.cpp
    src/order_book.cpp
    src/itch_reader.cpp
    src/itch_parser.cpp
    src/sinks.cpp
    src/match_engine.cpp
)
target_include_directories(ob_core PUBLIC include)
target_link_libraries(ob_core PUBLIC ob_warnings PRIVATE ob_sanitizers)

enable_testing()
add_subdirectory(tests)
add_subdirectory(benchmarks)
add_subdirectory(apps)
