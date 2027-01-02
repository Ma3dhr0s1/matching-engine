#include "order_book.hpp"

#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <random>
#include <vector>

namespace {
using matching_engine::OrderBook;
using matching_engine::OrderId;
using matching_engine::Price;
using matching_engine::Quantity;
using matching_engine::Side;

// Measure one API call per reported iteration. Batch the setup/cleanup so
// pausing and restarting the timer doesn't dominate a single order.
void BM_RestBid(benchmark::State &state) {
    const auto count = state.range(0);
    OrderBook book{4095};
    std::vector<OrderId> ids(count);
    if (!book.submit(Side::SELL, 3000, 1)) {
        state.SkipWithError("Failed to seed the ask");
        return;
    }

    while (state.KeepRunningBatch(count)) {
        for (std::int64_t i = 0; i < count; ++i) {
            auto result = book.submit(Side::BUY, 2000 + i % 64, 1);
            if (!result || !result->trades.empty()) {
                state.SkipWithError("Expected a resting bid");
                return;
            }
            ids[i] = result->incoming_order_id;
        }

        state.PauseTiming();
        for (auto id : ids) {
            if (!book.cancel(id)) {
                state.SkipWithError("Could not reset bids");
                return;
            }
        }
        state.ResumeTiming();
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_RestBid)
    ->ArgName("orders")->RangeMultiplier(10)->Range(100, 1'000'000);

void BM_CancelShuffled(benchmark::State &state) {
    const auto count = state.range(0);
    OrderBook book{4095};
    std::vector<OrderId> ids(count);
    std::vector<std::size_t> positions(count);
    std::iota(positions.begin(), positions.end(), std::size_t{0});
    std::mt19937 rng{42};
    std::shuffle(positions.begin(), positions.end(), rng);

    while (state.KeepRunningBatch(count)) {
        state.PauseTiming();
        for (std::int64_t i = 0; i < count; ++i) {
            auto result = book.submit(Side::BUY, 2000 + i % 64, 1);
            if (!result || !result->trades.empty()) {
                state.SkipWithError("Failed to seed bids");
                return;
            }
            ids[positions[i]] = result->incoming_order_id;
        }
        state.ResumeTiming();

        for (auto id : ids) {
            if (!book.cancel(id)) {
                state.SkipWithError("Failed to cancel a live bid");
                return;
            }
        }
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_CancelShuffled)
    ->ArgName("orders")->RangeMultiplier(10)->Range(100, 1'000'000);

// One iteration is a cancel/replace pair. Keep the same number of bids at
// each price, and choose a live slot uniformly with replacement.
void BM_CancelAndReplace(benchmark::State &state) {
    const auto count = static_cast<std::size_t>(state.range(0));
    OrderBook book{4095};
    std::vector<OrderId> ids(count);
    const auto bid_price = [](std::size_t slot) -> Price {
        return 2000 + static_cast<Price>(slot % 64);
    };

    for (std::size_t slot = 0; slot < count; ++slot) {
        auto bid = book.submit(Side::BUY, bid_price(slot), 1);
        if (!bid || !bid->trades.empty()) {
            state.SkipWithError("Failed to seed the fixed-size book");
            return;
        }
        ids[slot] = bid->incoming_order_id;
    }

    std::mt19937 rng{42};
    std::uniform_int_distribution<std::size_t> pick_slot(0, count - 1);
    std::array<std::size_t, 4096> slots;
    while (state.KeepRunningBatch(slots.size())) {
        // Keep RNG cost out of the measurement and vary the sequence each batch.
        state.PauseTiming();
        for (auto &slot : slots) {
            slot = pick_slot(rng);
        }
        state.ResumeTiming();

        for (auto slot : slots) {
            if (!book.cancel(ids[slot])) {
                state.SkipWithError("Failed to cancel a live bid");
                return;
            }
            auto bid = book.submit(Side::BUY, bid_price(slot), 1);
            if (!bid || !bid->trades.empty()) {
                state.SkipWithError("Replacement bid did not rest");
                return;
            }
            ids[slot] = bid->incoming_order_id;
        }
    }

    // Timing has stopped. Every slot should still own one distinct live bid.
    for (auto id : ids) {
        if (!book.cancel(id)) {
            state.SkipWithError("Missing or duplicate live ID after replacements");
            return;
        }
    }
    if (book.best_bid() || book.best_ask()) {
        state.SkipWithError("Unexpected orders left after draining the book");
        return;
    }
    state.counters["pairs/s"] = benchmark::Counter(
        static_cast<double>(state.iterations()), benchmark::Counter::kIsRate);
}
BENCHMARK(BM_CancelAndReplace)
    ->ArgName("orders")->RangeMultiplier(10)->Range(100, 1'000'000);

// Each buy consumes exactly 'fills' one-unit asks. Compare the same number
// of trade records with and without clearing a level on every fill.
void BM_Match(benchmark::State &state, bool separate_prices) {
    constexpr std::int64_t ask_count = 4096;
    const auto fills = state.range(0);
    const auto batch = ask_count / fills;
    OrderBook book{ask_count - 1};

    while (state.KeepRunningBatch(batch)) {
        state.PauseTiming();
        for (std::int64_t i = 0; i < ask_count; ++i) {
            const Price price = separate_prices ? i : 0;
            auto ask = book.submit(Side::SELL, price, 1);
            if (!ask || !ask->trades.empty()) {
                state.SkipWithError("Failed to seed asks");
                return;
            }
        }
        state.ResumeTiming();

        for (std::int64_t i = 0; i < batch; ++i) {
            auto buy = book.submit(Side::BUY, ask_count - 1, fills);
            if (!buy || buy->trades.size() != static_cast<std::size_t>(fills)) {
                state.SkipWithError("Unexpected number of trades");
                return;
            }
            benchmark::DoNotOptimize(buy->trades);
        }
    }
    state.SetItemsProcessed(state.iterations());
    state.counters["fills/s"] = benchmark::Counter(
        static_cast<double>(state.iterations()) * fills,
        benchmark::Counter::kIsRate);
}
BENCHMARK_CAPTURE(BM_Match, OnePrice, false)
    ->ArgName("fills")->Arg(1)->Arg(8)->Arg(32);
BENCHMARK_CAPTURE(BM_Match, Sweep, true)
    ->ArgName("fills")->Arg(1)->Arg(8)->Arg(32);

// Model a large resting order that is only partially filled on each submit.
void BM_PartialFill(benchmark::State &state) {
    OrderBook book{4095};
    constexpr auto quantity = std::numeric_limits<Quantity>::max();
    if (!book.submit(Side::SELL, 2000, quantity)) {
        state.SkipWithError("Failed to seed the resting order");
        return;
    }

    for (auto _ : state) {
        auto result = book.submit(Side::BUY, 2000, 1);
        if (!result || result->trades.size() != 1) {
            state.SkipWithError("Expected one partial fill");
            return;
        }
        benchmark::DoNotOptimize(result->trades);
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_PartialFill);

// Repeated reads of a populated book isolate the hot lookup path. The three
// inclusive maximum prices exercise one, two and three bitboard layers.
void BM_BestPrice(benchmark::State &state, Side side) {
    const Price max_price = state.range(0);
    OrderBook book{max_price};
    if (!book.submit(side, max_price, 1)) {
        state.SkipWithError("Failed to seed the lookup");
        return;
    }

    for (auto _ : state) {
        auto price = side == Side::BUY ? book.best_bid() : book.best_ask();
        benchmark::DoNotOptimize(price);
    }
}
BENCHMARK_CAPTURE(BM_BestPrice, Bid, Side::BUY)
    ->ArgName("max_price")->Arg(63)->Arg(4095)->Arg(4096);
BENCHMARK_CAPTURE(BM_BestPrice, Ask, Side::SELL)
    ->ArgName("max_price")->Arg(63)->Arg(4095)->Arg(4096);

} // namespace
