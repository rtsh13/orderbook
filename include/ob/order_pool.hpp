#pragma once

#include "ob/types.hpp"

#include <cstddef>
#include <memory>
#include <vector>

namespace ob {

struct Order {
    OrderId   id;
    Qty       qty;
    Price     price;
    Side      side;
    Timestamp enqueue_ts;

    // Freelist link stored in the same bytes as `id` while the order is free.
    Order* next_free() const noexcept;
    void   set_next_free(Order* p) noexcept;
};

class OrderPool {
public:
    static constexpr std::size_t kBlockSize = 4096;

    OrderPool();
    ~OrderPool();

    OrderPool(const OrderPool&)            = delete;
    OrderPool& operator=(const OrderPool&) = delete;

    Order* alloc() noexcept;
    void   free(Order* o) noexcept;

    std::size_t alloc_count() const noexcept { return alloc_count_; }
    std::size_t free_count()  const noexcept { return free_count_; }
    std::size_t live_count()  const noexcept { return alloc_count_ - free_count_; }

private:
    void grow();

    std::vector<std::unique_ptr<Order[]>> slabs_;
    Order*      free_head_ = nullptr;
    std::size_t alloc_count_ = 0;
    std::size_t free_count_  = 0;
};

}  // namespace ob
