#include "ob/itch_reader.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <system_error>
#include <unistd.h>

namespace {
std::string write_tmp(const std::string& contents) {
    char tmpl[] = "/tmp/itch_reader_test_XXXXXX";
    int fd = ::mkstemp(tmpl);
    if (fd < 0) throw std::runtime_error("mkstemp failed");
    ssize_t n = ::write(fd, contents.data(), contents.size());
    (void)n;
    ::close(fd);
    return tmpl;
}
}  // namespace

TEST(ItchReaderTest, ReadsFileContents) {
    std::string path = write_tmp("hello world");
    {
        ob::ItchReader r(path);
        ASSERT_EQ(r.size(), 11u);
        std::string s(reinterpret_cast<const char*>(r.begin()), r.size());
        EXPECT_EQ(s, "hello world");
    }
    std::remove(path.c_str());
}

TEST(ItchReaderTest, EmptyFile) {
    std::string path = write_tmp("");
    {
        ob::ItchReader r(path);
        EXPECT_EQ(r.size(), 0u);
        EXPECT_EQ(r.begin(), r.end());
    }
    std::remove(path.c_str());
}

TEST(ItchReaderTest, MissingFileThrows) {
    EXPECT_THROW(ob::ItchReader("/does/not/exist/orderbook-test-file"),
                 std::system_error);
}
