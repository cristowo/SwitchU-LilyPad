#include "Config.hpp"
#include "FolderStore.hpp"
#include "widgets/FolderPalette.hpp"
#include <nxui/core/ReadFile.hpp>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <mutex>
#include <system_error>

namespace {

static constexpr const char* kLegacyConfigPath = "sdmc:/config/SwitchU/config.json";
static constexpr const char* kLegacyBackupPath = "sdmc:/config/SwitchU/config.json.bak";
std::mutex g_configSaveMutex;

template <typename T>
void readJsonOpt(const nlohmann::json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it != j.end() && !it->is_null()) {
        try {
            out = it->get<T>();
        } catch (...) {
        }
    }
}

void readLook(const nlohmann::json& j, HomeLook& look) {
    int shape = static_cast<int>(look.rowShape);
    readJsonOpt(j, "rowShape", shape);
    look.rowShape = static_cast<RowShape>(std::clamp(shape, 0, kRowShapes - 1));
    readJsonOpt(j, "rowSize", look.rowSize);
    look.rowSize = std::clamp(look.rowSize, switchu::row::kLeastSize, 100);
    look.shellSize = look.rowShape == RowShape::Mixed ? 100 : look.rowSize; // it was one, that Mixed did not take
    readJsonOpt(j, "shellSize", look.shellSize);
    look.shellSize = std::clamp(look.shellSize, switchu::row::kLeastSize, 100);
    const auto color = [](int value, int least) {
        return value < 0 ? std::max(value, least) : switchu::folders::sanitizeColorIndex(value);
    };
    look.shellColors.fill(kShellOwnColor);
    readJsonOpt(j, "caseColor", look.shellColors[static_cast<std::size_t>(RowShape::Case)]); // it was the only one
    if (auto it = j.find("shellColors"); it != j.end() && it->is_array())
        for (std::size_t i = 0; i < look.shellColors.size() && i < it->size(); ++i)
            if ((*it)[i].is_number_integer()) look.shellColors[i] = (*it)[i].get<int>();
    for (int& value : look.shellColors) value = color(value, kShellCoverColor);
    const auto gameShell = [](int shell) {
        return shell >= static_cast<int>(RowShape::Cartridge) && shell < kRowShapes
            && shell != static_cast<int>(RowShape::Mixed);
    };
    int usual = static_cast<int>(RowShape::Cartridge);
    readJsonOpt(j, "usualShell", usual);
    look.usualShell = gameShell(usual) ? static_cast<RowShape>(usual) : RowShape::Cartridge;
    look.gameShells.clear();
    if (auto it = j.find("gameShells"); it != j.end() && it->is_object())
        for (const auto& [id, own] : it->items()) {
            if (!own.is_array() || own.size() != 2 || !own[0].is_number_integer() || !own[1].is_number_integer())
                continue;
            const int shell = own[0].get<int>();
            const std::uint64_t titleId = std::strtoull(id.c_str(), nullptr, 16);
            if (titleId != 0 && gameShell(shell))
                look.gameShells[titleId] = {static_cast<RowShape>(shell), color(own[1].get<int>(), kShellSameColor)};
        }
    look.boxInside.clear();
    int inBoxes = static_cast<int>(BoxInside::Cartridge);
    readJsonOpt(j, "usualInside", inBoxes);
    look.usualInside = inBoxes == static_cast<int>(BoxInside::Disc) ? BoxInside::Disc : BoxInside::Cartridge;
    if (auto it = j.find("boxInside"); it != j.end() && it->is_object())
        for (const auto& [id, inside] : it->items()) {
            const std::uint64_t titleId = std::strtoull(id.c_str(), nullptr, 16);
            const int what = inside.is_number_integer() ? inside.get<int>() : 0;
            if (titleId != 0 && (what == static_cast<int>(BoxInside::Disc) || what == static_cast<int>(BoxInside::Cartridge)))
                look.boxInside[titleId] = static_cast<BoxInside>(what);
        }
    std::erase_if(look.boxInside, [&look](const auto& own) { return own.second == look.usualInside; });
    int place = static_cast<int>(look.rowPlace);
    readJsonOpt(j, "rowPlace", place);
    look.rowPlace = place >= 0 && place < kRowPlaces ? static_cast<RowPlace>(place) : RowPlace::Middle;
    look.rowPlayTime = look.rowPlace != RowPlace::Middle; // there it was always said, before one could choose
    readJsonOpt(j, "rowPlayTime", look.rowPlayTime);
    readJsonOpt(j, "rowOpens", look.rowOpens);
    readJsonOpt(j, "rowNoBorders", look.rowNoBorders);
    readJsonOpt(j, "rowSidesLow", look.rowSidesLow);
    const auto number = [&j](const char* key, int& value, int least, int most) {
        readJsonOpt(j, key, value);
        value = std::clamp(value, least, most);
    };
    number("homeStripRow", look.homeStripRow, 0, 1);
    number("homeStripAlign", look.homeStripAlign, 0, 2);
    number("gridColumns", look.gridColumns, 1, 8);
    number("gridRows", look.gridRows, 1, 5);
    number("cartridgeColumns", look.cartridgeColumns, 1, 8);
    number("cartridgeRows", look.cartridgeRows, 1, 5);
    readJsonOpt(j, "themeColors", look.themeColors);
    readJsonOpt(j, "iconContrastAdapt", look.iconContrastAdapt);
    readJsonOpt(j, "steamGridDbShowLogoInDynamicLine", look.steamGridDbShowLogoInDynamicLine);
    look.backgrounds = kEveryBackground;
    if (j.contains("backgrounds")) {
        readJsonOpt(j, "backgrounds", look.backgrounds);
        look.backgrounds &= kEveryBackground;
    } else { // (2.4.0 and before) one switch for the grid and the shelf, another for the row, another for the folders
        bool slots = true, row = true, folders = true;
        readJsonOpt(j, "steamGridDbShowInGrid", slots);
        readJsonOpt(j, "steamGridDbShowInFolders", folders);
        if (j.contains("rowBackgrounds")) {
            readJsonOpt(j, "rowBackgrounds", row);
        } else { // and before, the row's had the logos too
            readJsonOpt(j, "steamGridDbShowInDynamicLine", row);
            look.steamGridDbShowLogoInDynamicLine = look.steamGridDbShowLogoInDynamicLine && row;
        }
        const auto drop = [&look](bool on, unsigned bits) { if (!on) look.backgrounds &= ~static_cast<int>(bits); };
        drop(slots, homeViewBit(HomeView::Grid) | homeViewBit(HomeView::Cartridges));
        drop(row, homeViewBit(HomeView::Row));
        drop(folders, kFolderBackground);
    }
    look.backgroundOpacity = kUsualOpacity;
    if (auto it = j.find("backgroundOpacity"); it != j.end() && it->is_array())
        for (std::size_t i = 0; i < look.backgroundOpacity.size() && i < it->size(); ++i)
            if ((*it)[i].is_number_integer()) look.backgroundOpacity[i] = std::clamp((*it)[i].get<int>(), kLeastOpacity, 100);
    int logo = static_cast<int>(look.logoPlace), height = static_cast<int>(look.logoHeight);
    number("logoPlace", logo, 0, kLogoPlaces - 1);
    number("logoHeight", height, 0, kLogoHeights - 1);
    number("logoSize", look.logoSize, kLeastLogo, kMostLogo);
    look.logoPlace = static_cast<LogoPlace>(logo);
    look.logoHeight = static_cast<LogoHeight>(height);
    readJsonOpt(j, "folderStyle", look.folderStyle); // (load() puts it in range: the old ones go first)
    readJsonOpt(j, "folderShowCover", look.folderShowCover);
    readJsonOpt(j, "folderCaseOpen", look.folderCaseOpen);
    number("folderCaseShell", look.folderCaseShell, 0, kFolderShells - 1);
    if (auto it = j.find("launchMotions"); it != j.end() && it->is_array())
        for (std::size_t i = 0; i < look.launchMotions.size() && i < it->size(); ++i) {
            // A list of them; up to 2.4, one alone, or Random for all.
            const auto& saved = (*it)[i];
            const auto ticked = [&saved](std::span<const LaunchMotion> of) {
                LaunchSet set = 0;
                for (const LaunchMotion each : of)
                    if (saved == static_cast<int>(each) || saved == static_cast<int>(LaunchMotion::Random)
                        || (saved.is_array() && std::find(saved.begin(), saved.end(), static_cast<int>(each)) != saved.end()))
                        set |= launchBit(each);
                return set;
            };
            if (const LaunchSet set = ticked(launchMotionsOf(static_cast<LaunchKind>(i)))) look.launchMotions[i] = set;
            if (saved.is_array()) look.launchMotions[i] |= ticked(kLogoMotions);
        }
    int close = static_cast<int>(look.launchClose);
    readJsonOpt(j, "launchClose", close);
    if (close >= 0 && close <= static_cast<int>(LaunchClose::Fade)) look.launchClose = static_cast<LaunchClose>(close);
}

