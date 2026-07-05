#pragma once

#include "ob/itch_parser.hpp"
#include "ob/order_book.hpp"
#include "ob/order_pool.hpp"
#include "ob/sinks.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace ob {

class MatchEngine {
public:
    MatchEngine(EventRing& in,
                IAuditSink& audit,
                FileSnapshotSink* snap,
                Timestamp snap_interval_ns,
                std::size_t snap_depth);

    void run(std::atomic<bool>& producer_done);

    const OrderBook& book() const noexcept { return book_; }
    const OrderPool& pool() const noexcept { return pool_; }
    std::uint64_t   applied() const noexcept { return applied_; }

private:
    void apply(const L3Event& ev);
    void maybe_snapshot(Timestamp ev_ts);
    void write_audit(const L3Event& ev, Timestamp applied_ts);
    Timestamp now_ns() const noexcept;

    EventRing&        in_;
    IAuditSink&       audit_;
    FileSnapshotSink* snap_;
    Timestamp         snap_interval_ns_;
    std::size_t       snap_depth_;

    OrderBook         book_;
    OrderPool         pool_;
    Timestamp         next_snap_ts_ = 0;
    std::uint64_t     applied_      = 0;
};

}  // namespace ob
