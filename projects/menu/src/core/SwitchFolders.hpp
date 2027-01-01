#pragma once

// Which folder of /switch a title of HOME opens. One made from a .nro says
// nowhere which it was, but it keeps its name and its author. No libnx here, so
// the host test can check it.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace switchu::folders_of_switch {

struct Nro {
    std::string folder; // of /switch that it is in; empty, loose in it
    std::string name, maker;
};

// What a .nro says of itself: false when it has no name.
inline bool readNro(const char* path, Nro& out) {
    std::FILE* file = std::fopen(path, "rb");
    if (!file) return false;
    const auto read = [&](long at, void* to, std::size_t size) {
        return std::fseek(file, at, SEEK_SET) == 0 && std::fread(to, 1, size, file) == size;
    };
    constexpr std::size_t kLanguages = 16, kEntry = 0x300, kName = 0x200;
    char magic[4], asset[0x28];
    std::uint32_t size = 0;
    std::uint64_t nacp = 0;
    std::vector<char> titles(kLanguages * kEntry);
    bool found = read(0x10, magic, 4) && std::memcmp(magic, "NRO0", 4) == 0 && read(0x18, &size, 4)
        && size < 0x40000000u && read(static_cast<long>(size), asset, sizeof(asset)) && std::memcmp(asset, "ASET", 4) == 0;
    if (found) {
        std::memcpy(&nacp, asset + 0x18, 8);
        found = nacp < 0x10000000u && read(static_cast<long>(size + nacp), titles.data(), titles.size());
    }
    std::fclose(file);
    if (!found) return false;
    const auto text = [](const char* at, std::size_t room) { return std::string(at, std::find(at, at + room, '\0')); };
    for (std::size_t i = 0; i < kLanguages; ++i) {
        const char* entry = titles.data() + i * kEntry;
        out.name = text(entry, kName);
        out.maker = text(entry + kName, kEntry - kName);
        if (!out.name.empty()) return true;
    }
    return false;
}

// Letters and digits, in small letters (only ASCII has the two).
inline std::string plain(std::string_view text) {
    std::string out;
    for (const char c : text) {
        if (c >= 'A' && c <= 'Z') out += static_cast<char>(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (static_cast<unsigned char>(c) & 0x80)) out += c;
    }
    return out;
}

// Empty when none is, or when it could be more than one.
inline std::string folderOf(std::string_view title, std::string_view maker, const std::vector<Nro>& nros) {
    const std::string name = plain(title), by = plain(maker);
    if (name.empty()) return {};
    int best = 0;
    bool several = false;
    std::string folder;
    for (const Nro& nro : nros) {
        const std::string other = plain(nro.name);
        if (other.empty()) continue;
        const bool same = other == name, sameMaker = !by.empty() && plain(nro.maker) == by;
        const bool begins = name.starts_with(other) || other.starts_with(name); // "LEGO Batman 1", of LEGO Batman
        const int match = same && sameMaker ? 3 : same ? 2 : sameMaker && begins ? 1 : 0;
        if (match == 0 || match < best) continue;
        several = match == best && (several || folder != nro.folder);
        best = match;
        folder = nro.folder;
    }
    return several ? std::string() : folder;
}

} // namespace switchu::folders_of_switch
