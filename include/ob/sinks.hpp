#pragma once

#include "ob/types.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <type_traits>

namespace ob {

struct alignas(8) AuditRecord {
    Timestamp     exchange_ts_ns;
    Timestamp     applied_ts_ns;
    L3Event       event;
    Price         best_bid;
    Price         best_ask;
    Qty           best_bid_qty;
    Qty           best_ask_qty;
    std::uint8_t  _pad[8];
};
static_assert(std::is_trivially_copyable_v<AuditRecord>);
static_assert(sizeof(AuditRecord) == 64 + 8 + 8 + 8 + 8 + 4 + 4 + 8);

struct alignas(8) SnapshotHeader {
    Timestamp     ts_ns;
    std::uint16_t n_bid;
    std::uint16_t n_ask;
    std::uint32_t _pad;
};
static_assert(sizeof(SnapshotHeader) == 16);

struct alignas(8) LevelEntry {
    Price         price;
    std::uint64_t qty;
    std::uint32_t order_count;
    std::uint32_t _pad;
};
static_assert(sizeof(LevelEntry) == 24);

class IAuditSink {
public:
    virtual void write(const AuditRecord&) = 0;
    virtual void flush()                   = 0;
    virtual ~IAuditSink()                  = default;
};

class FileAuditSink final : public IAuditSink {
public:
    explicit FileAuditSink(const std::string& path);
    ~FileAuditSink() override;

    FileAuditSink(const FileAuditSink&)            = delete;
    FileAuditSink& operator=(const FileAuditSink&) = delete;

    void write(const AuditRecord&) override;
    void flush() override;

private:
    std::FILE* fp_;
    std::unique_ptr<char[]> buf_;
};

class FileSnapshotSink {
public:
    explicit FileSnapshotSink(const std::string& path);
    ~FileSnapshotSink();

    FileSnapshotSink(const FileSnapshotSink&)            = delete;
    FileSnapshotSink& operator=(const FileSnapshotSink&) = delete;

    void write(const SnapshotHeader& hdr,
               const LevelEntry* bids,
               const LevelEntry* asks);
    void flush();

private:
    std::FILE* fp_;
    std::unique_ptr<char[]> buf_;
};

}  // namespace ob
