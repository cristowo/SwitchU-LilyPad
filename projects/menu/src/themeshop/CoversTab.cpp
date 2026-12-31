#include "ThemeShopTabBuilders.hpp"
#include "settings/ShellRows.hpp"
#include "settings/tabs/TabBuilders.hpp"
#include "widgets/FolderPalette.hpp"
#include "widgets/FolderStyleDraw.hpp"
#include "widgets/GlossyIcon.hpp"
#include "widgets/RowCaption.hpp"
#include "widgets/ThemeTone.hpp"

#include <nxui/core/I18n.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace {
constexpr float kLogoShape = 2.4f; // of most of them

// The row as it is set up, for the pictures of it.
struct RowSetup {
    RowPlace place;
    RowShape shape;
    float size;
    bool opens, playTime, logos, sidesLow, noBorders, backgrounds;
    LogoLook logo;
    switchu::sidebar::StripSetup strip;
    bool onPicture() const { return logos && opens && logo.place == LogoPlace::Picture && switchu::row::opensOut(shape); }
    float line() const { return playTime ? RowCaption::kDetailH : 0.f; }
    bool stripUnderBar() const { return !switchu::sidebar::placeStrip(strip).inBar; }
};

// The bar at the top of HOME, with the side buttons where they would go.
template <class Box>
void drawTopBar(const Box& box, const switchu::sidebar::StripSetup& s, const nxui::Color& bar, const nxui::Color& strip) {
    namespace sb = switchu::sidebar;
    const auto place = sb::placeStrip(s);
    const float inner = place.barEdge + sb::kBarTile + place.barGap;
    for (const float x : {place.barEdge, inner, s.canvasW - inner - sb::kBarTile,
                          s.canvasW - place.barEdge - sb::kBarTile})
        box(x, sb::kBarMargin, sb::kBarTile, sb::kBarTile, bar);
    if (s.rotateButton)
        box(s.clockX(), sb::kBarMargin, sb::kBarTile, sb::kBarTile, bar);
    box(s.clockEnd() - sb::kBarClockW, sb::kBarMargin, sb::kBarClockW, sb::kBarTile, bar);
    for (int i = 0; i < s.left; ++i)
        box(place.leftX + i * (place.size + place.gap), place.y, place.size, place.size, strip);
    for (int i = 0; i < s.right; ++i)
        box(place.rightX + i * (place.size + place.gap), place.y, place.size, place.size, strip);
}

// Those seen of the row, from the farthest to the chosen one (0): each its place on
// a 1280x720 screen and how many it is after that one. Then, the logo or the name.
template <class Game, class Box>
void placeRow(const RowSetup& row, const Game& game, const Box& box, const nxui::Color& text) {
    using namespace switchu::row;
    const bool inside = row.onPicture(), over = row.logos && !inside;
    const Frame f = frameOf(row.place, row.shape, topOf(row.stripUnderBar()), row.size, row.opens);
    const RowTile t = rowTile(row.shape);
    const float open = openBy(f, t);
    const auto picture = [&](const nxui::Rect& me) { // on it
        box(me.x + me.width * 0.04f, me.y + me.height * 0.62f, me.width * 0.42f, me.height * 0.24f, text);
    };
    if (row.place == RowPlace::Middle) { // as IconGrid::dynamicIconRect
        const bool rises = isPosterRow(row.shape) || isShell(row.shape), low = over || row.sidesLow;
        const float sideY = low ? 446.f : 360.f, chosenY = rises || (row.sidesLow && !over) ? 346.f : sideY;
        for (int d = f.radius; d > 0; --d) {
            const float scale = (d == 1 ? t.scaleNear : t.scaleFar) * f.size, w = t.width * scale, h = t.height * scale;
            const float x = (t.stepFocus + static_cast<float>(d - 1) * t.stepSide) * f.size + open;
            for (const float side : {-1.f, 1.f})
                game(nxui::Rect{640.f + side * x - w * 0.5f, sideY - h * 0.5f, w, h}, side < 0.f ? -d : d);
        }
        const float w = t.width * t.scaleFocus * f.size + open * 2.f, h = t.height * t.scaleFocus * f.size;
        const nxui::Rect me{640.f - w * 0.5f, chosenY - h * 0.5f, w, h};
        game(me, 0);
        box(500.f, 628.f, 280.f, 44.f, text);
        if (inside) picture(me);
        if (!over) return;
        const auto s = logoOfMiddle(row.shape, f.size, rises, me.x, w, row.stripUnderBar(), row.logo);
        const float lw = std::min(s.w, s.h * kLogoShape), lh = lw / kLogoShape;
        box(s.x + (s.w - lw) * s.alignX, s.y + (s.h - lh) * s.alignY, lw, lh, text);
        return;
    }
    const float anchor = anchorOf(f, t, open);
    const auto at = [&](int d) {
        const Spot s = spotOf(f, t, t, static_cast<float>(d), anchor, d ? 0.f : open, d < 0 ? -open * kGrow : d ? open * kGrow : 0.f);
        return nxui::Rect{s.x, s.y, s.w, s.h};
    };
    for (int d = f.ahead(); d > 0; --d) {
        if (d <= f.radius && f.side == 0) game(at(-d), -d);
        game(at(d), d);
    }
    game(at(0), 0);
    const LogoSpot s = logoOf(f, spanOf(f, anchor), over ? row.logo : LogoLook{}, row.line());
    const float h = row.logos ? s.h : 44.f, w = row.logos ? std::min(s.w, h * kLogoShape) : 300.f; // or a name
    const float x = s.x + (s.w - w) * s.alignX, y = s.y + (s.h - h) * (f.line < 0 && !row.logos ? 0.f : 1.f);
    if (inside) picture(at(0));
    else box(x, y, w, h, text);
    if (row.playTime) box(x + (w - 200.f) * s.alignX, y + h + 14.f, 200.f, 18.f, text);
}

