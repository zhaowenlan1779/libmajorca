add_executable(tests
    AI_tests.cpp
    Calls/CallTests.cpp
    Calls/CallTests.h
    Calls/ConcealedKong_tests.cpp
    Calls/Multiples_tests.cpp
    Calls/Riichi_tests.cpp
    Calls/Ron_tests.cpp
    Calls/SemiOpenKong_tests.cpp
    Calls/Tsumo_tests.cpp
    Charleston_tests.cpp
    CoreRegression_tests.cpp
    CoreTestTable.h
    NoGame_tests.cpp
    MahjongRule_tests.cpp
    MCR_tests.cpp
    RiichiWinMatcher_tests.cpp
    RiichiVariants_tests.cpp
    Sichuan_tests.cpp
    ZungJung_tests.cpp
    SearchCombination_tests.cpp
)

target_link_libraries(tests PRIVATE majorca_ai Catch2::Catch2WithMain)

add_test(NAME tests COMMAND tests)
