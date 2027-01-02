#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The links YouTube gave, by song. A song heard again (back, repeat, after a long
// pause or sleep) goes on with the one it has: each new request may be refused.
template <class Stream>
class GrantedStreams {
    struct Kept { std::string id; Stream stream; };
    std::vector<Kept> m_kept; // the last ones at the end
    static constexpr std::size_t kMost = 16; // (about 1.5 KB each)

public:
    // Until when it works, in seconds since 1970 (0: it does not say).
    static std::int64_t expiry(std::string_view url) {
        for (const std::string_view mark : {"?expire=", "&expire=", "/expire/"})
            if (const auto at = url.find(mark); at != url.npos)
                return std::strtoll(std::string(url.substr(at + mark.size(), 12)).c_str(), nullptr, 10);
        return 0;
    }
    // Null: to be asked for. It has to last the whole song, and a minute more.
    const Stream* find(const std::string& id, std::int64_t now, std::uint32_t durationMs) const {
        for (const auto& kept : m_kept)
            if (kept.id == id) return expiry(kept.stream.url) > now + durationMs / 1000 + 60 ? &kept.stream : nullptr;
        return nullptr;
    }
    void keep(const std::string& id, Stream stream) {
        forget(id);
        if (m_kept.size() == kMost) m_kept.erase(m_kept.begin());
        m_kept.push_back({id, std::move(stream)});
    }
    void forget(const std::string& id) {
        std::erase_if(m_kept, [&id](const Kept& kept) { return kept.id == id; });
    }
};