void writeLook(nlohmann::json& j, const HomeLook& look) {
    j["rowShape"] = static_cast<int>(look.rowShape);
    j["rowSize"] = look.rowSize;
    j["shellSize"] = look.shellSize;
    j["shellColors"] = look.shellColors;
    j["usualShell"] = static_cast<int>(look.usualShell);
    {
        auto own = nlohmann::json::object();
        for (const auto& [id, shell] : look.gameShells) {
            char hex[17];
            std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(id));
            own[hex] = {static_cast<int>(shell.shell), shell.color};
        }
        j["gameShells"] = std::move(own);
    }
    j["usualInside"] = static_cast<int>(look.usualInside);
    {
        auto known = nlohmann::json::object();
        for (const auto& [id, inside] : look.boxInside) {
            char hex[17];
            std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(id));
            known[hex] = static_cast<int>(inside);
        }
        j["boxInside"] = std::move(known);
    }
    j["rowPlace"] = static_cast<int>(look.rowPlace);
    j["rowPlayTime"] = look.rowPlayTime;
    j["rowOpens"] = look.rowOpens;
    j["rowNoBorders"] = look.rowNoBorders;
    j["rowSidesLow"] = look.rowSidesLow;
    j["homeStripRow"] = look.homeStripRow;
    j["homeStripAlign"] = look.homeStripAlign;
    j["gridColumns"] = std::clamp(look.gridColumns, 1, 8);
    j["gridRows"] = std::clamp(look.gridRows, 1, 5);
    j["cartridgeColumns"] = std::clamp(look.cartridgeColumns, 1, 8);
    j["cartridgeRows"] = std::clamp(look.cartridgeRows, 1, 5);
    j["themeColors"] = look.themeColors;
    j["iconContrastAdapt"] = look.iconContrastAdapt;
    j["backgrounds"] = look.backgrounds;
    j["backgroundOpacity"] = look.backgroundOpacity;
    j["steamGridDbShowLogoInDynamicLine"] = look.steamGridDbShowLogoInDynamicLine;
    j["logoPlace"] = static_cast<int>(look.logoPlace);
    j["logoHeight"] = static_cast<int>(look.logoHeight);
    j["logoSize"] = look.logoSize;
    j["folderStyle"] = std::clamp(look.folderStyle, 0, switchu::folders::kFolderStyleCount - 1);
    j["folderShowCover"] = look.folderShowCover;
    j["folderCaseOpen"] = look.folderCaseOpen;
    j["folderCaseShell"] = look.folderCaseShell;
    j["launchMotions"] = nlohmann::json::array();
    for (std::size_t i = 0; i < look.launchMotions.size(); ++i) {
        auto ticked = nlohmann::json::array();
        for (const auto& of : {launchMotionsOf(static_cast<LaunchKind>(i)), std::span<const LaunchMotion>(kLogoMotions)})
            for (const LaunchMotion each : of)
                if (look.launchMotions[i] & launchBit(each)) ticked.push_back(static_cast<int>(each));
        j["launchMotions"].push_back(std::move(ticked));
    }
    j["launchClose"] = static_cast<int>(look.launchClose);
}

