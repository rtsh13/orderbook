#include "ob/itch_reader.hpp"

#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>

namespace ob {

ItchReader::ItchReader(const std::string& path) {
    fd_ = ::open(path.c_str(), O_RDONLY);
    if (fd_ < 0) {
        throw std::system_error(errno, std::generic_category(),
                                "ItchReader: open failed for " + path);
    }
    struct stat st;
    if (::fstat(fd_, &st) < 0) {
        int e = errno; ::close(fd_); fd_ = -1;
        throw std::system_error(e, std::generic_category(),
                                "ItchReader: fstat failed");
    }
    size_ = static_cast<std::size_t>(st.st_size);
    if (size_ == 0) return;

    void* p = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd_, 0);
    if (p == MAP_FAILED) {
        int e = errno; ::close(fd_); fd_ = -1;
        throw std::system_error(e, std::generic_category(),
                                "ItchReader: mmap failed");
    }
    data_ = static_cast<const std::uint8_t*>(p);
#ifdef MADV_WILLNEED
    ::madvise(const_cast<std::uint8_t*>(data_), size_, MADV_WILLNEED);
#endif
}

ItchReader::~ItchReader() {
    if (data_ != nullptr) {
        ::munmap(const_cast<std::uint8_t*>(data_), size_);
    }
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

}  // namespace ob
