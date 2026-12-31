#pragma once
#include "order.hpp"
#include <array>
#include <list>
#include <memory_resource>
#include <optional>
#include <unordered_map>
#include <vector>

// Store array of price levels, where each item is a deque
// Each deque stores orders, buy + sell or only 1?

// Inserting at price level O(1)
// Removing specific order O(1) since hash map to spot in deque
// Keep track of minimum price level (max?), finding min to match is O(1)
// If need to find new minimum, O(log m), where m is number of price levels
// Actually matching takes time depending on number of trades too
// Do some goofy bit stuff

namespace matching_engine {

class OrderBook {
public:
    explicit OrderBook(const Price &max_price);

    OrderBook(const OrderBook &) = delete;
    OrderBook &operator=(const OrderBook &) = delete;

    std::optional<TradeList> submit(const Side &incoming_side,
                                    const Price &incoming_price,
                                    const Quantity &incoming_quantity);

    bool cancel(const OrderId &order_id);

    // Returns highest buy order price
    std::optional<Price> best_bid() const;

    // Returns lowest sell order price
    std::optional<Price> best_ask() const;

private:
    static constexpr auto expected_resting_orders = 1000;

    Price max_price_{};
    OrderId next_order_id_{1};

    std::pmr::unsynchronized_pool_resource pool_;

    using OrderList = std::list<Order>;
    // Buy is index 0, sell is index 1
    std::array<std::vector<OrderList>, 2> price_levels_both_{};

    std::unordered_map<OrderId, OrderList::iterator> order_id_map_;

    std::array<std::vector<std::vector<uint64_t>>, 2> word_layers_both_{};


    // Called AFTER either order added / deleted
    void sync_price_occupancy(const Side &side, const Price &price);

    std::optional<Price> best_price(Side side) const;
};
} // namespace matching_engine
