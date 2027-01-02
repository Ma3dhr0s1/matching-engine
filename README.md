# C++ Limit Order Book & Matching Engine

<!-- 2–3 sentences explaining what the project does, why you built it,
and its main technical objectives. -->
This is my implementation of a limit order book and matching engine in C++. I did this project to develop my design and implementation skills in C++, building on the algorithmic foundations that I've practiced in Leetcode and CS courses. I was especially interested in setting myself the challenge of optimising time complexity and execution speed. The main technical objectives are to make all of the functions highly efficient and scalable as the number of orders increased, preferably O(1).


## Features

<!-- List the supported functionality. Keep these concise. -->

- An order contains whether it is a buy or sell, price and quantity.
- Orders can be placed and cancelled.
- If a buy order price is greater than or equal to a sell order price, then those order(s) are matched and a trade(s) occurs.

## Getting Started

### Requirements

The library requires CMake 3.20 or later and a C++23 compiler and standard library. The commands below were tested on Ubuntu under WSL2. Run them from the project root.

On Ubuntu, the following command installs the build tools, GoogleTest and Google Benchmark.

```bash
sudo apt update
sudo apt install build-essential cmake libgtest-dev libbenchmark-dev
```

GoogleTest and Google Benchmark are only needed for their respective suites. For performance measurements, use a [Release build of Google Benchmark](https://github.com/google/benchmark/blob/main/README.md#debug-vs-release).

### Building

Build the order book library on its own with CMake.

```bash
cmake -S . -B build/lib -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build/lib --target order_book
```

This produces `build/lib/liborder_book.a`. The test and benchmark scripts each configure and build their own targets, so you can also run them directly.

### Running Tests

```bash
./test.sh
```

### Running Benchmarks

```bash
./bench.sh
```

## Example Usage

A sell order for 5 units at 100 rests on the book. A buy order for 3 units with a limit of 102 trades at the resting price of 100. The seller then cancels the remaining 2 units.

```cpp
#include "order_book.hpp"
#include <iostream>

int main() {
    using matching_engine::OrderBook;
    using matching_engine::Side;

    OrderBook book{4095};  // Valid prices range from 0 to 4095 ticks.

    const auto sell = book.submit(Side::SELL, 100, 5);
    const auto buy = book.submit(Side::BUY, 102, 3);
    if (!sell || !buy || buy->trades.empty()) {
        return 1;
    }

    const auto &trade = buy->trades.front();
    std::cout << trade.quantity << " @ " << trade.price << '\n';

    return book.cancel(sell->incoming_order_id) ? 0 : 1;
}
```

Save the example as `example.cpp` in the project root and link it against the library built above.

```bash
g++ -std=c++23 -Iinclude example.cpp build/lib/liborder_book.a -o build/lib/example
./build/lib/example
```

The program prints `3 @ 100` and exits successfully if the cancellation succeeds.

## Design

### Order Book Structure

<!-- Explain how orders are organised, the data structures you
selected and why you selected them. -->

There are 3 data structures:

1. For both BUY and SELL, there is a vector of lists, where each list is orders at a price level.
1. There is also a hash map from OrderId -> iterator to Order inside the list above.
1. Finally, for both BUY and SELL, there is 

### Matching Algorithm

<!-- Explain matching rules, execution prices, priority and
partial fills. -->

### Price Level Tracking

<!-- Explain your hierarchical bitboard implementation.
Consider including a diagram and a small worked example. -->

### Order Cancellation

<!-- Explain how orders are located and removed efficiently. -->

### Time and Space Complexity

<!-- Define the variables used in your complexity analysis.
Distinguish average-case, worst-case and amortised complexity. -->

| Operation | Time Complexity | Explanation |
|-----------|-----------------|-------------|
| Insert resting order | | |
| Cancel order | | |
| Best bid / ask | | |
| Match orders | | |

<!-- Discuss memory usage and trade-offs. -->

## Testing

[`test.sh`](test.sh) builds in Debug mode and runs the [GoogleTest suite](tests/order_book_test.cpp) through CTest. The tests cover FIFO ordering at a price, partial fills, trades across multiple prices, cancellations and invalid inputs. They also check that the best bid and ask update correctly across bitboard layers at prices 63, 64, 4095 and 4096.

## Performance

### Benchmark Methodology

The [benchmarks](benchmarks/order_book_benchmark.cpp) use Google Benchmark. The [current results](results/current.txt) were collected on an Intel Core i7-9700K running Ubuntu under WSL2. The Release build used GCC 15.2 with `-O3`, `-march=native` and link-time optimisation.

[`bench.sh`](bench.sh) runs seven repetitions per benchmark in randomised order, targeting at least 0.15 seconds of CPU time per repetition. In the three workloads below, N is the number of bids spread across 64 price levels.

| Workload | What is timed |
| --- | --- |
| Insertion | Submit bids until the book holds N bids. Reset the book with the timer paused. |
| Random cancellation | Start with N bids and cancel them all in shuffled order. Setup is excluded. |
| Cancel and replace | Cancel a random live bid and submit another at the same price. Each pair restores the book to N bids. |

The suite also measures partial fills, matching 1, 8 or 32 orders at one price or across multiple prices, and best bid and ask lookups with one to three bitboard layers.

### Benchmark Results

Each run measures the average CPU time per operation. The table shows the median of those seven averages in **nanoseconds**. For cancel and replace, one operation is the whole pair.

| Workload | 100 orders | 1,000 orders | 10,000 orders | 100,000 orders | 1,000,000 orders |
| --- | ---: | ---: | ---: | ---: | ---: |
| Insertion | 54.7 | 47.3 | 45.3 | 46.5 | 50.5 |
| Random cancellation | 64.3 | 65.2 | 87.2 | 207 | 426 |
| Cancel and replace | 64.0 | 86.6 | 105 | 274 | 470 |

<!-- Consider adding a graph showing scaling behaviour. -->

### Performance Analysis

<!-- Discuss trends, unexpected results, bottlenecks and
hardware profiling findings. -->

### Memory Allocator Experiments

<!-- Explain your hypothesis, experimental setup, results
and conclusions from the PMR experiments. -->

### Reproducing Results

This command runs the three workloads at all five book sizes and saves the output separately from the original results.

```bash
./bench.sh --benchmark_filter=orders: --benchmark_out=build/bench/scaling.txt
```

To profile a single workload with Linux `perf`, list the available benchmarks and select one by name.

```bash
./perf.sh list
./perf.sh stat BM_CancelShuffled/orders:1000000
```

`perf stat` counts cycles and instructions for the whole process, including setup and cleanup. The benchmark timings exclude those steps.

**Saved reports**

- [Current implementation](results/current.txt)
- [Allocator experiment baseline](results/standard_results.txt)
- PMR variants for the [lists](results/pmr_list_simple.txt), [lists with an arena](results/pmr_list_complicated.txt), [hash map](results/pmr_hash_map.txt) and [both containers](results/pmr_both.txt)

## Limitations

<!-- Document assumptions, unsupported functionality and
trade-offs arising from your design decisions. -->

## Future Work

<!-- Include a small number of meaningful improvements
and explain their motivation. -->

- [ ] 
- [ ] 
- [ ] 

## References

<!-- Credit any articles, papers, documentation or other
implementations that informed your design. -->

## Licence

<!-- Include if applicable. -->