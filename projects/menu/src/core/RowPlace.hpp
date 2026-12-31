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

// Where the chosen game's logo goes in the room there is for it. Saved as numbers too.
enum class LogoPlace : std::uint8_t { Usual, Left, Middle, Right, Picture }; // on the wide picture, once open
constexpr int kLogoPlaces = 5;
enum class LogoHeight : std::uint8_t { Near, Between, Far }; // from the row
constexpr int kLogoHeights = 3;
inline constexpr int kLeastLogo = 50, kMostLogo = 150; // %
struct LogoLook {
    LogoPlace place = LogoPlace::Usual;
    LogoHeight height = LogoHeight::Near;
    float size = 1.f;
};

namespace switchu::row {

inline constexpr float kWidth = 1280.f;
inline constexpr float kMargin = 64.f;
inline constexpr float kFloor = 592.f;  // over the button hints
inline constexpr float kGrow = 1.075f;  // a focused tile is drawn that larger (GlossyIcon)
inline constexpr float kGap = 14.f;
inline constexpr int kLeastSize = 60; // %, that the player can have the tiles
inline constexpr float kDrop = 36.f; // under the bar, of the row at the top
// The chosen one, opened to show its wide picture: its shape, and the widest it gets.
inline constexpr float kOpenShape = 16.f / 9.f;
inline constexpr float kOpenMost = 704.f;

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
    float size = 1.f;   // of the tiles and of the way between them, for the row to fit
    bool open = false;  // the chosen one opens, if it has a wide picture
    // That are seen: so many a side in the middle; at a side, one before the
    // chosen one, going out, and 2 * radius - 1 after it.
    int radius = 4;
    float top = 0.f;
    float level = 0.f; // where they are level
    float focusY = 0.f, sideY = 0.f; // middles, where they are not level
    float focusH = 0.f, sideH = 0.f; // of the tallest
    // Free for the logo, the name and the time played.
    float captionTop = 0.f, captionBottom = 0.f;

    constexpr int lead() const { return side ? radius - 1 : 0; } // the middle of those seen
    constexpr int ahead() const { return radius + lead(); }
};

// The tallest there can be, focused.
constexpr float tallest(RowShape shape) {
    const RowTile t = rowTile(shape);
    return (shape == RowShape::Mixed ? mixedTile(RowShape::CaseBand).height : t.height) * t.scaleFocus * kGrow;
}

// The shapes with room to grow to the sides: a wide one is there already.
constexpr bool opensOut(RowShape shape) { return !isShell(shape) && shape != RowShape::Wide; }

// `top`: from topOf(). `chosen`: the size the player wants.
constexpr Frame frameOf(RowPlace place, RowShape shape, float top, float chosen = 1.f, bool open = false) {
    const RowTile row = rowTile(shape);
    Frame f;
    f.side = sideOf(place);
    f.line = lineOf(place);
    f.top = top;
    const float full = tallest(shape), room = kFloor - top;
    f.size = place == RowPlace::Middle ? 1.f : std::min(1.f, (f.line ? std::min(340.f, room - 112.f) : room) / full);
    f.open = open && opensOut(shape);
    if (f.open) f.size = std::min(f.size, kOpenMost / (full * kOpenShape));
    f.size *= chosen;
    f.focusH = full * f.size;
    f.sideH = full / kGrow / row.scaleFocus * row.scaleNear * f.size;
    const float reach = f.side ? kWidth - kMargin - row.width * row.scaleFocus * f.size * 0.5f : kWidth * 0.5f;
    int seen = 1; // smaller they are as close together, and more fit
    while ((row.stepFocus + static_cast<float>(seen) * row.stepSide - row.width * row.scaleFar * 0.5f) * f.size < reach) ++seen;
    f.radius = std::max(4, f.side ? (seen + 2) / 2 : seen);
    if (f.line == 0) {
        f.focusY = (top + kFloor) * 0.5f;
        f.sideY = std::min(f.focusY + 100.f, kFloor + 40.f - f.sideH * 0.5f);
        f.captionTop = top;
        f.captionBottom = f.sideY - f.sideH * 0.525f - kGap; // turned, a little taller
    } else if (f.line > 0) {
        f.captionTop = top;
        f.captionBottom = kFloor - f.focusH - kGap;
        f.level = kFloor;
    } else {
        f.level = top + kDrop;
        f.captionTop = f.level + f.focusH + kGap;
        f.captionBottom = std::min(kFloor + kDrop, f.captionTop + 150.f);
    }
    return f;
}

