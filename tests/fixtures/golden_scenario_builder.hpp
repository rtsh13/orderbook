#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ob::test {

class ItchBuilder {
public:
    ItchBuilder& R(std::uint16_t locate, const std::string& symbol) {
        std::size_t start = buf_.size();
        buf_.push_back('R');
        be16(locate);
        be16(0);
        be48(0);
        symbol8(symbol);
        while (buf_.size() - start < 39) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& A(std::uint16_t locate, std::uint64_t ts, std::uint64_t oid,
                   char side, std::uint32_t qty, const std::string& sym,
                   std::uint32_t price) {
        std::size_t start = buf_.size();
        buf_.push_back('A');
        be16(locate); be16(0); be48(ts); be64(oid);
        buf_.push_back(static_cast<std::uint8_t>(side));
        be32(qty); symbol8(sym); be32(price);
        while (buf_.size() - start < 36) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& E(std::uint16_t locate, std::uint64_t ts, std::uint64_t oid,
                   std::uint32_t executed) {
        std::size_t start = buf_.size();
        buf_.push_back('E');
        be16(locate); be16(0); be48(ts); be64(oid); be32(executed); be64(0);
        while (buf_.size() - start < 31) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& X(std::uint16_t locate, std::uint64_t ts, std::uint64_t oid,
                   std::uint32_t cancelled) {
        std::size_t start = buf_.size();
        buf_.push_back('X');
        be16(locate); be16(0); be48(ts); be64(oid); be32(cancelled);
        while (buf_.size() - start < 23) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& D(std::uint16_t locate, std::uint64_t ts, std::uint64_t oid) {
        std::size_t start = buf_.size();
        buf_.push_back('D');
        be16(locate); be16(0); be48(ts); be64(oid);
        while (buf_.size() - start < 19) buf_.push_back(0);
        return *this;
    }

    ItchBuilder& U(std::uint16_t locate, std::uint64_t ts,
                   std::uint64_t old_oid, std::uint64_t new_oid,
                   std::uint32_t shares, std::uint32_t price) {
        std::size_t start = buf_.size();
        buf_.push_back('U');
        be16(locate); be16(0); be48(ts); be64(old_oid); be64(new_oid);
        be32(shares); be32(price);
        while (buf_.size() - start < 35) buf_.push_back(0);
        return *this;
    }

    const std::vector<std::uint8_t>& bytes() const { return buf_; }

private:
    void be16(std::uint16_t x) {
        buf_.push_back(static_cast<std::uint8_t>(x >> 8));
        buf_.push_back(static_cast<std::uint8_t>(x));
    }
    void be32(std::uint32_t x) {
        buf_.push_back(static_cast<std::uint8_t>(x >> 24));
        buf_.push_back(static_cast<std::uint8_t>(x >> 16));
        buf_.push_back(static_cast<std::uint8_t>(x >> 8));
        buf_.push_back(static_cast<std::uint8_t>(x));
    }
    void be48(std::uint64_t x) {
        buf_.push_back(static_cast<std::uint8_t>(x >> 40));
        buf_.push_back(static_cast<std::uint8_t>(x >> 32));
        buf_.push_back(static_cast<std::uint8_t>(x >> 24));
        buf_.push_back(static_cast<std::uint8_t>(x >> 16));
        buf_.push_back(static_cast<std::uint8_t>(x >> 8));
        buf_.push_back(static_cast<std::uint8_t>(x));
    }
    void be64(std::uint64_t x) {
        be32(static_cast<std::uint32_t>(x >> 32));
        be32(static_cast<std::uint32_t>(x));
    }
    void symbol8(const std::string& s) {
        for (std::size_t i = 0; i < 8; ++i) {
            buf_.push_back(i < s.size() ? static_cast<std::uint8_t>(s[i]) : ' ');
        }
    }

    std::vector<std::uint8_t> buf_;
};

}  // namespace ob::test
