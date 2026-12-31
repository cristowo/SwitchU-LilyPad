#include "core/Loop.hpp"
#include "core/RowPlace.hpp"
#include <nxui/core/Tilt.hpp>

#include <cassert>
#include <cmath>
#include <cstdio>

using namespace switchu::row;

// What a tile turned that way covers from its middle, with its thickness.
static void reach(float w, float h, float turn, float depth, float& left, float& right) {
    const nxui::Tilt tilt({0.f, 0.f}, {turn, 0.f});
    left = right = 0.f;
    for (const float x : {-w * 0.5f, w * 0.5f})
        for (const float y : {0.f, h * 0.5f})
            for (const float z : {0.f, -depth}) {
                const auto p = tilt.project(x, y, z);
                left = std::max(left, -p.x);
                right = std::max(right, p.x);
            }
}

int main() {
    for (const bool open : {false, true})
    for (int p = 1; p < kRowPlaces; ++p)
        for (int i = 0; i < kRowShapes; ++i)
            for (const float top : {104.f, 180.f}) // the side icons in the bar, or under it
                for (const float size : {1.f, 0.8f, kLeastSize * 0.01f}) {
                const auto place = static_cast<RowPlace>(p);
                const auto shape = static_cast<RowShape>(i);
                const Frame f = frameOf(place, shape, top, size, open);
                assert(f.open == (open && (shape == RowShape::Square || shape == RowShape::Tall)));
                const RowTile row = rowTile(shape);
                const RowTile tile = shape == RowShape::Mixed ? mixedTile(RowShape::CaseBand) : row;
                const float wide = openBy(f, tile);
                assert((wide > 0.f) == f.open);
                const float at = anchorOf(f, tile, wide);
                const auto spot = [&](float d) { // with the chosen one open, if it opens
                    const float push = std::fabs(d) < 0.5f ? 0.f : (d > 0.f ? wide : -wide) * kGrow;
                    return spotOf(f, row, tile, d, at, wide, push);
                };
                assert(f.size > 0.5f * size && f.size <= 1.f);

                // The chosen one, as large as it is drawn, between the bar and the hints.
                const Spot me = spot(0.f);
                const float grow = (kGrow - 1.f) * 0.5f;
                assert(me.alpha == 1.f && me.x - me.w * grow >= kMargin - 0.1f
                       && me.x + me.w * (1.f + grow) <= kWidth - kMargin + 0.1f);
                assert(me.y - me.h * grow >= top - 0.1f && me.y + me.h * (1.f + grow) <= kFloor + 0.1f);
                if (f.open) assert(std::fabs(me.w / me.h - kOpenShape) < 0.01f && me.w * kGrow <= kOpenMost + 0.1f);

                // The logo has its room, and nothing over it.
                assert(f.captionBottom - f.captionTop >= 90.f && f.captionTop >= top
                       && f.captionBottom <= kFloor + (f.line < 0 ? kDrop : 0.f));
                for (int d = f.line ? 0 : 1; d <= f.ahead(); ++d) {
                    const Spot s = spot(static_cast<float>(d));
                    assert(s.y >= f.captionBottom || s.y + s.h <= f.captionTop);
                    assert(s.y >= top - 0.1f || f.line == 0);
                    assert(s.y + s.h <= kFloor + 41.f);
                }

                // None touches the next one, and the row gets to the edge with those seen.
                const bool solid = isShell(shape);
                const auto half = [&](float d, bool outer) {
                    const Spot s = spot(d);
                    float l = 0, r = 0;
                    reach(s.w, s.h, solid && d > 0 ? -kCartridgeTurn : 0.f, solid ? s.w * shellDepth(shape) : 0.f, l, r);
                    return d == 0.f ? s.w * kGrow * 0.5f : outer ? r : l;
                };
                const auto middle = [&](float d) { const Spot s = spot(d); return s.x + s.w * 0.5f; };
                const int seen = f.ahead();
                assert(f.radius - f.lead() == (f.side ? 1 : seen)); // the one before, or as many
                for (int d = 0; d < seen; ++d) {
                    const float gap = std::fabs(middle(d + 1.f) - middle(static_cast<float>(d)));
                    if (gap - half(static_cast<float>(d), true) - half(d + 1.f, false) < 2.f)
                        std::printf("place %d shape %d top %.0f: %d and %d, %.1f\n", p, i, top, d, d + 1,
                                    gap - half(static_cast<float>(d), true) - half(d + 1.f, false)), assert(false);
                }
                const Spot out = spot(seen + 1.f);
                assert(f.side < 0 ? out.x + out.w <= 0.f : out.x >= kWidth);
                if (f.side) assert(spot(-1.f).alpha == 0.f);
                else assert(std::fabs(spot(-2.f).x + spot(-2.f).w - (kWidth - spot(2.f).x)) < 0.1f);
            }
    // The logo, wherever it goes: in its room, off the chosen one and not on the time played.
    for (int p = 0; p < kRowPlaces; ++p)
        for (int i = 0; i < kRowShapes; ++i)
            for (const bool strip : {false, true}) for (const bool open : {false, true}) for (const float size : {1.f, 0.6f})
                for (int l = 0; l < kLogoPlaces; ++l) for (int h = 0; h < kLogoHeights; ++h) for (const float k : {0.5f, 1.f, 1.5f}) {
                    const auto place = static_cast<RowPlace>(p);
                    const auto shape = static_cast<RowShape>(i);
                    const RowTile t = rowTile(shape);
                    const LogoLook look{static_cast<LogoPlace>(l), static_cast<LogoHeight>(h), k};
                    const Frame f = frameOf(place, shape, topOf(strip), size, open);
                    if (place == RowPlace::Middle) {
                        const float w = t.width * t.scaleFocus * f.size + openBy(f, t) * 2.f, x = (kWidth - w) * 0.5f;
                        const LogoSpot s = logoOfMiddle(shape, f.size, true, x, w, strip, look);
                        assert(s.x >= 27.9f && s.x + s.w <= kWidth - 27.9f && s.y >= (strip ? 179.9f : 87.9f));
                        assert(s.x + s.w <= x || s.x >= x + w || s.y + s.h <= 346.f - tallest(shape) * f.size * 0.5f);
                        if (look.place == LogoPlace::Right) assert(s.x > kWidth * 0.5f);
                        const LogoSpot flat = logoOfMiddle(shape, f.size, false, x, w, strip, look);
                        assert(flat.x >= 63.9f && flat.x + flat.w <= kWidth - 63.9f && flat.y + flat.h <= 300.1f);
                        continue;
                    }
                    for (const float line : {0.f, 32.f}) {
                        const Span span = spanOf(f, anchorOf(f, t, openBy(f, t)));
                        const LogoSpot s = logoOf(f, span, look, line);
                        assert(s.w > 200.f && s.h > 44.f && s.x >= span.left - 0.1f && s.x + s.w <= span.right + 0.1f);
                        assert(s.y >= f.captionTop - 0.1f && s.y + s.h + line <= f.captionBottom + 0.1f);
                        const int most = mostLogo(f, look, line);
                        assert(most >= 100 && most <= kMostLogo && (most == 100 || kLogoH * static_cast<float>(most) * 0.01f <= f.captionBottom - f.captionTop - line));
                    }
                }
    // Its height is seen in every view, however large it is: off the row, always the same way.
    for (int p = 0; p < kRowPlaces; ++p)
        for (int i = 0; i < kRowShapes; ++i)
            for (const bool strip : {false, true}) for (const bool rises : {false, true}) for (const float size : {1.f, 0.6f})
                for (int l = 0; l < kLogoPlaces - 1; ++l) for (const float k : {0.5f, 1.f, 1.5f}) for (const float line : {0.f, 32.f}) {
                    const auto place = static_cast<RowPlace>(p);
                    const auto shape = static_cast<RowShape>(i);
                    const RowTile t = rowTile(shape);
                    const Frame f = frameOf(place, shape, topOf(strip), size);
                    const float away = place == RowPlace::LeftTop ? -1.f : 1.f;
                    const auto edge = [&](LogoHeight height) { // of a usual logo, the one that looks to the row
                        const LogoLook look{static_cast<LogoPlace>(l), height, k};
                        const float w = t.width * t.scaleFocus * f.size;
                        const LogoSpot s = place == RowPlace::Middle ? logoOfMiddle(shape, f.size, rises, (kWidth - w) * 0.5f, w, strip, look)
                                                                     : logoOf(f, spanOf(f, anchorOf(f, t)), look, line);
                        const float h = std::min(s.h, s.w / 2.4f);
                        return s.y + (s.h - h) * s.alignY + (away > 0.f ? h : 0.f);
                    };
                    const float near = edge(LogoHeight::Near), between = edge(LogoHeight::Between), far = edge(LogoHeight::Far);
                    assert((near - between) * away > 4.f && (between - far) * away > 4.f);
                }
    // As close together at any size: the gap goes with it.
    for (const auto place : {RowPlace::Middle, RowPlace::LeftTop, RowPlace::Bottom}) {
        const RowTile t = rowTile(RowShape::Tall);
        const auto gap = [&](float size) {
            const Frame f = frameOf(place, RowShape::Tall, 104.f, size);
            const float at = anchorOf(f, t);
            const Spot a = spotOf(f, t, t, 2.f, at), b = spotOf(f, t, t, 3.f, at);
            return (b.x - a.x - a.w) / a.w;
        };
        assert(std::fabs(gap(1.f) - gap(0.6f)) < 0.001f);
    }
    // Between two of them the row does not jump: what one closes the other opens.
    {
        const RowTile t = rowTile(RowShape::Tall);
        const Frame f = frameOf(RowPlace::Left, RowShape::Tall, 104.f, 1.f, true);
        for (float on = 0.f; on <= 1.f; on += 0.125f)
            assert(std::fabs(focusOf(-on) + focusOf(1.f - on) - 1.f) < 0.001f);
        assert(openBy(f, t) > 100.f && openBy(frameOf(RowPlace::Left, RowShape::Tall, 104.f), t) == 0.f);
    }
    // In the middle nothing is another size unless the player wants it; smaller, the
    // row still gets to both edges, with the games that are loaded.
    for (int i = 0; i < kRowShapes; ++i) {
        const auto shape = static_cast<RowShape>(i);
        const RowTile t = rowTile(shape);
        const Frame whole = frameOf(RowPlace::Middle, shape, 104.f);
        assert(whole.size == 1.f && whole.radius == 4 && whole.lead() == 0);
        for (int size = kLeastSize; size < 100; size += 5) {
            const Frame f = frameOf(RowPlace::Middle, shape, 104.f, static_cast<float>(size) * 0.01f);
            assert(f.size < 1.f);
            const auto at = [&](int d) { return (t.stepFocus + static_cast<float>(d - 1) * t.stepSide) * f.size; };
            const float half = t.width * t.scaleFar * f.size * 0.5f;
            assert(at(f.radius + 1) - half >= kWidth * 0.5f);
        }
    }
    // The right is the left in a mirror.
    for (const float d : {0.f, 0.4f, 1.f, 5.f}) {
        const RowTile t = rowTile(RowShape::Case);
        const Frame l = frameOf(RowPlace::Left, RowShape::Case, 104.f), r = frameOf(RowPlace::Right, RowShape::Case, 104.f);
        const Spot a = spotOf(l, t, t, d, anchorOf(l, t)), b = spotOf(r, t, t, d, anchorOf(r, t));
        assert(std::fabs(a.x + b.x + b.w - kWidth) < 0.01f && a.y == b.y && a.h == b.h);
    }
    // Endless with the fewest games: each is once, and those ahead are not behind.
    for (const float size : {1.f, 0.6f}) {
        const Frame f = frameOf(RowPlace::LeftTop, RowShape::Square, 104.f, size);
        const float lead = static_cast<float>(f.lead());
        for (int count : {switchu::loop::leastRow(f.radius), switchu::loop::leastRow(f.radius) + 1, 25})
            for (int d = -1; d <= f.ahead(); ++d)
                for (const int turn : {-count, 0, count})
                    assert(std::fabs(switchu::loop::shortest(static_cast<float>(d + turn) - lead, count) + lead - static_cast<float>(d)) < 0.001f);
    }
    // As many games loaded as in the middle, those that are seen.
    for (int radius = 0; radius < 6; ++radius) {
        assert(shiftOf(radius, 0) == 0 && shiftOf(radius, 3) >= 0);
        assert(radius == 0 || radius - shiftOf(radius, 3) >= 1);
    }
    static_assert(frameOf(RowPlace::Left, RowShape::Square, 104.f).ahead() == 7);
    return 0;
}