// What the chosen one grows to each side when it opens.
constexpr float openBy(const Frame& f, const RowTile& tile) {
    return f.open ? std::max(0.f, (tile.height * kOpenShape - tile.width) * tile.scaleFocus * f.size * 0.5f) : 0.f;
}

// The middle of the chosen one, so wide at scale 1, and `opened` more a side.
constexpr float anchorOf(const Frame& f, const RowTile& tile, float opened = 0.f) {
    const float edge = kMargin + (tile.width * tile.scaleFocus * f.size * 0.5f + opened) * kGrow;
    return f.side > 0 ? edge : f.side < 0 ? kWidth - edge : kWidth * 0.5f;
}

struct Spot {
    float x, y, w, h; // from its corner
    float scale;
    float alpha;
};

// How much of the chosen one's look has a tile `d` games after it.
inline float focusOf(float d) {
    const float near = std::max(0.f, 1.f - std::abs(d));
    return near * near * (3.f - 2.f * near);
}

// A tile `d` games after the chosen one, whose middle is at `anchor`. `opened`:
// openBy() of it, if it opens; `push`: what those opened move it on.
inline Spot spotOf(const Frame& f, const RowTile& row, const RowTile& tile, float d, float anchor,
                   float opened = 0.f, float push = 0.f) {
    const float away = std::abs(d), focus = focusOf(d);
    Spot s{};
    s.scale = f.size * (away <= 1.f ? tile.scaleNear + (tile.scaleFocus - tile.scaleNear) * focus
                                    : tile.scaleNear + (tile.scaleFar - tile.scaleNear) * std::min(1.f, away - 1.f));
    // The one just left goes out by the edge.
    s.alpha = f.side && d < 0.f ? std::clamp(1.f + d * 1.6f, 0.f, 1.f) : 1.f;
    s.w = tile.width * s.scale + opened * 2.f * focus;
    s.h = tile.height * s.scale;
    const float way = (std::min(away, 1.f) * row.stepFocus + std::max(0.f, away - 1.f) * row.stepSide) * f.size;
    const float middle = anchor + (f.side < 0 ? -1.f : 1.f) * ((d < 0.f ? -way : way) + push);
    const float half = s.h * 0.5f * (1.f + (kGrow - 1.f) * focus);
    const float y = f.line > 0 ? f.level - half : f.line < 0 ? f.level + half
        : f.sideY + (f.focusY - f.sideY) * focus;
    s.x = middle - s.w * 0.5f;
    s.y = y - s.h * 0.5f;
    return s;
}

// From where to where there is nothing beside the row, for what is said of the game.
struct Span { float left, right; };
constexpr Span spanOf(const Frame& f, float anchor) {
    Span s{kMargin, kWidth - kMargin};
    constexpr float kBeside = 28.f;
    if (f.line == 0 && f.side > 0) s.left = anchor * 2.f - kMargin + kBeside; // beside the chosen one, over the others
    if (f.line == 0 && f.side < 0) s.right = anchor * 2.f - kWidth + kMargin - kBeside;
    return s;
}

struct LogoSpot {
    float x, y, w, h;
    float alignX, alignY; // against which of its edges, from 0 to 1
};
inline constexpr float kLogoW = 480.f, kLogoH = 124.f; // at 100 %
inline constexpr float kLogoLeastH = 64.f;

// The way there is for it, however large it is, when the player wants it off its place.
constexpr float liftOf(const LogoLook& look, float room) {
    return look.height == LogoHeight::Near ? 0.f : std::min(40.f, room * 0.2f);
}