// Draws on a screen that wide, seen down to `height`, as large as it fits there.
template <class Draw>
void onScreen(nxui::Renderer& ren, const nxui::Rect& area, float width, float height, const nxui::Theme& theme,
              float opacity, const Draw& draw) {
    const float k = std::min(area.width / width, area.height / height);
    const nxui::Rect screen{area.center().x - width * 0.5f * k, area.center().y - height * 0.5f * k, width * k, height * k};
    ren.drawRoundedRect(screen, theme.panelBorder.withAlpha(0.16f * opacity), 22.f * k);
    ren.pushClipRect(screen);
    draw(screen, k, [&](float x, float y, float w, float h, const nxui::Color& color) {
        ren.drawRoundedRect({screen.x + x * k, screen.y + y * k, w * k, h * k}, color, std::min(22.f, h * 0.3f) * k);
    });
    ren.popClipRect();
}

// The whole screen, in greys.
void drawPlaceCard(nxui::Renderer& ren, const nxui::Rect& area, const RowSetup& row, bool on,
                   const nxui::Theme& theme, float opacity) {
    const auto grey = theme.textSecondary.withAlpha(0.26f * opacity);
    const auto text = theme.textSecondary.withAlpha(0.42f * opacity);
    const auto chosen = on ? theme.cursorNormal.withAlpha(0.9f * opacity) : theme.textSecondary.withAlpha(0.6f * opacity);
    onScreen(ren, area, 1280.f, 720.f, theme, opacity, [&](const nxui::Rect&, float, const auto& box) {
        placeRow(row, [&](const nxui::Rect& r, int d) { box(r.x, r.y, r.width, r.height, d ? grey : chosen); }, box, text);
    });
}

// All that the tab changes, at once: any games, with the colours they would have.
void drawRowPreview(nxui::Renderer& ren, const nxui::Rect& area, const RowSetup& row, int color,
                    const nxui::Theme& theme, float opacity) {
    const auto& s = row.strip;
    const auto bar = theme.textSecondary.withAlpha(0.3f * opacity);
    const auto text = theme.textPrimary.withAlpha(0.62f * opacity);
    const auto accent = theme.cursorNormal.withAlpha(0.9f * opacity);
    const auto art = [&](int d) { return switchu::folders::schematicGame(d + 8, opacity); };
    const auto behind = [&](const nxui::Rect& screen, float k) { // the chosen game's background
        if (!row.backgrounds) return;
        ren.drawRoundedRect(screen, art(0).withAlpha(0.3f * opacity), 22.f * k);
        ren.drawCircle({screen.x + screen.width * 0.8f, screen.y + screen.height * 0.3f}, 190.f * k, art(0).withAlpha(0.22f * opacity));
        ren.drawCircle({screen.x + screen.width * 0.16f, screen.y + screen.height * 0.72f}, 260.f * k, art(0).withAlpha(0.22f * opacity));
    };
    float chosenX = s.canvasW * 0.5f;
    if (const int side = s.portrait ? 0 : switchu::row::sideOf(row.place)) chosenX = side > 0 ? 0.f : 1280.f;
    const auto gamesOn = [&](const nxui::Rect& screen, float k) {
        return [&, screen, k](const nxui::Rect& r, int d) {
            const nxui::Rect at{screen.x + r.x * k, screen.y + r.y * k, r.width * k, r.height * k};
            if (isShell(row.shape)) {
                constexpr RowShape kSome[] = {RowShape::Cartridge, RowShape::Nes, RowShape::Gb};
                const RowShape mine = row.shape != RowShape::Mixed ? row.shape : kSome[(d + 9) % 3];
                const nxui::Vec2 mid = at.center();
                const RowTile whole = rowTile(row.shape), own = row.shape == RowShape::Mixed ? mixedTile(mine) : whole;
                const float w = at.width * own.width / whole.width, h = at.height * own.height / whole.height;
                settings::shells::drawShell(ren, {mid.x - w * 0.5f, mid.y - h * 0.5f, w, h},
                    d == 0 ? 0.f : r.center().x > chosenX ? -kCartridgeTurn : kCartridgeTurn, mine,
                    GlossyIcon::shellColor(mine, switchu::tones::apply(color, static_cast<std::uint64_t>(d + 9)),
                                           switchu::folders::packCustomColor(art(d))), art(d), nullptr, opacity);
                return;
            }
            const float edge = row.noBorders ? 0.f : 10.f * k;
            if (edge > 0.f) ren.drawRoundedRect(at, theme.textSecondary.withAlpha((d ? 0.35f : 0.6f) * opacity), 22.f * k);
            ren.drawRoundedRect(at.shrunk(edge), art(d), (edge > 0.f ? 14.f : 22.f) * k);
        };
    };
    if (s.portrait) { // always in the middle, on one line, and the logo over it (WiiUMenuApp::syncSteamGridDbLogoArea)
        onScreen(ren, area, s.canvasW, 1280.f, theme, opacity, [&](const nxui::Rect& screen, float k, const auto& box) {
            const auto game = gamesOn(screen, k);
            const RowTile t = rowTile(row.shape);
            const auto f = switchu::row::frameOf(RowPlace::Middle, row.shape, 0.f, row.size);
            const float midY = row.logos ? 790.f : 640.f;
            behind(screen, k);
            drawTopBar(box, s, bar, accent);
            for (int d = 3; d >= 0; --d)
                for (const int way : {-d, d}) {
                    const float scale = (d == 0 ? t.scaleFocus : d == 1 ? t.scaleNear : t.scaleFar) * f.size;
                    const float x = d == 0 ? 0.f : (t.stepFocus + static_cast<float>(d - 1) * t.stepSide) * f.size;
                    const float w = t.width * scale, h = t.height * scale;
                    game(nxui::Rect{chosenX + (way < 0 ? -x : x) - w * 0.5f, midY - h * 0.5f, w, h}, way);
                    if (d == 0) break;
                }
            box(chosenX - 140.f, 1114.f, 280.f, 44.f, text);
            if (!row.logos) return;
            const float top = 166.f, room = std::min(300.f, midY - t.height * t.scaleFocus * f.size * 0.5f - 12.f - top);
            const float w = std::min(s.canvasW - 56.f, std::max(48.f, room) * kLogoShape), h = w / kLogoShape;
            box(chosenX - w * 0.5f, top + (std::max(48.f, room) - h) * 0.5f, w, h, text);
        });
        return;
    }
    onScreen(ren, area, 1280.f, 720.f, theme, opacity, [&](const nxui::Rect& screen, float k, const auto& box) {
        behind(screen, k);
        drawTopBar(box, s, bar, accent);
        placeRow(row, gamesOn(screen, k), box, text);
    });
}

