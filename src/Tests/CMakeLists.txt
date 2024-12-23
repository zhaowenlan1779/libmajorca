add_executable(tests
    MahjongRule_tests.cpp
    RiichiWinMatcher_tests.cpp
    SearchCombination_tests.cpp
)

target_link_libraries(tests PRIVATE majorca Catch2::Catch2WithMain)

add_test(NAME tests COMMAND tests)
