add_library(majorca_ai STATIC
    Analysis.h
    MCRAI.h
    MCRAI.cpp
    MCRStrategy.h
    TwoHandAI.cpp
    ZungJungAI.h
    ZungJungAI.cpp
    SichuanAI.h
    SichuanAI.cpp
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

# Identical policies must tie after rotating every seat, even when labels differ.
add_test(NAME arena_sichuan_rotation COMMAND majorca-arena --sichuan --hand --seeds 2
    --players tuned tuned sc:0.5:1:1.5:2:1:3:1 sc:0.5:1:1.5:2:1:3:1)
set_tests_properties(arena_sichuan_rotation PROPERTIES
    PASS_REGULAR_EXPRESSION "tuned,16,16,2[.]500,0[.]00,25[.]00,25[.]00")
add_test(NAME arena_sichuan_teams COMMAND majorca-arena --sichuan --teams --seeds 2
    --players tuned sc:0.5:1:1.5:2:1:3:1 tuned sc:0.5:1:1.5:2:1:3:1)
set_tests_properties(arena_sichuan_teams PROPERTIES
    PASS_REGULAR_EXPRESSION "tuned,16,128,1[.]500,0[.]00,50[.]00,50[.]00")
add_test(NAME arena_sichuan_match COMMAND majorca-arena --sichuan --extra-han)
set_tests_properties(arena_sichuan_match PROPERTIES PASS_REGULAR_EXPRESSION "tuned,16,128,")
add_test(NAME arena_sichuan_invalid COMMAND majorca-arena --sichuan --hand
    --players tuned tuned tuned sc:1:1:1:1:1:nan)
set_tests_properties(arena_sichuan_invalid PROPERTIES WILL_FAIL TRUE)

add_test(NAME arena_zung_jung_rotation COMMAND majorca-arena --zung-jung --hand --seeds 2
    --players tuned tuned zj:1:1:1:1:1:0.65:1:1:1 zj:1:1:1:1:1:0.65:1:1:1)
set_tests_properties(arena_zung_jung_rotation PROPERTIES
    PASS_REGULAR_EXPRESSION "tuned,16,16,2[.]500,0[.]00,25[.]00,25[.]00")
add_test(NAME arena_zung_jung_match COMMAND majorca-arena --zung-jung --minimum-five)
set_tests_properties(arena_zung_jung_match PROPERTIES PASS_REGULAR_EXPRESSION "tuned,16,256,")
add_test(NAME arena_zung_jung_invalid COMMAND majorca-arena --zung-jung
    --players tuned tuned tuned zj:1:1:1:1:1:0.65:1:1:nan)
set_tests_properties(arena_zung_jung_invalid PROPERTIES WILL_FAIL TRUE)

add_test(NAME arena_mcr_rotation COMMAND majorca-arena --mcr --hand --seed 700
    --players tuned tuned mcr:1:1:1:0.8:1.25 mcr:1:1:1:0.8:1.25)
set_tests_properties(arena_mcr_rotation PROPERTIES
    PASS_REGULAR_EXPRESSION "tuned,8,8,2[.]500,0[.]00,25[.]00,25[.]00")
add_test(NAME arena_mcr_invalid COMMAND majorca-arena --mcr --hand
    --players tuned tuned tuned mcr:1:1:1:nan:1)
set_tests_properties(arena_mcr_invalid PROPERTIES WILL_FAIL TRUE)
