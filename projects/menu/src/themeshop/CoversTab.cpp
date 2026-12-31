#include "ThemeShopTabBuilders.hpp"
#include "settings/ShellRows.hpp"
#include "settings/tabs/TabBuilders.hpp"
#include "widgets/FolderPalette.hpp"
#include "widgets/FolderStyleDraw.hpp"
#include "widgets/GlossyIcon.hpp"
#include "widgets/ThemeTone.hpp"

#include <nxui/core/I18n.hpp>
#include <algorithm>
#include <bit>
#include <cmath>

namespace {
// The games of the row where that place has them, and the room for the logo, as
// flat boxes on a 1280x720 screen of which only the first `shownH` are seen.
template <class Box>
void drawPlacedRow(const Box& box, RowPlace place, RowShape shape, float size, bool playTime, float top, float shownH,
                   const nxui::Color& others, const nxui::Color& chosen, const nxui::Color& text) {
    using namespace switchu::row;
    const Frame f = frameOf(place, shape, top, size);
    const RowTile tile = rowTile(shape);
    const float anchor = anchorOf(f, tile);
    const auto cut = [&](float x, float y, float w, float h, const nxui::Color& color) {
        const float left = std::max(x, 0.f), right = std::min(x + w, kWidth), bottom = std::min(y + h, shownH);
        if (right > left && bottom > y) box(left, y, right - left, bottom - y, color);
    };
    for (int d = f.side ? 1 : -4; d <= (f.side ? kAhead : 4); ++d) {
        if (d == 0) continue;
        const Spot s = spotOf(f, tile, tile, static_cast<float>(d), anchor);
        cut(s.x, s.y, s.w, s.h, others);
    }
    const Spot me = spotOf(f, tile, tile, 0.f, anchor);
    cut(me.x, me.y, me.w, me.h, chosen);
    float left = kMargin, right = kWidth - kMargin;
    if (f.line == 0) (f.side > 0 ? left : right) = f.side > 0 ? me.x + me.w + 46.f : me.x - 46.f;
    const float w = std::min(360.f, right - left);
    const float x = f.side > 0 ? left : f.side < 0 ? right - w : (left + right - w) * 0.5f;
    const float h = std::min(90.f, f.captionBottom - f.captionTop - 42.f);
    const float y = f.line < 0 ? f.captionTop + 8.f : f.captionBottom - 34.f - h;
    cut(x, y, w, h, text);
    if (playTime) cut(f.side > 0 ? x : f.side < 0 ? x + w * 0.4f : x + w * 0.2f, y + h + 14.f, w * 0.6f, 18.f, text);
}

// The whole screen, with the chosen game there.
void drawPlaceCard(nxui::Renderer& ren, const nxui::Rect& area, RowPlace place, RowShape shape, float size,
                   bool playTime, bool on, const nxui::Theme& theme, float opacity) {
    const float k = std::min(area.width / 1280.f, area.height / 720.f);
    const float ox = area.center().x - 640.f * k, oy = area.center().y - 360.f * k;
    const auto box = [&](float x, float y, float w, float h, const nxui::Color& color) {
        ren.drawRoundedRect({ox + x * k, oy + y * k, w * k, h * k}, color, std::min(22.f, h * 0.3f) * k);
    };
    const auto grey = theme.textSecondary.withAlpha(0.26f * opacity);
    const auto text = theme.textSecondary.withAlpha(0.42f * opacity);
    const auto chosen = on ? theme.cursorNormal.withAlpha(0.9f * opacity) : theme.textSecondary.withAlpha(0.6f * opacity);
    box(0.f, 0.f, 1280.f, 720.f, theme.panelBorder.withAlpha(0.16f * opacity));
    if (place != RowPlace::Middle) {
        drawPlacedRow(box, place, shape, size, playTime, switchu::row::topOf(false), 720.f, grey, chosen, text);
        return;
    }
    const RowTile t = rowTile(shape);
    const auto f = switchu::row::frameOf(place, shape, 0.f, size);
    for (int i = 0; i < 4; ++i) {
        const float scale = (i == 0 ? t.scaleNear : t.scaleFar) * f.size, w = t.width * scale, h = t.height * scale;
        const float x = 640.f + (t.stepFocus + static_cast<float>(i) * t.stepSide) * f.steps - w * 0.5f;
        const float shown = std::min(w, 1280.f - x);
        if (shown <= 0.f) break;
        box(x, 346.f - h * 0.5f, shown, h, grey);
        box(1280.f - x - shown, 346.f - h * 0.5f, shown, h, grey);
    }
    const float w = t.width * t.scaleFocus * f.size, h = t.height * t.scaleFocus * f.size;
    box(640.f - w * 0.5f, 346.f - h * 0.5f, w, h, chosen);
    box(500.f, 628.f, 280.f, 44.f, text);
}

// The top of HOME in small, with the side buttons where they would go.
void drawStripPreview(nxui::Renderer& ren, const nxui::Rect& area, const nxui::Theme& theme,
                      float opacity, const switchu::sidebar::StripSetup& s, RowShape shape,
                      RowPlace row, float size, bool playTime) {
    namespace sb = switchu::sidebar;
    constexpr float kShownH = 330.f; // down to the first half of the games
    const float k = std::min(area.width / s.canvasW, area.height / kShownH);
    const float ox = area.x + (area.width - s.canvasW * k) * 0.5f;
    const auto box = [&](float x, float y, float w, float h, const nxui::Color& color) {
        ren.drawRoundedRect({ox + x * k, area.y + y * k, w * k, h * k}, color, 14.f * k);
    };
    const auto grey = theme.textSecondary.withAlpha(0.38f * opacity);
    const auto tile = theme.textSecondary.withAlpha(0.16f * opacity);
    const auto accent = theme.cursorNormal.withAlpha(0.9f * opacity);
    box(0.f, 0.f, s.canvasW, kShownH, theme.panelBorder.withAlpha(0.16f * opacity));

    const auto place = sb::placeStrip(s);
    const float inner = place.barEdge + sb::kBarTile + place.barGap;
    for (const float x : {place.barEdge, inner, s.canvasW - inner - sb::kBarTile,
                          s.canvasW - place.barEdge - sb::kBarTile})
        box(x, sb::kBarMargin, sb::kBarTile, sb::kBarTile, grey);
    if (s.rotateButton)
        box(s.clockX(), sb::kBarMargin, sb::kBarTile, sb::kBarTile, grey);
    box(s.clockEnd() - sb::kBarClockW, sb::kBarMargin, sb::kBarClockW, sb::kBarTile, grey);

    const float mid = s.canvasW * 0.5f;
    // The games, cut by the edge of the preview.
    const RowTile game = rowTile(shape);
    const auto f = switchu::row::frameOf(RowPlace::Middle, shape, 0.f, size);
    const float focusW = game.width * game.scaleFocus * f.size, sideW = game.width * game.scaleNear * f.size;
    if (row != RowPlace::Middle && !s.portrait) {
        drawPlacedRow(box, row, shape, size, playTime, switchu::row::topOf(!place.inBar), kShownH, tile, tile, tile);
    } else {
        box(mid - focusW * 0.5f, 196.f, focusW, kShownH - 196.f, tile);
        for (float x = game.stepFocus * f.steps; x - sideW * 0.5f < mid; x += game.stepSide * f.steps) {
            const float left = x - sideW * 0.5f, shown = std::min(sideW, mid - left);
            box(mid + left, 222.f, shown, kShownH - 222.f, tile);
            box(mid - left - shown, 222.f, shown, kShownH - 222.f, tile);
        }
    }

    for (int i = 0; i < s.left; ++i)
        box(place.leftX + i * (place.size + place.gap), place.y, place.size, place.size, accent);
    for (int i = 0; i < s.right; ++i)
        box(place.rightX + i * (place.size + place.gap), place.y, place.size, place.size, accent);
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
    if (look.rowSize < 100 && look.rowShape != RowShape::Mixed) text += dot + std::to_string(look.rowSize) + "%";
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

    settings::tabs::addSection(t, i18n.tr("page_tools.covers", "Covers"));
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
        it.label = i18n.tr("themeshop.options.row_size", "Size of the covers");
        it.description = i18n.tr("themeshop.options.row_size_desc", "Smaller, more of them fit on the screen.");
        it.type = ItemType::Slider;
        it.sliderSteps = (100 - kLeastSize) / 5;
        it.floatVal = it.anim01 = sizeAmount(screen.m_rowSize);
        it.onChange = [&screen](SettingItem& self) {
            screen.m_rowSize = kLeastSize + static_cast<int>(std::lround(self.floatVal * (100 - kLeastSize)));
            if (screen.m_rowSizeCb) screen.m_rowSizeCb(screen.m_rowSize);
        };
        t.items.push_back(std::move(it));
    }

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
        it.drawCard = [&screen](nxui::Renderer& ren, const nxui::Rect& area, int index, bool on,
                                const nxui::Theme& theme, float opacity) {
            drawPlaceCard(ren, area, static_cast<RowPlace>(index), screen.m_rowShape,
                          static_cast<float>(screen.m_rowSize) * 0.01f, screen.m_rowPlayTime, on, theme, opacity);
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

    settings::tabs::addSection(t, i18n.tr("game.row_icons_section", "Logo and side icons"));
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
        it.extraHeight = 150.f;
        it.drawExtra = [&screen](nxui::Renderer& ren, const nxui::Rect& area,
                                 const nxui::Theme& theme, float opacity) {
            drawStripPreview(ren, area, theme, opacity, screen.m_homeStrip, screen.m_rowShape, screen.m_rowPlace,
                             static_cast<float>(screen.m_rowSize) * 0.01f, screen.m_rowPlayTime);
        };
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

    t.onUpdate = [&screen, shapeIndex, rows, syncColor, sizeIndex, placeIndex, logoIndex](Tab& tab, TabbedOverlayScreen&) {
        for (std::size_t i = 0; i < rows.size(); ++i)
            shells::syncShapeCards(tab.items[shapeIndex + i], rows[i],
                                   i < 2 ? listedShape(screen.m_rowShape) : screen.m_rowShape);
        for (std::size_t i = 2; i < rows.size(); ++i)
            tab.items[shapeIndex + i].hidden = listedShape(rows[i].front()) != listedShape(screen.m_rowShape);
        syncColor(tab, !isShell(screen.m_rowShape)); // the flat ones have none
        tab.items[placeIndex].intVal = 1 << static_cast<int>(screen.m_rowPlace);
        auto& i18n = nxui::I18n::instance();
        auto& size = tab.items[sizeIndex]; // each its own: they are as large as fits them all
        size.hidden = screen.m_rowShape == RowShape::Mixed;
        size.floatVal = sizeAmount(screen.m_rowSize);
        size.infoText = std::to_string(screen.m_rowSize) + "%";
        tab.items[placeIndex + 1].boolVal = screen.m_rowPlayTime;
        auto& logo = tab.items[logoIndex];
        logo.enabled = screen.m_steamGridDbEnabled;
        logo.description = logo.enabled
            ? i18n.tr("settings.steamgriddb.show_logo_line_desc", "The game's logo, above the row.")
            : i18n.tr("settings.steamgriddb.show_logo_line_off",
                      "First turn on the SteamGridDB artwork, in Artwork.");
        auto& low = tab.items[logoIndex + 1]; // the logo lowers them on its own
        low.hidden = screen.m_rowPlace != RowPlace::Middle; // each has them where they go
        low.enabled = !(logo.enabled && screen.m_steamGridDbShowLogoInDynamicLine);
        low.boolVal = screen.m_rowSidesLow || !low.enabled;
        low.description = low.enabled
            ? i18n.tr("themeshop.options.sides_low_desc", "The focused one stands out above the others.")
            : i18n.tr("themeshop.options.sides_low_logo", "Already so with the logo on.");
    };
    t.onUpdate(t, screen);

    return t;
}
