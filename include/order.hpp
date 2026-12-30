#pragma once
#include <cstdint>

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

} // namespace matching_engine
