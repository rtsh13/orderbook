#include "ob/order_pool.hpp"

#include <cstring>
#include <new>

namespace ob {

Order* Order::next_free() const noexcept {
    Order* p;
    std::memcpy(&p, &id, sizeof(p));
    return p;
}

void Order::set_next_free(Order* p) noexcept {
    std::memcpy(&id, &p, sizeof(p));
}

OrderPool::OrderPool() {
    grow();
}

OrderPool::~OrderPool() = default;

void OrderPool::grow() {
    auto slab = std::make_unique<Order[]>(kBlockSize);
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        Order* o = &slab[i];
        o->set_next_free(free_head_);
        free_head_ = o;
    }
    slabs_.push_back(std::move(slab));
}

Order* OrderPool::alloc() noexcept {
    if (free_head_ == nullptr) grow();
    Order* o = free_head_;
    free_head_ = o->next_free();
    ++alloc_count_;
    return o;
}

void OrderPool::free(Order* o) noexcept {
    o->set_next_free(free_head_);
    free_head_ = o;
    ++free_count_;
}

}  // namespace ob
