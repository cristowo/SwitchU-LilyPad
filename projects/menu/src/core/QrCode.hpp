#pragma once

// A QR code for a short link. ponytail: one size only, version 3 with level L
// and mask 0, which holds 53 bytes; a longer text gives none. A real encoder
// (sizes, the best mask) if something ever needs more.

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace switchu::qr {

inline constexpr int kSide = 29;
inline constexpr std::size_t kMaxBytes = 53;

struct Code {
    std::array<bool, kSide * kSide> dark{};
    bool valid = false;
    bool at(int x, int y) const { return dark[static_cast<std::size_t>(y * kSide + x)]; }
};

inline Code encode(const std::string& text) {
    constexpr int kData = 55, kEcc = 15;
    Code code;
    if (text.empty() || text.size() > kMaxBytes) return code;

    // Byte mode, the length, the text, the terminator, then padding.
    std::vector<std::uint8_t> words;
    std::uint32_t pending = 0b0100u << 8 | static_cast<std::uint32_t>(text.size());
    int bits = 12;
    const auto flush = [&]() {
        for (; bits >= 8; bits -= 8) words.push_back(static_cast<std::uint8_t>(pending >> (bits - 8)));
    };
    flush();
    for (const unsigned char byte : text) {
        pending = pending << 8 | byte;
        bits += 8;
        flush();
    }
    pending <<= 4; // the terminator: four bits are what is left of the last byte
    bits += 4;
    flush();
    for (std::uint8_t pad = 0xEC; words.size() < kData; pad ^= 0xEC ^ 0x11) words.push_back(pad);

    // Reed-Solomon over GF(256), polynomial 0x11D.
    const auto times = [](std::uint8_t a, std::uint8_t b) {
        int product = 0;
        for (int i = 7; i >= 0; --i) {
            product = product << 1 ^ (product >> 7) * 0x11D;
            product ^= (b >> i & 1) * a;
        }
        return static_cast<std::uint8_t>(product);
    };
    std::array<std::uint8_t, kEcc> generator{}, rest{};
    generator[kEcc - 1] = 1;
    for (std::uint8_t root = 1, i = 0; i < kEcc; ++i, root = times(root, 2))
        for (int j = 0; j < kEcc; ++j)
            generator[j] = times(generator[j], root) ^ (j + 1 < kEcc ? generator[j + 1] : 0);
    for (int i = 0; i < kData; ++i) {
        const std::uint8_t factor = words[static_cast<std::size_t>(i)] ^ rest[0];
        for (int j = 0; j < kEcc; ++j)
            rest[j] = (j + 1 < kEcc ? rest[j + 1] : 0) ^ times(generator[j], factor);
    }
    words.insert(words.end(), rest.begin(), rest.end());

    std::array<bool, kSide * kSide> fixed{};
    const auto set = [&](int x, int y, bool dark) {
        if (x < 0 || y < 0 || x >= kSide || y >= kSide) return;
        code.dark[static_cast<std::size_t>(y * kSide + x)] = dark;
        fixed[static_cast<std::size_t>(y * kSide + x)] = true;
    };
    for (int i = 0; i < kSide; ++i) { // the timing lines
        set(6, i, i % 2 == 0);
        set(i, 6, i % 2 == 0);
    }
    const auto square = [&](int cx, int cy, int radius) { // rings: a corner's or the small one's
        for (int dy = -radius; dy <= radius; ++dy)
            for (int dx = -radius; dx <= radius; ++dx) {
                const int ring = std::max(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy);
                set(cx + dx, cy + dy, radius == 4 ? ring != 2 && ring != 4 : ring != 1);
            }
    };
    square(3, 3, 4);
    square(kSide - 4, 3, 4);
    square(3, kSide - 4, 4);
    square(22, 22, 2);
    constexpr std::uint32_t kFormat = 0b111011111000100; // level L, mask 0
    const auto format = [](int i) { return (kFormat >> i & 1) != 0; };
    for (int i = 0; i < 6; ++i) set(8, i, format(i));
    set(8, 7, format(6));
    set(8, 8, format(7));
    set(7, 8, format(8));
    for (int i = 9; i < 15; ++i) set(14 - i, 8, format(i));
    for (int i = 0; i < 8; ++i) set(kSide - 1 - i, 8, format(i));
    for (int i = 8; i < 15; ++i) set(8, kSide - 15 + i, format(i));
    set(8, kSide - 8, true);

    // The words, in pairs of columns from the right, up and down in turn.
    std::size_t bit = 0;
    for (int right = kSide - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int step = 0; step < kSide; ++step)
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const int y = ((right + 1) & 2) == 0 ? kSide - 1 - step : step;
                const std::size_t index = static_cast<std::size_t>(y * kSide + x);
                if (fixed[index]) continue;
                const bool value = bit < words.size() * 8 && (words[bit / 8] >> (7 - bit % 8) & 1);
                ++bit;
                code.dark[index] = value != ((x + y) % 2 == 0);
            }
    }
    code.valid = true;
    return code;
}

} // namespace switchu::qr