// The one-row view with covers of that shape, all to the same scale, and its
// shells in the colour chosen for them.
void drawRowCard(nxui::Renderer& ren, const nxui::Rect& area, RowShape shape, int color, bool on,
                 const nxui::Theme& theme, float opacity) {
    const bool shells = isShell(shape);
    const RowTile t = rowTile(shape);
    // The tallest cover fits; shells come closer, only the first ones beside it.
    const float kW = shells ? std::max(800.f, (t.stepFocus + t.width * t.scaleNear * 0.5f) * 2.f + 24.f) : 1280.f;
    constexpr float kH = 470.f;
    const float k = std::min(area.width / kW, area.height / kH);
    const nxui::Vec2 mid = area.center();
    const auto grey = theme.textSecondary.withAlpha(0.26f * opacity);
    const auto focused = on ? theme.cursorNormal.withAlpha(0.9f * opacity)
                            : theme.textSecondary.withAlpha(0.6f * opacity);
    if (shells) {
        const auto shell = [&](int side) { // -1, 0 the focused one, 1
            const RowShape mine = shape != RowShape::Mixed ? shape
                : side < 0 ? RowShape::Gb : side > 0 ? RowShape::Nes : RowShape::Cartridge;
            const RowTile own = shape == RowShape::Mixed ? mixedTile(mine) : t;
            const float scale = side == 0 ? t.scaleFocus : t.scaleNear;
            const float w = own.width * scale * k, h = own.height * scale * k;
            const nxui::Rect body{mid.x + side * t.stepFocus * k - w * 0.5f, mid.y - h * 0.5f, w, h};
            const nxui::Color game = switchu::folders::schematicGame(side + 4, opacity);
            const bool fromCover = color == kShellCoverColor && !switchu::tones::s_on; // three games, to see it
            settings::shells::drawShell(ren, body, -side * kCartridgeTurn, mine,
                GlossyIcon::shellColor(mine, switchu::tones::apply(color, static_cast<std::uint64_t>(side + 2)),
                                       switchu::folders::packCustomColor(game)),
                fromCover ? game : side == 0 ? focused : grey, nullptr, opacity);
        };
        for (const int side : {-1, 1, 0}) shell(side);
        return;
    }
    const auto tile = [&](float x, float scale, const nxui::Color& ink) {
        const float half = t.width * scale * 0.5f, h = t.height * scale;
        const float left = std::max(x - half, -kW * 0.5f), right = std::min(x + half, kW * 0.5f);
        if (right > left)
            ren.drawRoundedRect({mid.x + left * k, mid.y - h * 0.5f * k, (right - left) * k, h * k},
                                ink, 22.f * k);
    };
    for (int i = 0; i < 4; ++i)
        for (const float side : {-1.f, 1.f})
            tile(side * (t.stepFocus + i * t.stepSide), i == 0 ? t.scaleNear : t.scaleFar, grey);
    tile(0.f, t.scaleFocus, focused);
}

// Where it goes if none is chosen, and those there are: over a tall one there may be no
// room, and only a chosen one that opens has a wide picture.
LogoPlace usualLogo(const RowSetup& row) {
    const int side = switchu::row::sideOf(row.place);
    if (row.place == RowPlace::Middle) return isPosterRow(row.shape) || isShell(row.shape) ? LogoPlace::Left : LogoPlace::Middle;
    return side > 0 ? LogoPlace::Left : side < 0 ? LogoPlace::Right : LogoPlace::Middle;
}
std::vector<LogoPlace> logoPlaces(const RowSetup& row) {
    std::vector<LogoPlace> places{LogoPlace::Left, LogoPlace::Middle, LogoPlace::Right};
    if (row.place == RowPlace::Middle && usualLogo(row) == LogoPlace::Left
        && !switchu::row::logoFitsOver(row.shape, switchu::row::frameOf(row.place, row.shape, 0.f, row.size, row.opens).size, row.stripUnderBar()))
        places.erase(places.begin() + 1);
    if (row.opens && switchu::row::opensOut(row.shape)) places.push_back(LogoPlace::Picture);
    return places;
}

std::vector<std::string> placeNames() { // as RowPlace has them
    auto& i18n = nxui::I18n::instance();
    return {i18n.tr("themeshop.options.row_place_middle", "In the middle"),
            i18n.tr("themeshop.options.row_place_left", "Lead"),
            i18n.tr("themeshop.options.row_place_left_bottom", "Cinema"),
            i18n.tr("themeshop.options.row_place_left_top", "Showcase"),
            i18n.tr("themeshop.options.row_place_right", "Mirror"),
            i18n.tr("themeshop.options.row_place_bottom", "Stage")};
}

