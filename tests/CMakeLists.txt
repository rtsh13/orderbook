include(GoogleTest)

function(ob_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE
        ob_core GTest::gtest_main Threads::Threads ob_warnings ob_sanitizers)
    gtest_discover_tests(${name})
endfunction()

ob_add_test(test_types)
ob_add_test(test_spsc_ring)
ob_add_test(test_order_pool)
ob_add_test(test_order_book_basic)
ob_add_test(test_order_book_ops)
ob_add_test(test_itch_reader)
ob_add_test(test_itch_parser)
ob_add_test(test_sinks)
ob_add_test(test_match_engine)
