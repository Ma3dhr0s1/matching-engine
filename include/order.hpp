#pragma once
#include <cstdint>
#include <vector>

namespace matching_engine {

using OrderId = std::uint64_t;
using Price = std::int64_t;
using Quantity = std::int64_t;

enum class Side : std::uint8_t { BUY = 0, SELL = 1 };

struct Order {
    OrderId id;
    Side side;
    Price price;
    Quantity quantity;
};

struct Trade {
    OrderId buy_order_id;
    OrderId sell_order_id;
    Price price;
    Quantity quantity;
};

struct TradeList {
    std::vector<Trade> trades;
    OrderId incoming_order_id;
};

} // namespace matching_engine