// Of a row that is not in the middle. `line`: the height of the one under it.
constexpr LogoSpot logoOf(const Frame& f, const Span& span, const LogoLook& look, float line) {
    const float room = f.captionBottom - f.captionTop - line;
    LogoSpot s{};
    s.w = std::min(span.right - span.left, kLogoW * look.size);
    s.h = std::min(room - liftOf(look, room), kLogoH * look.size);
    s.alignX = look.place == LogoPlace::Left ? 0.f : look.place == LogoPlace::Middle ? 0.5f
        : look.place == LogoPlace::Right ? 1.f : f.side > 0 ? 0.f : f.side < 0 ? 1.f : 0.5f;
    s.alignY = 1.f;
    s.x = span.left + (span.right - span.left - s.w) * s.alignX;
    const float low = f.captionBottom - line - s.h;
    const float far = static_cast<float>(look.height) * 0.5f;
    s.y = f.line < 0 ? f.captionTop + (low - f.captionTop) * far : low - (low - f.captionTop) * far;
    return s;
}

// The largest that is any larger there, in %.
constexpr int mostLogo(const Frame& f, const LogoLook& look, float line) {
    const float room = f.captionBottom - f.captionTop - line;
    const int fits = static_cast<int>((room - liftOf(look, room)) / kLogoH * 10.f) * 10;
    return std::clamp(fits, 100, kMostLogo);
}

// Of a row in the middle, to 100 %: over it, or at a side of a chosen one that
// `rises` among the others and takes that room. Its rect, as it is on the screen.
constexpr LogoSpot logoOfMiddle(RowShape shape, float size, bool rises, float x, float w, bool stripUnderBar,
                                const LogoLook& look) {
    const float top = stripUnderBar ? 180.f : 88.f;
    int side = look.place == LogoPlace::Left ? -1 : look.place == LogoPlace::Right ? 1
        : look.place == LogoPlace::Middle ? 0 : rises ? -1 : 0;
    LogoSpot s{370.f, stripUnderBar ? 180.f : 149.f, 540.f, stripUnderBar ? 120.f : 150.f, 0.5f, 0.5f};
    if (rises && side == 0) {
        const float over = 346.f - tallest(shape) * size * 0.5f - 12.f - top; // IconGrid::dynamicIconRect
        if (over < kLogoLeastH) side = -1;
        else s = {370.f, top, 540.f, over, 0.5f, 0.5f};
    }
    if (rises && side != 0) {
        s.y = top;
        s.h = stripUnderBar ? 160.f : 220.f;
        s.w = std::max(40.f, (side < 0 ? x : kWidth - x - w) - 18.f - 28.f);
        s.x = side < 0 ? 28.f : kWidth - 28.f - s.w;
    } else if (side != 0) {
        s.alignX = side < 0 ? 0.f : 1.f;
        s.x = side < 0 ? kMargin : kWidth - kMargin - s.w;
    }
    const float k = std::min(1.f, look.size), room = s.y + s.h - top;
    const float h = std::min(s.h * k, room - liftOf(look, room)), far = static_cast<float>(look.height) * 0.5f;
    const float low = s.y + (s.h - h) * (rises && side != 0 ? 0.5f : 1.f); // beside, the covers are lower
    s.x += s.w * (1.f - k) * s.alignX;
    s.w *= k;
    s.y = low - (low - top) * far;
    s.h = h;
    s.alignY *= 1.f - far;
    return s;
}
constexpr bool logoFitsOver(RowShape shape, float size, bool stripUnderBar) {
    return logoOfMiddle(shape, size, true, 0.f, 0.f, stripUnderBar, {LogoPlace::Middle}).x > 28.f;
}

// The ones to have ready are `radius` a side of the one so many after the chosen
// one: as many as in the middle, but those that are seen, and always one before.
constexpr int shiftOf(int radius, int lead) { return std::clamp(radius - 1, 0, std::max(0, lead)); }

} // namespace switchu::row
