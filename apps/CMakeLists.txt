add_executable(replay_itch replay_itch.cpp)
target_link_libraries(replay_itch PRIVATE ob_core ob_warnings ob_sanitizers Threads::Threads)
