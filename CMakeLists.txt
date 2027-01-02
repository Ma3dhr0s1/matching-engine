cmake_minimum_required(VERSION 3.20)
project(matching_engine LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(order_book src/order_book.cpp)
target_include_directories(order_book PUBLIC include)
target_compile_features(order_book PUBLIC cxx_std_23)

target_compile_options(order_book PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wsign-conversion
)


include(CTest)
if(BUILD_TESTING)
    find_package(GTest REQUIRED)

    add_executable(order_book_tests tests/order_book_test.cpp)
    target_link_libraries(order_book_tests PRIVATE order_book GTest::gtest_main)

    include(GoogleTest)
    gtest_discover_tests(order_book_tests)
endif()

option(BUILD_BENCHMARKS "Build benchmarks" OFF)

if(BUILD_BENCHMARKS)
    find_package(benchmark REQUIRED)

    add_executable(order_book_benchmarks
        benchmarks/order_book_benchmark.cpp
    )

    target_link_libraries(order_book_benchmarks PRIVATE
        order_book
        benchmark::benchmark_main
    )
endif()
