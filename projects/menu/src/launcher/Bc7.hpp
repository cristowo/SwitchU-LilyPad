#pragma once

// BC7, the compressed format the console's GPU reads by itself: 16 bytes for
// each 4x4 pixels, a quarter of RGBA8. Two of its eight modes: 6, one line of
// colours per block, with alpha, and 1, the block split in two with a line each
// (a logo's letters over its picture), tried only where one line is not enough.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace switchu::bc7 {

inline constexpr std::array<int, 16> kWeights{0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

// Mode 1: which pixels are the second half's, and that half's first pixel, whose
// step is kept in a bit less.
inline constexpr std::array<std::uint16_t, 64> kHalves{
    0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80, 0xC800, 0xFFEC, 0xFE80, 0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000,
    0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE, 0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C,
    0xAAAA, 0xF0F0, 0x5A5A, 0x33CC, 0x3C3C, 0x55AA, 0x9696, 0xA55A, 0x73CE, 0x13C8, 0x324C, 0x3BDC, 0x6996, 0xC33C, 0x9966, 0x0660,
    0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6, 0x639C, 0x9336, 0x9CC6, 0x817E, 0xE718, 0xCCF0, 0x0FCC, 0x7744, 0xEE22};
inline constexpr std::array<std::uint8_t, 64> kHalfStart{
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
    15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
inline constexpr std::array<int, 8> kWeights3{0, 9, 18, 27, 37, 46, 55, 64};

inline constexpr std::size_t bytesFor(int width, int height) {
    return static_cast<std::size_t>(width / 4) * static_cast<std::size_t>(height / 4) * 16u;
}

namespace detail {

using Vec = std::array<float, 4>;
using Pixels = std::array<std::array<int, 4>, 16>;

inline float dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }

// An end of the line as the block keeps it: 7 bits a channel and a shared last one.
struct End { std::array<int, 4> bits{}; int last = 0; std::array<int, 4> value{}; };

inline End quantize(const Vec& wanted, bool opaque) {
    End best;
    float bestError = 1e30f;
    for (int last = opaque ? 1 : 0; last < 2; ++last) {
        End end;
        end.last = last;
        float error = 0.f;
        for (int c = 0; c < 4; ++c) {
            end.bits[c] = std::clamp(static_cast<int>((wanted[c] - static_cast<float>(last)) * 0.5f + 0.5f), 0, 127);
            end.value[c] = end.bits[c] * 2 + last;
            const float off = static_cast<float>(end.value[c]) - wanted[c];
            error += off * off;
        }
        if (error < bestError) { bestError = error; best = end; }
    }
    return best;
}

inline int assign(const Pixels& px, const End& a, const End& b, std::array<int, 16>& index) {
    int axis[4], length = 0;
    std::array<std::array<int, 4>, 16> shades;
    for (int c = 0; c < 4; ++c) {
        axis[c] = b.value[c] - a.value[c];
        length += axis[c] * axis[c];
        for (int i = 0; i < 16; ++i)
            shades[i][c] = ((64 - kWeights[i]) * a.value[c] + kWeights[i] * b.value[c] + 32) >> 6;
    }
    const float scale = length > 0 ? 15.f / static_cast<float>(length) : 0.f;
    int total = 0;
    for (int p = 0; p < 16; ++p) {
        int along = 0;
        for (int c = 0; c < 4; ++c) along += (px[p][c] - a.value[c]) * axis[c];
        const int guess = std::clamp(static_cast<int>(static_cast<float>(along) * scale + 0.5f), 0, 15);
        int best = 0x7FFFFFFF;
        for (int i = std::max(0, guess - 1); i <= std::min(15, guess + 1); ++i) {
            int error = 0;
            for (int c = 0; c < 4; ++c) { const int off = shades[i][c] - px[p][c]; error += off * off; }
            if (error < best) { best = error; index[p] = i; }
        }
        total += best;
    }
    return total;
}

struct Bits {
    std::uint64_t word[2] = {0, 0};
    int at = 0;
    void put(int value, int bits) {
        word[at >> 6] |= static_cast<std::uint64_t>(value) << (at & 63);
        if ((at & 63) + bits > 64) word[1] |= static_cast<std::uint64_t>(value) >> (64 - (at & 63));
        at += bits;
    }
    void write(std::uint8_t* out) const {
        for (int i = 0; i < 16; ++i) out[i] = static_cast<std::uint8_t>(word[i >> 3] >> ((i & 7) * 8));
    }
};

// One half of a mode 1 block: the two ends (6 bits a channel, and a last bit for both).
struct Half { int bits[2][3]{}; int last = 0; std::array<int, 16> index{}; int error = 0x7FFFFFFF; };

inline Half fitHalf(const Pixels& px, const int* list, int count, const float (&from)[3], const float (&to)[3]) {
    Half best;
    for (int last = 0; last < 2; ++last) {
        Half half;
        half.last = last;
        int value[2][3];
        for (int e = 0; e < 2; ++e)
            for (int c = 0; c < 3; ++c) {
                const float wanted = (e ? to[c] : from[c]) * (127.f / 255.f);
                half.bits[e][c] = std::clamp(static_cast<int>((wanted - static_cast<float>(last)) * 0.5f + 0.5f), 0, 63);
                const int seven = half.bits[e][c] * 2 + last;
                value[e][c] = seven * 2 + (seven >> 6);
            }
        int shades[8][3];
        for (int i = 0; i < 8; ++i)
            for (int c = 0; c < 3; ++c)
                shades[i][c] = ((64 - kWeights3[i]) * value[0][c] + kWeights3[i] * value[1][c] + 32) >> 6;
        half.error = 0;
        for (int n = 0; n < count; ++n) {
            int least = 0x7FFFFFFF;
            for (int i = 0; i < 8; ++i) {
                int error = 0;
                for (int c = 0; c < 3; ++c) { const int off = shades[i][c] - px[list[n]][c]; error += off * off; }
                if (error < least) { least = error; half.index[n] = i; }
            }
            half.error += least;
        }
        if (half.error < best.error) best = half;
    }
    return best;
}

// How far some pixels are from the line that suits them best, and that line.
struct Spread {
    float n = 0.f, sum[3]{}, sq[6]{}; // rr rg rb gg gb bb
    void add(const std::array<int, 4>& p) {
        const float r = static_cast<float>(p[0]), g = static_cast<float>(p[1]), b = static_cast<float>(p[2]);
        n += 1.f; sum[0] += r; sum[1] += g; sum[2] += b;
        sq[0] += r * r; sq[1] += r * g; sq[2] += r * b; sq[3] += g * g; sq[4] += g * b; sq[5] += b * b;
    }
    Spread without(const Spread& o) const {
        Spread s = *this;
        s.n -= o.n;
        for (int i = 0; i < 3; ++i) s.sum[i] -= o.sum[i];
        for (int i = 0; i < 6; ++i) s.sq[i] -= o.sq[i];
        return s;
    }
    float offLine(float (&line)[3], int rounds) const {
        line[0] = line[1] = line[2] = 0.f;
        if (n < 1.f) return 0.f;
        const float k = 1.f / n;
        const float m[3][3] = {
            {sq[0] - sum[0] * sum[0] * k, sq[1] - sum[0] * sum[1] * k, sq[2] - sum[0] * sum[2] * k},
            {sq[1] - sum[0] * sum[1] * k, sq[3] - sum[1] * sum[1] * k, sq[4] - sum[1] * sum[2] * k},
            {sq[2] - sum[0] * sum[2] * k, sq[4] - sum[1] * sum[2] * k, sq[5] - sum[2] * sum[2] * k}};
        const int widest = m[0][0] >= m[1][1] && m[0][0] >= m[2][2] ? 0 : m[1][1] >= m[2][2] ? 1 : 2;
        float v[3] = {m[widest][0], m[widest][1], m[widest][2]}, along = 0.f;
        for (int round = 0; round < rounds; ++round) {
            const float size = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (size < 1e-3f) return std::max(0.f, m[0][0] + m[1][1] + m[2][2]);
            for (int c = 0; c < 3; ++c) line[c] = v[c] / size;
            for (int c = 0; c < 3; ++c) v[c] = m[c][0] * line[0] + m[c][1] * line[1] + m[c][2] * line[2];
            along = v[0] * line[0] + v[1] * line[1] + v[2] * line[2];
        }
        return std::max(0.f, m[0][0] + m[1][1] + m[2][2] - along);
    }
};

inline Half encodeHalf(const Pixels& px, const int* list, int count, const Spread& spread) {
    float line[3], from[3], to[3];
    spread.offLine(line, 5);
    float low = 1e30f, high = -1e30f;
    for (int n = 0; n < count; ++n) {
        float along = 0.f;
        for (int c = 0; c < 3; ++c) along += (static_cast<float>(px[list[n]][c]) - spread.sum[c] / spread.n) * line[c];
        low = std::min(low, along);
        high = std::max(high, along);
    }
    for (int c = 0; c < 3; ++c) { from[c] = spread.sum[c] / spread.n + line[c] * low; to[c] = spread.sum[c] / spread.n + line[c] * high; }
    Half best = fitHalf(px, list, count, from, to);
    for (int round = 0; round < 2 && best.error > 0; ++round) {
        float aa = 0.f, ab = 0.f, bb = 0.f, pa[3]{}, pb[3]{};
        for (int n = 0; n < count; ++n) {
            const float w = static_cast<float>(kWeights3[best.index[n]]) / 64.f, v = 1.f - w;
            aa += v * v; ab += v * w; bb += w * w;
            for (int c = 0; c < 3; ++c) { pa[c] += v * static_cast<float>(px[list[n]][c]); pb[c] += w * static_cast<float>(px[list[n]][c]); }
        }
        const float det = aa * bb - ab * ab;
        if (std::fabs(det) < 1e-4f) break;
        for (int c = 0; c < 3; ++c) { from[c] = (pa[c] * bb - pb[c] * ab) / det; to[c] = (pb[c] * aa - pa[c] * ab) / det; }
        const Half next = fitHalf(px, list, count, from, to);
        if (next.error >= best.error) break;
        best = next;
    }
    return best;
}

// The opaque block in two halves, when that is closer than `error`.
inline void encodeSplit(const Pixels& px, int error, std::uint8_t* out) {
    Spread all;
    for (const auto& p : px) all.add(p);
    // The three ways to split it that leave each half nearest to a line.
    std::array<std::pair<float, int>, 3> best{{{1e30f, 0}, {1e30f, 0}, {1e30f, 0}}};
    for (int way = 0; way < 64; ++way) {
        Spread second;
        for (int i = 0; i < 16; ++i) if (kHalves[way] >> i & 1) second.add(px[i]);
        float line[3];
        const float off = second.offLine(line, 2) + all.without(second).offLine(line, 2);
        if (off < best[2].first) {
            best[2] = {off, way};
            if (best[2].first < best[1].first) std::swap(best[2], best[1]);
            if (best[1].first < best[0].first) std::swap(best[1], best[0]);
        }
    }
    for (const auto& [off, way] : best) {
        if (off >= static_cast<float>(error)) break;
        int list[2][16], count[2] = {0, 0}, place[16];
        Spread spread[2];
        for (int i = 0; i < 16; ++i) {
            const int half = kHalves[way] >> i & 1;
            place[i] = count[half];
            list[half][count[half]++] = i;
            spread[half].add(px[i]);
        }
        Half half[2] = {encodeHalf(px, list[0], count[0], spread[0]), encodeHalf(px, list[1], count[1], spread[1])};
        if (half[0].error + half[1].error >= error) continue;
        error = half[0].error + half[1].error;
        const int start[2] = {0, kHalfStart[way]};
        for (int h = 0; h < 2; ++h)
            if (half[h].index[place[start[h]]] >= 4) {
                std::swap(half[h].bits[0], half[h].bits[1]);
                for (int n = 0; n < count[h]; ++n) half[h].index[n] = 7 - half[h].index[n];
            }
        Bits bits;
        bits.put(2, 2);
        bits.put(way, 6);
        for (int c = 0; c < 3; ++c)
            for (int h = 0; h < 2; ++h) { bits.put(half[h].bits[0][c], 6); bits.put(half[h].bits[1][c], 6); }
        bits.put(half[0].last, 1);
        bits.put(half[1].last, 1);
        for (int i = 0; i < 16; ++i) bits.put(half[kHalves[way] >> i & 1].index[place[i]], i == start[0] || i == start[1] ? 2 : 3);
        bits.write(out);
    }
}

inline void encodeBlock(const Pixels& px, std::uint8_t* out) {
    Vec mean{};
    bool opaque = true;
    for (const auto& p : px) {
        for (int c = 0; c < 4; ++c) mean[c] += static_cast<float>(p[c]) / 16.f;
        opaque = opaque && p[3] == 255;
    }
    float cov[4][4] = {};
    for (const auto& p : px)
        for (int i = 0; i < 4; ++i)
            for (int j = i; j < 4; ++j)
                cov[i][j] += (static_cast<float>(p[i]) - mean[i]) * (static_cast<float>(p[j]) - mean[j]);
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < i; ++j) cov[i][j] = cov[j][i];
    // The line the colours lie along, from the channel that changes the most.
    int widest = 0;
    for (int c = 1; c < 4; ++c) if (cov[c][c] > cov[widest][widest]) widest = c;
    Vec line{cov[widest][0], cov[widest][1], cov[widest][2], cov[widest][3]};
    for (int round = 0; round < 6; ++round) {
        const float size = std::sqrt(dot(line, line));
        if (size < 1e-6f) break;
        for (float& v : line) v /= size;
        Vec next{};
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) next[i] += cov[i][j] * line[j];
        line = next;
    }
    if (const float size = std::sqrt(dot(line, line)); size > 1e-6f) for (float& v : line) v /= size;
    else line = {};
    float low = 0.f, high = 0.f;
    for (const auto& p : px) {
        float along = 0.f;
        for (int c = 0; c < 4; ++c) along += (static_cast<float>(p[c]) - mean[c]) * line[c];
        low = std::min(low, along);
        high = std::max(high, along);
    }
    Vec from, to;
    for (int c = 0; c < 4; ++c) { from[c] = mean[c] + line[c] * low; to[c] = mean[c] + line[c] * high; }

    End a = quantize(from, opaque), b = quantize(to, opaque);
    std::array<int, 16> index{};
    int error = assign(px, a, b, index);
    // The ends that suit those steps best (least squares), twice.
    for (int round = 0; round < 2 && error > 0; ++round) {
        float aa = 0.f, ab = 0.f, bb = 0.f;
        Vec pa{}, pb{};
        for (int p = 0; p < 16; ++p) {
            const float w = static_cast<float>(kWeights[index[p]]) / 64.f, v = 1.f - w;
            aa += v * v; ab += v * w; bb += w * w;
            for (int c = 0; c < 4; ++c) { pa[c] += v * static_cast<float>(px[p][c]); pb[c] += w * static_cast<float>(px[p][c]); }
        }
        const float det = aa * bb - ab * ab;
        if (std::fabs(det) < 1e-4f) break;
        for (int c = 0; c < 4; ++c) {
            from[c] = (pa[c] * bb - pb[c] * ab) / det;
            to[c] = (pb[c] * aa - pa[c] * ab) / det;
        }
        const End a2 = quantize(from, opaque), b2 = quantize(to, opaque);
        std::array<int, 16> index2{};
        const int error2 = assign(px, a2, b2, index2);
        if (error2 >= error) break;
        error = error2; a = a2; b = b2; index = index2;
    }
    if (index[0] >= 8) { // the first step is kept in 3 bits
        std::swap(a, b);
        for (int& i : index) i = 15 - i;
    }
    Bits bits;
    bits.put(0x40, 7);
    for (int c = 0; c < 4; ++c) { bits.put(a.bits[c], 7); bits.put(b.bits[c], 7); }
    bits.put(a.last, 1);
    bits.put(b.last, 1);
    for (int p = 0; p < 16; ++p) bits.put(index[p], p == 0 ? 3 : 4);
    bits.write(out);
    constexpr int kSeen = 16 * 3 * 3 * 3; // 3 of 255 off, on average
    if (opaque && error > kSeen) encodeSplit(px, error, out);
}

} // namespace detail

