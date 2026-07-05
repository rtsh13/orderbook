#include "ob/sinks.hpp"
#include "ob/types.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
std::string tmp_path(const char* stem) {
    std::string p = std::string("/tmp/ob_sinks_test_") + stem + "_XXXXXX";
    std::vector<char> tmpl(p.begin(), p.end());
    tmpl.push_back(0);
    int fd = ::mkstemp(tmpl.data());
    if (fd < 0) throw std::runtime_error("mkstemp failed");
    ::close(fd);
    return std::string(tmpl.data());
}
}  // namespace

TEST(SinksTest, AuditRoundTrip) {
    std::string path = tmp_path("audit");
    ob::AuditRecord in{};
    in.exchange_ts_ns = 1'000'000'000;
    in.applied_ts_ns  = 1'000'000'123;
    in.event.kind     = ob::L3Event::Kind::Add;
    in.event.qty      = 100;
    in.event.price    = 500'0000;
    in.best_bid       = 499'0000;
    in.best_ask       = 501'0000;
    in.best_bid_qty   = 300;
    in.best_ask_qty   = 200;

    {
        ob::FileAuditSink sink(path);
        sink.write(in);
        sink.flush();
    }

    std::ifstream f(path, std::ios::binary);
    ob::AuditRecord out{};
    f.read(reinterpret_cast<char*>(&out), sizeof(out));
    EXPECT_EQ(f.gcount(), static_cast<std::streamsize>(sizeof(out)));
    EXPECT_EQ(out.exchange_ts_ns, in.exchange_ts_ns);
    EXPECT_EQ(out.best_bid, in.best_bid);
    EXPECT_EQ(out.best_ask, in.best_ask);
    std::remove(path.c_str());
}

TEST(SinksTest, SnapshotRoundTrip) {
    std::string path = tmp_path("snap");
    ob::SnapshotHeader hdr{};
    hdr.ts_ns = 42;
    hdr.n_bid = 2;
    hdr.n_ask = 1;
    ob::LevelEntry bids[2] = {
        {500'0000, 300, 3, 0},
        {499'0000, 100, 1, 0},
    };
    ob::LevelEntry asks[1] = {
        {501'0000, 200, 2, 0},
    };

    {
        ob::FileSnapshotSink sink(path);
        sink.write(hdr, bids, asks);
        sink.flush();
    }

    std::ifstream f(path, std::ios::binary);
    ob::SnapshotHeader h_out{};
    f.read(reinterpret_cast<char*>(&h_out), sizeof(h_out));
    EXPECT_EQ(h_out.ts_ns, 42u);
    EXPECT_EQ(h_out.n_bid, 2u);
    EXPECT_EQ(h_out.n_ask, 1u);

    ob::LevelEntry b0{}, b1{}, a0{};
    f.read(reinterpret_cast<char*>(&b0), sizeof(b0));
    f.read(reinterpret_cast<char*>(&b1), sizeof(b1));
    f.read(reinterpret_cast<char*>(&a0), sizeof(a0));
    EXPECT_EQ(b0.price, 500'0000);
    EXPECT_EQ(b0.qty, 300u);
    EXPECT_EQ(b1.price, 499'0000);
    EXPECT_EQ(a0.price, 501'0000);
    std::remove(path.c_str());
}
