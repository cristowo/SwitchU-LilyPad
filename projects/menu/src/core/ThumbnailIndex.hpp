#pragma once

// Pure parts of the thumbnail atlas: cell bookkeeping, file layout and pixel
// scaling. No libnx or GPU here so the host test can check them.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace switchu::thumbs {

struct AtlasLayout {
    int cellWidth = 0;
    int cellHeight = 0;
    int columns = 0;
    int rows = 0;

    int capacity() const { return columns * rows; }
    int atlasWidth() const { return cellWidth * columns; }
    int atlasHeight() const { return cellHeight * rows; }
    std::size_t cellBytes() const {
        return static_cast<std::size_t>(cellWidth) * cellHeight * 4u;
    }
    std::size_t atlasBytes() const { return cellBytes() * capacity(); }
};

// On disk: FileHeader, one titleId per cell, then the cells one after another,
// so filling a cell is a small in-place write instead of rewriting megabytes.
struct FileHeader {
    std::uint32_t magic = 0x41545553; // "SUTA"
    std::uint32_t version = 1;
    std::int32_t cellWidth = 0;
    std::int32_t cellHeight = 0;
    std::int32_t columns = 0;
    std::int32_t rows = 0;
};

inline std::size_t titleOffset(int cell) {
    return sizeof(FileHeader) + static_cast<std::size_t>(cell) * sizeof(std::uint64_t);
}

inline std::size_t cellOffset(const AtlasLayout& layout, int cell) {
    return titleOffset(layout.capacity()) + layout.cellBytes() * static_cast<std::size_t>(cell);
}

inline std::size_t fileBytes(const AtlasLayout& layout) {
    return cellOffset(layout, layout.capacity());
}

// Linear scan: at most a few hundred cells, looked up on rare events only.
// A full atlas keeps the titles ranked first (evictFor); the rest show no
// thumbnail. ponytail: no second page; add one if libraries beyond capacity
// should all get thumbnails.
class Index {
public:
    explicit Index(int capacity = 0) : m_titles(static_cast<std::size_t>(capacity), 0) {}

    const std::vector<std::uint64_t>& titles() const { return m_titles; }
    void assignAll(std::vector<std::uint64_t> titles) { m_titles = std::move(titles); }

    int find(std::uint64_t titleId) const {
        if (titleId == 0) return -1;
        const auto it = std::find(m_titles.begin(), m_titles.end(), titleId);
        return it == m_titles.end() ? -1 : static_cast<int>(it - m_titles.begin());
    }

    // The title's cell, reusing a free one if it has none. -1 when full.
    int acquire(std::uint64_t titleId) {
        if (titleId == 0) return -1;
        if (const int cell = find(titleId); cell >= 0) return cell;
        const auto it = std::find(m_titles.begin(), m_titles.end(), std::uint64_t{0});
        if (it == m_titles.end()) return -1;
        *it = titleId;
        return static_cast<int>(it - m_titles.begin());
    }

    // Full index only: frees the cell of the title ranked last (rank: lower =
    // wanted more) when titleId ranks before it, for titleId's acquire().
    // Returns the evicted title, or 0.
    template <class Rank>
    std::uint64_t evictFor(std::uint64_t titleId, Rank rank) {
        if (titleId == 0 || find(titleId) >= 0 ||
            std::find(m_titles.begin(), m_titles.end(), std::uint64_t{0}) != m_titles.end())
            return 0;
        const auto worst = std::max_element(
            m_titles.begin(), m_titles.end(),
            [&](std::uint64_t a, std::uint64_t b) { return rank(a) < rank(b); });
        if (worst == m_titles.end() || rank(*worst) <= rank(titleId)) return 0;
        const std::uint64_t evicted = *worst;
        *worst = 0;
        return evicted;
    }

    int release(std::uint64_t titleId) {
        const int cell = find(titleId);
        if (cell >= 0) m_titles[static_cast<std::size_t>(cell)] = 0;
        return cell;
    }

private:
    std::vector<std::uint64_t> m_titles;
};

