#!/bin/sh

# This will save results
# ./bench.sh --benchmark_out=results/current.txt

set -eu
cd "$(dirname "$0")"

cmake -S . -B build/bench -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_BENCHMARKS=ON -DBUILD_TESTING=OFF \
    -DCMAKE_CXX_FLAGS="-march=native" \
    -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON
cmake --build build/bench --target order_book_benchmarks --parallel 4

exec ./build/bench/order_book_benchmarks \
    --benchmark_min_time=0.15s \
    --benchmark_repetitions=7 \
    --benchmark_enable_random_interleaving=true \
    --benchmark_report_aggregates_only=true \
    --benchmark_out_format=console \
    "$@"
