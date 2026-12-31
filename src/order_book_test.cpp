#include "order_book.hpp"

#include <gtest/gtest.h>
#include <stdexcept>

using matching_engine::OrderBook;
using matching_engine::Side;

TEST(OrderBookTest, MatchesAsksInFifoOrderAndPreservesPartialFill) {
    OrderBook book{100};

    const auto first = book.submit(Side::SELL, 100, 5);
    const auto second = book.submit(Side::SELL, 100, 5);
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());

    const auto buy = book.submit(Side::BUY, 100, 7);
    ASSERT_TRUE(buy.has_value());
    ASSERT_EQ(buy->trades.size(), 2u);
    EXPECT_EQ(buy->trades[0].sell_order_id, first->incoming_order_id);
    EXPECT_EQ(buy->trades[0].quantity, 5);
    EXPECT_EQ(buy->trades[1].sell_order_id, second->incoming_order_id);
    EXPECT_EQ(buy->trades[1].quantity, 2);
    EXPECT_EQ(book.best_ask(), 100);
    EXPECT_FALSE(book.best_bid().has_value());

    const auto finish = book.submit(Side::BUY, 100, 3);
    ASSERT_TRUE(finish.has_value());
    ASSERT_EQ(finish->trades.size(), 1u);
    EXPECT_EQ(finish->trades[0].sell_order_id, second->incoming_order_id);
    EXPECT_EQ(finish->trades[0].quantity, 3);
    EXPECT_FALSE(book.best_ask().has_value());
}

TEST(OrderBookTest, CancellationClearsPriceOnlyAfterLastOrderLeaves) {
    OrderBook book{64};

    const auto first = book.submit(Side::SELL, 0, 1);
    const auto second = book.submit(Side::SELL, 0, 1);
    const auto higher = book.submit(Side::SELL, 64, 1);
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());
    ASSERT_TRUE(higher.has_value());

    ASSERT_TRUE(book.cancel(first->incoming_order_id));
    EXPECT_EQ(book.best_ask(), 0);

    ASSERT_TRUE(book.cancel(second->incoming_order_id));
    EXPECT_EQ(book.best_ask(), 64);
    EXPECT_FALSE(book.cancel(second->incoming_order_id));
}

TEST(OrderBookTest, IncomingSellTradesAtHighestRestingBid) {
    OrderBook book{100};

    const auto lower = book.submit(Side::BUY, 98, 1);
    const auto higher = book.submit(Side::BUY, 100, 1);
    ASSERT_TRUE(lower.has_value());
    ASSERT_TRUE(higher.has_value());

    const auto sell = book.submit(Side::SELL, 98, 1);
    ASSERT_TRUE(sell.has_value());
    ASSERT_EQ(sell->trades.size(), 1u);
    EXPECT_EQ(sell->trades[0].buy_order_id, higher->incoming_order_id);
    EXPECT_EQ(sell->trades[0].sell_order_id, sell->incoming_order_id);
    EXPECT_EQ(sell->trades[0].price, 100);
    EXPECT_EQ(book.best_bid(), 98);
}

TEST(OrderBookTest, ZeroIsAValidPriceEvenWhenItIsTheOnlyPrice) {
    OrderBook book{0};
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_FALSE(book.cancel(1));

    const auto bid = book.submit(Side::BUY, 0, 2);
    ASSERT_TRUE(bid.has_value());
    EXPECT_TRUE(bid->trades.empty());
    EXPECT_EQ(book.best_bid(), 0);

    const auto sell = book.submit(Side::SELL, 0, 2);
    ASSERT_TRUE(sell.has_value());
    ASSERT_EQ(sell->trades.size(), 1u);
    EXPECT_EQ(sell->trades.front().price, 0);
    EXPECT_EQ(sell->trades.front().quantity, 2);
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
}

TEST(OrderBookTest, RejectsInvalidInputBeforeChangingTheBook) {
    EXPECT_THROW(OrderBook{-1}, std::invalid_argument);
    OrderBook book{100};
    const auto ask = book.submit(Side::SELL, 100, 5);
    ASSERT_TRUE(ask.has_value());

    EXPECT_FALSE(book.submit(Side::SELL, -1, 1).has_value());
    EXPECT_FALSE(book.submit(Side::BUY, 101, 1).has_value());
    EXPECT_FALSE(book.submit(Side::BUY, 100, 0).has_value());
    EXPECT_FALSE(book.submit(Side::BUY, 100, -1).has_value());
    EXPECT_FALSE(book.submit(static_cast<Side>(2), 100, 1).has_value());

    EXPECT_EQ(book.best_ask(), 100);
    EXPECT_FALSE(book.best_bid().has_value());
    const auto buy = book.submit(Side::BUY, 100, 5);
    ASSERT_TRUE(buy.has_value());
    ASSERT_EQ(buy->trades.size(), 1u);
    EXPECT_EQ(buy->trades.front().sell_order_id, ask->incoming_order_id);
    EXPECT_EQ(buy->trades.front().quantity, 5);
    EXPECT_FALSE(book.best_ask().has_value());
}

