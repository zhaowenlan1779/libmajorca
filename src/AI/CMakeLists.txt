add_library(majorca_ai STATIC
    Analysis.h
    Defense.cpp
    Hand.cpp
    Projection.h
    RiichiAI.cpp
    RiichiAI.h
)
target_link_libraries(majorca_ai PUBLIC majorca)

add_executable(majorca-arena Arena.cpp)
target_link_libraries(majorca-arena PRIVATE majorca_ai spdlog::spdlog)
add_test(NAME arena_smoke COMMAND majorca-arena --hand --red --seed 42)
add_test(NAME arena_profiles COMMAND majorca-arena --hand --red --seed 42
    --players aggressive defensive balanced aggressive)
set_tests_properties(arena_profiles PROPERTIES PASS_REGULAR_EXPRESSION "aggressive,8,")
add_test(NAME arena_weights COMMAND majorca-arena --hand --seed 42
    --players balanced balanced balanced:1:1:0.55 balanced:1:1:0.55)
set_tests_properties(arena_weights PROPERTIES PASS_REGULAR_EXPRESSION "balanced:1:1:0[.]55,8,")
add_test(NAME arena_wait_weight COMMAND majorca-arena --hand
    --players balanced:1:1:1:0 aggressive balanced defensive)
add_test(NAME arena_invalid_weights COMMAND majorca-arena --hand
    --players balanced:1:nan:1 balanced attack efficiency)
set_tests_properties(arena_invalid_weights PROPERTIES WILL_FAIL TRUE)
