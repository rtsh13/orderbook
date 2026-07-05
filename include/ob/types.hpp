#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace ob {

using Price     = int64_t;   // ITCH raw price * 10^4
using Qty       = uint32_t;
using OrderId   = uint64_t;
using Timestamp = uint64_t;  // nanoseconds since midnight (ITCH)

enum class Side : uint8_t { Bid = 0, Ask = 1 };

struct alignas(8) L3Event {
    enum class Kind : uint8_t {
        Add = 0,
        Cancel,
        Delete,
        Execute,
        ExecuteWithPrice,
        Replace,
    };

    Timestamp ts_ns;
    OrderId   order_id;
    Kind      kind;
    Side      side;
    Qty       qty;
    Price     price;
    OrderId   new_order_id;
    Price     new_price;
    Qty       new_qty;
    uint8_t   _pad[8];
};

static_assert(std::is_trivially_copyable_v<L3Event>);
static_assert(sizeof(L3Event) == 64, "L3Event must be exactly one cache line");

}  // namespace ob