// The ids in one string: eight styles with a node for each of their cells would
// make reading this file, on every return to HOME, much slower.
std::string idsText(const std::vector<std::uint64_t>& ids) {
    std::string text;
    char hex[18];
    for (const auto id : ids) {
        std::snprintf(hex, sizeof(hex), "%llX ", static_cast<unsigned long long>(id));
        text += hex;
    }
    return text;
}

std::vector<std::uint64_t> readIds(const nlohmann::json& j, const char* key) {
    std::string text;
    readJsonOpt(j, key, text);
    std::vector<std::uint64_t> ids;
    const char* at = text.c_str();
    for (char* end = nullptr;; at = end) {
        const std::uint64_t id = std::strtoull(at, &end, 16);
        if (end == at) return ids;
        ids.push_back(id);
    }
}

SavedOrder readOrder(const nlohmann::json& j) {
    SavedOrder order;
    readJsonOpt(j, "sortMode", order.sortMode);
    order.sortMode = std::clamp(order.sortMode, 0, 2);
    order.row = readIds(j, "row");
    const auto grid = [&j](const char* key) -> std::optional<SavedOrder::Grid> {
        const auto at = j.find(key);
        if (at == j.end() || !at->is_object()) return std::nullopt;
        SavedOrder::Grid out{readIds(*at, "slots"), {}};
        if (const auto sizes = at->find("sizes"); sizes != at->end() && sizes->is_object())
            for (const auto& [id, size] : sizes->items())
                if (size.is_array() && size.size() == 2 && size[0].is_number_integer() && size[1].is_number_integer())
                    out.sizes[std::strtoull(id.c_str(), nullptr, 16)] = {size[0].get<int>(), size[1].get<int>()};
        if (out.slots.empty()) return std::nullopt;
        return out;
    };
    order.grid = grid("grid");
    order.shelves = grid("shelves");
    if (const auto groups = j.find("groups"); groups != j.end() && groups->is_object())
        for (const auto& [name, ids] : groups->items()) order.groups[name] = readIds(*groups, name.c_str());
    return order;
}

nlohmann::json writeOrder(const SavedOrder& order) {
    nlohmann::json j{{"sortMode", order.sortMode}, {"row", idsText(order.row)}};
    const auto grid = [&j](const char* key, const std::optional<SavedOrder::Grid>& from) {
        if (!from) return;
        auto sizes = nlohmann::json::object();
        for (const auto& [id, size] : from->sizes) {
            char hex[17];
            std::snprintf(hex, sizeof(hex), "%llX", static_cast<unsigned long long>(id));
            sizes[hex] = {size.first, size.second};
        }
        j[key] = {{"slots", idsText(from->slots)}, {"sizes", std::move(sizes)}};
    };
    grid("grid", order.grid);
    grid("shelves", order.shelves);
    j["groups"] = nlohmann::json::object();
    for (const auto& [name, ids] : order.groups) j["groups"][name] = idsText(ids);
    return j;
}

} // namespace

