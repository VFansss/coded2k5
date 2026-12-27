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

add_library(coded2k5_core STATIC
    src/core/version.cpp
    src/core/kss_player.cpp
    src/core/async_protocol.cpp
    src/core/async_overlay.cpp
)
target_include_directories(coded2k5_core PUBLIC src/core)
target_compile_definitions(coded2k5_core PRIVATE CODED2K5_VERSION="${CODED2K5_VERSION}")
target_link_libraries(coded2k5_core PRIVATE coded2k5_warnings)

add_library(coded2k5_jit STATIC src/jit/arm64_compiler.cpp src/jit/region_jit.cpp src/jit/region_translator.cpp)
target_include_directories(coded2k5_jit PUBLIC src/jit)
target_link_libraries(coded2k5_jit PUBLIC psprecomp_core PRIVATE coded2k5_warnings)

add_library(coded2k5_game STATIC
    src/game/async_runtime.cpp
    src/game/coded_arms.cpp
    src/game/contagion/contagion.cpp
    src/game/contagion/contagion_state.cpp
    src/game/game_state.cpp
    src/game/save_summary.cpp
    src/game/session.cpp
)
target_include_directories(coded2k5_game PUBLIC src/game)
target_link_libraries(coded2k5_game PUBLIC hell2k_host coded2k5_jit coded2k5_core PRIVATE coded2k5_warnings)

set(PORTAL_FILE "${CMAKE_CURRENT_SOURCE_DIR}/config/web-portal.json")
file(READ "${PORTAL_FILE}" PORTAL)
string(JSON CODED2K5_RELAY_URL GET "${PORTAL}" relayUrl)
string(JSON CODED2K5_ASYNC_URL GET "${PORTAL}" asyncUrl)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PORTAL_FILE}")

if(NOT EMSCRIPTEN)
    set(APP_SOURCES src/app/main.cpp src/app/async_http.cpp src/app/audio.cpp src/app/player_files.cpp
        src/app/screen.cpp src/app/settings.cpp src/app/system_movie_decoder.cpp)
    if(ANDROID)
        add_library(coded2k5 SHARED ${APP_SOURCES} src/app/android.cpp src/app/android_movie_decoder.cpp)
        target_link_libraries(coded2k5 PRIVATE mediandk log)
        set_target_properties(coded2k5 PROPERTIES OUTPUT_NAME main)
        set_target_properties(hell2k_sdl3 PROPERTIES OUTPUT_NAME hell2k_unused)
    else()
        add_executable(coded2k5 WIN32 ${APP_SOURCES})
    endif()
    target_include_directories(coded2k5 PRIVATE "${HELL2K_DIR}/src/platform")
    target_link_libraries(coded2k5 PRIVATE coded2k5_core coded2k5_game SDL3::SDL3 coded2k5_warnings)
    target_compile_definitions(coded2k5 PRIVATE
        CODED2K5_RELAY_URL="${CODED2K5_RELAY_URL}"
        CODED2K5_ASYNC_URL="${CODED2K5_ASYNC_URL}")
    if(MINGW)
        target_link_options(coded2k5 PRIVATE -static)
    endif()
    if(WIN32)
        target_sources(coded2k5 PRIVATE packaging/windows/coded2k5.rc)
        target_link_libraries(coded2k5 PRIVATE mfuuid ole32 winhttp)
        add_custom_command(TARGET coded2k5 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:SDL3::SDL3>" "$<TARGET_FILE_DIR:coded2k5>")
    endif()
endif()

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

    add_executable(coded2k5_jit_tests tests/test_region_jit.cpp)
    target_link_libraries(coded2k5_jit_tests PRIVATE coded2k5_jit coded2k5_warnings)
    target_link_options(coded2k5_jit_tests PRIVATE
        -O2 -pthread -fwasm-exceptions -sENVIRONMENT=node,worker -sEXIT_RUNTIME=1 -sINITIAL_MEMORY=268435456
        -sSTACK_SIZE=8388608 -sALLOW_TABLE_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=wasmMemory,wasmTable)

    add_executable(coded2k5_web src/web/main.cpp)
    set_target_properties(coded2k5_web PROPERTIES OUTPUT_NAME coded2k5)
    target_link_libraries(coded2k5_web PRIVATE coded2k5_core coded2k5_game coded2k5_warnings)
    target_compile_options(coded2k5_web PRIVATE -O3)
    target_link_options(coded2k5_web PRIVATE
        -O2 -pthread -fwasm-exceptions -sENVIRONMENT=web,worker -sEXIT_RUNTIME=0 -sFORCE_FILESYSTEM=1 -lidbfs.js
        -sINITIAL_MEMORY=335544320 -sSTACK_SIZE=8388608 -sPTHREAD_POOL_SIZE=1 -sDEFAULT_PTHREAD_STACK_SIZE=2097152
        -sOFFSCREENCANVAS_SUPPORT=1 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
        "-sEXPORTED_FUNCTIONS=_main,_malloc,_free"
        -sALLOW_TABLE_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToUTF8,lengthBytesUTF8,wasmMemory,wasmTable)
endif()

if(NOT EMSCRIPTEN AND NOT ANDROID)
    install(TARGETS coded2k5 RUNTIME DESTINATION .)
    if(WIN32)
        install(FILES "$<TARGET_FILE:SDL3::SDL3>" DESTINATION .)
    endif()
    install(FILES "${HELL2K_DIR}/THIRD_PARTY_LICENSES.md" DESTINATION . RENAME THIRD_PARTY_LICENSES-hell2k.md)
endif()
install(FILES THIRD_PARTY_LICENSES.md README.md DESTINATION .)
install(FILES LICENSE DESTINATION . OPTIONAL)

if(CODED2K5_BUILD_TESTS)
    enable_testing()
    add_executable(coded2k5_tests tests/test_core.cpp)
    target_link_libraries(coded2k5_tests PRIVATE coded2k5_core coded2k5_warnings)
    add_test(NAME core COMMAND coded2k5_tests)
    add_executable(coded2k5_async_tests tests/test_async_protocol.cpp)
    target_link_libraries(coded2k5_async_tests PRIVATE coded2k5_core coded2k5_warnings)
    add_test(NAME async_protocol COMMAND coded2k5_async_tests)
    add_executable(coded2k5_game_tests tests/test_game_state.cpp)
    target_link_libraries(coded2k5_game_tests PRIVATE coded2k5_game coded2k5_warnings)
    if(MINGW)
        target_link_options(coded2k5_game_tests PRIVATE -static)
    endif()
    add_test(NAME game_state COMMAND coded2k5_game_tests)
    add_executable(coded2k5_timing_tests tests/test_coded_arms_timing.cpp src/app/settings.cpp)
    target_link_libraries(coded2k5_timing_tests PRIVATE coded2k5_game coded2k5_warnings)
    if(MINGW)
        target_link_options(coded2k5_timing_tests PRIVATE -static)
    endif()
    add_test(NAME coded_arms_timing COMMAND coded2k5_timing_tests)
    add_executable(coded2k5_contagion_tests tests/test_contagion.cpp)
    target_link_libraries(coded2k5_contagion_tests PRIVATE coded2k5_game coded2k5_warnings)
    if(MINGW)
        target_link_options(coded2k5_contagion_tests PRIVATE -static)
    endif()
    add_test(NAME contagion COMMAND coded2k5_contagion_tests)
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
