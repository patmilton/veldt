cmake_minimum_required(VERSION 3.20)
project(Veldt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Determinism: never enable fast-math. Same seed + same binary = same world.
set(VELDT_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)

add_library(veldt_core
  core/src/genome.cpp
  core/src/brain.cpp
  core/src/world.cpp
  core/src/assay.cpp
  core/src/snapshot.cpp
  core/src/wolf.cpp
  core/src/grazer.cpp
  core/src/body.cpp
  core/src/place.cpp
  core/src/terrain.cpp
  core/src/family.cpp
  core/src/soil.cpp
  core/src/shelter.cpp
  core/src/fire.cpp
  core/src/acoustics.cpp
  core/src/parallel.cpp
  core/src/object_index.cpp
)
find_package(Threads REQUIRED)
target_link_libraries(veldt_core PUBLIC Threads::Threads)
target_include_directories(veldt_core PUBLIC core/include)
target_compile_options(veldt_core PRIVATE ${VELDT_WARNINGS})

add_executable(veldt_bench tools/bench.cpp)
target_link_libraries(veldt_bench PRIVATE veldt_core)

add_executable(veldt_headless apps/headless/main.cpp)
target_link_libraries(veldt_headless PRIVATE veldt_core)
target_compile_options(veldt_headless PRIVATE ${VELDT_WARNINGS})
target_compile_definitions(veldt_headless PRIVATE
  VELDT_VIEWER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/viewer")

add_executable(veldt_live apps/live/main.cpp)
target_link_libraries(veldt_live PRIVATE veldt_core)
target_compile_options(veldt_live PRIVATE ${VELDT_WARNINGS})
target_compile_definitions(veldt_live PRIVATE
  VELDT_VIEWER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/viewer")

enable_testing()
add_executable(veldt_tests
  tests/test_main.cpp
  tests/test_rng.cpp
  tests/test_spatial_hash.cpp
  tests/test_brain.cpp
  tests/test_world.cpp
  tests/test_snapshot.cpp
  tests/test_wolves.cpp
  tests/test_grazers.cpp
  tests/test_body.cpp
  tests/test_family.cpp
  tests/test_fire.cpp
  tests/test_solids.cpp
  tests/test_childhood.cpp
  tests/test_memory.cpp
  tests/test_acoustics.cpp
  tests/test_sound.cpp
  tests/test_shade.cpp
  tests/test_threads.cpp
  tests/test_object_index.cpp
  tests/test_wearing.cpp
  tests/test_places.cpp
  tests/test_overhaul.cpp
  tests/test_core23.cpp
  tests/test_mind.cpp
)
target_compile_definitions(veldt_tests PRIVATE VELDT_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
target_link_libraries(veldt_tests PRIVATE veldt_core)
target_compile_options(veldt_tests PRIVATE ${VELDT_WARNINGS})
add_test(NAME veldt_tests COMMAND veldt_tests)
