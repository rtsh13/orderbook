#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ob {

class ItchReader {
public:
    explicit ItchReader(const std::string& path);
    ~ItchReader();

    ItchReader(const ItchReader&)            = delete;
    ItchReader& operator=(const ItchReader&) = delete;

    const std::uint8_t* begin() const noexcept { return data_; }
    const std::uint8_t* end()   const noexcept { return data_ + size_; }
    std::size_t         size()  const noexcept { return size_; }

private:
    const std::uint8_t* data_ = nullptr;
    std::size_t         size_ = 0;
    int                 fd_   = -1;
};

}  // namespace ob