// RGBA8, tightly packed, to BC7. The result is as wide and as high as the
// multiples of 4 that fit, taken from the middle: up to 3 pixels are left out.
inline std::vector<std::uint8_t> encode(const std::uint8_t* rgba, int width, int height, int& outW, int& outH,
                                        const std::atomic<bool>* stop = nullptr) {
    outW = width & ~3;
    outH = height & ~3;
    if (!rgba || outW <= 0 || outH <= 0) { outW = outH = 0; return {}; }
    const int left = (width - outW) / 2, top = (height - outH) / 2;
    std::vector<std::uint8_t> out(bytesFor(outW, outH));
    std::uint8_t* to = out.data();
    detail::Pixels px;
    for (int by = 0; by < outH; by += 4) {
        if (stop && stop->load(std::memory_order_relaxed)) return {}; // (half a second a cover)
        for (int bx = 0; bx < outW; bx += 4, to += 16) {
            for (int i = 0; i < 16; ++i) {
                const std::uint8_t* p = rgba + (static_cast<std::size_t>(top + by + i / 4) * width + left + bx + i % 4) * 4;
                px[i] = {p[0], p[1], p[2], p[3]};
            }
            detail::encodeBlock(px, to);
        }
    }
    return out;
}

} // namespace switchu::bc7
