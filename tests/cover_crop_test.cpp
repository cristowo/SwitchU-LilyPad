// The crop of a cover: what the crop screen shows is what the file gets.
#include "steamgriddb/CoverCrop.hpp"

#undef NDEBUG
#include <cassert>
#include <cstdlib>

using steamgriddb::cropPixels;

int main() {
    // 8x4: the column in red, the line in green.
    constexpr int W = 8, H = 4;
    std::vector<std::uint8_t> picture;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) picture.insert(picture.end(), {static_cast<std::uint8_t>(x * 30), static_cast<std::uint8_t>(y * 60), 7, 255});
    const auto at = [](const std::vector<std::uint8_t>& out, int width, int x, int y) { return out.data() + (y * width + x) * 4; };

    // The same size: as it was, to the byte.
    assert(cropPixels(picture.data(), W, H, W, H, true, 0.5f, 0.5f, 1.f) == picture);

    // A square of it, filled: the left, the middle and the right.
    for (const auto& [focus, first] : {std::pair(0.f, 0), std::pair(0.5f, 2), std::pair(1.f, 4)}) {
        const auto out = cropPixels(picture.data(), W, H, 4, 4, true, focus, 0.5f, 1.f);
        for (int x = 0; x < 4; ++x) assert(at(out, 4, x, 1)[0] == (first + x) * 30 && at(out, 4, x, 1)[3] == 255);
    }

    // Whole: clear above and below, and all its width between.
    auto out = cropPixels(picture.data(), W, H, 8, 8, false, 0.5f, 0.5f, 1.f);
    assert(at(out, 8, 3, 1)[3] == 0 && at(out, 8, 3, 6)[3] == 0);
    assert(at(out, 8, 7, 2)[0] == 210 && at(out, 8, 0, 5)[1] == 180 && at(out, 8, 0, 2)[3] == 255);
    // ...and at its top, where the focus says.
    out = cropPixels(picture.data(), W, H, 8, 8, false, 0.5f, 0.f, 1.f);
    assert(at(out, 8, 3, 0)[3] == 255 && at(out, 8, 3, 4)[3] == 0);

    // Zoomed to the double at the bottom right corner: the last quarter.
    out = cropPixels(picture.data(), W, H, W, H, true, 1.f, 1.f, 2.f);
    assert(at(out, W, 7, 3)[0] == 210 && at(out, W, 7, 3)[1] == 180 && std::abs(at(out, W, 0, 0)[0] - 112) <= 1);

    // Shrunk, each pixel is the mean of those it covers.
    out = cropPixels(picture.data(), W, H, 4, 2, true, 0.5f, 0.5f, 1.f);
    assert(at(out, 4, 0, 0)[0] == 15 && at(out, 4, 3, 1)[1] == 150);

    // What is clear gives no colour to the edge.
    const std::uint8_t edge[] = {200, 100, 50, 255, 0, 0, 0, 0};
    out = cropPixels(edge, 2, 1, 1, 1, false, 0.5f, 0.5f, 1.f);
    assert(out[0] == 200 && out[1] == 100 && out[2] == 50);
    return 0;
}