bool AppConfig::load() {
    // The previous copy is tried when the current one is missing or unreadable.
    // A crash used to cost the player every setting they had ever chosen --
    // including tutorialCompleted, which is why the tutorial greeted them again
    // after the theme crash. Losing the last change is acceptable; losing the
    // whole file is not. Legacy paths remain last so existing installations
    // migrate without taking precedence over the new settings file.
    nlohmann::json j;
    bool parsed = false;
    for (const char* path : {kConfigPath, kBackupPath,
                             kLegacyConfigPath, kLegacyBackupPath}) {
        auto f = nxui::openText(path);
        if (!f) continue;
        try {
            f >> j;
            parsed = true;
            break;
        } catch (...) {
            // Truncated or half-written: fall through to the backup.
        }
    }
    if (!parsed) return false;

    readJsonOpt(j, "musicEnabled", musicEnabled);
    readJsonOpt(j, "musicVolume", musicVolume);
    readJsonOpt(j, "musicSource", musicSource);
    musicSource = std::clamp(musicSource, 0, 2);
    readJsonOpt(j, "sfxVolume", sfxVolume);
    readJsonOpt(j, "vibrationVolume", vibrationVolume);
    readJsonOpt(j, "musicTrackIndex", musicTrackIndex);
    readJsonOpt(j, "musicTrackKey", musicTrackKey);
    readJsonOpt(j, "musicPositionSeconds", musicPositionSeconds);
    readJsonOpt(j, "musicResumePosition", musicResumePosition);
    readJsonOpt(j, "musicShuffle", musicShuffle);
    readJsonOpt(j, "musicRepeatMode", musicRepeatMode);
    musicPlaylistOrder.clear();
    if (auto it = j.find("musicPlaylistOrder"); it != j.end() && it->is_array()) {
        for (const auto& item : *it) {
            if (item.is_string())
                musicPlaylistOrder.push_back(item.get<std::string>());
        }
    }
    {
        std::string modeStr;
        readJsonOpt(j, "appLayoutMode", modeStr);
        if (modeStr == "dynamic_line" || modeStr == "line")
            appLayoutMode = AppLayoutMode::DynamicLine;
        else if (modeStr == "grid")
            appLayoutMode = AppLayoutMode::Grid;
    }
    {
        std::string orientStr;
        readJsonOpt(j, "homeOrientation", orientStr);
        if (!orientStr.empty())
            homeOrientation = homeOrientationFromString(orientStr);
    }
    readJsonOpt(j, "homeOrientationButton", homeOrientationButton);
    {
        int cycle = static_cast<int>(kHomeOrientationCycleAll);
        readJsonOpt(j, "homeOrientationCycle", cycle);
        homeOrientationCycle = sanitizeHomeOrientationCycle(
            static_cast<std::uint8_t>(std::clamp(cycle, 0, 15)),
            homeOrientation,
            homeOrientationButton);
    }
    readJsonOpt(j, "separatePortraitLayout", separatePortraitLayout);
    readJsonOpt(j, "actionHintStyle", actionHintStyle);
    readJsonOpt(j, "cursorMotionMode", cursorMotionMode);
    readJsonOpt(j, "pageTransitionMode", pageTransitionMode);
    readJsonOpt(j, "endlessScroll", endlessScroll);
    readJsonOpt(j, "uiLanguageOverride", uiLanguageOverride);
    readJsonOpt(j, "soundPreset", soundPreset);
    readJsonOpt(j, "defaultProfileEnabled", defaultProfileEnabled);
    readJsonOpt(j, "defaultProfileUid", defaultProfileUid);
    readJsonOpt(j, "lastUserUid", lastUserUid);
    for (auto [key, list] : {std::pair{"sidebarLeft", &sidebarLeft}, std::pair{"sidebarRight", &sidebarRight}}) {
        list->clear();
        if (auto it = j.find(key); it != j.end() && it->is_array())
            for (const auto& item : *it)
                if (item.is_string()) list->push_back(item.get<std::string>());
    }
    sidebarIcons.clear();
    if (auto it = j.find("sidebarIcons"); it != j.end() && it->is_object())
        for (const auto& [id, path] : it->items())
            if (path.is_string()) sidebarIcons[id] = path.get<std::string>();
    readJsonOpt(j, "hiddenViews", hiddenViews);
    hiddenViews = hiddenHomeViews(hiddenViews);
    hiddenApps.clear();
    if (auto it = j.find("hiddenApps"); it != j.end()) {
        const auto hide = [this](const std::string& id, unsigned views) {
            const std::uint64_t titleId = std::strtoull(id.c_str(), nullptr, 16);
            if (titleId != 0 && (views & kEveryHomeView) != 0) hiddenApps[titleId] = views & kEveryHomeView;
        };
        if (it->is_object()) {
            for (const auto& [id, views] : it->items())
                if (views.is_number_unsigned()) hide(id, views.get<unsigned>());
        } else if (it->is_array()) { // a list, when it was from all of them
            for (const auto& item : *it)
                if (item.is_string()) hide(item.get<std::string>(), kEveryHomeView);
        }
    }
    groups.clear();
    if (auto it = j.find("groups"); it != j.end() && it->is_array())
        for (const auto& item : *it) {
            if (groups.size() >= kMaxGroups) break;
            if (!item.is_object() || !item.contains("name") || !item["name"].is_string()) continue;
            Group group{item["name"].get<std::string>(), {}};
            if (group.name.empty()) continue;
            if (const auto icon = item.find("icon"); icon != item.end() && icon->is_number_unsigned()
                && icon->get<std::uint64_t>() >= 0xE000 && icon->get<std::uint64_t>() <= 0xF8FF)
                group.icon = icon->get<std::uint32_t>();
            if (const auto ids = item.find("titles"); ids != item.end() && ids->is_array())
                for (const auto& id : *ids)
                    if (id.is_string())
                        if (const std::uint64_t titleId = std::strtoull(id.get<std::string>().c_str(), nullptr, 16);
                            titleId != 0 && !group.has(titleId))
                            group.titles.push_back(titleId);
            groups.push_back(std::move(group));
        }
    readJsonOpt(j, "tutorialCompleted", tutorialCompleted);
    readJsonOpt(j, "clockUse12Hour", clockUse12Hour);
    readJsonOpt(j, "lockScreenEnabled", lockScreenEnabled);
    readJsonOpt(j, "lockSinglePress", lockSinglePress);
    if (j.contains("unlockAnimation")) {
        readJsonOpt(j, "unlockAnimation", unlockAnimation);
    } else {
        bool lockCascade = false; // the old on/off switch for the fall
        readJsonOpt(j, "lockCascade", lockCascade);
        unlockAnimation = lockCascade ? 1 : 0;
    }
    // Older settings had one switch for both sources.
    const auto sourcesOf = [&j](const char* key, const char* legacyKey, int& out) {
        bool legacy = false;
        readJsonOpt(j, legacyKey, legacy);
        out = legacy ? kMusicSourceAll : 0;
        readJsonOpt(j, key, out);
        out = std::clamp(out, 0, kMusicSourceAll);
    };
    sourcesOf("lockMusicSources", "lockMusic", lockMusicSources);
    readJsonOpt(j, "lockShapes", lockShapes);
    sourcesOf("screenOffMusicSources", "screenOffMusic", screenOffMusicSources);
    readJsonOpt(j, "musicKeepsAwake", musicKeepsAwake);
    readJsonOpt(j, "musicTimerSleeps", musicTimerSleeps);
    {
        int legacyStyle = 0; // the build before had one style for both
        readJsonOpt(j, "lockStyle", legacyStyle);
        lockAlbumSources = legacyStyle == 1 ? kMusicSourceAll : 0;
        readJsonOpt(j, "lockAlbumSources", lockAlbumSources);
        lockAlbumSources = std::clamp(lockAlbumSources, 0, kMusicSourceAll);
    }
    readJsonOpt(j, "lockMusicModel", lockMusicModel);
    lockMusicModel = std::clamp(lockMusicModel, 1, 3);
    readJsonOpt(j, "lockHiddenSources", lockHiddenSources);
    lockHiddenSources = std::clamp(lockHiddenSources, 0, kMusicSourceAll) & ~(lockMusicSources | lockAlbumSources);
    readJsonOpt(j, "musicChipSources", musicChipSources);
    readJsonOpt(j, "turntable3d", turntable3d);
    musicChipSources = std::clamp(musicChipSources, 0, kMusicSourceAll);
    // YouTube had Spotify's bit before it had its own: it keeps what it had.
    if (!j.contains("musicSourcesYouTube"))
        for (int* mask : {&lockMusicSources, &screenOffMusicSources, &lockAlbumSources, &musicChipSources})
            if (*mask & kMusicSourceSpotify) *mask |= kMusicSourceYouTube;
    readJsonOpt(j, "glassEffects", glassEffects);
    readJsonOpt(j, "lockPicturePath", lockPicturePath);
    readJsonOpt(j, "actionHintsVisible", actionHintsVisible);
    readJsonOpt(j, "lockHintsVisible", lockHintsVisible);
    readJsonOpt(j, "buttonLook", buttonLook);
    buttonLook = std::clamp(buttonLook, 0, 3);
    readJsonOpt(j, "showPageArrows", showPageArrows);
    readJsonOpt(j, "giftWrapNewInstalls", giftWrapNewInstalls);
    readJsonOpt(j, "webClockSyncEnabled", webClockSyncEnabled);
    readJsonOpt(j, "accessibilityEnabled", accessibilityEnabled);
    readJsonOpt(j, "accessibilitySpeakHints", accessibilitySpeakHints);
    readJsonOpt(j, "accessibilitySpeakContextEveryFocus", accessibilitySpeakContextEveryFocus);
    readJsonOpt(j, "accessibilitySpeakPosition", accessibilitySpeakPosition);
    readJsonOpt(j, "accessibilitySpeechRate", accessibilitySpeechRate);
    bool artwork = true; // one switch more, for all the backgrounds and the logos (2.4.0 and before)
    readJsonOpt(j, "steamGridDbEnabled", artwork);
    {
        // It was a SteamGridDB switch: posters or squares.
        bool posters = true;
        readJsonOpt(j, "steamGridDbShowPosterInDynamicLine", posters);
        int shape = posters && artwork ? 1 : 0;
        rowShape = shape ? RowShape::Tall : RowShape::Square;
        readLook(j, *this);
        myColors.clear();
        if (auto it = j.find("myColors"); it != j.end() && it->is_array())
            for (const auto& own : *it) {
                if (!own.is_number_integer() || myColors.size() >= 10) continue;
                const int value = own.get<int>();
                if (value < 0 || !switchu::folders::isCustomColor(value)) continue;
                const int clean = switchu::folders::sanitizeColorIndex(value);
                if (std::find(myColors.begin(), myColors.end(), clean) == myColors.end()) myColors.push_back(clean);
            }
        if (auto it = j.find("launchLast"); it != j.end() && it->is_array())
            for (std::size_t i = 0; i < launchLast.size() && i < it->size(); ++i)
                if ((*it)[i].is_number_integer())
                    launchLast[i] = static_cast<LaunchMotion>(std::clamp((*it)[i].get<int>(), 0, static_cast<int>(LaunchMotion::Into)));
        int close = static_cast<int>(launchLastClose);
        readJsonOpt(j, "launchLastClose", close);
        launchLastClose = static_cast<LaunchClose>(std::clamp(close, 0, static_cast<int>(LaunchClose::Fade)));
    }
    looks.clear();
    if (auto it = j.find("looks"); it != j.end() && it->is_array())
        for (const auto& one : *it) {
            if (!one.is_object() || looks.size() >= kMaxLooks) continue;
            SavedLook saved;
            saved.look.launchMotions = launchMotions; // (2.5.0 and before did not keep them)
            saved.look.launchClose = launchClose;
            readJsonOpt(one, "name", saved.name);
            if (saved.name.empty()) continue;
            readLook(one, saved.look);
            saved.look.folderStyle = std::clamp(saved.look.folderStyle, 0, switchu::folders::kFolderStyleCount - 1);
            int view = 0;
            readJsonOpt(one, "view", view);
            saved.view = static_cast<HomeView>(std::clamp(view, 0, 2));
            if (auto order = one.find("order"); order != one.end() && order->is_object()) saved.order = readOrder(*order);
            looks.push_back(std::move(saved));
        }
    readJsonOpt(j, "steamGridDbHeroQuality", steamGridDbHeroQuality);
    {
        int qualityScale = 0;
        readJsonOpt(j, "steamGridDbHeroQualityScale", qualityScale);
        if (qualityScale < 4) {
            // v1: 0 Standard, 1 Sharp → Medium / High.
            steamGridDbHeroQuality = (steamGridDbHeroQuality == 1) ? 3 : 2;
        }
        // (and the quality could be none)
        if (!j.contains("backgrounds") && (!artwork || steamGridDbHeroQuality == 0)) {
            const auto off = [artwork](HomeLook& look) {
                look.backgrounds = 0;
                look.steamGridDbShowLogoInDynamicLine = look.steamGridDbShowLogoInDynamicLine && artwork;
            };
            off(*this);
            for (auto& saved : looks) off(saved.look);
        }
        steamGridDbHeroQuality = steamGridDbHeroQuality == 0 ? 2 : std::clamp(steamGridDbHeroQuality, 1, 3);
    }
    if (auto it = j.find("steamGridDbHeroBlur"); it != j.end() && !it->is_null()) {
        try {
            if (it->is_boolean())
                steamGridDbHeroBlur = it->get<bool>() ? 6 : 0;
            else
                steamGridDbHeroBlur = it->get<int>();
        } catch (...) {
        }
    }
    {
        int blurSteps = 0;
        readJsonOpt(j, "steamGridDbHeroBlurSteps", blurSteps);
        if (blurSteps != 10) {
            static constexpr int kMap[] = {0, 3, 6, 10};
            steamGridDbHeroBlur = kMap[std::clamp(steamGridDbHeroBlur, 0, 3)];
        }
        steamGridDbHeroBlur = std::clamp(steamGridDbHeroBlur, 0, 10);
    }
    readJsonOpt(j, "steamGridDbScanHeroes", steamGridDbScanHeroes);
    readJsonOpt(j, "steamGridDbScanLogos", steamGridDbScanLogos);
    readJsonOpt(j, "steamGridDbScanPosters", steamGridDbScanPosters);
    readJsonOpt(j, "steamGridDbScanSquare", steamGridDbScanSquare);
    readJsonOpt(j, "steamGridDbScanWide", steamGridDbScanWide);
    readJsonOpt(j, "steamGridDbScanAll", steamGridDbScanAll);
    steamGridDbScanSquare = std::clamp(steamGridDbScanSquare, 0, 3);
    steamGridDbScanWide = std::clamp(steamGridDbScanWide, 0, 3);
    readJsonOpt(j, "steamGridDbApiKey", steamGridDbApiKey);
    readJsonOpt(j, "sortMode", sortMode);
    readJsonOpt(j, "sortLargeTiles", sortLargeTiles);
    readJsonOpt(j, "batterySaver", batterySaver);
    readJsonOpt(j, "saverPausesMusic", saverPausesMusic);
    readJsonOpt(j, "lockScreenEnabled", lockScreenEnabled);
    readJsonOpt(j, "themeIconPackOverride", themeIconPackOverride);
    readJsonOpt(j, "themeMusicOverride", themeMusicOverride);
    readJsonOpt(j, "themeMusicAddToPlaylist", themeMusicAddToPlaylist);
    readJsonOpt(j, "themeMusicPlayOnApply", themeMusicPlayOnApply);
    iconPackTints.clear();
    if (auto it = j.find("iconPackTints"); it != j.end() && it->is_object()) {
        for (auto& [packId, value] : it->items()) {
            if (!value.is_object() || packId.empty())
                continue;
            IconPackTint tint;
            readJsonOpt(value, "enabled", tint.enabled);
            readJsonOpt(value, "flatten", tint.flatten);
            readJsonOpt(value, "grayscale", tint.grayscale);
            readJsonOpt(value, "matchTheme", tint.matchTheme);
            readJsonOpt(value, "hue", tint.hue);
            readJsonOpt(value, "sat", tint.sat);
            readJsonOpt(value, "light", tint.light);
            readJsonOpt(value, "color", tint.color);
            tint.color = tint.color > 0 && switchu::folders::isCustomColor(tint.color)
                ? switchu::folders::sanitizeColorIndex(tint.color) : 0;
            if (tint.matchTheme)
                tint.enabled = true;
            tint.hue = std::clamp(tint.hue, 0.f, 1.f);
            tint.sat = std::clamp(tint.sat, 0.f, 1.f);
            tint.light = std::clamp(tint.light, 0.f, 1.f);
            // Legacy pack ids (grayscale/solid/tinted) → atmos.
            std::string id = packId;
            if (id == "tinted" || id == "grayscale" || id == "solid")
                id = "atmos";
            iconPackTints[id] = tint;
        }
    } else {
        bool legacyEnabled = false;
        float legacyHue = 0.5f, legacySat = 0.5f, legacyLight = 0.5f;
        readJsonOpt(j, "iconCustomTint", legacyEnabled);
        readJsonOpt(j, "iconTintHue", legacyHue);
        readJsonOpt(j, "iconTintSat", legacySat);
        readJsonOpt(j, "iconTintLight", legacyLight);
        if (legacyEnabled
            || std::fabs(legacyHue - 0.5f) > 0.0005f
            || std::fabs(legacySat - 0.5f) > 0.0005f
            || std::fabs(legacyLight - 0.5f) > 0.0005f) {
            IconPackTint tint;
            tint.enabled = legacyEnabled;
            tint.hue = std::clamp(legacyHue, 0.f, 1.f);
            tint.sat = std::clamp(legacySat, 0.f, 1.f);
            tint.light = std::clamp(legacyLight, 0.f, 1.f);
            std::string packId = "default";
            readJsonOpt(j, "iconPack", packId);
            if (packId.empty())
                packId = "default";
            iconPackTints[packId] = tint;
        }
    }
    readJsonOpt(j, "lastOpenedSequence", lastOpenedSequence);
    lastOpened.clear();
    if (auto it = j.find("lastOpened"); it != j.end() && it->is_object()) {
        for (auto& [key, value] : it->items()) {
            if (!value.is_number_unsigned()) continue;
            const auto titleId = std::strtoull(key.c_str(), nullptr, 16);
            if (titleId != 0)
                lastOpened.emplace_back(titleId, value.get<std::uint64_t>());
        }
    }
    readJsonOpt(j, "themePreset", themePreset);
    readJsonOpt(j, "iconPack", iconPack);
    if (iconPack.empty())
        iconPack = "default";
    else if (iconPack == "tinted" || iconPack == "grayscale" || iconPack == "solid")
        iconPack = "atmos";
    readJsonOpt(j, "autoThemeMode", autoThemeMode);
    readJsonOpt(j, "autoThemeRotation", autoThemeRotation);
    readJsonOpt(j, "autoThemeRotationHours", autoThemeRotationHours);
    readJsonOpt(j, "autoThemeRotationBag", autoThemeRotationBag);
    autoThemeRotationHours.resize(autoThemeRotation.size(), 0);
    readJsonOpt(j, "autoThemeDayPreset", autoThemeDayPreset);
    readJsonOpt(j, "autoThemeNightPreset", autoThemeNightPreset);
    readJsonOpt(j, "autoThemeDayStartHour", autoThemeDayStartHour);
    readJsonOpt(j, "autoThemeNightStartHour", autoThemeNightStartHour);
    readJsonOpt(j, "autoThemeGeoResolved", autoThemeGeoResolved);
    readJsonOpt(j, "autoThemeGeoLat", autoThemeGeoLat);
    readJsonOpt(j, "autoThemeGeoLon", autoThemeGeoLon);
    readJsonOpt(j, "autoThemeGeoCity", autoThemeGeoCity);
    const bool hasShowCoverKey = j.find("folderShowCover") != j.end();
    readJsonOpt(j, "folderDefaultView", folderDefaultView);
    folderDefaultView = std::clamp(folderDefaultView, 0, 3);

    if (musicVolume < 0.f) musicVolume = 0.f;
    if (musicVolume > 1.f) musicVolume = 1.f;
    if (sfxVolume   < 0.f) sfxVolume   = 0.f;
    if (sfxVolume   > 1.f) sfxVolume   = 1.f;
    if (!(vibrationVolume > 0.f && vibrationVolume <= 1.f)) vibrationVolume = 1.f; // on again must be felt
    if (actionHintStyle != "panel" && actionHintStyle != "capsules")
        actionHintStyle = "capsules";
    cursorMotionMode = std::clamp(cursorMotionMode, 0, 1);
    pageTransitionMode = std::clamp(pageTransitionMode, 0, 4);
    unlockAnimation = std::clamp(unlockAnimation, 0, 3);
    if (uiLanguageOverride.empty()) uiLanguageOverride = "auto";
    if (soundPreset.empty()) soundPreset = "wiiu";
    if (!defaultProfileEnabled) defaultProfileUid.clear();
    accessibilitySpeechRate = std::clamp(accessibilitySpeechRate, 120, 320);
    sortMode = std::clamp(sortMode, 0, 2);
    if (themePreset.empty()) themePreset = "Default Light";
    if (!hasShowCoverKey) {
        // Local 9-style table used while vetting Cover/Plate as separate styles.
        switch (folderStyle) {
            case 0: // Classic
            case 1: // Simple
                break;
            case 2: // Cover → Simple + cover
                folderStyle = switchu::folders::kFolderStyleSimple;
                folderShowCover = true;
                break;
            case 3: folderStyle = switchu::folders::kFolderStyleMinimal; break;
            case 4: folderStyle = switchu::folders::kFolderStyleTab; break;
            case 5: folderStyle = switchu::folders::kFolderStyleRing; break;
            case 6: folderStyle = switchu::folders::kFolderStyleManila; break;
            case 7: folderStyle = switchu::folders::kFolderStyleClassic; break; // Plate
            case 8: folderStyle = switchu::folders::kFolderStyleLabel; break;
            default:
                folderStyle = switchu::folders::kDefaultFolderStyle;
                break;
        }
    }
    folderStyle = std::clamp(folderStyle, 0, switchu::folders::kFolderStyleCount - 1);

    if (autoThemeMode != "off" && autoThemeMode != "manual" && autoThemeMode != "geo" &&
        autoThemeMode != "random" && autoThemeMode != "schedule")
        autoThemeMode = "off";
    autoThemeDayStartHour = std::clamp(autoThemeDayStartHour, 0, 23);
    autoThemeNightStartHour = std::clamp(autoThemeNightStartHour, 0, 23);
    if (autoThemeGeoLat < -90.0 || autoThemeGeoLat > 90.0
        || autoThemeGeoLon < -180.0 || autoThemeGeoLon > 180.0) {
        autoThemeGeoResolved = false;
        autoThemeGeoLat = 0.0;
        autoThemeGeoLon = 0.0;
        autoThemeGeoCity.clear();
    }

    return true;
}

