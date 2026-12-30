#pragma once
#include "order.hpp"
#include <array>
#include <cmath>
#include <list>
#include <numbers>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <unordered_map>
#include <utility>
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

class OrderBook {
public:
    explicit OrderBook(Price max_price)
        : max_price_(max_price),
          layer_count_(
              (std::bit_width(static_cast<std::uint64_t>(max_price_)) + 5) /
              6) {

        if (max_price < 0) {
            throw std::invalid_argument("max_price must be non-negative");
        }

        for (auto &levels : price_levels_both_) {
            levels.resize(max_price);
        }

        // Summary layer at back
        for (auto &word_layers : word_layers_both_) {
            word_layers.resize(layer_count_);
            size_t layer_size{static_cast<size_t>(std::pow(64, layer_count_))};
            for (auto [layer_num, layer] : std::views::enumerate(word_layers)) {
                layer.resize(layer_size);
                layer_size /= 64;
            }
        }
    };

    std::optional<TradeList> submit(Side incoming_side, Price incoming_price,
                                    Quantity incoming_quantity) {
        auto incoming_order = Order{.id = next_order_id_,
                                    .side = incoming_side,
                                    .price = incoming_price,
                                    .quantity = incoming_quantity};
        if (incoming_order.price < 0 || incoming_order.price >= max_price_ ||
            incoming_order.quantity <= 0) {
            return std::nullopt;
        }
        ++next_order_id_;

        std::vector<Trade> trades;

        std::array ask_funcs = {&OrderBook::best_ask, &OrderBook::best_bid};

        auto ask =
            (this->*ask_funcs[std::to_underlying(incoming_order.side)])();

        while (ask && incoming_order.quantity > 0 &&
               ((incoming_order.side == Side::BUY &&
                 *ask <= incoming_order.price) ||
                (incoming_order.side == Side::SELL &&
                 *ask >= incoming_order.price))) {

            auto &resting_price_level =
                price_levels_both_[!std::to_underlying(incoming_order.side)]
                                  [*ask];
            auto &resting_order = resting_price_level.front();

            // These are the buy and sell orders that have matched
            auto &buy_order = incoming_order.side == Side::BUY ? incoming_order
                                                               : resting_order;
            auto &sell_order = incoming_order.side == Side::SELL
                                   ? incoming_order
                                   : resting_order;

            Quantity traded =
                std::min(incoming_order.quantity, resting_order.quantity);
            trades.push_back(Trade{.buy_order_id = buy_order.id,
                                   .sell_order_id = sell_order.id,
                                   .price = *ask,
                                   .quantity = traded});
            incoming_order.quantity -= traded;
            resting_order.quantity -= traded;
            if (!resting_order.quantity) {
                order_id_map_.erase(resting_order.id);
                resting_price_level.pop_front();

                // Pass the side's price level
                if (resting_price_level.empty()) {
                }
            }

            ask = (this->*ask_funcs[std::to_underlying(incoming_order.side)])();
        }

        if (incoming_order.quantity > 0) {
            auto &level =
                price_levels_both_[std::to_underlying(incoming_order.side)]
                                  [incoming_order.price];

            auto ref = level.insert(level.end(), incoming_order);

            order_id_map_[incoming_order.id] = ref;
        }

        return TradeList{.trades = trades,
                         .incoming_order_id = incoming_order.id};
    }

    bool cancel(OrderId order_id) {
    }

    // Returns highest buy order price
    std::optional<Price> best_bid() {
    }

    // Returns lowest sell order price
    std::optional<Price> best_ask() {
    }

private:
    Price max_price_{};
    size_t layer_count_{};

    OrderId next_order_id_{1};

    // Buy is index 0, sell is index 1
    std::array<std::vector<std::list<Order>>, 2> price_levels_both_{};

    std::unordered_map<OrderId, std::list<Order>::iterator> order_id_map_;

    std::array<std::vector<std::vector<uint64_t>>, 2> word_layers_both_{};

    void set_price_either(Side side, Price price, bool inserted) {

        // Summary layer at back
        auto slot = price;
        for (auto [layer_num, layer] : std::views::enumerate(
                 word_layers_both_[std::to_underlying(side)])) {
            auto index = slot / 64;
            auto bit_index = slot % 64;

            auto &word = layer[index];

            auto old_word = word;

            if (inserted) {
                word |= (1ull << bit_index);
                if (old_word) {
                    break;
                }
            } else {
                word &= ~(1ull << bit_index);
                if (!old_word) {
                    break;
                }
            }

            if ((old_word == 0) == (word == 0)) {
                break;
            }
            slot = index;
        }
    }
};
} // namespace matching_engine
