#include "ThemeShopTabBuilders.hpp"

#include <nxui/core/I18n.hpp>

#include "settings/SettingItemWidgets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace {

constexpr float kStepHeight = 40.f;

std::string formatCount(std::string pattern, int count) {
    if (const auto at = pattern.find("%d"); at != std::string::npos) pattern.replace(at, 2, std::to_string(count));
    return pattern;
}

// What each picture looks like.
enum class Shape { Tall, Wide, Square, Hero, Logo };
void drawShape(nxui::Renderer& ren, const nxui::Rect& area, Shape shape, const nxui::Theme& theme, float opacity) {
    const float aspect = shape == Shape::Tall ? 2.f / 3.f : shape == Shape::Square ? 1.f : shape == Shape::Wide ? 460.f / 215.f : 16.f / 9.f;
    const float h = std::min(area.height - 8.f, area.width / aspect), w = h * aspect;
    const nxui::Rect r{area.center().x - w * 0.5f, area.center().y - h * 0.5f, w, h};
    const nxui::Color color = theme.cursorNormal;
    const bool logo = shape == Shape::Logo; // (the background it goes on, dim)
    ren.drawRoundedRect(r, color.withAlpha((logo ? 0.10f : 0.26f) * opacity), 5.f);
    ren.drawRoundedRectOutline(r, color.withAlpha((logo ? 0.35f : 0.9f) * opacity), 5.f, 1.6f);
    if (logo) ren.drawRoundedRect({r.center().x - w * 0.3f, r.center().y - 5.f, w * 0.6f, 10.f}, color.withAlpha(0.95f * opacity), 5.f);
    if (shape == Shape::Hero) { // the line of a land, and its sun
        ren.drawCircle({r.x + w * 0.72f, r.y + h * 0.34f}, h * 0.13f, color.withAlpha(0.9f * opacity));
        ren.drawRoundedRect({r.x + 4.f, r.bottom() - h * 0.34f, w - 8.f, h * 0.34f - 4.f}, color.withAlpha(0.55f * opacity), 3.f);
    }
}

} // namespace

