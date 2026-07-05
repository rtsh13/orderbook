function(ob_add_bench name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE
        ob_core benchmark::benchmark Threads::Threads ob_warnings ob_sanitizers)
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/tests)
endfunction()

ob_add_bench(bench_book)
ob_add_bench(bench_ring)
ob_add_bench(bench_end_to_end)
