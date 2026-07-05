#include "ob/order_book.hpp"

#include <algorithm>
#include <cassert>

namespace ob {

OrderBook::OrderBook()  = default;
OrderBook::~OrderBook() = default;

void OrderBook::add(Order* o) {
    if (o->side == Side::Bid) {
        auto [it, inserted] = bids_.try_emplace(o->price, Level{o->price, 0, {}});
        (void)inserted;
        it->second.orders.push_back(o);
        it->second.total_qty += o->qty;
    } else {
        auto [it, inserted] = asks_.try_emplace(o->price, Level{o->price, 0, {}});
        (void)inserted;
        it->second.orders.push_back(o);
        it->second.total_qty += o->qty;
    }
    index_[o->id] = o;
}

Order* OrderBook::find(OrderId id) const {
    auto it = index_.find(id);
    return it == index_.end() ? nullptr : it->second;
}

void OrderBook::erase_from_deque(std::deque<Order*>& d, Order* target) {
    auto it = std::find(d.begin(), d.end(), target);
    assert(it != d.end());
    d.erase(it);
}

template <class Map>
Order* OrderBook::delete_impl(Map& side, OrderId id) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    Order* o = ix->second;

    auto level_it = side.find(o->price);
    assert(level_it != side.end());

    erase_from_deque(level_it->second.orders, o);
    level_it->second.total_qty -= o->qty;

    if (level_it->second.orders.empty()) side.erase(level_it);
    index_.erase(ix);
    return o;
}

Order* OrderBook::delete_order(OrderId id) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    return (ix->second->side == Side::Bid) ? delete_impl(bids_, id)
                                           : delete_impl(asks_, id);
}

template <class Map>
Order* OrderBook::decrement_impl(Map& side, OrderId id, Qty delta) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    Order* o = ix->second;

    auto level_it = side.find(o->price);
    assert(level_it != side.end());

    if (delta >= o->qty) {
        level_it->second.total_qty -= o->qty;
        erase_from_deque(level_it->second.orders, o);
        if (level_it->second.orders.empty()) side.erase(level_it);
        index_.erase(ix);
        o->qty = 0;
        return o;
    } else {
        o->qty -= delta;
        level_it->second.total_qty -= delta;
        return nullptr;
    }
}

Order* OrderBook::execute(OrderId id, Qty qty) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    return (ix->second->side == Side::Bid) ? decrement_impl(bids_, id, qty)
                                           : decrement_impl(asks_, id, qty);
}

Order* OrderBook::execute_with_price(OrderId id, Qty qty, Price /*trade_price*/) {
    return execute(id, qty);
}

Order* OrderBook::cancel(OrderId id, Qty delta) {
    auto ix = index_.find(id);
    if (ix == index_.end()) return nullptr;
    return (ix->second->side == Side::Bid) ? decrement_impl(bids_, id, delta)
                                           : decrement_impl(asks_, id, delta);
}

Price OrderBook::best_bid() const noexcept {
    return bids_.empty() ? std::numeric_limits<Price>::min() : bids_.begin()->first;
}

Price OrderBook::best_ask() const noexcept {
    return asks_.empty() ? std::numeric_limits<Price>::max() : asks_.begin()->first;
}

Qty OrderBook::best_bid_qty() const noexcept {
    return bids_.empty() ? 0u : static_cast<Qty>(bids_.begin()->second.total_qty);
}

Qty OrderBook::best_ask_qty() const noexcept {
    return asks_.empty() ? 0u : static_cast<Qty>(asks_.begin()->second.total_qty);
}

bool OrderBook::check_invariants() const {
    if (!bids_.empty() && !asks_.empty()) {
        if (bids_.begin()->first >= asks_.begin()->first) return false;
    }
    std::size_t counted = 0;
    for (const auto& [p, lvl] : bids_) {
        if (lvl.price != p) return false;
        std::uint64_t sum = 0;
        for (Order* o : lvl.orders) {
            sum += o->qty; ++counted;
            if (o->qty == 0) return false;
        }
        if (sum != lvl.total_qty) return false;
    }
    for (const auto& [p, lvl] : asks_) {
        if (lvl.price != p) return false;
        std::uint64_t sum = 0;
        for (Order* o : lvl.orders) {
            sum += o->qty; ++counted;
            if (o->qty == 0) return false;
        }
        if (sum != lvl.total_qty) return false;
    }
    return counted == index_.size();
}

}  // namespace ob