// Box-filters src (RGBA) into dst, cropping like the tiles' cover fit.
inline void scaleCover(const std::uint8_t* src, int srcWidth, int srcHeight,
                       std::uint8_t* dst, int dstWidth, int dstHeight) {
    if (!src || !dst || srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0)
        return;
    int cropWidth = srcWidth;
    int cropHeight = srcHeight;
    if (static_cast<long long>(srcWidth) * dstHeight > static_cast<long long>(srcHeight) * dstWidth)
        cropWidth = std::max(1, static_cast<int>(static_cast<long long>(srcHeight) * dstWidth / dstHeight));
    else
        cropHeight = std::max(1, static_cast<int>(static_cast<long long>(srcWidth) * dstHeight / dstWidth));
    const int offsetX = (srcWidth - cropWidth) / 2;
    const int offsetY = (srcHeight - cropHeight) / 2;

    for (int y = 0; y < dstHeight; ++y) {
        const int y0 = offsetY + y * cropHeight / dstHeight;
        const int y1 = std::max(y0 + 1, offsetY + (y + 1) * cropHeight / dstHeight);
        for (int x = 0; x < dstWidth; ++x) {
            const int x0 = offsetX + x * cropWidth / dstWidth;
            const int x1 = std::max(x0 + 1, offsetX + (x + 1) * cropWidth / dstWidth);
            unsigned sum[4] = {0, 0, 0, 0};
            for (int sy = y0; sy < y1; ++sy) {
                const std::uint8_t* pixel =
                    src + (static_cast<std::size_t>(sy) * srcWidth + x0) * 4u;
                for (int sx = x0; sx < x1; ++sx, pixel += 4) {
                    for (int c = 0; c < 4; ++c) sum[c] += pixel[c];
                }
            }
            const unsigned count = static_cast<unsigned>((y1 - y0) * (x1 - x0));
            std::uint8_t* out = dst + (static_cast<std::size_t>(y) * dstWidth + x) * 4u;
            for (int c = 0; c < 4; ++c)
                out[c] = static_cast<std::uint8_t>((sum[c] + count / 2) / count);
        }
    }
}

// Alpha-blends a logo into dst inside the box given in dst pixels, fitted and
// bottom-left aligned the way the wide tile places its live logo.
inline void blendLogo(const std::uint8_t* logo, int logoWidth, int logoHeight,
                      std::uint8_t* dst, int dstWidth, int dstHeight,
                      int boxX, int boxY, int boxWidth, int boxHeight) {
    if (!logo || logoWidth <= 0 || logoHeight <= 0 || boxWidth <= 0 || boxHeight <= 0)
        return;
    int width = boxWidth;
    int height = static_cast<int>(static_cast<long long>(boxWidth) * logoHeight / logoWidth);
    if (height > boxHeight) {
        height = boxHeight;
        width = static_cast<int>(static_cast<long long>(boxHeight) * logoWidth / logoHeight);
    }
    width = std::max(1, width);
    height = std::max(1, height);
    const int startY = boxY + (boxHeight - height) / 2;
    for (int y = 0; y < height; ++y) {
        const int targetY = startY + y;
        if (targetY < 0 || targetY >= dstHeight) continue;
        const int sourceY = y * logoHeight / height;
        for (int x = 0; x < width; ++x) {
            const int targetX = boxX + x;
            if (targetX < 0 || targetX >= dstWidth) continue;
            const int sourceX = x * logoWidth / width;
            const std::uint8_t* in =
                logo + (static_cast<std::size_t>(sourceY) * logoWidth + sourceX) * 4u;
            std::uint8_t* out =
                dst + (static_cast<std::size_t>(targetY) * dstWidth + targetX) * 4u;
            const unsigned alpha = in[3];
            for (int c = 0; c < 3; ++c)
                out[c] = static_cast<std::uint8_t>((in[c] * alpha + out[c] * (255u - alpha) + 127u) / 255u);
            out[3] = std::max(out[3], in[3]);
        }
    }
}

