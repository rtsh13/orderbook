#include "ob/itch_parser.hpp"
#include "ob/spsc_ring.hpp"
#include "ob/types.hpp"

#include <atomic>
#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {

void put_be16(std::vector<std::uint8_t>& v, std::uint16_t x) {
    v.push_back(static_cast<std::uint8_t>(x >> 8));
    v.push_back(static_cast<std::uint8_t>(x));
}
void put_be32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x >> 24));
    v.push_back(static_cast<std::uint8_t>(x >> 16));
    v.push_back(static_cast<std::uint8_t>(x >> 8));
    v.push_back(static_cast<std::uint8_t>(x));
}
void put_be48(std::vector<std::uint8_t>& v, std::uint64_t x) {
    v.push_back(static_cast<std::uint8_t>(x >> 40));
    v.push_back(static_cast<std::uint8_t>(x >> 32));
    v.push_back(static_cast<std::uint8_t>(x >> 24));
    v.push_back(static_cast<std::uint8_t>(x >> 16));
    v.push_back(static_cast<std::uint8_t>(x >> 8));
    v.push_back(static_cast<std::uint8_t>(x));
}
void put_be64(std::vector<std::uint8_t>& v, std::uint64_t x) {
    put_be32(v, static_cast<std::uint32_t>(x >> 32));
    put_be32(v, static_cast<std::uint32_t>(x));
}
void put_symbol8(std::vector<std::uint8_t>& v, const std::string& s) {
    for (std::size_t i = 0; i < 8; ++i) {
        v.push_back(i < s.size() ? static_cast<std::uint8_t>(s[i]) : ' ');
    }
}

void emit_R(std::vector<std::uint8_t>& v) {
    std::size_t start = v.size();
    v.push_back('R');
    put_be16(v, 7);
    put_be16(v, 0);
    put_be48(v, 0);
    put_symbol8(v, "AAPL");
    for (int i = 0; i < 20; ++i) v.push_back(0);
    while (v.size() - start < 39) v.push_back(0);
}

void emit_A(std::vector<std::uint8_t>& v,
            std::uint64_t ts, std::uint64_t oid, char side,
            std::uint32_t qty, std::uint32_t price) {
    std::size_t start = v.size();
    v.push_back('A');
    put_be16(v, 7);
    put_be16(v, 0);
    put_be48(v, ts);
    put_be64(v, oid);
    v.push_back(static_cast<std::uint8_t>(side));
    put_be32(v, qty);
    put_symbol8(v, "AAPL");
    put_be32(v, price);
    while (v.size() - start < 36) v.push_back(0);
}

}  // namespace

TEST(ItchParserTest, ResolvesLocateFromR) {
    std::vector<std::uint8_t> buf;
    emit_R(buf);

    auto ring = std::make_unique<ob::EventRing>();
    ob::ItchParser p(buf.data(), buf.data() + buf.size(), "AAPL", *ring);
    std::atomic<bool> stop{false};
    p.run(stop);
    EXPECT_EQ(p.resolved_locate(), 7u);

    ob::L3Event ev;
    EXPECT_FALSE(ring->try_pop(ev));
}

TEST(ItchParserTest, DecodesAddMessage) {
    std::vector<std::uint8_t> buf;
    emit_R(buf);
    emit_A(buf, 1'000'000'000, 42, 'B', 100, 100'0000);

    auto ring = std::make_unique<ob::EventRing>();
    ob::ItchParser p(buf.data(), buf.data() + buf.size(), "AAPL", *ring);
    std::atomic<bool> stop{false};
    p.run(stop);

    ob::L3Event ev;
    ASSERT_TRUE(ring->try_pop(ev));
    EXPECT_EQ(ev.kind, ob::L3Event::Kind::Add);
    EXPECT_EQ(ev.ts_ns, 1'000'000'000u);
    EXPECT_EQ(ev.order_id, 42u);
    EXPECT_EQ(ev.side, ob::Side::Bid);
    EXPECT_EQ(ev.qty, 100u);
    EXPECT_EQ(ev.price, 100'0000);
    EXPECT_FALSE(ring->try_pop(ev));
}

TEST(ItchParserTest, FiltersByLocate) {
    std::vector<std::uint8_t> buf;
    emit_R(buf);

    std::size_t start = buf.size();
    buf.push_back('A');
    put_be16(buf, 99);
    put_be16(buf, 0);
    put_be48(buf, 1);
    put_be64(buf, 1);
    buf.push_back('B');
    put_be32(buf, 100);
    put_symbol8(buf, "MSFT");
    put_be32(buf, 500'0000);
    while (buf.size() - start < 36) buf.push_back(0);

    auto ring = std::make_unique<ob::EventRing>();
    ob::ItchParser p(buf.data(), buf.data() + buf.size(), "AAPL", *ring);
    std::atomic<bool> stop{false};
    p.run(stop);

    ob::L3Event ev;
    EXPECT_FALSE(ring->try_pop(ev));
}
