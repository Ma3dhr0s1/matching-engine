#include "order_book.hpp"
#include "order.hpp"
#include <algorithm>
#include <bit>
#include <cstddef>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace matching_engine {

OrderBook::OrderBook(Price max_price) : max_price_(max_price) {

    if (max_price < 0) {
        throw std::invalid_argument("max_price must be non-negative");
    }

    if (std::cmp_greater_equal(max_price_,
                               price_levels_both_.front().max_size())) {
        throw std::out_of_range("max_price is too large");
    }
    auto price_count = static_cast<std::size_t>(max_price_) + 1;

    for (auto &levels : price_levels_both_) {
        levels.resize(price_count);
    }

    order_id_map_.reserve(expected_resting_orders);

    for (auto &word_layers : word_layers_both_) {
        // Summary layer at back
        auto slots = price_count;
        do {
            slots = slots / 64 + (slots % 64 != 0);
            word_layers.emplace_back(slots);
        } while (slots > 1);
    }
};

std::optional<TradeList> OrderBook::submit(Side incoming_side,
                                           Price incoming_price,
                                           Quantity incoming_quantity) {
    auto incoming_order = Order{.id = next_order_id_,
                                .side = incoming_side,
                                .price = incoming_price,
                                .quantity = incoming_quantity};
    if (incoming_order.price < 0 || incoming_order.price > max_price_ ||
        incoming_order.quantity <= 0) {
        return std::nullopt;
    }

    if (incoming_order.side != Side::BUY && incoming_order.side != Side::SELL) {
        return std::nullopt;
    }
    ++next_order_id_;

    std::vector<Trade> trades;

    auto opposite_side =
        incoming_order.side == Side::BUY ? Side::SELL : Side::BUY;

    auto best_opposite_price = best_price(opposite_side);

    while (best_opposite_price && incoming_order.quantity > 0 &&
           ((incoming_order.side == Side::BUY &&
             *best_opposite_price <= incoming_order.price) ||
            (incoming_order.side == Side::SELL &&
             *best_opposite_price >= incoming_order.price))) {

        auto &resting_price_level =
            level_at(opposite_side, *best_opposite_price);
        auto &resting_order = resting_price_level.front();

        // These are the buy and sell orders that have matched
        auto &buy_order =
            incoming_order.side == Side::BUY ? incoming_order : resting_order;
        auto &sell_order =
            incoming_order.side == Side::SELL ? incoming_order : resting_order;

        Quantity traded =
            std::min(incoming_order.quantity, resting_order.quantity);
        trades.push_back(Trade{.buy_order_id = buy_order.id,
                               .sell_order_id = sell_order.id,
                               .price = *best_opposite_price,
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

        best_opposite_price = best_price(opposite_side);
    }

    if (incoming_order.quantity > 0) {
        auto &incoming_level =
            level_at(incoming_order.side, incoming_order.price);
        auto ref = incoming_level.insert(incoming_level.end(), incoming_order);

        try {
            order_id_map_[incoming_order.id] = ref;
        } catch (...) {
            incoming_level.pop_back();
            throw;
        }

        sync_price_occupancy(incoming_order.side, incoming_order.price);
    }

    return TradeList{.trades = std::move(trades),
                     .incoming_order_id = incoming_order.id};
}

bool OrderBook::cancel(OrderId order_id) {

    auto order_id_it = order_id_map_.find(order_id);
    if (order_id_it == order_id_map_.end()) {
        return false;
    }
    const auto &order_it = order_id_it->second;

    auto &level = level_at(order_it->side, order_it->price);
    auto side = order_it->side;
    auto price = order_it->price;
    level.erase(order_it);
    sync_price_occupancy(side, price);
    order_id_map_.erase(order_id_it);
    return true;
}

std::optional<Price> OrderBook::best_bid() const {
    return best_price(Side::BUY);
}

std::optional<Price> OrderBook::best_ask() const {
    return best_price(Side::SELL);
}

void OrderBook::sync_price_occupancy(Side side, Price price) {

    auto slot = static_cast<std::size_t>(price);
    // Structured such that summary layer is at the back
    // Since sync_price_occupancy is always run after insertion or deletion,
    // If the price level is empty, we must have just removed the last order at that price
    // If the price level is non-empty, either empty -> non-empty or non-empty -> non-empty
    auto inserting = !level_at(side, price).empty();
    for (auto &layer : word_layers_both_[std::to_underlying(side)]) {
        auto index = slot / 64;
        auto bit_index = slot % 64;

        auto &word = layer[index];

        auto old_word = word;
        
        if (inserting) {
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

std::optional<Price> OrderBook::best_price(Side side) const {
    std::size_t word_index{};
    for (const auto &layer :
         std::views::reverse(word_layers_both_[std::to_underlying(side)])) {

        auto word = layer[word_index];

        if (word == 0) {
            return std::nullopt;
        }

        auto set_bit = side == Side::BUY ? 63 - std::countl_zero(word)
                                         : std::countr_zero(word);
        word_index = word_index * 64 + static_cast<std::size_t>(set_bit);
    }
    return static_cast<Price>(word_index);
}

OrderBook::OrderList &OrderBook::level_at(Side side, Price price) {
    return price_levels_both_[std::to_underlying(side)]
                             [static_cast<std::size_t>(price)];
}

} // namespace matching_engine