// A logo without its empty margins, whole and in the middle of dst (blank as it
// comes), with a soft edge around it: dark for a light one and light for a dark
// one, so that it is seen on any colour. False when there is nothing in it.
inline bool fitLogo(const std::uint8_t* src, int srcWidth, int srcHeight,
                    std::uint8_t* dst, int dstWidth, int dstHeight) {
    constexpr int kEdge = 2;
    int x0 = srcWidth, y0 = srcHeight, x1 = 0, y1 = 0;
    for (int y = 0; y < srcHeight; ++y)
        for (int x = 0; x < srcWidth; ++x)
            if (src[(static_cast<std::size_t>(y) * srcWidth + x) * 4u + 3u] > 24) {
                x0 = std::min(x0, x); x1 = std::max(x1, x + 1);
                y0 = std::min(y0, y); y1 = std::max(y1, y + 1);
            }
    if (x1 <= x0) return false;
    const float scale = std::min(static_cast<float>(dstWidth - kEdge * 2) / (x1 - x0),
                                 static_cast<float>(dstHeight - kEdge * 2) / (y1 - y0));
    const int width = std::max(1, static_cast<int>((x1 - x0) * scale)), height = std::max(1, static_cast<int>((y1 - y0) * scale));
    const int left = (dstWidth - width) / 2, top = (dstHeight - height) / 2;
    // Averaged with their alpha: what is clear has no colour to give.
    struct Pixel { float c[3] = {}, a = 0.f; };
    std::vector<Pixel> out(static_cast<std::size_t>(dstWidth) * dstHeight);
    float light = 0.f, solid = 0.f;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const int fromX = x0 + x * (x1 - x0) / width, fromY = y0 + y * (y1 - y0) / height;
            const int toX = std::max(fromX + 1, x0 + (x + 1) * (x1 - x0) / width);
            const int toY = std::max(fromY + 1, y0 + (y + 1) * (y1 - y0) / height);
            Pixel& p = out[static_cast<std::size_t>(top + y) * dstWidth + left + x];
            for (int sy = fromY; sy < toY; ++sy)
                for (int sx = fromX; sx < toX; ++sx) {
                    const std::uint8_t* in = src + (static_cast<std::size_t>(sy) * srcWidth + sx) * 4u;
                    const float a = in[3] / 255.f;
                    for (int c = 0; c < 3; ++c) p.c[c] += in[c] * a;
                    p.a += a;
                }
            const float n = 1.f / static_cast<float>((toX - fromX) * (toY - fromY));
            for (float& c : p.c) c *= n;
            p.a *= n;
            light += 0.30f * p.c[0] + 0.59f * p.c[1] + 0.11f * p.c[2];
            solid += p.a;
        }
    const float edge = light > 115.f * solid ? 0.f : 255.f;
    for (int y = 0; y < dstHeight; ++y)
        for (int x = 0; x < dstWidth; ++x) {
            float around = 0.f;
            for (int dy = -kEdge; dy <= kEdge; ++dy)
                for (int dx = -kEdge; dx <= kEdge; ++dx) {
                    if (x + dx < 0 || x + dx >= dstWidth || y + dy < 0 || y + dy >= dstHeight) continue;
                    const int far = dx * dx + dy * dy;
                    const float k = far <= 1 ? 0.60f : far <= 2 ? 0.42f : far <= 4 ? 0.20f : 0.f;
                    around = std::max(around, k * out[static_cast<std::size_t>(y + dy) * dstWidth + x + dx].a);
                }
            const Pixel& p = out[static_cast<std::size_t>(y) * dstWidth + x];
            const float under = around * (1.f - p.a), a = p.a + under;
            std::uint8_t* to = dst + (static_cast<std::size_t>(y) * dstWidth + x) * 4u;
            for (int c = 0; c < 3; ++c)
                to[c] = static_cast<std::uint8_t>(std::min(255.f, (a > 0.f ? (p.c[c] + edge * under) / a : edge) + 0.5f));
            to[3] = static_cast<std::uint8_t>(std::min(255.f, a * 255.f + 0.5f));
        }
    return true;
}

} // namespace switchu::thumbs
