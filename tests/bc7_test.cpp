// BC7 covers: what the encoder writes, read back as the GPU does.
#include "launcher/Bc7.hpp"
#include "bc7_decode.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>

using namespace switchu;

static std::vector<std::uint8_t> picture(int w, int h, auto pixel) {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const std::array<int, 4> c = pixel(x, y);
            for (int i = 0; i < 4; ++i) out[(static_cast<std::size_t>(y) * w + x) * 4 + i] = static_cast<std::uint8_t>(c[i]);
        }
    return out;
}

static int worst(const std::vector<std::uint8_t>& from, int w, int h) {
    int outW = 0, outH = 0;
    const auto blocks = bc7::encode(from.data(), w, h, outW, outH);
    assert(outW == w && outH == h && blocks.size() == static_cast<std::size_t>(w) * h);
    const auto back = bc7test::decode(blocks, w, h);
    int off = 0;
    for (std::size_t i = 0; i < from.size(); ++i) off = std::max(off, std::abs(int(from[i]) - int(back[i])));
    return off;
}

int main() {
    // One colour, black, white, and nothing at all: exact or one step away.
    for (const std::array<int, 4> c : {std::array<int, 4>{0, 0, 0, 255}, {255, 255, 255, 255}, {13, 200, 77, 255}, {0, 0, 0, 0}})
        assert(worst(picture(8, 8, [&](int, int) { return c; }), 8, 8) <= 1);
    // Opaque stays opaque: a seam of 254 would show over the theme.
    {
        std::srand(7);
        const auto noise = picture(64, 64, [](int, int) { return std::array<int, 4>{std::rand() & 255, std::rand() & 255, std::rand() & 255, 255}; });
        int w, h;
        const auto back = bc7test::decode(bc7::encode(noise.data(), 64, 64, w, h), 64, 64);
        for (std::size_t i = 3; i < back.size(); i += 4) assert(back[i] == 255);
    }
    // Gradients, the edge of a rounded corner, two colours side by side.
    assert(worst(picture(64, 64, [](int x, int y) { return std::array<int, 4>{x * 4, y * 4, 128, 255}; }), 64, 64) <= 8);
    assert(worst(picture(16, 16, [](int x, int) { return std::array<int, 4>{200, 40, 40, x * 17}; }), 16, 16) <= 6);
    assert(worst(picture(16, 16, [](int x, int) { return x & 1 ? std::array<int, 4>{255, 0, 0, 255} : std::array<int, 4>{0, 0, 255, 255}; }), 16, 16) <= 2);
    // Letters over a picture: three colours in a block that no single line has.
    assert(worst(picture(64, 64, [](int x, int y) {
        return (x + y / 2) % 9 < 4 ? std::array<int, 4>{250, 220, 20, 255} : std::array<int, 4>{20 + y, 40, 200 - y, 255};
    }), 64, 64) <= 40);
    // Sizes that are not multiples of 4 lose the border, evenly; tiny ones are refused.
    int w = 0, h = 0;
    const auto odd = picture(11, 7, [](int x, int) { return std::array<int, 4>{x == 0 || x > 8 ? 255 : 0, 0, 0, 255}; });
    const auto cut = bc7test::decode(bc7::encode(odd.data(), 11, 7, w, h), 8, 4);
    assert(w == 8 && h == 4);
    for (std::size_t i = 0; i < cut.size(); i += 4) assert(cut[i] <= 1);
    assert(bc7::encode(odd.data(), 3, 7, w, h).empty() && w == 0);
    const std::atomic<bool> stop{true};
    assert(bc7::encode(odd.data(), 11, 7, w, h, &stop).empty());
    std::puts("bc7 ok");
}
