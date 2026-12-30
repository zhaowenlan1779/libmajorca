# Enable modules to include each other's files
include_directories(.)

# CMake seems to only define _DEBUG on Windows
set_property(DIRECTORY APPEND PROPERTY
    COMPILE_DEFINITIONS $<$<CONFIG:Debug>:_DEBUG> $<$<NOT:$<CONFIG:Debug>>:NDEBUG>)

# Ensure that projects build with Unicode support.
add_definitions(-DUNICODE -D_UNICODE)

# Set compilation flags
if(MSVC)
    set(CMAKE_CONFIGURATION_TYPES Debug Release CACHE STRING "" FORCE)

    # Silence "deprecation" warnings
    add_definitions(-D_CRT_SECURE_NO_WARNINGS -D_CRT_NONSTDC_NO_DEPRECATE -D_SCL_SECURE_NO_WARNINGS -D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING)

    # /W4                        - Level 4 warnings
    # /w34263                    - Non-virtual member function hides base class virtual function
    # /w44265                    - Class has virtual functions, but destructor is not virtual
    # /w34456                    - Declaration of 'var' hides previous local declaration
    # /w34457                    - Declaration of 'var' hides function parameter
    # /w34458                    - Declaration of 'var' hides class member
    # /w34459                    - Declaration of 'var' hides global definition
    # /w34946                    - Reinterpret-cast between related types
    # /wd4592                    - Symbol will be dynamically initialized (implementation limitation)
    # /wd4201                    - nonstandard extension used : nameless struct/union (This is actually standard)
    # /MP                        - Multi-threaded compilation
    # /Zi                        - Output debugging information
    # /Zo                        - Enhanced debug info for optimized builds
    # /permissive-               - Enables stricter C++ standards conformance checks
    # /EHsc                      - C++-only exception handling semantics
    # /volatile:iso              - Use strict standards-compliant volatile semantics.
    # /Zc:externConstexpr        - Allow extern constexpr variables to have external linkage, like the standard mandates
    # /Zc:inline                 - Let codegen omit inline functions in object files
    # /Zc:throwingNew            - Let codegen assume `operator new` (without std::nothrow) will never return null
    # /Zc:preprocessor           - Use std-conforming MSVC preprocessor
    add_compile_options(
        /W4
        /w34263
        /w44265
        /w34456
        /w34457
        /w34458
        /w34459
        /w34946
        /wd4592
        /wd4201
        /wd4267
        /wd4244
        /MP
        /Zi
        /Zo
        /permissive-
        /EHsc
        /std:c++latest
        /volatile:iso
        /Zc:externConstexpr
        /Zc:inline
        /Zc:throwingNew
        /Zc:preprocessor
    )

    # /GS- - No stack buffer overflow checks
    add_compile_options("$<$<CONFIG:Release>:/GS->")

    if(WARNINGS_AS_ERRORS)
        add_compile_options(/WX)
    endif()

    set(CMAKE_EXE_LINKER_FLAGS_DEBUG "/DEBUG /MANIFEST:NO" CACHE STRING "" FORCE)
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "/MANIFEST:NO /INCREMENTAL:NO" CACHE STRING "" FORCE)
else()
    add_compile_options(
        -Wall
        -Wno-attributes
        -Wno-unused-variable
        -Wno-deprecated-declarations # For u8path
    )

    if(WARNINGS_AS_ERRORS)
        add_compile_options(-Werror -Wfatal-errors)
    endif()

    if(APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL Clang)
        add_compile_options("-stdlib=libc++")
    endif()

    # Set file offset size to 64 bits.
    #
    # On modern Unixes, this is typically already the case. The lone exception is
    # glibc, which may default to 32 bits. glibc allows this to be configured
    # by setting _FILE_OFFSET_BITS.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR MINGW)
        add_definitions(-D_FILE_OFFSET_BITS=64)
    endif()

    if(MINGW)
        add_definitions(-DMINGW_HAS_SECURE_API)

        if(COMPILE_WITH_DWARF)
            add_compile_options("-gdwarf")
        endif()

        if(MINGW_STATIC_BUILD)
            add_definitions(-DQT_STATICPLUGIN)
            add_compile_options("-static")
        endif()
    endif()
endif()

add_subdirectory(Core)
add_subdirectory(AI)
add_subdirectory(Tests)
option(MAJORCA_NETWORK "Build the network protocol and native client" ON)
option(MAJORCA_WEB "Build the web frontend and table server (requires networking)" ON)
if(MAJORCA_NETWORK)
    set(Boost_USE_STATIC_LIBS ON)
    find_package(Boost 1.81 CONFIG QUIET COMPONENTS json)
    if(Boost_FOUND)
        add_subdirectory(Network)
        if(MAJORCA_WEB)
            add_subdirectory(FrontendWeb)
        endif()
    else()
        message(WARNING "Boost 1.81+ including Boost.JSON not found. Building offline targets only.")
    endif()
endif()
option(MAJORCA_CLI "Build the curses terminal frontend" ON)
if(MAJORCA_CLI)
    add_subdirectory(FrontendCli)
endif()
