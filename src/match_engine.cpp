#include "ob/match_engine.hpp"

#include "ob/pause.hpp"

#include <chrono>
#include <vector>

namespace ob {

MatchEngine::MatchEngine(EventRing& in,
                         IAuditSink& audit,
                         FileSnapshotSink* snap,
                         Timestamp snap_interval_ns,
                         std::size_t snap_depth)
    : in_(in), audit_(audit), snap_(snap),
      snap_interval_ns_(snap_interval_ns), snap_depth_(snap_depth) {}

Timestamp MatchEngine::now_ns() const noexcept {
    using clock = std::chrono::steady_clock;
    return static_cast<Timestamp>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            clock::now().time_since_epoch()).count());
}

void MatchEngine::write_audit(const L3Event& ev, Timestamp applied_ts) {
    AuditRecord r{};
    r.exchange_ts_ns = ev.ts_ns;
    r.applied_ts_ns  = applied_ts;
    r.event          = ev;
    r.best_bid       = book_.best_bid();
    r.best_ask       = book_.best_ask();
    r.best_bid_qty   = book_.best_bid_qty();
    r.best_ask_qty   = book_.best_ask_qty();
    audit_.write(r);
}

void MatchEngine::maybe_snapshot(Timestamp ev_ts) {
    if (snap_ == nullptr) return;
    if (next_snap_ts_ == 0) {
        next_snap_ts_ = ev_ts + snap_interval_ns_;
        return;
    }
    if (ev_ts < next_snap_ts_) return;

    std::vector<LevelEntry> bids;
    std::vector<LevelEntry> asks;
    bids.reserve(snap_depth_);
    asks.reserve(snap_depth_);
    book_.top_bids(snap_depth_, [&](Price p, std::uint64_t q, std::uint32_t n) {
        bids.push_back({p, q, n, 0});
    });
    book_.top_asks(snap_depth_, [&](Price p, std::uint64_t q, std::uint32_t n) {
        asks.push_back({p, q, n, 0});
    });

    SnapshotHeader h{};
    h.ts_ns = ev_ts;
    h.n_bid = static_cast<std::uint16_t>(bids.size());
    h.n_ask = static_cast<std::uint16_t>(asks.size());
    snap_->write(h, bids.data(), asks.data());
    next_snap_ts_ = ev_ts + snap_interval_ns_;
}

void MatchEngine::apply(const L3Event& ev) {
    using K = L3Event::Kind;
    switch (ev.kind) {
        case K::Add: {
            Order* o = pool_.alloc();
            o->id         = ev.order_id;
            o->qty        = ev.qty;
            o->price      = ev.price;
            o->side       = ev.side;
            o->enqueue_ts = ev.ts_ns;
            book_.add(o);
            break;
        }
        case K::Execute: {
            if (Order* evicted = book_.execute(ev.order_id, ev.qty)) pool_.free(evicted);
            break;
        }
        case K::ExecuteWithPrice: {
            if (Order* evicted = book_.execute_with_price(ev.order_id, ev.qty, ev.price))
                pool_.free(evicted);
            break;
        }
        case K::Cancel: {
            if (Order* evicted = book_.cancel(ev.order_id, ev.qty)) pool_.free(evicted);
            break;
        }
        case K::Delete: {
            if (Order* evicted = book_.delete_order(ev.order_id)) pool_.free(evicted);
            break;
        }
        case K::Replace: {
            Side side = Side::Bid;
            if (Order* prev = book_.find(ev.order_id)) side = prev->side;
            if (Order* old = book_.delete_order(ev.order_id)) pool_.free(old);
            Order* o = pool_.alloc();
            o->id         = ev.new_order_id;
            o->qty        = ev.new_qty;
            o->price      = ev.new_price;
            o->side       = side;
            o->enqueue_ts = ev.ts_ns;
            book_.add(o);
            break;
        }
    }
    ++applied_;
}

void MatchEngine::run(std::atomic<bool>& producer_done) {
    L3Event ev;
    for (;;) {
        if (in_.try_pop(ev)) {
            const Timestamp applied_ts = now_ns();
            apply(ev);
            write_audit(ev, applied_ts);
            maybe_snapshot(ev.ts_ns);
        } else if (producer_done.load(std::memory_order_acquire)) {
            if (!in_.try_pop(ev)) break;
            const Timestamp applied_ts = now_ns();
            apply(ev);
            write_audit(ev, applied_ts);
            maybe_snapshot(ev.ts_ns);
        } else {
            cpu_pause();
        }
    }
    audit_.flush();
    if (snap_ != nullptr) snap_->flush();
}

}  // namespace ob
