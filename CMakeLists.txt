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

enable_testing()
add_subdirectory(tests)
