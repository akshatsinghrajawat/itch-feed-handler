cmake_minimum_required(VERSION 3.20)
project(itch-feed-handler LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(ITCH_WERROR "Treat warnings as errors" ON)
option(ITCH_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(ITCH_FUZZ "Build the libFuzzer target, needs Clang" OFF)

add_library(itch_options INTERFACE)
target_compile_options(itch_options INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow)

if(ITCH_WERROR)
  target_compile_options(itch_options INTERFACE -Werror)
endif()

if(ITCH_SANITIZE)
  # no-sanitize-recover makes a UB report abort the test instead of only printing
  target_compile_options(itch_options INTERFACE
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  target_link_options(itch_options INTERFACE -fsanitize=address,undefined)
  target_compile_definitions(itch_options INTERFACE ITCH_EXPECT_SANITIZERS=1)
endif()

add_library(itch INTERFACE)
target_include_directories(itch INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable(dump_messages tools/dump_messages.cpp)
target_link_libraries(dump_messages PRIVATE itch itch_options)

add_executable(gen_synthetic tools/gen_synthetic.cpp)
target_link_libraries(gen_synthetic PRIVATE itch itch_options)

add_executable(replay tools/replay.cpp)
target_link_libraries(replay PRIVATE itch itch_options)

add_executable(census tools/census.cpp)
target_link_libraries(census PRIVATE itch itch_options)

add_executable(validate tools/validate.cpp)
target_link_libraries(validate PRIVATE itch itch_options)

add_executable(compare tools/compare.cpp)
target_link_libraries(compare PRIVATE itch itch_options)

set(ITCH_BENCH_FLAGS -O3 -march=native -fno-plt)
add_executable(bench bench/bench.cpp)
target_include_directories(bench PRIVATE tools)
target_compile_options(bench PRIVATE ${ITCH_BENCH_FLAGS})
list(JOIN ITCH_BENCH_FLAGS " " bench_flags)
target_compile_definitions(bench PRIVATE ITCH_BENCH_FLAGS="${bench_flags}")
target_link_libraries(bench PRIVATE itch itch_options)

add_executable(cut_window bench/cut_window.cpp)
target_include_directories(cut_window PRIVATE tools)
target_link_libraries(cut_window PRIVATE itch itch_options)

if(ITCH_FUZZ)
  add_executable(fuzz_decode fuzz/fuzz_decode.cpp)
  target_include_directories(fuzz_decode PRIVATE tests)
  target_compile_options(fuzz_decode PRIVATE
    -g -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined)
  target_link_options(fuzz_decode PRIVATE -fsanitize=fuzzer,address,undefined)
  target_link_libraries(fuzz_decode PRIVATE itch itch_options)

  add_executable(make_seeds fuzz/make_seeds.cpp)
  target_include_directories(make_seeds PRIVATE tests)
  target_link_libraries(make_seeds PRIVATE itch itch_options)
endif()

enable_testing()
add_subdirectory(tests)