TEST(OrderBookTest, BuySweepsCheapestAsksAndRestsRemainderAtItsLimit) {
    OrderBook book{103};
    // Submit out of price order so FIFO alone would give the wrong result.
    const auto expensive = book.submit(Side::SELL, 103, 10);
    const auto middle = book.submit(Side::SELL, 101, 3);
    const auto cheapest = book.submit(Side::SELL, 99, 2);
    ASSERT_TRUE(expensive.has_value());
    ASSERT_TRUE(middle.has_value());
    ASSERT_TRUE(cheapest.has_value());

    const auto buy = book.submit(Side::BUY, 102, 8);
    ASSERT_TRUE(buy.has_value());
    ASSERT_EQ(buy->trades.size(), 2u);
    EXPECT_EQ(buy->trades[0].sell_order_id, cheapest->incoming_order_id);
    EXPECT_EQ(buy->trades[0].price, 99);
    EXPECT_EQ(buy->trades[0].quantity, 2);
    EXPECT_EQ(buy->trades[1].sell_order_id, middle->incoming_order_id);
    EXPECT_EQ(buy->trades[1].price, 101);
    EXPECT_EQ(buy->trades[1].quantity, 3);
    EXPECT_EQ(book.best_bid(), 102);
    EXPECT_EQ(book.best_ask(), 103);

    // A larger sell reveals exactly how much of the buy was left.
    const auto sell = book.submit(Side::SELL, 100, 4);
    ASSERT_TRUE(sell.has_value());
    ASSERT_EQ(sell->trades.size(), 1u);
    EXPECT_EQ(sell->trades.front().buy_order_id, buy->incoming_order_id);
    EXPECT_EQ(sell->trades.front().quantity, 3);
    EXPECT_EQ(sell->trades.front().price, 102);
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_EQ(book.best_ask(), 100);
    EXPECT_FALSE(book.cancel(buy->incoming_order_id));
    ASSERT_TRUE(book.cancel(sell->incoming_order_id));
    EXPECT_EQ(book.best_ask(), 103);
}

TEST(OrderBookTest, CancellingMiddleBidPreservesFifoAndPartialFill) {
    OrderBook book{100};
    const auto first = book.submit(Side::BUY, 100, 2);
    const auto middle = book.submit(Side::BUY, 100, 3);
    const auto last = book.submit(Side::BUY, 100, 4);
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(middle.has_value());
    ASSERT_TRUE(last.has_value());
    ASSERT_TRUE(book.cancel(middle->incoming_order_id));

    const auto sell = book.submit(Side::SELL, 100, 3);
    ASSERT_TRUE(sell.has_value());
    ASSERT_EQ(sell->trades.size(), 2u);
    EXPECT_EQ(sell->trades[0].buy_order_id, first->incoming_order_id);
    EXPECT_EQ(sell->trades[0].quantity, 2);
    EXPECT_EQ(sell->trades[1].buy_order_id, last->incoming_order_id);
    EXPECT_EQ(sell->trades[1].quantity, 1);
    EXPECT_FALSE(book.cancel(first->incoming_order_id));
    EXPECT_FALSE(book.cancel(sell->incoming_order_id));
    EXPECT_EQ(book.best_bid(), 100);
    ASSERT_TRUE(book.cancel(last->incoming_order_id));
    EXPECT_FALSE(book.best_bid().has_value());
}

TEST(OrderBookTest, BestBidFallsAcrossThreeBitboardLayers) {
    OrderBook book{4096};
    const auto low = book.submit(Side::BUY, 63, 1);
    const auto middle = book.submit(Side::BUY, 64, 1);
    const auto high = book.submit(Side::BUY, 4096, 1);
    ASSERT_TRUE(low.has_value());
    ASSERT_TRUE(middle.has_value());
    ASSERT_TRUE(high.has_value());

    EXPECT_EQ(book.best_bid(), 4096);
    ASSERT_TRUE(book.cancel(high->incoming_order_id));
    EXPECT_EQ(book.best_bid(), 64);
    ASSERT_TRUE(book.cancel(middle->incoming_order_id));
    EXPECT_EQ(book.best_bid(), 63);
    ASSERT_TRUE(book.cancel(low->incoming_order_id));
    EXPECT_FALSE(book.best_bid().has_value());
}

TEST(OrderBookTest, BestAskAdvancesAcrossThreeLayersAfterFills) {
    OrderBook book{4096};
    ASSERT_TRUE(book.submit(Side::SELL, 4096, 1).has_value());
    ASSERT_TRUE(book.submit(Side::SELL, 4095, 1).has_value());
    ASSERT_TRUE(book.submit(Side::SELL, 4094, 1).has_value());
    EXPECT_EQ(book.best_ask(), 4094);

    const auto buy = book.submit(Side::BUY, 4096, 2);
    ASSERT_TRUE(buy.has_value());
    ASSERT_EQ(buy->trades.size(), 2u);
    EXPECT_EQ(buy->trades[0].price, 4094);
    EXPECT_EQ(buy->trades[1].price, 4095);
    EXPECT_EQ(book.best_ask(), 4096);
    EXPECT_FALSE(book.best_bid().has_value());
}
