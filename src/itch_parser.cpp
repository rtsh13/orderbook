#include "ob/itch_parser.hpp"

#include "ob/pause.hpp"

#include <cstring>
#include <utility>

namespace ob {

namespace {

inline std::uint16_t be16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((p[0] << 8) | p[1]);
}
inline std::uint32_t be32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) <<  8) |
            static_cast<std::uint32_t>(p[3]);
}
inline std::uint64_t be48(const std::uint8_t* p) {
    return (static_cast<std::uint64_t>(p[0]) << 40) |
           (static_cast<std::uint64_t>(p[1]) << 32) |
           (static_cast<std::uint64_t>(p[2]) << 24) |
           (static_cast<std::uint64_t>(p[3]) << 16) |
           (static_cast<std::uint64_t>(p[4]) <<  8) |
            static_cast<std::uint64_t>(p[5]);
}
inline std::uint64_t be64(const std::uint8_t* p) {
    return (static_cast<std::uint64_t>(p[0]) << 56) |
           (static_cast<std::uint64_t>(p[1]) << 48) |
           (static_cast<std::uint64_t>(p[2]) << 40) |
           (static_cast<std::uint64_t>(p[3]) << 32) |
           (static_cast<std::uint64_t>(p[4]) << 24) |
           (static_cast<std::uint64_t>(p[5]) << 16) |
           (static_cast<std::uint64_t>(p[6]) <<  8) |
            static_cast<std::uint64_t>(p[7]);
}

std::size_t message_size(std::uint8_t t) {
    switch (t) {
        case 'S': return 12;
        case 'R': return 39;
        case 'H': return 25;
        case 'Y': return 20;
        case 'L': return 26;
        case 'V': return 35;
        case 'W': return 12;
        case 'K': return 28;
        case 'J': return 35;
        case 'h': return 21;
        case 'A': return 36;
        case 'F': return 40;
        case 'E': return 31;
        case 'C': return 36;
        case 'X': return 23;
        case 'D': return 19;
        case 'U': return 35;
        case 'P': return 44;
        case 'Q': return 40;
        case 'B': return 19;
        case 'I': return 50;
        case 'N': return 20;
        default:  return 0;
    }
}

bool symbol_matches(const std::uint8_t* p, const std::string& target) {
    for (std::size_t i = 0; i < 8; ++i) {
        char c = (i < target.size()) ? target[i] : ' ';
        if (static_cast<char>(p[i]) != c) return false;
    }
    return true;
}

void push_blocking(EventRing& r, const L3Event& e, std::atomic<bool>& stop) {
    while (!r.try_push(e)) {
        if (stop.load(std::memory_order_acquire)) return;
        cpu_pause();
    }
}

}  // namespace

ItchParser::ItchParser(const std::uint8_t* begin,
                       const std::uint8_t* end,
                       std::string target_symbol,
                       EventRing& out)
    : cursor_(begin), end_(end),
      target_symbol_(std::move(target_symbol)), out_(out) {}

void ItchParser::run(std::atomic<bool>& stop_requested) {
    while (cursor_ < end_ && !stop_requested.load(std::memory_order_acquire)) {
        const std::uint8_t t = *cursor_;
        const std::size_t sz = message_size(t);
        if (sz == 0 || cursor_ + sz > end_) return;

        if (t == 'R') {
            std::uint16_t locate = be16(cursor_ + 1);
            const std::uint8_t* stock = cursor_ + 11;
            if (target_locate_ == 0 && symbol_matches(stock, target_symbol_)) {
                target_locate_ = locate;
            }
            cursor_ += sz;
            continue;
        }

        const std::uint16_t locate = be16(cursor_ + 1);
        if (target_locate_ != 0 && locate != target_locate_) {
            cursor_ += sz;
            continue;
        }

        L3Event ev{};
        ev.ts_ns = be48(cursor_ + 5);

        switch (t) {
            case 'A': {
                ev.order_id = be64(cursor_ + 11);
                ev.side     = (cursor_[19] == 'B') ? Side::Bid : Side::Ask;
                ev.qty      = be32(cursor_ + 20);
                ev.price    = static_cast<Price>(be32(cursor_ + 32));
                ev.kind     = L3Event::Kind::Add;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'F': {
                ev.order_id = be64(cursor_ + 11);
                ev.side     = (cursor_[19] == 'B') ? Side::Bid : Side::Ask;
                ev.qty      = be32(cursor_ + 20);
                ev.price    = static_cast<Price>(be32(cursor_ + 32));
                ev.kind     = L3Event::Kind::Add;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'E': {
                ev.order_id = be64(cursor_ + 11);
                ev.qty      = be32(cursor_ + 19);
                ev.kind     = L3Event::Kind::Execute;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'C': {
                ev.order_id = be64(cursor_ + 11);
                ev.qty      = be32(cursor_ + 19);
                ev.price    = static_cast<Price>(be32(cursor_ + 32));
                ev.kind     = L3Event::Kind::ExecuteWithPrice;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'X': {
                ev.order_id = be64(cursor_ + 11);
                ev.qty      = be32(cursor_ + 19);
                ev.kind     = L3Event::Kind::Cancel;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'D': {
                ev.order_id = be64(cursor_ + 11);
                ev.kind     = L3Event::Kind::Delete;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            case 'U': {
                ev.order_id     = be64(cursor_ + 11);
                ev.new_order_id = be64(cursor_ + 19);
                ev.new_qty      = be32(cursor_ + 27);
                ev.new_price    = static_cast<Price>(be32(cursor_ + 31));
                ev.kind         = L3Event::Kind::Replace;
                push_blocking(out_, ev, stop_requested);
                break;
            }
            default:
                break;
        }

        cursor_ += sz;
    }
}

}  // namespace ob
