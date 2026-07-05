#pragma once

#include "ob/spsc_ring.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <cstdint>
#include <string>

namespace ob {

constexpr std::size_t kRingCapacity = 1u << 20;
using EventRing = SpscRing<L3Event, kRingCapacity>;

class ItchParser {
public:
    ItchParser(const std::uint8_t* begin,
               const std::uint8_t* end,
               std::string target_symbol,
               EventRing& out);

    void run(std::atomic<bool>& stop_requested);

    std::uint16_t resolved_locate() const noexcept { return target_locate_; }

private:
    const std::uint8_t* cursor_;
    const std::uint8_t* end_;
    std::string         target_symbol_;
    std::uint16_t       target_locate_ = 0;
    EventRing&          out_;
};

}  // namespace ob
