cmake_minimum_required(VERSION 3.20)
project(WildPitch C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(WP_BUILD_GAME  "Build the SDL game executable" ON)
option(WP_BUILD_TESTS "Build headless tests and benchmarks" ON)
option(WP_SANITIZE    "Build with ASan+UBSan" OFF)

# Warnings for our code only (not SDL).
set(WP_WARN -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion
            -Wstrict-prototypes -Wmissing-prototypes -Werror=implicit-function-declaration)
if(WP_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# Simulation core: pure C17, NO SDL, NO floats, NO libm. Deterministic.
# ---------------------------------------------------------------------------
file(GLOB WP_SIM_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/sim/*.c)
add_library(wp_sim STATIC ${WP_SIM_SRC})
target_include_directories(wp_sim PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_compile_options(wp_sim PRIVATE ${WP_WARN})
# PUBLIC: inline maths in sim headers must wrap identically in every target that includes them.
target_compile_options(wp_sim PUBLIC -fwrapv)

# Training (CP1.0): drills run headless + the learning rule. No SDL, integers only (deterministic like the sim).
file(GLOB WP_TRAIN_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/train/*.c)
add_library(wp_train STATIC ${WP_TRAIN_SRC})
target_link_libraries(wp_train PUBLIC wp_sim)
target_compile_options(wp_train PRIVATE ${WP_WARN})

# ---------------------------------------------------------------------------
# Game executable (SDL3 vendored + static)
# ---------------------------------------------------------------------------
if(WP_BUILD_GAME)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  if(NOT EXISTS ${CMAKE_SOURCE_DIR}/third_party/SDL/CMakeLists.txt)
    message(FATAL_ERROR "SDL3 source missing. Run tools/fetch_deps.sh first.")
  endif()
  add_subdirectory(third_party/SDL EXCLUDE_FROM_ALL)

  file(GLOB WP_GAME_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/game/*.c)
  add_executable(wildpitch ${WP_GAME_SRC})
  target_link_libraries(wildpitch PRIVATE wp_train wp_sim SDL3::SDL3-static m)
  target_compile_options(wildpitch PRIVATE ${WP_WARN})
endif()

# ---------------------------------------------------------------------------
# Tests (headless, no SDL)
# ---------------------------------------------------------------------------
if(WP_BUILD_TESTS)
  enable_testing()
  file(GLOB WP_TEST_SRC CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/test_*.c)
  foreach(src ${WP_TEST_SRC})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    target_link_libraries(${name} PRIVATE wp_train wp_sim m)
    target_compile_options(${name} PRIVATE ${WP_WARN})
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  endforeach()
  if(WP_BUILD_GAME)   # presentation check without a window: kicking instep at the ball on the contact tick
    add_test(NAME avatar_kick_pose COMMAND wildpitch --check-kick-pose)
    add_test(NAME keymap COMMAND wildpitch --check-keymap)
    add_test(NAME gamepad COMMAND wildpitch --check-gamepad)    # pure pad -> seat input mapping (no pad needed)
    add_test(NAME replay COMMAND wildpitch --check-replay)      # instant replay re-steps to the same hashes
    add_test(NAME audio COMMAND wildpitch --check-audio)        # synthesised sounds + mixer, no device (D-055)
    add_test(NAME settings COMMAND wildpitch --check-settings)  # settings.cfg round trip, old files, menu rows
    add_test(NAME squad COMMAND wildpitch --check-squad)        # squad.cfg round trip, odd files, 5v5, reset (CP1.0)
    add_test(NAME sfx COMMAND wildpitch --check-sfx)            # a ruled AI match -> the sounds asked for
  endif()
  add_executable(train_cli ${CMAKE_SOURCE_DIR}/tools/train_cli.c)   # a training session from the shell (CP1.0)
  target_link_libraries(train_cli PRIVATE wp_train wp_sim)
  target_compile_options(train_cli PRIVATE ${WP_WARN})
  add_executable(bench_sim ${CMAKE_SOURCE_DIR}/tests/bench_sim.c)
  target_link_libraries(bench_sim PRIVATE wp_sim)
  target_compile_options(bench_sim PRIVATE ${WP_WARN})
endif()
