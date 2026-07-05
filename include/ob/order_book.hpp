#pragma once

#include "ob/order_pool.hpp"
#include "ob/types.hpp"

#include <cstddef>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <unordered_map>

namespace ob {

class OrderBook {
public:
    struct Level {
        Price              price;
        std::uint64_t      total_qty;
        std::deque<Order*> orders;
    };

    using BidMap = std::map<Price, Level, std::greater<>>;
    using AskMap = std::map<Price, Level>;

    OrderBook();
    ~OrderBook();

    OrderBook(const OrderBook&)            = delete;
    OrderBook& operator=(const OrderBook&) = delete;

    void   add(Order* o);
    Order* delete_order(OrderId id);
    Order* execute(OrderId id, Qty qty);
    Order* execute_with_price(OrderId id, Qty qty, Price trade_price);
    Order* cancel(OrderId id, Qty delta);
    Order* find(OrderId id) const;

    Price best_bid() const noexcept;
    Price best_ask() const noexcept;
    Qty   best_bid_qty() const noexcept;
    Qty   best_ask_qty() const noexcept;

    std::size_t resident_orders() const noexcept { return index_.size(); }

    bool check_invariants() const;

    template <class F> void top_bids(std::size_t n, F&& fn) const;
    template <class F> void top_asks(std::size_t n, F&& fn) const;

private:
    template <class Map> Order* delete_impl(Map& side, OrderId id);
    template <class Map> Order* decrement_impl(Map& side, OrderId id, Qty delta);
    void erase_from_deque(std::deque<Order*>& d, Order* target);

    BidMap bids_;
    AskMap asks_;
    std::unordered_map<OrderId, Order*> index_;
};

template <class F>
void OrderBook::top_bids(std::size_t n, F&& fn) const {
    std::size_t i = 0;
    for (auto it = bids_.begin(); it != bids_.end() && i < n; ++it, ++i) {
        fn(it->second.price, it->second.total_qty,
           static_cast<std::uint32_t>(it->second.orders.size()));
    }
}

template <class F>
void OrderBook::top_asks(std::size_t n, F&& fn) const {
    std::size_t i = 0;
    for (auto it = asks_.begin(); it != asks_.end() && i < n; ++it, ++i) {
        fn(it->second.price, it->second.total_qty,
           static_cast<std::uint32_t>(it->second.orders.size()));
    }
}

}  // namespace ob
