#pragma once
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sstream>
#include <string>

namespace nxui {

/// The whole file in one read. An ifstream asks the SD card for 1 KB at a time
/// when it is parsed or copied through its buffer: 200 requests for 200 KB.
/// `Bytes` is a std::string or a vector of bytes; false when it can't be read.
template <typename Bytes>
bool readFile(const std::string& path, Bytes& out) {
    out.clear();
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0)
        return false;
    struct stat info {};
    bool ok = ::fstat(fd, &info) == 0;
    if (ok) {
        out.resize(static_cast<std::size_t>(info.st_size));
        std::size_t done = 0;
        while (done < out.size()) {
            const auto got = ::read(fd, reinterpret_cast<char*>(out.data()) + done, out.size() - done);
            if (got <= 0) {
                ok = false;
                break;
            }
            done += static_cast<std::size_t>(got);
        }
    }
    ::close(fd);
    if (!ok)
        out.clear();
    return ok;
}

/// The same to parse from, in an ifstream's place: failed when there is no file.
inline std::istringstream openText(const std::string& path) {
    std::string text;
    const bool ok = readFile(path, text);
    std::istringstream stream(std::move(text));
    if (!ok)
        stream.setstate(std::ios::failbit);
    return stream;
}

} // namespace nxui