bool writeFileSwapped(const char* path, const char* backup, const std::string& text) {
    // Written beside the real file and swapped in, never over it. Truncating
    // the live config and then dying mid-write is how a crash used to reset
    // every setting to its default: load() found a half-written file, failed to
    // parse it, and started from scratch. The staging file absorbs that risk.
    const std::string staging = std::string(path) + ".part";

    {
        std::ofstream f(staging, std::ios::trunc);
        if (!f.is_open()) return false;
        f << text;
        f.flush();
        if (!f.good()) {
            f.close();
            std::remove(staging.c_str());
            return false;
        }
    }

    // The outgoing copy becomes the backup rather than being deleted, so the
    // window in which neither file is complete costs nothing.
    std::remove(backup);
    std::rename(path, backup);   // absent on the very first save
    if (std::rename(staging.c_str(), path) != 0) {
        std::remove(staging.c_str());
        std::rename(backup, path);
        return false;
    }
    // No commit here: save() is submitted to the thread pool, so this ran on a
    // worker while the main thread was also writing. Committing an fs session
    // from two threads at once is its own hazard, and the author's build -
    // which does not corrupt - commits nowhere.
    return true;
}

bool AppConfig::save() const {
    // Settings closes are persisted by a worker while launch actions
    // can save on the UI thread. Both use the same staging filename, so those
    // writes must never overlap.
    const std::lock_guard<std::mutex> saveLock(g_configSaveMutex);
    std::error_code ec;
    std::filesystem::create_directory("sdmc:/config", ec);
    ec.clear();
    std::filesystem::create_directory(kConfigDir, ec);

    nlohmann::json j;
    j["musicEnabled"] = musicEnabled;
    j["musicVolume"] = musicVolume;
    j["musicSource"] = musicSource;
    j["sfxVolume"] = sfxVolume;
    j["vibrationVolume"] = vibrationVolume;
    j["musicTrackIndex"] = musicTrackIndex;
    j["musicTrackKey"] = musicTrackKey;
    j["musicPositionSeconds"] = musicPositionSeconds;
    j["musicResumePosition"] = musicResumePosition;
    j["musicShuffle"] = musicShuffle;
    j["musicRepeatMode"] = std::clamp(musicRepeatMode, 0, 2);
    j["musicPlaylistOrder"] = musicPlaylistOrder;
    j["appLayoutMode"] = (appLayoutMode == AppLayoutMode::DynamicLine) ? "dynamic_line" : "grid";
    j["homeOrientation"] = homeOrientationToString(homeOrientation);
    j["homeOrientationButton"] = homeOrientationButton;
    j["homeOrientationCycle"] = static_cast<int>(sanitizeHomeOrientationCycle(
        homeOrientationCycle, homeOrientation, homeOrientationButton));
    j["separatePortraitLayout"] = separatePortraitLayout;
    j["actionHintStyle"] = actionHintStyle == "panel" ? "panel" : "capsules";
    j["cursorMotionMode"] = std::clamp(cursorMotionMode, 0, 1);
    j["pageTransitionMode"] = std::clamp(pageTransitionMode, 0, 4);
    j["endlessScroll"] = endlessScroll;
    j["uiLanguageOverride"] = uiLanguageOverride;
    j["soundPreset"] = soundPreset;
    j["defaultProfileEnabled"] = defaultProfileEnabled;
    j["defaultProfileUid"] = defaultProfileEnabled ? defaultProfileUid : std::string();
    j["lastUserUid"] = lastUserUid;
    j["sidebarLeft"] = sidebarLeft;
    j["sidebarRight"] = sidebarRight;
    j["sidebarIcons"] = sidebarIcons;
    j["hiddenViews"] = hiddenViews;
    {
        auto hidden = nlohmann::json::object();
        for (const auto& [id, views] : hiddenApps) {
            char hex[17];
            std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(id));
            hidden[hex] = views;
        }
        j["hiddenApps"] = std::move(hidden);
    }
    j["groups"] = nlohmann::json::array();
    for (const auto& group : groups) {
        auto titles = nlohmann::json::array();
        for (const std::uint64_t id : group.titles) {
            char hex[17];
            std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(id));
            titles.push_back(hex);
        }
        j["groups"].push_back({{"name", group.name}, {"icon", group.icon}, {"titles", std::move(titles)}});
    }
    j["tutorialCompleted"] = tutorialCompleted;
    j["clockUse12Hour"] = clockUse12Hour;
    j["lockScreenEnabled"] = lockScreenEnabled;
    j["lockSinglePress"] = lockSinglePress;
    j["unlockAnimation"] = std::clamp(unlockAnimation, 0, 3);
    j["lockMusicSources"] = lockMusicSources;
    j["lockShapes"] = lockShapes;
    j["screenOffMusicSources"] = screenOffMusicSources;
    j["musicKeepsAwake"] = musicKeepsAwake;
    j["musicTimerSleeps"] = musicTimerSleeps;
    j["lockAlbumSources"] = lockAlbumSources;
    j["lockMusicModel"] = lockMusicModel;
    j["lockHiddenSources"] = lockHiddenSources;
    j["musicChipSources"] = musicChipSources;
    j["turntable3d"] = turntable3d;
    j["musicSourcesYouTube"] = true;
    j["glassEffects"] = glassEffects;
    j["lockPicturePath"] = lockPicturePath;
    j["actionHintsVisible"] = actionHintsVisible;
    j["lockHintsVisible"] = lockHintsVisible;
    j["buttonLook"] = buttonLook;
    j["showPageArrows"] = showPageArrows;
    j["giftWrapNewInstalls"] = giftWrapNewInstalls;
    j["webClockSyncEnabled"] = webClockSyncEnabled;
    j["accessibilityEnabled"] = accessibilityEnabled;
    j["accessibilitySpeakHints"] = accessibilitySpeakHints;
    j["accessibilitySpeakContextEveryFocus"] = accessibilitySpeakContextEveryFocus;
    j["accessibilitySpeakPosition"] = accessibilitySpeakPosition;
    j["accessibilitySpeechRate"] = std::clamp(accessibilitySpeechRate, 120, 320);
    writeLook(j, *this);
    j["looks"] = nlohmann::json::array();
    for (const auto& saved : looks) {
        nlohmann::json one{{"name", saved.name}, {"view", static_cast<int>(saved.view)}};
        writeLook(one, saved.look);
        if (saved.order) one["order"] = writeOrder(*saved.order);
        j["looks"].push_back(std::move(one));
    }
    j["myColors"] = myColors;
    j["launchLast"] = nlohmann::json::array();
    for (const LaunchMotion motion : launchLast) j["launchLast"].push_back(static_cast<int>(motion));
    j["launchLastClose"] = static_cast<int>(launchLastClose);
    j["steamGridDbHeroQuality"] = std::clamp(steamGridDbHeroQuality, 1, 3);
    j["steamGridDbHeroQualityScale"] = 4;
    j["steamGridDbHeroBlur"] = std::clamp(steamGridDbHeroBlur, 0, 10);
    j["steamGridDbHeroBlurSteps"] = 10;
    j["steamGridDbScanHeroes"] = steamGridDbScanHeroes;
    j["steamGridDbScanLogos"] = steamGridDbScanLogos;
    j["steamGridDbScanPosters"] = steamGridDbScanPosters;
    j["steamGridDbScanSquare"] = steamGridDbScanSquare;
    j["steamGridDbScanWide"] = steamGridDbScanWide;
    j["steamGridDbScanAll"] = steamGridDbScanAll;
    j["steamGridDbApiKey"] = steamGridDbApiKey;
    j["sortMode"] = std::clamp(sortMode, 0, 2);
    j["sortLargeTiles"] = sortLargeTiles;
    j["batterySaver"] = batterySaver;
    j["saverPausesMusic"] = saverPausesMusic;
    j["lockScreenEnabled"] = lockScreenEnabled;
    j["themeIconPackOverride"] = themeIconPackOverride;
    j["themeMusicOverride"] = themeMusicOverride;
    j["themeMusicAddToPlaylist"] = themeMusicAddToPlaylist;
    j["themeMusicPlayOnApply"] = themeMusicPlayOnApply;
    {
        nlohmann::json tints = nlohmann::json::object();
        for (const auto& [packId, tint] : iconPackTints) {
            if (packId.empty())
                continue;
            tints[packId] = {
                {"enabled", tint.enabled},
                {"flatten", tint.flatten},
                {"grayscale", tint.grayscale},
                {"matchTheme", tint.matchTheme},
                {"hue", std::clamp(tint.hue, 0.f, 1.f)},
                {"sat", std::clamp(tint.sat, 0.f, 1.f)},
                {"light", std::clamp(tint.light, 0.f, 1.f)},
                {"color", tint.color},
            };
        }
        j["iconPackTints"] = std::move(tints);
    }
    j["lastOpenedSequence"] = lastOpenedSequence;
    {
        nlohmann::json opened = nlohmann::json::object();
        char key[17];
        for (const auto& entry : lastOpened) {
            std::snprintf(key, sizeof(key), "%016llX",
                          static_cast<unsigned long long>(entry.first));
            opened[key] = entry.second;
        }
        j["lastOpened"] = std::move(opened);
    }
    j["themePreset"] = themePreset;
    j["iconPack"] = iconPack.empty() ? "default" : iconPack;
    j["autoThemeMode"] = (autoThemeMode == "manual" || autoThemeMode == "geo" ||
                          autoThemeMode == "random" || autoThemeMode == "schedule")
        ? autoThemeMode : "off";
    j["autoThemeRotation"] = autoThemeRotation;
    j["autoThemeRotationHours"] = autoThemeRotationHours;
    j["autoThemeRotationBag"] = autoThemeRotationBag;
    j["autoThemeDayPreset"] = autoThemeDayPreset;
    j["autoThemeNightPreset"] = autoThemeNightPreset;
    j["autoThemeDayStartHour"] = std::clamp(autoThemeDayStartHour, 0, 23);
    j["autoThemeNightStartHour"] = std::clamp(autoThemeNightStartHour, 0, 23);
    j["autoThemeGeoResolved"] = autoThemeGeoResolved;
    j["autoThemeGeoLat"] = autoThemeGeoLat;
    j["autoThemeGeoLon"] = autoThemeGeoLon;
    j["autoThemeGeoCity"] = autoThemeGeoCity;
    j["folderDefaultView"] = std::clamp(folderDefaultView, 0, 3);

    return writeFileSwapped(kConfigPath, kBackupPath, j.dump(2));
}
