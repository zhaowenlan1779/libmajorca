add_executable(tests
    Calls/CallTests.cpp
    Calls/CallTests.h
    Calls/ConcealedKong_tests.cpp
    Calls/Multiples_tests.cpp
    Calls/Riichi_tests.cpp
    Calls/Ron_tests.cpp
    Calls/SemiOpenKong_tests.cpp
    Calls/Tsumo_tests.cpp
    CoreRegression_tests.cpp
    CoreTestTable.h
    NoGame_tests.cpp
    MahjongRule_tests.cpp
    RiichiWinMatcher_tests.cpp
    SearchCombination_tests.cpp
)

target_link_libraries(tests PRIVATE majorca Catch2::Catch2WithMain)

add_test(NAME tests COMMAND tests)