// A saved one, in small: the cells of its grid; on the row its shell, a flat cover, or
// some when each game has its own, as on the shelves.
void drawLook(nxui::Renderer& ren, const nxui::Rect& area, const SavedLook& saved, const nxui::Theme& theme, float opacity) {
    const HomeLook& look = saved.look;
    if (saved.view == HomeView::Grid) {
        const float columns = static_cast<float>(look.gridColumns), rows = static_cast<float>(look.gridRows);
        constexpr float kGap = 0.22f; // of a cell
        const float cell = std::min(area.width / (columns + (columns - 1.f) * kGap), area.height / (rows + (rows - 1.f) * kGap));
        const float step = cell * (1.f + kGap), left = area.center().x - (step * columns - cell * kGap) * 0.5f,
                    top = area.center().y - (step * rows - cell * kGap) * 0.5f;
        for (int i = 0; i < look.gridColumns * look.gridRows; ++i)
            ren.drawRoundedRect({left + step * static_cast<float>(i % look.gridColumns),
                                 top + step * static_cast<float>(i / look.gridColumns), cell, cell},
                                i == 0 ? theme.cursorNormal.withAlpha(0.9f * opacity)
                                       : theme.textSecondary.withAlpha(0.4f * opacity), cell * 0.2f);
        return;
    }
    const RowShape shape = saved.view == HomeView::Cartridges ? RowShape::Mixed : look.rowShape;
    const int color = look.shellColors[static_cast<std::size_t>(shape)];
    if (shape == RowShape::Mixed) {
        drawRowCard(ren, area, shape, color, true, theme, opacity);
        return;
    }
    const RowTile t = rowTile(shape);
    const float k = std::min(area.width / t.width, area.height / t.height), w = t.width * k, h = t.height * k;
    const nxui::Rect body{area.center().x - w * 0.5f, area.center().y - h * 0.5f, w, h};
    const nxui::Color art = switchu::folders::schematicGame(4, opacity);
    if (isShell(shape))
        settings::shells::drawShell(ren, body, 0.f, shape,
            GlossyIcon::shellColor(shape, switchu::tones::apply(color, 2), switchu::folders::packCustomColor(art)), art, nullptr, opacity);
    else ren.drawRoundedRect(body, art, 22.f * k);
}

constexpr int kLeastSize = switchu::row::kLeastSize;
float sizeAmount(int size) { return static_cast<float>(size - kLeastSize) / static_cast<float>(100 - kLeastSize); }

// "One-row view · GBA cartridge · 80% · Cinema", "Grid · 5 × 3".
std::string describe(const SavedLook& saved) {
    auto& i18n = nxui::I18n::instance();
    const HomeLook& look = saved.look;
    const std::string dot = " \u00b7 ";
    const auto grid = [&](int columns, int rows) { return dot + std::to_string(columns) + " \u00d7 " + std::to_string(rows); };
    if (saved.view == HomeView::Grid) return i18n.tr("page_tools.view_grid", "Grid") + grid(look.gridColumns, look.gridRows);
    if (saved.view == HomeView::Cartridges)
        return i18n.tr("game.view_cartridges", "Shelf") + grid(look.cartridgeColumns, look.cartridgeRows);
    std::string text = i18n.tr("themeshop.options.row_section", "One-row view") + dot + settings::shells::shapeName(look.rowShape);
    if (const int size = look.sizeOfRow(); size < 100) text += dot + std::to_string(size) + "%";
    if (look.rowPlace != RowPlace::Middle) text += dot + placeNames()[static_cast<std::size_t>(look.rowPlace)];
    return text;
}
} // namespace

std::size_t themeshop::tabs::CoversTab::addLooks(ThemeShopScreen::Tab& t, ThemeShopScreen& screen) {
    using SettingItem = ThemeShopScreen::SettingItem;
    using ItemType = ThemeShopScreen::ItemType;
    auto& i18n = nxui::I18n::instance();
    settings::tabs::addSection(t, i18n.tr("looks.section", "Saved styles"));
    const std::size_t first = t.items.size();
    {
        SettingItem it;
        it.label = i18n.tr("looks.save", "Save the current one");
        it.type = ItemType::Action;
        it.buttonLabel = i18n.tr("button.save", "Save");
        it.onChange = [&screen](SettingItem&) { if (screen.m_lookSaveCb) screen.m_lookSaveCb(); };
        t.items.push_back(std::move(it));
    }
    for (int i = 0; i < static_cast<int>(AppConfig::kMaxLooks); ++i) { // those there are, shown (onUpdate)
        SettingItem it;
        it.type = ItemType::Action;
        it.picture = [&screen, i](nxui::Renderer& ren, const nxui::Rect& area, float opacity) {
            if (screen.m_theme && screen.m_looks && i < static_cast<int>(screen.m_looks->size()))
                drawLook(ren, area, (*screen.m_looks)[static_cast<std::size_t>(i)], *screen.m_theme, opacity);
        };
        it.onChange = [&screen, i](SettingItem&) { if (screen.m_lookUseCb) screen.m_lookUseCb(i); };
        it.secondaryButtonLabel = i18n.tr("button.clear_x", "\u00d7");
        it.onSecondary = [&screen, i](SettingItem&) { if (screen.m_lookDeleteCb) screen.m_lookDeleteCb(i); };
        t.items.push_back(std::move(it));
    }
    return first;
}

