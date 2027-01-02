#pragma once
#include "order.hpp"
#include <array>
#include <list>
#include <optional>
#include <unordered_map>
#include <vector>

namespace matching_engine {

class OrderBook {
public:
    explicit OrderBook(Price max_price);

    OrderBook(const OrderBook &) = delete;
    OrderBook &operator=(const OrderBook &) = delete;

    std::optional<TradeList> submit(Side incoming_side, Price incoming_price,
                                    Quantity incoming_quantity);

    bool cancel(OrderId order_id);

    // Returns highest buy order price
    std::optional<Price> best_bid() const;

    // Returns lowest sell order price
    std::optional<Price> best_ask() const;

private:
    static constexpr auto expected_resting_orders = 1000;

    Price max_price_{};
    OrderId next_order_id_{1};

    using OrderList = std::list<Order>;
    // Buy is index 0, sell is index 1
    std::array<std::vector<OrderList>, 2> price_levels_both_{};

    std::unordered_map<OrderId, OrderList::iterator> order_id_map_;

    std::array<std::vector<std::vector<std::uint64_t>>, 2> word_layers_both_{};

    // Called AFTER either order added / deleted
    void sync_price_occupancy(Side side, Price price);

    std::optional<Price> best_price(Side side) const;

    OrderList &level_at(Side side, Price price);
};
} // namespace matching_engine
