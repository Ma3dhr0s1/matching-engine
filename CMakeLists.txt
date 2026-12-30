cmake_minimum_required(VERSION 3.20)

project(MatchingEngine LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(SOURCES
    src/main.cpp
    src/order_book.cpp
)

add_executable(order_book ${SOURCES})
target_include_directories(order_book PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(order_book
    PUBLIC cxx_std_23
)