void themeshop::tabs::CoversTab::syncLooks(ThemeShopScreen::Tab& tab, ThemeShopScreen& screen, std::size_t first) {
    auto& i18n = nxui::I18n::instance();
    const bool shown = screen.m_tabIndex >= 0 && screen.m_tabIndex < static_cast<int>(screen.m_tabs.size())
        && &screen.m_tabs[static_cast<std::size_t>(screen.m_tabIndex)] == &tab;
    const int focused = shown ? screen.rawIndexFromFocusable(screen.m_contentIdx) : 0;
    const std::size_t looks = screen.m_looks ? screen.m_looks->size() : 0;
    const int inUse = screen.m_lookInUse ? screen.m_lookInUse() : -1;
    tab.items[first].description = looks < AppConfig::kMaxLooks
        ? i18n.tr("looks.save_desc", "The view with its layout, the order, the covers, the colors, the folders and the backgrounds.")
        : i18n.tr("looks.full", "8 at most: delete one, or save with the name of one to replace it.");
    for (std::size_t i = 0; i < AppConfig::kMaxLooks; ++i) {
        auto& row = tab.items[first + 1 + i];
        row.hidden = i >= looks;
        if (row.hidden) continue;
        const auto& saved = (*screen.m_looks)[i];
        row.label = saved.name;
        row.description = describe(saved);
        row.buttonLabel = static_cast<int>(i) == inUse ? i18n.tr("artwork.in_use", "In use") : i18n.tr("looks.use", "Use");
    }
    // One deleted hides its row: the focus goes to the one before when it was the last.
    if (!shown || screen.focusableCount() == 0) return;
    int at = -1;
    for (int i = 0; i <= focused; ++i)
        if (screen.itemFocusable(tab.items[static_cast<std::size_t>(i)])) ++at;
    if (at = std::max(at, 0); at != screen.m_contentIdx) {
        screen.m_contentIdx = at;
        screen.scrollToFocused();
    }
}

