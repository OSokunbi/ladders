cmake_minimum_required(VERSION 3.25)
project(order_book VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-O3 -march=native -pthread -Wall -Wextra)

include_directories(include)

# Core library
add_library(orderbook STATIC src/orderbook.cpp)
target_include_directories(orderbook PUBLIC include)

# Benchmark binary
add_executable(benchmark src/main.cpp)
target_link_libraries(benchmark PRIVATE orderbook)

# Unit tests
add_executable(unit_tests tests/unit_tests.cpp)
target_link_libraries(unit_tests PRIVATE orderbook)

enable_testing()
add_test(NAME unit_tests COMMAND unit_tests)
