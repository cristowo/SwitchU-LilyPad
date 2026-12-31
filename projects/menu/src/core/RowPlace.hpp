#pragma once
// Where the one-row view has the chosen game, and with it the others, the logo
// and the folder's plate. Held sideways only: upright it is always in the middle.

#include "core/AppLayoutMode.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

enum class RowPlace : std::uint8_t { // saved as its number: a new one goes last
    Middle,      // the others at both sides, as high as each shape has it (IconGrid)
    Left,        // the others at its right
    LeftBottom,
    LeftTop,
    Right,       // the others at its left, and the next one is there
    Bottom,
};
constexpr int kRowPlaces = 6;

namespace switchu::row {

inline constexpr float kWidth = 1280.f;
inline constexpr float kMargin = 64.f;
inline constexpr float kFloor = 592.f;  // over the button hints
inline constexpr float kGrow = 1.075f;  // a focused tile is drawn that larger (GlossyIcon)
inline constexpr float kGap = 14.f;
inline constexpr int kLeastSize = 60; // %, that the player can have the tiles
// How many are seen after the chosen one at the edge. Before it, one, going out.
inline constexpr int kAhead = 7;
// The middle of those. (The row goes round by ten, loop::kMinRow: from 2 before to 8 after.)
inline constexpr int kLead = 3;

// Where the screen is free: under the bar, or under the side icons' line too.
constexpr float topOf(bool stripUnderBar) { return stripUnderBar ? 180.f : 104.f; }

constexpr int sideOf(RowPlace p) { // where the others are, seen from it
    return p == RowPlace::Right ? -1
        : p == RowPlace::Left || p == RowPlace::LeftBottom || p == RowPlace::LeftTop ? 1 : 0;
}
constexpr int lineOf(RowPlace p) { // what they are level with: the top, their middle, the floor
    return p == RowPlace::LeftTop ? -1 : p == RowPlace::LeftBottom || p == RowPlace::Bottom ? 1 : 0;
}

struct Frame {
    int side = 0, line = 0;
    float size = 1.f;   // of the tiles, for the row to fit
    float steps = 1.f;  // of the way between them, for it to reach the edge
    float top = 0.f;
    float focusY = 0.f, sideY = 0.f; // middles, where they are not level
    float focusH = 0.f, sideH = 0.f; // of the tallest
    // Free for the logo, the name and the time played.
    float captionTop = 0.f, captionBottom = 0.f;
};

// The tallest there can be, focused.
constexpr float tallest(RowShape shape) {
    const RowTile t = rowTile(shape);
    return (shape == RowShape::Mixed ? mixedTile(RowShape::CaseBand).height : t.height) * t.scaleFocus * kGrow;
}

// `top`: from topOf(). `chosen`: the size the player wants, when all are the same.
constexpr Frame frameOf(RowPlace place, RowShape shape, float top, float chosen = 1.f) {
    const RowTile row = rowTile(shape);
    Frame f;
    f.side = sideOf(place);
    f.line = lineOf(place);
    f.top = top;
    const float full = tallest(shape), room = kFloor - top;
    f.size = place == RowPlace::Middle ? 1.f : std::min(1.f, (f.line ? std::min(340.f, room - 112.f) : room) / full);
    if (shape != RowShape::Mixed) f.size *= chosen;
    f.focusH = full * f.size;
    f.sideH = full / kGrow / row.scaleFocus * row.scaleNear * f.size;
    const float reach = f.side ? kWidth - kMargin - row.width * row.scaleFocus * f.size * 0.5f : kWidth * 0.5f;
    const float seen = static_cast<float>(f.side ? kAhead : 4);
    f.steps = std::max(f.size, reach / (row.stepFocus + (seen - 1.f) * row.stepSide));
    if (f.line == 0) {
        f.focusY = (top + kFloor) * 0.5f;
        f.sideY = std::min(f.focusY + 100.f, kFloor + 40.f - f.sideH * 0.5f);
        f.captionTop = top;
        f.captionBottom = f.sideY - f.sideH * 0.525f - kGap; // turned, a little taller
    } else if (f.line > 0) {
        f.captionTop = top;
        f.captionBottom = kFloor - f.focusH - kGap;
    } else {
        f.captionTop = top + f.focusH + kGap;
        f.captionBottom = std::min(kFloor, f.captionTop + 150.f);
    }
    return f;
}

// The middle of the chosen one, so wide at scale 1.
constexpr float anchorOf(const Frame& f, const RowTile& tile) {
    const float edge = kMargin + tile.width * tile.scaleFocus * kGrow * f.size * 0.5f;
    return f.side > 0 ? edge : f.side < 0 ? kWidth - edge : kWidth * 0.5f;
}

struct Spot {
    float x, y, w, h; // from its corner
    float scale;
    float alpha;
};

// A tile `d` games after the chosen one, whose middle is at `anchor`.
inline Spot spotOf(const Frame& f, const RowTile& row, const RowTile& tile, float d, float anchor) {
    const float away = std::abs(d);
    const float near = std::max(0.f, 1.f - away), focus = near * near * (3.f - 2.f * near);
    Spot s{};
    s.scale = f.size * (away <= 1.f ? tile.scaleNear + (tile.scaleFocus - tile.scaleNear) * focus
                                    : tile.scaleNear + (tile.scaleFar - tile.scaleNear) * std::min(1.f, away - 1.f));
    // The one just left goes out by the edge.
    s.alpha = f.side && d < 0.f ? std::clamp(1.f + d * 1.6f, 0.f, 1.f) : 1.f;
    s.w = tile.width * s.scale;
    s.h = tile.height * s.scale;
    const float way = (std::min(away, 1.f) * row.stepFocus + std::max(0.f, away - 1.f) * row.stepSide) * f.steps;
    const float middle = anchor + (f.side < 0 ? -1.f : 1.f) * (d < 0.f ? -way : way);
    const float half = s.h * 0.5f * (1.f + (kGrow - 1.f) * focus);
    const float y = f.line > 0 ? kFloor - half : f.line < 0 ? f.top + half
        : f.sideY + (f.focusY - f.sideY) * focus;
    s.x = middle - s.w * 0.5f;
    s.y = y - s.h * 0.5f;
    return s;
}

// The ones to have ready are `radius` a side of the one so many after the chosen
// one: as many as in the middle, but those that are seen, and always one before.
constexpr int shiftOf(int radius, int lead) { return std::clamp(radius - 1, 0, std::max(0, lead)); }

} // namespace switchu::row
