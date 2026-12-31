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
    for (int p = 1; p < kRowPlaces; ++p)
        for (int i = 0; i < kRowShapes; ++i)
            for (const float top : {104.f, 180.f}) // the side icons in the bar, or under it
                for (const float size : {1.f, 0.8f, kLeastSize * 0.01f}) {
                const auto place = static_cast<RowPlace>(p);
                const auto shape = static_cast<RowShape>(i);
                const Frame f = frameOf(place, shape, top, size);
                assert(shape != RowShape::Mixed || f.size == frameOf(place, shape, top).size); // each its own
                const RowTile row = rowTile(shape);
                const RowTile tile = shape == RowShape::Mixed ? mixedTile(RowShape::CaseBand) : row;
                const float at = anchorOf(f, tile);
                const auto spot = [&](float d) { return spotOf(f, row, tile, d, at); };
                assert(f.size > 0.5f * size && f.size <= 1.f && f.steps >= f.size);

                // The chosen one, as large as it is drawn, between the bar and the hints.
                const Spot me = spot(0.f);
                const float grow = (kGrow - 1.f) * 0.5f;
                assert(me.alpha == 1.f && me.x - me.w * grow >= kMargin - 0.1f
                       && me.x + me.w * (1.f + grow) <= kWidth - kMargin + 0.1f);
                assert(me.y - me.h * grow >= top - 0.1f && me.y + me.h * (1.f + grow) <= kFloor + 0.1f);

                // The logo has its room, and nothing over it.
                assert(f.captionBottom - f.captionTop >= 90.f && f.captionTop >= top && f.captionBottom <= kFloor);
                for (int d = f.line ? 0 : 1; d <= kAhead; ++d) {
                    const Spot s = spot(static_cast<float>(d));
                    assert(s.y >= f.captionBottom || s.y + s.h <= f.captionTop);
                    assert(s.y >= top - 0.1f || f.line == 0);
                    assert(s.y + s.h <= kFloor + 41.f);
                }

                // None touches the next one, and the row gets to the edge and no further.
                const bool solid = isShell(shape);
                const auto half = [&](float d, bool outer) {
                    const Spot s = spot(d);
                    float l = 0, r = 0;
                    reach(s.w, s.h, solid && d > 0 ? -kCartridgeTurn : 0.f, solid ? s.w * shellDepth(shape) : 0.f, l, r);
                    return d == 0.f ? s.w * kGrow * 0.5f : outer ? r : l;
                };
                const auto middle = [&](float d) { const Spot s = spot(d); return s.x + s.w * 0.5f; };
                const int seen = f.side ? kAhead : 4;
                for (int d = 0; d < seen; ++d) {
                    const float gap = std::fabs(middle(d + 1.f) - middle(static_cast<float>(d)));
                    if (gap - half(static_cast<float>(d), true) - half(d + 1.f, false) < 2.f)
                        std::printf("place %d shape %d top %.0f: %d and %d, %.1f\n", p, i, top, d, d + 1,
                                    gap - half(static_cast<float>(d), true) - half(d + 1.f, false)), assert(false);
                }
                const float last = std::fabs(middle(static_cast<float>(seen)) - at);
                const float edge = f.side > 0 ? kWidth - at : f.side < 0 ? at : kWidth * 0.5f;
                assert(last >= edge - 100.f);
                const Spot out = spot(seen + 1.f);
                assert(f.side < 0 ? out.x + out.w <= 0.f : out.x >= kWidth);
                if (f.side) assert(spot(-1.f).alpha == 0.f);
                else assert(std::fabs(spot(-2.f).x + spot(-2.f).w - (kWidth - spot(2.f).x)) < 0.1f);
            }
    // In the middle nothing is another size unless the player wants it; smaller, the
    // row still gets to both edges, with no more games than are loaded (4 a side).
    for (int i = 0; i < kRowShapes; ++i) {
        const auto shape = static_cast<RowShape>(i);
        const RowTile t = rowTile(shape);
        const Frame whole = frameOf(RowPlace::Middle, shape, 104.f);
        assert(whole.size == 1.f && whole.steps == 1.f);
        for (int size = kLeastSize; size < 100; size += 5) {
            const Frame f = frameOf(RowPlace::Middle, shape, 104.f, static_cast<float>(size) * 0.01f);
            if (shape == RowShape::Mixed) { assert(f.size == 1.f && f.steps == 1.f); continue; }
            assert(f.size < 1.f && f.steps >= f.size && f.steps <= 1.f);
            const auto at = [&](int d) { return (t.stepFocus + static_cast<float>(d - 1) * t.stepSide) * f.steps; };
            const float half = t.width * t.scaleFar * f.size * 0.5f;
            assert(at(4) + half >= kWidth * 0.5f && at(5) - half >= kWidth * 0.5f - 1.f);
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
    for (int count : {10, 11, 25})
        for (int d = -1; d <= kAhead; ++d)
            for (const int turn : {-count, 0, count})
                assert(std::fabs(switchu::loop::shortest(static_cast<float>(d + turn) - kLead, count) + kLead - d) < 0.001f);
    // As many games loaded as in the middle, those that are seen.
    for (int radius = 0; radius < 6; ++radius) {
        assert(shiftOf(radius, 0) == 0 && shiftOf(radius, kLead) >= 0);
        assert(radius == 0 || radius - shiftOf(radius, kLead) >= 1);
    }
    static_assert(4 - shiftOf(4, kLead) == 1 && 4 + shiftOf(4, kLead) == kAhead);
    return 0;
}