ThemeShopScreen::Tab themeshop::tabs::CoversTab::build(ThemeShopScreen& screen) {
    using Tab = ThemeShopScreen::Tab;
    using SettingItem = ThemeShopScreen::SettingItem;
    using ItemType = ThemeShopScreen::ItemType;
    namespace shells = settings::shells;
    auto& i18n = nxui::I18n::instance();

    Tab t;
    t.name = i18n.tr("themeshop.options.row_section", "One-row view");
    t.glyph = ThemeShopScreen::TabGlyph::RowView;

    const auto setup = [&screen]() {
        const bool behind = screen.m_steamGridDbEnabled && screen.m_steamGridDbHeroQuality != 0 && screen.m_rowBackgrounds;
        return RowSetup{screen.m_rowPlace, screen.m_rowShape, static_cast<float>(screen.sizeOfRow()) * 0.01f,
                        screen.m_rowOpens, screen.m_rowPlayTime,
                        screen.m_steamGridDbEnabled && screen.m_steamGridDbShowLogoInDynamicLine,
                        screen.m_rowSidesLow, screen.m_rowNoBorders, behind, screen.m_logoLook, screen.m_homeStrip};
    };
    t.drawPicture = [&screen, setup](nxui::Renderer& ren, const nxui::Rect& area, const nxui::Theme& theme, float opacity) {
        drawRowPreview(ren, area, setup(), screen.m_shellColors[static_cast<std::size_t>(screen.m_rowShape)], theme, opacity);
    };
    enum Group { Covers, Game, Logo, Icons };
    t.items.push_back(Tab::groupsRow({i18n.tr("page_tools.covers", "Covers"),
                                      i18n.tr("themeshop.options.row_group_game", "Chosen game"),
                                      i18n.tr("themeshop.options.row_group_logo", "Logo"),
                                      i18n.tr("themeshop.options.row_group_icons", "Icons")}));
    std::size_t grouped = 1;
    const auto group = [&t, &grouped](Group of) { // those added since
        for (; grouped < t.items.size(); ++grouped) t.items[grouped].group = of;
    };

    // Flat, or in a shell: two lists of pictures, one choice. Then one for the versions of each that has them.
    const std::size_t shapeIndex = t.items.size();
    std::vector<std::vector<RowShape>> rows{shells::listed(0, kFirstShell, RowShape::Square),
                                            shells::listed(kFirstShell, kRowShapes, RowShape::Square)};
    for (const auto family : kShapeFamilies) rows.emplace_back(family.begin(), family.end());
    const auto addShapes = [&](std::size_t row, int columns, std::string label, std::string description) {
        t.items.push_back(shells::shapeCards(std::move(label), std::move(description), rows[row], columns, screen.m_rowShape,
            [&screen, row](RowShape shape) {
                if (row < 2 && shape == listedShape(screen.m_rowShape)) return; // it keeps its version
                screen.m_rowShape = shape;
                if (screen.m_rowShapeCb) screen.m_rowShapeCb(shape);
            },
            [&screen, row](nxui::Renderer& ren, const nxui::Rect& area, RowShape shape, bool on,
                           const nxui::Theme& theme, float opacity) {
                if (row < 2 && shape == listedShape(screen.m_rowShape)) shape = screen.m_rowShape;
                drawRowCard(ren, area, shape, screen.m_shellColors[static_cast<std::size_t>(shape)], on, theme, opacity);
            }));
    };
    addShapes(0, kFirstShell, i18n.tr("themeshop.options.row_shape", "Cover shape"),
              i18n.tr("themeshop.options.row_shape_desc",
                      "A game without a cover of that shape shows its icon. Per game: hold L over each one."));
    addShapes(1, 4, i18n.tr("game.row_3d", "3D covers"),
              i18n.tr("game.row_3d_desc",
                      "Move them with the right stick."));
    for (std::size_t row = 2; row < rows.size(); ++row) {
        addShapes(row, static_cast<int>(rows[row].size()), i18n.tr("game.shape_version", "Version"),
                  isSwitchCard(rows[row].front())
                      ? i18n.tr("game.card_version_desc", "With the color band, the color you choose goes on it.") : "");
        for (std::size_t i = 0; i < rows[row].size(); ++i) t.items.back().options[i] = shells::versionName(rows[row][i]);
    }
    // Each shape keeps its own.
    ColorPalette::Request color;
    color.title = i18n.tr("game.shell_color", "Color of these covers");
    color.first = shells::shellColorChoices(false);
    color.set = [&screen](int value) {
        screen.m_shellColors[static_cast<std::size_t>(screen.m_rowShape)] = value;
        if (screen.m_shellColorsCb) screen.m_shellColorsCb(screen.m_shellColors);
    };
    color.preview = [&screen](nxui::Renderer& ren, const nxui::Rect& area, const nxui::Theme& theme, float opacity) {
        drawRowCard(ren, area, screen.m_rowShape, screen.m_shellColors[static_cast<std::size_t>(screen.m_rowShape)],
                    true, theme, opacity);
    };
    const auto syncColor = shells::addColorRow(t, screen,
        i18n.tr("game.shell_color_desc", "From the cover: each one takes the main color of its picture."), std::move(color),
        [&screen]() { return screen.m_shellColors[static_cast<std::size_t>(screen.m_rowShape)]; });

    const std::size_t sizeIndex = t.items.size();
    {
        SettingItem it;
        it.type = ItemType::Slider;
        it.sliderSteps = (100 - kLeastSize) / 5;
        it.floatVal = it.anim01 = sizeAmount(screen.sizeOfRow());
        it.onChange = [&screen](SettingItem& self) {
            screen.sizeOfRow() = kLeastSize + static_cast<int>(std::lround(self.floatVal * (100 - kLeastSize)));
            if (screen.m_rowSizeCb) screen.m_rowSizeCb(screen.sizeOfRow());
        };
        t.items.push_back(std::move(it));
    }

    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.row_no_borders", "Without borders");
        it.description = i18n.tr("themeshop.options.row_no_borders_desc", "The cover fills its whole tile.");
        it.type = ItemType::Toggle;
        it.boolVal = screen.m_rowNoBorders;
        it.anim01 = it.boolVal ? 1.f : 0.f;
        it.onChange = [&screen](SettingItem& self) {
            screen.m_rowNoBorders = self.boolVal;
            if (screen.m_rowNoBordersCb) screen.m_rowNoBordersCb(self.boolVal);
        };
        t.items.push_back(std::move(it));
    }
    group(Covers);

    const std::size_t placeIndex = t.items.size();
    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.row_place", "Position of the game");
        it.description = i18n.tr("themeshop.options.row_place_desc",
            "Where the chosen one goes, with its logo or its name. Held upright, always in the middle.");
        it.type = ItemType::Toggle;
        it.options = placeNames();
        it.checkGlyphs.resize(it.options.size()); // their pictures instead
        it.checkColumns = 3;
        it.extraHeight = 160.f * static_cast<float>(it.linesOfChecks());
        it.drawCard = [setup](nxui::Renderer& ren, const nxui::Rect& area, int index, bool on,
                                          const nxui::Theme& theme, float opacity) {
            RowSetup row = setup();
            row.place = static_cast<RowPlace>(index);
            drawPlaceCard(ren, area, row, on, theme, opacity);
        };
        it.onChange = [&screen](SettingItem& self) {
            const int index = std::countr_zero(static_cast<unsigned>(self.intVal));
            if (index >= kRowPlaces) return;
            screen.m_rowPlace = static_cast<RowPlace>(index);
            if (screen.m_rowPlaceCb) screen.m_rowPlaceCb(screen.m_rowPlace);
        };
        t.items.push_back(std::move(it));
    }

    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.row_opens", "Widen the chosen game");
        it.description = i18n.tr("themeshop.options.row_opens_desc",
            "It opens with its wide picture; a game without one stays as it is. Not held upright.");
        it.type = ItemType::Toggle;
        it.boolVal = screen.m_rowOpens;
        it.anim01 = it.boolVal ? 1.f : 0.f;
        it.onChange = [&screen](SettingItem& self) {
            screen.m_rowOpens = self.boolVal;
            if (screen.m_rowOpensCb) screen.m_rowOpensCb(self.boolVal);
        };
        t.items.push_back(std::move(it));
    }
    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.row_play_time", "Show the time played");
        it.description = i18n.tr("themeshop.options.row_play_time_desc", "With the name or the logo of the chosen game.");
        it.type = ItemType::Toggle;
        it.boolVal = screen.m_rowPlayTime;
        it.anim01 = it.boolVal ? 1.f : 0.f;
        it.onChange = [&screen](SettingItem& self) {
            screen.m_rowPlayTime = self.boolVal;
            if (screen.m_rowPlayTimeCb) screen.m_rowPlayTimeCb(self.boolVal);
        };
        t.items.push_back(std::move(it));
    }
    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.row_backgrounds", "Game backgrounds");
        it.type = ItemType::Toggle;
        it.boolVal = screen.m_rowBackgrounds;
        it.anim01 = it.boolVal ? 1.f : 0.f;
        it.onChange = [&screen](SettingItem& self) {
            screen.m_rowBackgrounds = self.boolVal;
            if (screen.m_steamGridDbViewFlagsCb)
                screen.m_steamGridDbViewFlagsCb(screen.m_steamGridDbShowInGrid, self.boolVal, screen.m_steamGridDbShowInFolders);
        };
        t.items.push_back(std::move(it));
    }
    {
        SettingItem low;
        low.type = ItemType::Toggle;
        low.label = i18n.tr("themeshop.options.sides_low", "Lower side covers");
        low.boolVal = screen.m_rowSidesLow;
        low.anim01 = low.boolVal ? 1.f : 0.f;
        low.onChange = [&screen](SettingItem& self) {
            screen.m_rowSidesLow = self.boolVal;
            if (screen.m_rowSidesLowCb) screen.m_rowSidesLowCb(self.boolVal);
        };
        t.items.push_back(std::move(low));
    }
    group(Game);

    const std::size_t logoIndex = t.items.size();
    {
        SettingItem logo;
        logo.type = ItemType::Toggle;
        logo.label = i18n.tr("settings.steamgriddb.show_logo_line",
                             "Show logo in single-row view");
        logo.description = i18n.tr("settings.steamgriddb.show_logo_line_desc",
            "Logo above the carousel.");
        logo.boolVal = screen.m_steamGridDbShowLogoInDynamicLine;
        logo.anim01 = logo.boolVal ? 1.f : 0.f;
        logo.enabled = screen.m_steamGridDbEnabled;
        logo.onChange = [&screen](SettingItem& self) {
            if (!screen.m_steamGridDbEnabled)
                return;
            screen.m_steamGridDbShowLogoInDynamicLine = self.boolVal;
            if (screen.m_steamGridDbLogoInLineCb)
                screen.m_steamGridDbLogoInLineCb(self.boolVal);
        };
        t.items.push_back(std::move(logo));
    }
    {
        SettingItem it; // those there are, in onUpdate
        it.label = i18n.tr("themeshop.options.logo_place", "Position of the logo");
        it.type = ItemType::Toggle;
        it.extraHeight = 130.f;
        it.checkGlyphs.resize(1); // their pictures instead
        it.drawCard = [setup](nxui::Renderer& ren, const nxui::Rect& area, int index, bool on,
                                          const nxui::Theme& theme, float opacity) {
            RowSetup row = setup();
            row.logos = true; // to see it while it is off
            const auto places = logoPlaces(row);
            if (index >= static_cast<int>(places.size())) return;
            row.logo.place = places[static_cast<std::size_t>(index)];
            drawPlaceCard(ren, area, row, on, theme, opacity);
        };
        it.onChange = [&screen, setup](SettingItem& self) {
            const RowSetup row = setup();
            const auto places = logoPlaces(row);
            const auto index = static_cast<std::size_t>(std::countr_zero(static_cast<unsigned>(self.intVal)));
            if (index >= places.size()) return;
            // The usual one of that view is not kept: in another it goes where it is usual there.
            screen.m_logoLook.place = places[index] == usualLogo(row) ? LogoPlace::Usual : places[index];
            if (screen.m_logoLookCb) screen.m_logoLookCb();
        };
        t.items.push_back(std::move(it));
    }
    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.logo_height", "Height of the logo");
        it.type = ItemType::Selector;
        it.options = {i18n.tr("themeshop.options.logo_near", "Next to the row"),
                      i18n.tr("themeshop.options.logo_between", "Halfway"),
                      i18n.tr("themeshop.options.logo_far", "Far from the row")};
        it.onChange = [&screen](SettingItem& self) {
            screen.m_logoLook.height = static_cast<LogoHeight>(std::clamp(self.intVal, 0, kLogoHeights - 1));
            if (screen.m_logoLookCb) screen.m_logoLookCb();
        };
        t.items.push_back(std::move(it));
    }
    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.logo_size", "Size of the logo");
        it.type = ItemType::Slider;
        it.onChange = [&screen](SettingItem& self) {
            const int size = kLeastLogo + 10 * static_cast<int>(std::lround(self.floatVal * static_cast<float>(self.sliderSteps)));
            screen.m_logoLook.size = static_cast<float>(size) * 0.01f;
            if (screen.m_logoLookCb) screen.m_logoLookCb();
        };
        t.items.push_back(std::move(it));
    }
    group(Logo);
    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.strip_row", "Side icons in the row view");
        it.description = i18n.tr("themeshop.options.strip_row_desc",
            "Held upright they always go under the bar: they do not fit in it.");
        it.type = ItemType::Selector;
        it.options = {i18n.tr("themeshop.options.strip_below", "Under the bar"),
                      i18n.tr("themeshop.options.strip_bar", "In the top bar")};
        it.intVal = static_cast<int>(screen.m_homeStrip.row);
        it.onChange = [&screen](SettingItem& self) {
            screen.m_homeStrip.row = static_cast<switchu::sidebar::StripRow>(std::clamp(self.intVal, 0, 1));
            if (screen.m_homeStripCb) screen.m_homeStripCb(screen.m_homeStrip);
        };
        t.items.push_back(std::move(it));
    }
    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.strip_align", "Side icons alignment");
        it.type = ItemType::Selector;
        it.options = {i18n.tr("themeshop.options.strip_edges", "To the edges"),
                      i18n.tr("themeshop.options.strip_middle", "Centred"),
                      i18n.tr("themeshop.options.strip_center", "To the centre")};
        it.intVal = static_cast<int>(screen.m_homeStrip.align);
        it.onChange = [&screen](SettingItem& self) {
            screen.m_homeStrip.align = static_cast<switchu::sidebar::StripAlign>(std::clamp(self.intVal, 0, 2));
            if (screen.m_homeStripCb) screen.m_homeStripCb(screen.m_homeStrip);
        };
        t.items.push_back(std::move(it));
    }

    {
        SettingItem it;
        it.label = i18n.tr("themeshop.options.icon_contrast", "Adaptive icon contrast");
        it.description = i18n.tr(
            "themeshop.options.icon_contrast_desc",
            "In single-row with a hero, HOME icons match the interface.");
        it.type = ItemType::Toggle;
        it.boolVal = screen.m_iconContrastAdapt;
        it.anim01 = it.boolVal ? 1.f : 0.f;
        it.onChange = [&screen](SettingItem& self) {
            screen.m_iconContrastAdapt = self.boolVal;
            if (screen.m_iconContrastAdaptCb)
                screen.m_iconContrastAdaptCb(self.boolVal);
        };
        t.items.push_back(std::move(it));
    }

    group(Icons);

    t.onUpdate = [&screen, shapeIndex, rows, syncColor, sizeIndex, placeIndex, logoIndex, setup](Tab& tab, TabbedOverlayScreen&) {
        tab.pictureHeight = screen.m_homeStrip.portrait ? 320.f : 196.f; // of all of it, upright too
        for (std::size_t i = 0; i < rows.size(); ++i)
            shells::syncShapeCards(tab.items[shapeIndex + i], rows[i],
                                   i < 2 ? listedShape(screen.m_rowShape) : screen.m_rowShape);
        for (std::size_t i = 2; i < rows.size(); ++i)
            tab.items[shapeIndex + i].hidden = listedShape(rows[i].front()) != listedShape(screen.m_rowShape);
        syncColor(tab, !isShell(screen.m_rowShape)); // the flat ones have none
        tab.items[placeIndex].intVal = 1 << static_cast<int>(screen.m_rowPlace);
        auto& i18n = nxui::I18n::instance();
        auto& size = tab.items[sizeIndex]; // one for the flat ones, another for those in a shell
        const bool shell = isShell(screen.m_rowShape);
        size.label = shell ? i18n.tr("themeshop.options.shell_size", "Size of the cartridges")
                           : i18n.tr("themeshop.options.row_size", "Size of the covers");
        size.description = shell
            ? i18n.tr("themeshop.options.shell_size_desc", "Of the boxes and the discs too. Smaller, more of them fit.")
            : i18n.tr("themeshop.options.row_size_desc", "Smaller, more of them fit. The cartridges have their own.");
        size.floatVal = sizeAmount(screen.sizeOfRow());
        size.infoText = std::to_string(screen.sizeOfRow()) + "%";
        auto& opens = tab.items[placeIndex + 1];
        opens.hidden = !switchu::row::opensOut(screen.m_rowShape);
        opens.boolVal = screen.m_rowOpens;
        auto& bare = tab.items[sizeIndex + 1];
        bare.hidden = shell; // those have none
        bare.boolVal = screen.m_rowNoBorders;
        tab.items[placeIndex + 2].boolVal = screen.m_rowPlayTime;
        const auto artworkOff = [&i18n]() {
            return i18n.tr("settings.steamgriddb.show_logo_line_off", "First turn on the SteamGridDB artwork, in Artwork.");
        };
        auto& behind = tab.items[placeIndex + 3];
        behind.enabled = screen.m_steamGridDbEnabled && screen.m_steamGridDbHeroQuality != 0;
        behind.boolVal = screen.m_rowBackgrounds;
        behind.description = behind.enabled
            ? i18n.tr("themeshop.options.row_backgrounds_desc", "On: every game with a background shows it. Off: none does.")
            : !screen.m_steamGridDbEnabled ? artworkOff()
            : i18n.tr("themeshop.options.row_backgrounds_quality", "First choose a background quality, in Artwork.");
        auto& logo = tab.items[logoIndex];
        logo.enabled = screen.m_steamGridDbEnabled;
        logo.description = logo.enabled
            ? i18n.tr("settings.steamgriddb.show_logo_line_desc", "The game's logo, above the row.")
            : artworkOff();
        const RowSetup row = setup();
        auto& where = tab.items[logoIndex + 1];
        auto& height = tab.items[logoIndex + 2];
        auto& large = tab.items[logoIndex + 3];
        where.enabled = row.logos;
        height.enabled = large.enabled = row.logos && !row.onPicture();
        const std::string off = i18n.tr("themeshop.options.logo_off", "First turn on the logo, above.");
        {
            const auto places = logoPlaces(row);
            const auto names = std::array{std::string(), i18n.tr("themeshop.options.logo_left", "At the left"),
                                          i18n.tr("themeshop.options.logo_middle", "In the middle"),
                                          i18n.tr("themeshop.options.logo_right", "At the right"),
                                          i18n.tr("themeshop.options.logo_picture", "On the wide picture")};
            where.options.clear();
            for (const LogoPlace place : places) where.options.push_back(names[static_cast<std::size_t>(place)]);
            where.checkGlyphs.resize(places.size());
            where.actionButtonFocus = std::min(where.actionButtonFocus, where.checkCount() - 1);
            auto chosen = std::find(places.begin(), places.end(), row.logo.place);
            if (chosen == places.end()) chosen = std::find(places.begin(), places.end(), usualLogo(row));
            where.intVal = 1 << static_cast<int>(chosen - places.begin());
            where.description = !row.logos ? off : row.onPicture()
                ? i18n.tr("themeshop.options.logo_picture_desc", "A game without a wide picture has it where it usually goes.") : "";
            const auto f = switchu::row::frameOf(row.place, row.shape, switchu::row::topOf(row.stripUnderBar()), row.size, row.opens);
            const bool middle = row.place == RowPlace::Middle;
            const int most = middle ? 100 : switchu::row::mostLogo(f, row.logo, row.line());
            const int size = std::min(most, static_cast<int>(std::lround(row.logo.size * 100.f)));
            large.sliderSteps = (most - kLeastLogo) / 10;
            large.floatVal = static_cast<float>(size - kLeastLogo) / static_cast<float>(most - kLeastLogo);
            large.infoText = std::to_string(size) + "%";
            height.intVal = static_cast<int>(row.logo.height);
            large.description = height.enabled ? "" : row.logos
                ? i18n.tr("themeshop.options.logo_on_picture", "On the wide picture it is always the same.") : off;
            height.description = height.enabled
                ? i18n.tr("themeshop.options.logo_height_desc", "Held upright it is always at the top.") : large.description;
        }
        auto& low = tab.items[placeIndex + 4]; // the logo lowers them on its own
        low.hidden = screen.m_rowPlace != RowPlace::Middle; // each has them where they go
        low.enabled = !row.logos || row.onPicture();
        low.boolVal = screen.m_rowSidesLow || !low.enabled;
        low.description = low.enabled
            ? i18n.tr("themeshop.options.sides_low_desc", "The focused one stands out above the others.")
            : i18n.tr("themeshop.options.sides_low_logo", "Already so with the logo on.");
    };
    t.onUpdate(t, screen);

    return t;
}
