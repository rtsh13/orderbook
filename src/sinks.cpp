#include "ob/sinks.hpp"

#include <cerrno>
#include <cstdio>
#include <system_error>

namespace ob {

namespace {
constexpr std::size_t kSinkBufferBytes = 1u << 20;  // 1 MiB per sink
}

FileAuditSink::FileAuditSink(const std::string& path)
    : fp_(std::fopen(path.c_str(), "wb")),
      buf_(std::make_unique<char[]>(kSinkBufferBytes)) {
    if (fp_ == nullptr) {
        throw std::system_error(errno, std::generic_category(),
                                "FileAuditSink: fopen failed: " + path);
    }
    std::setvbuf(fp_, buf_.get(), _IOFBF, kSinkBufferBytes);
}

FileAuditSink::~FileAuditSink() {
    if (fp_ != nullptr) {
        std::fflush(fp_);
        std::fclose(fp_);
    }
}

void FileAuditSink::write(const AuditRecord& r) {
    std::fwrite(&r, sizeof(r), 1, fp_);
}

void FileAuditSink::flush() {
    std::fflush(fp_);
}

FileSnapshotSink::FileSnapshotSink(const std::string& path)
    : fp_(std::fopen(path.c_str(), "wb")),
      buf_(std::make_unique<char[]>(kSinkBufferBytes)) {
    if (fp_ == nullptr) {
        throw std::system_error(errno, std::generic_category(),
                                "FileSnapshotSink: fopen failed: " + path);
    }
    std::setvbuf(fp_, buf_.get(), _IOFBF, kSinkBufferBytes);
}

FileSnapshotSink::~FileSnapshotSink() {
    if (fp_ != nullptr) {
        std::fflush(fp_);
        std::fclose(fp_);
    }
}

void FileSnapshotSink::write(const SnapshotHeader& hdr,
                             const LevelEntry* bids,
                             const LevelEntry* asks) {
    std::fwrite(&hdr, sizeof(hdr), 1, fp_);
    if (hdr.n_bid) std::fwrite(bids, sizeof(LevelEntry), hdr.n_bid, fp_);
    if (hdr.n_ask) std::fwrite(asks, sizeof(LevelEntry), hdr.n_ask, fp_);
}

void FileSnapshotSink::flush() {
    std::fflush(fp_);
}

}  // namespace ob
