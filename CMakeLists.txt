cmake_minimum_required(VERSION 3.24)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" CODED2K5_VERSION)
string(STRIP "${CODED2K5_VERSION}" CODED2K5_VERSION)
if(NOT CODED2K5_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-.+)?$")
    message(FATAL_ERROR "Invalid VERSION: '${CODED2K5_VERSION}'")
endif()
project(coded2k5 VERSION "${CMAKE_MATCH_1}" LANGUAGES C CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CODED2K5_BUILD_TESTS "Build the C++ tests" ON)

if(EMSCRIPTEN)
    add_compile_options(-pthread -fwasm-exceptions -msimd128)
endif()

if(NOT MSVC)
    add_compile_options(-ffp-contract=off)
endif()

set(HELL2K_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/hell2k")
if(NOT EXISTS "${HELL2K_DIR}/src/third_party/PSPRecomp/.hell2k-patches")
    message(FATAL_ERROR "The PSP runtime is not ready. Build with build.py, which prepares it.")
endif()
set(HELL2K_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(HELL2K_ZERO_PRELOAD ON CACHE BOOL "" FORCE)
if(NOT EMSCRIPTEN)
    set(HELL2K_ENABLE_SDL3 ON CACHE BOOL "" FORCE)
endif()
add_subdirectory("${HELL2K_DIR}" "${CMAKE_BINARY_DIR}/hell2k" EXCLUDE_FROM_ALL)

add_library(coded2k5_warnings INTERFACE)
target_compile_options(coded2k5_warnings INTERFACE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /utf-8>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>)

add_library(coded2k5_core STATIC src/core/version.cpp src/core/kss_player.cpp)
target_include_directories(coded2k5_core PUBLIC src/core)
target_compile_definitions(coded2k5_core PRIVATE CODED2K5_VERSION="${CODED2K5_VERSION}")
target_link_libraries(coded2k5_core PRIVATE coded2k5_warnings)

add_library(coded2k5_jit STATIC src/jit/arm64_compiler.cpp src/jit/region_jit.cpp src/jit/region_translator.cpp)
target_include_directories(coded2k5_jit PUBLIC src/jit)
target_link_libraries(coded2k5_jit PUBLIC psprecomp_core PRIVATE coded2k5_warnings)

add_library(coded2k5_game STATIC src/game/coded_arms.cpp src/game/game_state.cpp src/game/save_summary.cpp src/game/session.cpp)
target_include_directories(coded2k5_game PUBLIC src/game)
target_link_libraries(coded2k5_game PUBLIC hell2k_host coded2k5_jit PRIVATE coded2k5_warnings)

add_executable(coded2k5_headless src/headless/main.cpp)
target_include_directories(coded2k5_headless PRIVATE tests)
target_link_libraries(coded2k5_headless PRIVATE coded2k5_core coded2k5_game ${CMAKE_DL_LIBS} coded2k5_warnings)
if(MINGW)
    target_link_options(coded2k5_headless PRIVATE -static)
endif()
if(EMSCRIPTEN)
    target_compile_options(coded2k5_headless PRIVATE -O3)
    target_link_options(coded2k5_headless PRIVATE
        "--pre-js=${CMAKE_CURRENT_SOURCE_DIR}/src/headless/node_window.js"
        -O2 -pthread -fwasm-exceptions -sENVIRONMENT=node,worker -sNODERAWFS=1 -sEXIT_RUNTIME=1
        -sINITIAL_MEMORY=268435456 -sSTACK_SIZE=8388608 -sPTHREAD_POOL_SIZE=2
        -sALLOW_TABLE_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=wasmMemory,wasmTable
        -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2)
endif()

if(CODED2K5_BUILD_TESTS)
    enable_testing()
    add_executable(coded2k5_tests tests/test_core.cpp)
    target_link_libraries(coded2k5_tests PRIVATE coded2k5_core coded2k5_warnings)
    add_test(NAME core COMMAND coded2k5_tests)
    add_executable(coded2k5_game_tests tests/test_game_state.cpp)
    target_link_libraries(coded2k5_game_tests PRIVATE coded2k5_game coded2k5_warnings)
    if(MINGW)
        target_link_options(coded2k5_game_tests PRIVATE -static)
    endif()
    add_test(NAME game_state COMMAND coded2k5_game_tests)
    if(NOT EMSCRIPTEN)
        add_executable(coded2k5_jit_tests tests/test_region_jit.cpp)
        target_link_libraries(coded2k5_jit_tests PRIVATE coded2k5_jit ${CMAKE_DL_LIBS} coded2k5_warnings)
        if(MINGW)
            target_link_options(coded2k5_jit_tests PRIVATE -static)
        endif()
        add_test(NAME jit COMMAND coded2k5_jit_tests)
        set_tests_properties(jit PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
