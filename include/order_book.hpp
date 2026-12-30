#pragma once
#include "order.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <list>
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
    explicit OrderBook(const Price &max_price) : max_price_(max_price) {

        if (max_price < 0) {
            throw std::invalid_argument("max_price must be non-negative");
        }

        auto price_count = static_cast<std::uint64_t>(max_price_) + 1;
        if (price_count > price_levels_both_.front().max_size()) {
            throw std::out_of_range("max_price is too large");
        }

        for (auto &levels : price_levels_both_) {
            levels.resize(price_count);
        }

        for (auto &word_layers : word_layers_both_) {
            // Summary layer at back
            auto slots = price_count;
            do {
                slots = slots / 64 + (slots % 64 != 0);
                word_layers.emplace_back(slots);
            } while (slots > 1);
        }
    };

    OrderBook(const OrderBook &) = delete;
    OrderBook &operator=(const OrderBook &) = delete;

    std::optional<TradeList> submit(const Side &incoming_side,
                                    const Price &incoming_price,
                                    const Quantity &incoming_quantity) {
        auto incoming_order = Order{.id = next_order_id_,
                                    .side = incoming_side,
                                    .price = incoming_price,
                                    .quantity = incoming_quantity};
        if (incoming_order.price < 0 || incoming_order.price > max_price_ ||
            incoming_order.quantity <= 0) {
            return std::nullopt;
        }

        if (incoming_order.side != Side::BUY &&
            incoming_order.side != Side::SELL) {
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

                auto resting_side = resting_order.side;
                auto resting_price = resting_order.price;

                order_id_map_.erase(resting_order.id);
                resting_price_level.pop_front();
                sync_price_occupancy(resting_side, resting_price);
            }

            ask = (this->*ask_funcs[std::to_underlying(incoming_order.side)])();
        }

        if (incoming_order.quantity > 0) {
            auto &incoming_level =
                price_levels_both_[std::to_underlying(incoming_order.side)]
                                  [incoming_order.price];

            auto ref =
                incoming_level.insert(incoming_level.end(), incoming_order);

            sync_price_occupancy(incoming_order.side, incoming_order.price);
            order_id_map_[incoming_order.id] = ref;
        }

        return TradeList{.trades = trades,
                         .incoming_order_id = incoming_order.id};
    }

    bool cancel(const OrderId &order_id) {

        auto it = order_id_map_.find(order_id);
        if (it == order_id_map_.end()) {
            return false;
        }
        const auto &order_it = it->second;

        auto &level = price_levels_both_[std::to_underlying(order_it->side)]
                                        [order_it->price];
        auto side = order_it->side;
        auto price = order_it->price;
        level.erase(order_it);
        sync_price_occupancy(side, price);
        order_id_map_.erase(order_id);
        return true;
    }

    // Returns highest buy order price
    std::optional<Price> best_bid() const {
        return best_price(Side::BUY);
    }

    // Returns lowest sell order price
    std::optional<Price> best_ask() const {
        return best_price(Side::SELL);
    }

private:
    Price max_price_{};
    OrderId next_order_id_{1};

    // Buy is index 0, sell is index 1
    std::array<std::vector<std::list<Order>>, 2> price_levels_both_{};

    std::unordered_map<OrderId, std::list<Order>::iterator> order_id_map_;

    std::array<std::vector<std::vector<uint64_t>>, 2> word_layers_both_{};

    // Called AFTER either order added / deleted
    void sync_price_occupancy(const Side &side, const Price &price) {

        // Summary layer at back
        auto slot = price;
        for (auto [layer_num, layer] : std::views::enumerate(
                 word_layers_both_[std::to_underlying(side)])) {
            auto index = slot / 64;
            auto bit_index = slot % 64;

            auto &word = layer[index];

            auto old_word = word;

            const auto &level =
                price_levels_both_[std::to_underlying(side)][price];

            if (!level.empty()) {
                word |= (1ull << bit_index);
            } else {
                word &= ~(1ull << bit_index);
            }

            if ((old_word == 0) == (word == 0)) {
                break;
            }
            slot = index;
        }
    }

    std::optional<Price> best_price(Side side) const {
        size_t word_index{};
        for (const auto &layer :
             std::views::reverse(word_layers_both_[std::to_underlying(side)])) {

            auto word = layer[word_index];

            if (word == 0) {
                return std::nullopt;
            }

            auto set_bit = side == Side::BUY ? 63 - std::countl_zero(word)
                                             : std::countr_zero(word);
            word_index = word_index * 64 + set_bit;
        }
        return static_cast<Price>(word_index);
    }
};
} // namespace matching_engine