ThemeShopScreen::Tab themeshop::tabs::ArtworkTab::build(ThemeShopScreen& screen) {
    using ItemType = ThemeShopScreen::ItemType;
    using SettingItem = ThemeShopScreen::SettingItem;
    auto& i18n = nxui::I18n::instance();

    ThemeShopScreen::Tab tab;
    tab.name = i18n.tr("themeshop.tabs.backgrounds_covers", "Backgrounds and covers");
    tab.glyph = ThemeShopScreen::TabGlyph::SteamGridDb;

    enum Group { OnHome, Download };
    tab.pictureHeight = 0.f;
    tab.items.push_back(ThemeShopScreen::Tab::groupsRow({i18n.tr("settings.steamgriddb.on_home", "On HOME"),
                                                         i18n.tr("button.download", "Download")}));
    auto group = [&tab, grouped = std::size_t{1}](Group of) mutable { // those added since
        for (; grouped < tab.items.size(); ++grouped) tab.items[grouped].group = of;
    };
    const auto addSection = [&tab](std::string label) {
        SettingItem section;
        section.type = ItemType::Section;
        section.label = std::move(label);
        tab.items.push_back(std::move(section));
    };
    const std::size_t homeIndex = tab.items.size();
    const auto change = [&screen](int places) {
        screen.m_backgrounds = places;
        if (screen.m_backgroundsCb) screen.m_backgroundsCb(places);
    };
    SettingItem shown;
    shown.type = ItemType::Toggle;
    shown.label = i18n.tr("themeshop.options.backgrounds_show", "Show the backgrounds");
    shown.description = i18n.tr("themeshop.options.row_backgrounds_desc",
        "On: every game with a background shows it. Off: none does.");
    shown.boolVal = screen.m_backgrounds != 0;
    shown.anim01 = shown.boolVal ? 1.f : 0.f;
    // On again: where they were.
    shown.onChange = [&screen, change, last = kEveryBackground](SettingItem& self) mutable {
        if (!self.boolVal) last = screen.m_backgrounds;
        change(self.boolVal ? last : 0);
    };
    tab.items.push_back(std::move(shown));

    // The boxes are the bits of the config, in their order; with the last one unticked it is off.
    SettingItem where;
    where.type = ItemType::Toggle;
    where.label = i18n.tr("themeshop.options.backgrounds_where", "Where they are seen");
    const std::array<std::string, kBackgroundPlaces> places = {i18n.tr("page_tools.view_grid", "Grid"), i18n.tr("page_tools.view_row", "One row"),
                     i18n.tr("game.view_cartridges", "Shelf"), i18n.tr("themeshop.tabs.folders", "Folders")};
    where.options.assign(places.begin(), places.end());
    where.checkGlyphs = {0xE8F0, 0xE3F4, 0xE623, 0xE2C7}; // (the view button's)
    where.intVal = screen.m_backgrounds;
    where.onChange = [change](SettingItem& self) { change(self.intVal); };
    tab.items.push_back(std::move(where));

    SettingItem quality;
    quality.type = ItemType::Selector;
    quality.label = i18n.tr("settings.steamgriddb.hero_quality", "Hero backdrop quality");
    quality.options = {
        i18n.tr("settings.steamgriddb.hero_quality_low", "Low (320, 4×)"),
        i18n.tr("settings.steamgriddb.hero_quality_medium", "Medium (640, 2×)"),
        i18n.tr("settings.steamgriddb.hero_quality_high", "High (full 1280)")
    };
    quality.intVal = std::clamp(screen.m_steamGridDbHeroQuality, 1, 3) - 1;
    auto applyHeroQualityDesc = [](SettingItem& self) {
        auto& i18n = nxui::I18n::instance();
        if (self.intVal >= 2) {
            self.description = i18n.tr("settings.steamgriddb.hero_quality_high_warn",
                "High uses full-resolution heroes and can hurt HOME performance / hitching.");
            self.descriptionAlert = true;
        } else {
            self.description = i18n.tr("settings.steamgriddb.hero_quality_desc",
                "Adjust hero backdrop for quality/performance.");
            self.descriptionAlert = false;
        }
    };
    applyHeroQualityDesc(quality);
    quality.onChange = [&screen, applyHeroQualityDesc](SettingItem& self) {
        screen.m_steamGridDbHeroQuality = std::clamp(self.intVal, 0, 2) + 1;
        applyHeroQualityDesc(self);
        if (screen.m_steamGridDbHeroQualityCb)
            screen.m_steamGridDbHeroQualityCb(screen.m_steamGridDbHeroQuality);
    };
    tab.items.push_back(std::move(quality));

    SettingItem blur;
    blur.type = ItemType::Slider;
    blur.label = i18n.tr("settings.steamgriddb.hero_blur", "Hero backdrop blur");
    blur.description = i18n.tr("settings.steamgriddb.hero_blur_desc",
        "Adjust Hero blur (hides low quality well).");
    blur.sliderSteps = 10;
    blur.floatVal = std::clamp(screen.m_steamGridDbHeroBlur, 0, 10) / 10.f;
    blur.anim01 = blur.floatVal;
    // HOME's background in small: the panel covers the real one.
    blur.extraHeight = 150.f;
    blur.drawExtra = [&screen](nxui::Renderer& ren, const nxui::Rect& area,
                               const nxui::Theme& theme, float opacity) {
        const nxui::Texture* hero = screen.m_heroPreview ? screen.m_heroPreview() : nullptr;
        const float aspect = hero ? static_cast<float>(hero->width()) / static_cast<float>(hero->height())
                                  : 16.f / 9.f;
        const float w = std::min(area.width, area.height * aspect), h = w / aspect;
        const nxui::Rect box{area.x + (area.width - w) * 0.5f, area.y + (area.height - h) * 0.5f, w, h};
        if (hero) {
            ren.drawRoundedRect(box, theme.background.withAlpha(opacity), 12.f);
            ren.drawTextureRounded(hero, box, 12.f, nxui::Color::white().withAlpha(static_cast<float>(screen.m_opacityShown) * 0.01f * opacity));
        }
        else ren.drawRoundedRect(box, theme.textSecondary.withAlpha(0.14f * opacity), 12.f);
    };
    blur.onChange = [&screen](SettingItem& self) {
        screen.m_opacityShown = 100;
        screen.m_steamGridDbHeroBlur = std::clamp(
            static_cast<int>(std::lround(self.floatVal * 10.f)), 0, 10);
        if (screen.m_steamGridDbHeroBlurCb)
            screen.m_steamGridDbHeroBlurCb(screen.m_steamGridDbHeroBlur);
    };
    tab.items.push_back(std::move(blur));

    addSection(i18n.tr("themeshop.options.backgrounds_opacity", "Opacity of the background"));
    for (std::size_t i = 0; i < places.size(); ++i) { // in %, right under the preview
        SettingItem seen;
        seen.type = ItemType::Slider;
        seen.label = places[i];
        seen.floatVal = seen.anim01 = static_cast<float>(screen.m_backgroundOpacity[i]) * 0.01f;
        seen.onChange = [&screen, i](SettingItem& self) {
            const int value = std::clamp(static_cast<int>(std::lround(self.floatVal * 100.f)), kLeastOpacity, 100);
            self.floatVal = self.anim01 = static_cast<float>(value) * 0.01f;
            screen.m_backgroundOpacity[i] = screen.m_opacityShown = value;
            if (screen.m_backgroundOpacityCb) screen.m_backgroundOpacityCb(screen.m_backgroundOpacity);
        };
        tab.items.push_back(std::move(seen));
    }

    group(OnHome);

    const std::size_t getIndex = tab.items.size();
    SettingItem connect; // the first time, in the place of the download
    connect.type = ItemType::Action;
    connect.label = i18n.tr("settings.steamgriddb.connect", "Connect SteamGridDB");
    connect.description = i18n.tr("settings.steamgriddb.connect_desc", "Your pictures come from there. It is free, and done only once.");
    connect.buttonLabel = i18n.tr("settings.steamgriddb.connect_button", "Write the key");
    connect.extraHeight = 3.f * kStepHeight + 10.f;
    connect.drawExtra = [&screen, steps = std::array{
                             i18n.tr("settings.steamgriddb.connect_1", "On your phone, make an account at steamgriddb.com"),
                             i18n.tr("settings.steamgriddb.connect_2", "In Preferences > API, generate the key and copy it"),
                             i18n.tr("settings.steamgriddb.connect_3", "Write it here")}](
                            nxui::Renderer& ren, const nxui::Rect& area, const nxui::Theme& theme, float opacity) {
        if (!screen.m_smallFont) return;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const nxui::Vec2 dot{area.x + 14.f, area.y + kStepHeight * (static_cast<float>(i) + 0.5f)};
            const auto write = [&](const std::string& text, float x, bool middle, float scale, const nxui::Color& color) {
                const nxui::Vec2 size = screen.m_smallFont->measure(text) * scale;
                ren.drawText(text, {middle ? x - size.x * 0.5f : x, dot.y - size.y * 0.5f}, screen.m_smallFont,
                             color.withAlpha(opacity), scale);
            };
            ren.drawCircle(dot, 14.f, theme.cursorNormal.withAlpha(0.24f * opacity));
            write(std::to_string(i + 1), dot.x, true, 0.8f, theme.textPrimary);
            write(settings::widgets::fitTextToWidth(screen.m_smallFont, steps[i], 0.84f, area.width - 42.f), dot.x + 28.f, false,
                  0.84f, theme.textPrimary);
        }
    };
    const auto writeKey = [&screen](SettingItem&) {
        if (screen.m_steamGridDbApiKeyCb) screen.m_steamGridDbApiKeyCb();
    };
    connect.onChange = writeKey;
    tab.items.push_back(std::move(connect));

    SettingItem scan;
    scan.type = ItemType::Action;
    scan.buttonLabel = i18n.tr("button.download", "Download");
    scan.onChange = [&screen](SettingItem&) {
        auto& i18n = nxui::I18n::instance();
        const auto& wanted = screen.m_steamGridDbScan;
        if (screen.m_steamGridDbRunning)
            screen.requestToast(i18n.tr("settings.steamgriddb.already_running", "A scan is already running."));
        else if (!wanted.any())
            screen.requestToast(i18n.tr("settings.steamgriddb.scan_none", "Tick at least one kind of artwork."));
        else if (!wanted.all && screen.m_steamGridDbArt && steamgriddb::missingOf(wanted, *screen.m_steamGridDbArt) == 0)
            screen.requestToast(i18n.tr("settings.steamgriddb.missing_none", "Nothing is missing"));
        else if (screen.m_steamGridDbScrapeCb)
            screen.m_steamGridDbScrapeCb();
    };
    tab.items.push_back(std::move(scan));
    const std::size_t lostIndex = tab.items.size(); // (those not found, when there are some: onUpdate)

    addSection(i18n.tr("settings.steamgriddb.what", "What to download"));
    const std::size_t kindsIndex = tab.items.size();
    const auto changed = [&screen]() {
        if (screen.m_steamGridDbScanKindsCb) screen.m_steamGridDbScanKindsCb(screen.m_steamGridDbScan);
    };
    auto& wanted = screen.m_steamGridDbScan;
    // One of each shape, drawn before its name.
    const auto addKind = [&](Shape shape, std::string label, std::string where, bool on, std::function<void(bool)> tick) {
        SettingItem item;
        item.type = ItemType::Toggle;
        item.tick = true;
        item.label = std::move(label);
        item.description = std::move(where);
        item.boolVal = on;
        item.picture = [&screen, shape](nxui::Renderer& ren, const nxui::Rect& area, float opacity) {
            if (screen.m_theme) drawShape(ren, area, shape, *screen.m_theme, opacity);
        };
        item.onChange = [tick = std::move(tick), changed](SettingItem& self) {
            tick(self.boolVal);
            changed();
        };
        tab.items.push_back(std::move(item));
    };
    // Under it, which one goes there. `choose` takes its place in the list, or -1: none.
    const auto addWhich = [&](std::vector<std::string> names, int which, std::function<void(int)> choose) {
        SettingItem item;
        item.type = ItemType::Selector;
        item.indentLevel = SettingItem::kUnderTick;
        item.label = i18n.tr("settings.steamgriddb.which", "Picture to use");
        item.options = std::move(names);
        item.intVal = std::max(0, which);
        item.onChange = [choose = std::move(choose), changed](SettingItem& self) {
            choose(self.intVal);
            changed();
        };
        tab.items.push_back(std::move(item));
    };
    const std::string cover = i18n.tr("game.cover_label", "Cover");
    addKind(Shape::Tall, i18n.tr("game.cover_tall", "Vertical cover"),
            i18n.tr("settings.steamgriddb.where_tall", "In one row, and on tall tiles"), wanted.posters,
            [&wanted](bool on) { wanted.posters = on; });
    const auto chooseWide = [&wanted](int which) {
        wanted.wide = which == 0;
        wanted.heroTile = which == 1;
    };
    addKind(Shape::Wide, i18n.tr("game.cover_wide", "Wide cover"), i18n.tr("settings.steamgriddb.where_wide", "On wide tiles"),
            wanted.wide || wanted.heroTile,
            [chooseWide, &screen](bool on) { chooseWide(on ? screen.m_steamGridDbWhich[0] : -1); });
    screen.m_steamGridDbWhich = {wanted.heroTile && !wanted.wide ? 1 : 0, wanted.square && wanted.icon ? 2 : wanted.icon ? 1 : 0};
    addWhich({cover, i18n.tr("game.cover_hero", "Background with the logo")}, screen.m_steamGridDbWhich[0],
             [&screen, chooseWide](int which) { chooseWide(screen.m_steamGridDbWhich[0] = which); });
    const auto chooseSquare = [&wanted](int which) {
        wanted.square = which == 0 || which == 2;
        wanted.icon = which == 1 || which == 2;
    };
    addKind(Shape::Square, i18n.tr("game.cover_square", "Square cover"),
            i18n.tr("settings.steamgriddb.where_square", "On square tiles"), wanted.square || wanted.icon,
            [chooseSquare, &screen](bool on) { chooseSquare(on ? screen.m_steamGridDbWhich[1] : -1); });
    addWhich({cover, i18n.tr("settings.steamgriddb.kind_icon", "Icon"),
              i18n.tr("settings.steamgriddb.cover_or_icon", "Cover, or icon if none")}, screen.m_steamGridDbWhich[1],
             [&screen, chooseSquare](int which) { chooseSquare(screen.m_steamGridDbWhich[1] = which); });
    addKind(Shape::Hero, i18n.tr("settings.steamgriddb.kind_hero", "Background"),
            i18n.tr("settings.steamgriddb.where_hero", "Behind HOME, for the game you are on"), wanted.heroes,
            [&wanted](bool on) { wanted.heroes = on; });
    addKind(Shape::Logo, i18n.tr("settings.steamgriddb.kind_logo", "Logo"),
            i18n.tr("settings.steamgriddb.where_logo", "Over the game's background"), wanted.logos,
            [&wanted](bool on) { wanted.logos = on; });

    SettingItem all;
    all.type = ItemType::Selector;
    all.label = i18n.tr("settings.steamgriddb.has_one", "If the game already has a cover");
    all.description = i18n.tr("settings.steamgriddb.has_one_desc", "You keep yours either way.");
    all.options = {i18n.tr("settings.steamgriddb.has_keep", "Keep the one shown now"),
                   i18n.tr("settings.steamgriddb.has_change", "Show the one chosen here")};
    all.intVal = wanted.all;
    all.onChange = [&wanted, changed](SettingItem& self) {
        wanted.all = self.intVal == 1;
        changed();
    };
    tab.items.push_back(std::move(all));

    addSection(i18n.tr("settings.steamgriddb.storage_section", "Key and clean-up"));
    const std::size_t keyIndex = tab.items.size();
    SettingItem apiKey;
    apiKey.type = ItemType::Action;
    apiKey.label = i18n.tr("settings.steamgriddb.api_key", "API key");
    apiKey.buttonLabel = i18n.tr("button.configure", "Configure");
    apiKey.description = i18n.tr("settings.steamgriddb.api_key_set", "Configured (hidden)");
    apiKey.onChange = writeKey;
    tab.items.push_back(std::move(apiKey));

    SettingItem clearCaches;
    clearCaches.type = ItemType::Action;
    clearCaches.label = i18n.tr("settings.steamgriddb.clear_decode_caches",
                                "Rebuild image caches");
    clearCaches.buttonLabel = i18n.tr("button.clear", "Clear");
    clearCaches.description = i18n.tr("settings.steamgriddb.clear_decode_caches_desc",
        "Refresh cached previews; downloaded artwork is kept.");
    clearCaches.onChange = [&screen](SettingItem&) {
        if (screen.m_steamGridDbClearDecodeCachesCb)
            screen.m_steamGridDbClearDecodeCachesCb();
    };
    tab.items.push_back(std::move(clearCaches));

    SettingItem clearUnused;
    clearUnused.type = ItemType::Action;
    clearUnused.label = i18n.tr("settings.steamgriddb.clear_unused",
                                "Remove unused artwork");
    clearUnused.buttonLabel = i18n.tr("button.remove", "Remove");
    clearUnused.description = i18n.tr("settings.steamgriddb.clear_unused_desc",
        "Delete SteamGridDB folders for titles not in your library.");
    clearUnused.destructive = true;
    clearUnused.onChange = [&screen](SettingItem&) {
        if (screen.m_steamGridDbClearUnusedCb)
            screen.m_steamGridDbClearUnusedCb();
    };
    tab.items.push_back(std::move(clearUnused));

    SettingItem clearAll;
    clearAll.type = ItemType::Action;
    clearAll.label = i18n.tr("settings.steamgriddb.clear_all", "Delete every cover");
    clearAll.buttonLabel = i18n.tr("button.delete", "Delete");
    clearAll.description = i18n.tr("settings.steamgriddb.clear_all_desc",
        "Covers, backgrounds and logos of every game and folder. Asks first.");
    clearAll.destructive = true;
    clearAll.onChange = [&screen](SettingItem&) {
        if (screen.m_steamGridDbClearAllCb)
            screen.m_steamGridDbClearAllCb();
    };
    tab.items.push_back(std::move(clearAll));

    group(Download);

    tab.onUpdate = [&screen, homeIndex, getIndex, lostIndex, kindsIndex, keyIndex, lost = ThemeShopScreen::LostGames{},
                    counted = -1, countedFor = steamgriddb::ScrapeKinds{}](ThemeShopScreen::Tab& current, TabbedOverlayScreen&) mutable {
        auto& i18n = nxui::I18n::instance();
        // homeIndex: whether they show; then where, quality, blur, and the opacities with their title
        SettingItem* home = &current.items[homeIndex];
        home[0].boolVal = screen.m_backgrounds != 0;
        home[1].intVal = screen.m_backgrounds;
        home[1].checkColumns = screen.isPortraitCanvas() ? 2 : 4; // (upright, their names do not fit in one line)
        home[1].extraHeight = 54.f * static_cast<float>(home[1].linesOfChecks());
        home[2].enabled = home[3].enabled = screen.m_backgrounds != 0;
        home[4].hidden = screen.m_backgrounds == 0;
        for (int i = 0; i < kBackgroundPlaces; ++i) home[5 + i].hidden = !(screen.m_backgrounds & (1 << i));

        if (lost != screen.m_steamGridDbLost) {
            const auto at = current.items.begin() + static_cast<std::ptrdiff_t>(lostIndex);
            current.items.erase(at, at + static_cast<std::ptrdiff_t>(lost.empty() ? 0 : lost.size() + 1));
            lost = screen.m_steamGridDbLost;
            std::vector<SettingItem> rows(lost.empty() ? 0 : lost.size() + 1);
            for (std::size_t i = 0; i < rows.size(); ++i) {
                rows[i].group = Download;
                if (i == 0) {
                    rows[i].type = ItemType::Section;
                    rows[i].label = i18n.tr("settings.steamgriddb.lost", "Not found");
                    continue;
                }
                rows[i].type = ItemType::Action;
                rows[i].label = lost[i - 1].second;
                rows[i].description = i18n.tr("settings.steamgriddb.lost_desc", "Look for it by another name.");
                rows[i].buttonLabel = i18n.tr("button.search", "Search");
                rows[i].onChange = [&screen, id = lost[i - 1].first](SettingItem&) {
                    if (screen.m_steamGridDbFindLostCb) screen.m_steamGridDbFindLostCb(id);
                };
            }
            current.items.insert(current.items.begin() + static_cast<std::ptrdiff_t>(lostIndex),
                                 std::make_move_iterator(rows.begin()), std::make_move_iterator(rows.end()));
        }
        const std::size_t more = lost.empty() ? 0 : lost.size() + 1; // the rows under them are so many further down
        const auto& wanted = screen.m_steamGridDbScan;
        const bool wide = wanted.wide || wanted.heroTile, square = wanted.square || wanted.icon;
        current.items[getIndex].hidden = screen.m_steamGridDbHasApiKey;
        current.items[getIndex + 1].hidden = current.items[keyIndex + more].hidden = !screen.m_steamGridDbHasApiKey;
        // kindsIndex: vertical, wide, which one, square, which one, background, logo, if it has one
        SettingItem* kinds = &current.items[kindsIndex + more];
        kinds[2].hidden = !wide;
        kinds[4].hidden = !square;
        kinds[7].hidden = !wide && !square;

        if (counted == screen.m_steamGridDbArtVersion && countedFor == wanted) return;
        counted = screen.m_steamGridDbArtVersion;
        countedFor = wanted;
        const auto said = [&i18n](const char* key, const char* fallback, int count) {
            return formatCount(i18n.tr(key, fallback), count);
        };
        SettingItem& get = current.items[getIndex + 1];
        const auto& art = screen.m_steamGridDbArt;
        const int missing = art ? steamgriddb::missingOf(wanted, *art) : 0;
        get.label = !wanted.any() ? i18n.tr("settings.steamgriddb.tick_one", "Tick what you want to download")
            : !art ? i18n.tr("settings.steamgriddb.counting", "Counting what is missing...")
            : missing == 0 ? i18n.tr("settings.steamgriddb.missing_none", "Nothing is missing")
            : missing == 1 ? i18n.tr("settings.steamgriddb.missing_one", "1 picture is missing")
            : said("settings.steamgriddb.missing", "%d pictures are missing", missing);
        get.description = art ? said("settings.steamgriddb.missing_for", "For your %d games. Nothing you have is deleted.",
                                     static_cast<int>(art->size())) : std::string();
        // Each on its own, ticked or not.
        using Kinds = steamgriddb::ScrapeKinds;
        const bool hero = screen.m_steamGridDbWhich[0] == 1, all = wanted.all;
        const int which = screen.m_steamGridDbWhich[1];
        const Kinds none{.wide = false, .posters = false, .heroes = false, .logos = false, .all = all};
        Kinds alone[] = {none, none, none, none, none};
        alone[0].posters = true;
        (hero ? alone[1].heroTile : alone[1].wide) = true;
        alone[2].square = which != 1;
        alone[2].icon = which != 0;
        alone[3].heroes = true;
        alone[4].logos = true;
        constexpr int rowOf[] = {0, 1, 3, 5, 6};
        for (std::size_t i = 0; i < std::size(alone); ++i) {
            const int left = art ? steamgriddb::missingOf(alone[i], *art) : 0;
            kinds[rowOf[i]].infoText = !art ? std::string() : left == 0 ? i18n.tr("settings.steamgriddb.left_none", "Complete")
                : said("settings.steamgriddb.left", "%d missing", left);
        }
    };
    tab.onUpdate(tab, screen);

    return tab;
}
