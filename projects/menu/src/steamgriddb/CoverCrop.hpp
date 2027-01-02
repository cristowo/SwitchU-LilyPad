#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace steamgriddb {

// The part of a picture a crop shows, at the size of the cover: as HeroCustomizeScreen
// draws it. Where the picture does not reach (fill false), it is clear.
inline std::vector<std::uint8_t> cropPixels(const std::uint8_t* source, int width, int height, int outWidth, int outHeight,
                                            bool fill, float focusX, float focusY, float zoom) {
    const float scaleX = static_cast<float>(outWidth) / static_cast<float>(width);
    const float scaleY = static_cast<float>(outHeight) / static_cast<float>(height);
    const float scale = (fill ? std::max(scaleX, scaleY) : std::min(scaleX, scaleY)) * zoom;
    const float left = (static_cast<float>(outWidth) - static_cast<float>(width) * scale) * focusX;
    const float top = (static_cast<float>(outHeight) - static_cast<float>(height) * scale) * focusY;
    const int samples = std::clamp(static_cast<int>(std::ceil(1.f / scale - 0.01f)), 1, 8); // of each side, when it shrinks

    std::vector<std::uint8_t> out(static_cast<std::size_t>(outWidth) * static_cast<std::size_t>(outHeight) * 4);
    for (int y = 0; y < outHeight; ++y)
        for (int x = 0; x < outWidth; ++x) {
            float sum[4] = {}; // the colour weighed by its alpha: what is clear has none
            for (int s = 0; s < samples * samples; ++s) {
                const float px = (static_cast<float>(x) + (static_cast<float>(s % samples) + 0.5f) / static_cast<float>(samples) - left) / scale;
                const float py = (static_cast<float>(y) + (static_cast<float>(s / samples) + 0.5f) / static_cast<float>(samples) - top) / scale;
                constexpr float kEdge = 0.01f; // of rounding
                if (px < -kEdge || py < -kEdge || px > static_cast<float>(width) + kEdge || py > static_cast<float>(height) + kEdge) continue;
                const float fx = std::clamp(px - 0.5f, 0.f, static_cast<float>(width - 1));
                const float fy = std::clamp(py - 0.5f, 0.f, static_cast<float>(height - 1));
                const int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy);
                for (int corner = 0; corner < 4; ++corner) {
                    const int cx = std::min(x0 + corner % 2, width - 1), cy = std::min(y0 + corner / 2, height - 1);
                    const float wx = fx - static_cast<float>(x0), wy = fy - static_cast<float>(y0);
                    const std::uint8_t* p = source + (static_cast<std::size_t>(cy) * static_cast<std::size_t>(width) + static_cast<std::size_t>(cx)) * 4;
                    const float weight = (corner % 2 ? wx : 1.f - wx) * (corner / 2 ? wy : 1.f - wy) * static_cast<float>(p[3]);
                    for (int c = 0; c < 3; ++c) sum[c] += static_cast<float>(p[c]) * weight;
                    sum[3] += weight;
                }
            }
            if (sum[3] <= 0.f) continue;
            std::uint8_t* to = out.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(outWidth) + static_cast<std::size_t>(x)) * 4;
            for (int c = 0; c < 3; ++c) to[c] = static_cast<std::uint8_t>(std::min(255.f, sum[c] / sum[3] + 0.5f));
            to[3] = static_cast<std::uint8_t>(std::min(255.f, sum[3] / static_cast<float>(samples * samples) + 0.5f));
        }
    return out;
}

} // namespace steamgriddb
