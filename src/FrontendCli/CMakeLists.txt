
find_package(Curses)

add_executable(frontend
    Curses.cpp
    Curses.h
    MahjongWidgets.cpp
    MahjongWidgets.h
    main.cpp
)

target_compile_definitions(frontend PRIVATE -DNCURSES_STATIC)
if (NOT CURSES_HAVE_CURSES_H)
    target_compile_definitions(frontend PRIVATE -DUSE_NCURSES_INCLUDE_DIR)
endif()
target_link_libraries(frontend PRIVATE ${CURSES_LIBRARIES})

target_link_libraries(frontend PRIVATE majorca)
