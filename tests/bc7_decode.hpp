#pragma once
// BC7 modes 1 and 6 as the GPU reads them, from the format's description, not
// from the encoder (checked against Pillow's own decoder).
#include "launcher/Bc7.hpp" // the table of halves only
#include <array>
#include <cassert>
#include <cstdint>
#include <vector>

namespace bc7test {
inline std::vector<std::uint8_t> decode(const std::vector<std::uint8_t>& blocks, int w, int h) {
    static constexpr int kSteps[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    static constexpr int kSteps3[8] = {0, 9, 18, 27, 37, 46, 55, 64};
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h * 4);
    for (int b = 0; b < (w / 4) * (h / 4); ++b) {
        int at = 0;
        const auto take = [&](int bits) {
            int v = 0;
            for (int i = 0; i < bits; ++i, ++at) v |= ((blocks[static_cast<std::size_t>(b) * 16 + at / 8] >> (at % 8)) & 1) << i;
            return v;
        };
        const bool split = (blocks[static_cast<std::size_t>(b) * 16] & 3) == 2;
        int e[4][4], way = 0;
        if (split) {
            take(2);
            way = take(6);
            for (int c = 0; c < 3; ++c) for (auto& end : e) end[c] = take(6);
            const int last[2] = {take(1), take(1)};
            for (int i = 0; i < 4; ++i) {
                for (int c = 0; c < 3; ++c) { const int v = e[i][c] * 2 + last[i / 2]; e[i][c] = v << 1 | v >> 6; }
                e[i][3] = 255;
            }
        } else {
            [[maybe_unused]] const int mode = take(7);
            assert(mode == 0x40);
            for (int c = 0; c < 4; ++c) { e[0][c] = take(7); e[1][c] = take(7); }
            for (int i = 0; i < 2; ++i) { const int last = take(1); for (int& v : e[i]) v = v * 2 + last; }
        }
        for (int i = 0; i < 16; ++i) {
            const int half = split ? switchu::bc7::kHalves[way] >> i & 1 : 0;
            const bool first = i == 0 || (split && i == switchu::bc7::kHalfStart[way]);
            const int s = split ? kSteps3[take(first ? 2 : 3)] : kSteps[take(first ? 3 : 4)];
            const int x = (b % (w / 4)) * 4 + i % 4, y = (b / (w / 4)) * 4 + i / 4;
            for (int c = 0; c < 4; ++c)
                out[(static_cast<std::size_t>(y) * w + x) * 4 + c] =
                    static_cast<std::uint8_t>(((64 - s) * e[half * 2][c] + s * e[half * 2 + 1][c] + 32) >> 6);
        }
        assert(at == 128);
    }
    return out;
}
} // namespace bc7test
