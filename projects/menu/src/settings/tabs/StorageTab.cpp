#include "TabBuilders.hpp"
#include "core/DebugLog.hpp"
#include "core/PlayTimeText.hpp"
#include "core/SwitchFolders.hpp"
#include "widgets/MaterialIcon.hpp"
#include <nxui/core/I18n.hpp>
#include <nxui/core/Renderer.hpp>
#include <switch.h>
#ifdef SWITCHU_MENU
#include <switchu/control_cache.hpp>
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <fstream>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <fmt/format.h>

std::string formatBytes(uint64_t bytes) {
    if (bytes >= 1024ull * 1024ull * 1024ull) {
        double value = bytes / (1024.0 * 1024.0 * 1024.0);
        return fmt::format("{:.{}f} GB", value, value >= 99.95 ? 0 : value >= 9.995 ? 1 : 2);
    }
    if (bytes >= 1024ull * 1024ull) {
        double value = bytes / (1024.0 * 1024.0);
        return fmt::format("{:.1f} MB", value);
    }
    if (bytes >= 1024ull) {
        double value = bytes / 1024.0;
        return fmt::format("{:.1f} KB", value);
    }
    return fmt::format("{} B", bytes);
}

bool queryStorageSize(NcmStorageId storageId, uint64_t& total, uint64_t& freeSpace) {
#ifdef SWITCHU_HOMEBREW
    (void)storageId;
    total = 0;
    freeSpace = 0;
    return false;
#else
    s64 totalSize = 0;
    s64 freeSize  = 0;
    if (R_FAILED(nsGetStorageSize(storageId, &totalSize, &freeSize)))
        return false;
    if (totalSize < 0 || freeSize < 0)
        return false;
    total = static_cast<uint64_t>(totalSize);
    freeSpace = static_cast<uint64_t>(freeSize);
    return true;
#endif
}

namespace {

// What a title takes: the base, its updates and its DLC.
struct AppBytes {
    std::uint64_t sd = 0, internal = 0;
    std::uint64_t all() const { return sd + internal; }
};

AppBytes measureApplication(std::uint64_t titleId) {
    AppBytes bytes;
#ifndef SWITCHU_HOMEBREW
    NsApplicationOccupiedSize occ{};
    if (titleId == 0 || R_FAILED(nsCalculateApplicationOccupiedSize(titleId, &occ))) return bytes;
    // Four entities of {u8 storageId, pad[7], u64 app, u64 patch, u64 aoc}
    // (switchbrew), one for each storage.
    for (std::size_t e = 0; e < 4; ++e) {
        const u8* entity = occ.unk_x0 + e * 0x20;
        std::uint64_t sizes[3] = {};
        std::memcpy(sizes, entity + 8, sizeof(sizes));
        (entity[0] == NcmStorageId_SdCard ? bytes.sd : bytes.internal) += sizes[0] + sizes[1] + sizes[2];
    }
#else
    (void)titleId;
#endif
    return bytes;
}

using Folders = std::map<std::string, std::uint64_t>;

// What each folder of /switch takes (with no name, what is loose in it), and the
// programs at hand in them. The entries of a folder come with their size.
Folders switchFolders(const std::atomic<bool>& cancel, int& files, std::vector<std::string>& programs) {
    Folders folders;
#ifndef SWITCHU_HOMEBREW
    FsFileSystem* sd = fsdevGetDeviceFileSystem("sdmc");
    if (!sd) return folders;
    constexpr s64 kBatch = 64;
    std::vector<FsDirectoryEntry> entries(kBatch);
    std::vector<std::pair<std::string, std::string>> pending{{"/switch", ""}}; // its path, and which one it is of
    while (!pending.empty() && !cancel.load()) {
        const auto [folder, top] = std::move(pending.back());
        pending.pop_back();
        const bool root = top.empty();
        FsDir dir;
        if (folder.size() >= FS_MAX_PATH
            || R_FAILED(fsFsOpenDirectory(sd, folder.c_str(), FsDirOpenMode_ReadDirs | FsDirOpenMode_ReadFiles, &dir)))
            continue;
        s64 got = 0;
        while (!cancel.load() && R_SUCCEEDED(fsDirRead(&dir, &got, kBatch, entries.data())) && got > 0)
            for (s64 i = 0; i < got; ++i) {
                const FsDirectoryEntry& entry = entries[static_cast<std::size_t>(i)];
                if (entry.type == FsDirEntryType_Dir) {
                    pending.emplace_back(folder + "/" + entry.name, root ? entry.name : top);
                    continue;
                }
                folders[top] += static_cast<std::uint64_t>(entry.file_size);
                ++files;
                const std::string_view name = entry.name;
                if ((root || folder.size() == sizeof("/switch/") - 1 + top.size())
                    && name.size() > 4 && strcasecmp(entry.name + name.size() - 4, ".nro") == 0)
                    programs.push_back(folder + "/" + entry.name);
            }
        fsDirClose(&dir);
    }
#else
    (void)cancel; (void)files; (void)programs;
#endif
    return folders;
}

// One after the other, in the places of the %s.
std::string fill(std::string pattern, std::initializer_list<std::string> values) {
    std::size_t at = 0;
    for (const auto& value : values) {
        at = pattern.find("%s", at);
        if (at == std::string::npos) break;
        pattern.replace(at, 2, value);
        at += value.size();
    }
    return pattern;
}

struct Title {
    std::uint64_t id = 0;
    std::string name, maker;
};

Title titleOf(std::uint64_t titleId) {
#ifdef SWITCHU_MENU
    switchu::control_cache::Meta meta{};
    if (switchu::control_cache::readMeta(titleId, meta) && meta.name[0] != '\0') return {titleId, meta.name, meta.publisher};
#endif
    return {titleId, fmt::format("{:016X}", titleId), {}};
}

constexpr std::uint64_t kSmall = 64ull << 20; // a title that only opens a program of /switch is smaller
constexpr std::uint64_t kListed = 1ull << 20; // a folder smaller than this goes with the others

// Names, as the bar and its legend have them.
struct Part {
    std::string name;
    std::uint64_t bytes = 0;
    nxui::Color color;
};
constexpr float kBarHeight = 18.f, kLegendHeight = 34.f;

void drawBar(nxui::Renderer& ren, const nxui::Rect& at, nxui::Font* font, const std::vector<Part>& parts,
             std::uint64_t total, bool known, const nxui::Theme& theme, float opacity) {
    const nxui::Rect bar{at.x, at.y, at.width, kBarHeight};
    const nxui::Color free = theme.textSecondary.withAlpha(0.22f);
    ren.drawRoundedRect(bar, free.withAlpha(free.a * opacity), 6.f);
    float x = bar.x;
    const float column = at.width / static_cast<float>(parts.size());
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const Part& part = parts[i];
        const bool last = i + 1 == parts.size(); // the free space: the bar itself
        if (total > 0 && part.bytes > 0 && !last) {
            const float w = std::max(4.f, bar.width * static_cast<float>(static_cast<double>(part.bytes) / static_cast<double>(total)));
            const nxui::Rect piece{x, bar.y, std::min(w, bar.right() - x), bar.height};
            if (piece.width > 1.f)
                ren.drawRoundedRect({piece.x, piece.y, std::max(1.f, piece.width - 2.f), piece.height},
                                    part.color.withAlpha(opacity), std::min(6.f, piece.width * 0.5f));
            x += w;
        }
        if (!font) continue;
        constexpr float kScale = 0.7f;
        const float y = bar.bottom() + kLegendHeight * 0.5f + 2.f, left = at.x + column * static_cast<float>(i);
        const std::string text = part.name + "  " + (known || last ? formatBytes(part.bytes) : "...");
        const nxui::Vec2 size = font->measure(text);
        const float scale = std::min(kScale, kScale * (column - 24.f) / std::max(1.f, size.x * kScale));
        ren.drawCircle({left + 6.f, y}, 5.f, (last ? theme.textSecondary.withAlpha(0.5f * opacity) : part.color.withAlpha(opacity)));
        ren.drawText(text, {left + 18.f, y - size.y * scale * 0.5f}, font, theme.textSecondary.withAlpha(opacity), scale);
    }
}

} // namespace

std::uint64_t queryApplicationSize(std::uint64_t titleId) { return measureApplication(titleId).all(); }

// The sizes and when each was played, which take some seconds to find out: kept
// from one time to the next, and found out again while the tab is in sight.
struct settings::tabs::StorageScan {
    static constexpr const char* kPath = "sdmc:/config/SwitchU/cache/storage_sizes.txt";

    std::mutex lock; // of all below
    struct Known {
        AppBytes bytes;
        std::int64_t played = -1; // 0, never; -1, not known yet
        std::string folder;       // of /switch, that it opens
    };
    std::map<std::uint64_t, Known> games;
    std::uint64_t folder = 0; // /switch
    Folders folders;          // each one of it
    int layout = 0;           // another one when they are not the same, or not of the same titles
    bool unfolded = false;    // their list
    std::set<std::uint64_t> ticked;
    bool opened = false; // the file, looked for
    bool known = false;  // all of it, of now or of the last time
    int version = 0;     // of what the rows show

    std::atomic<int> done{0};
    int total = 0;
    bool started = false;
    std::atomic<bool> cancel{false};
    std::future<void> work;

    ~StorageScan() {
        cancel.store(true);
        if (work.valid()) work.wait();
    }

    void open() { // (with the lock)
        if (std::exchange(opened, true)) return;
        std::ifstream in(kPath);
        std::string line;
        while (std::getline(in, line)) {
            unsigned long long id = 0, sd = 0, internal = 0;
            long long played = -1;
            int at = 0;
            if (std::sscanf(line.c_str(), "/ %llu %n", &sd, &at) == 1 && at > 0) {
                folders[line.substr(static_cast<std::size_t>(at))] = sd;
                continue;
            }
            // (2.4.0 and before had only the first three)
            if (std::sscanf(line.c_str(), "%llx %llu %llu %lld %n", &id, &sd, &internal, &played, &at) < 3) continue;
            if (id == 0) { // the last line: without it, the file was cut short
                folder = sd;
                known = true;
            } else games[id] = {{sd, internal}, played, at > 0 ? line.substr(static_cast<std::size_t>(at)) : std::string()};
        }
    }

    void save(const std::vector<Title>& titles) {
        std::string text;
        {
            std::lock_guard guard(lock);
            for (const auto& [name, bytes] : folders) text += fmt::format("/ {} {}\n", bytes, name);
            for (const Title& title : titles) {
                const Known& game = games[title.id];
                text += fmt::format("{:016X} {} {} {} {}\n", title.id, game.bytes.sd, game.bytes.internal, game.played, game.folder);
            }
            text += fmt::format("0 {} 0\n", folder);
        }
        std::ofstream(kPath, std::ios::trunc) << text;
    }

    void measure(const std::vector<Title>& titles) {
        const auto startedAt = std::chrono::steady_clock::now();
        const auto ms = [&] {
            return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - startedAt).count());
        };
        std::uint64_t all = 0;
        for (const Title& title : titles) {
            if (cancel.load()) return;
            const AppBytes bytes = measureApplication(title.id);
            all += bytes.all();
            const int count = done.fetch_add(1) + 1;
            std::lock_guard guard(lock);
            games[title.id].bytes = bytes;
            if (count % 8 == 0) ++version;
        }
        const long long gamesMs = ms();
        int files = 0;
        std::vector<std::string> programs;
        Folders found = switchFolders(cancel, files, programs);
        const long long walkMs = ms() - gamesMs;
        std::vector<switchu::folders_of_switch::Nro> nros;
        for (const std::string& path : programs) {
            if (cancel.load()) return;
            switchu::folders_of_switch::Nro nro;
            if (!switchu::folders_of_switch::readNro(("sdmc:" + path).c_str(), nro)) continue;
            const std::size_t start = sizeof("/switch/") - 1, end = path.rfind('/');
            if (end > start) nro.folder = path.substr(start, end - start);
            nros.push_back(std::move(nro));
        }
        if (cancel.load()) return;
        int matched = 0;
        std::uint64_t switchBytes = 0;
        {
            std::lock_guard guard(lock);
            bool same = folders.size() == found.size()
                && std::equal(found.begin(), found.end(), folders.begin(), [](const auto& a, const auto& b) {
                       return a.first == b.first && (a.second < kListed) == (b.second < kListed);
                   });
            for (const Title& title : titles) {
                Known& game = games[title.id];
                std::string opens = game.bytes.all() < kSmall ? switchu::folders_of_switch::folderOf(title.name, title.maker, nros)
                                                              : std::string();
                matched += !opens.empty();
                same = same && opens == game.folder;
                game.folder = std::move(opens);
            }
            for (const auto& [name, bytes] : found) switchBytes += bytes;
            folders = std::move(found);
            folder = switchBytes;
            layout += !same;
            known = true;
            ++version;
        }
        save(titles);
        const long long readyMs = ms();
        DebugLog::log("[storage] %zu titles, %llu MiB, measured in %lldms; /switch %llu MiB in %d files, %lldms; %zu programs, of %d titles, %lldms",
                      titles.size(), static_cast<unsigned long long>(all >> 20), gamesMs,
                      static_cast<unsigned long long>(switchBytes >> 20), files, walkMs, nros.size(), matched,
                      readyMs - gamesMs - walkMs);

        // The slowest to say, and what is missed the least.
#ifndef SWITCHU_HOMEBREW
        if (R_FAILED(pdmqryInitialize())) return;
        for (const Title& title : titles) {
            if (cancel.load()) break;
            PdmPlayStatistics stats{};
            const bool asked = R_SUCCEEDED(pdmqryQueryPlayStatisticsByApplicationId(title.id, false, &stats));
            std::lock_guard guard(lock);
            if (asked) games[title.id].played = stats.playtime != 0 ? posixOf(stats.last_timestamp_user) : 0;
        }
        pdmqryExit();
        if (cancel.load()) return;
        {
            std::lock_guard guard(lock);
            ++version;
        }
        save(titles);
        DebugLog::log("[storage] when each was played, asked in %lldms", ms() - readyMs);
#endif
    }
};

void settings::tabs::StorageTab::forgetTicks(SettingsScreen& screen) {
    if (!screen.m_storage) return;
    std::lock_guard guard(screen.m_storage->lock);
    screen.m_storage->ticked.clear();
    screen.m_storage->unfolded = false;
}

SettingsScreen::Tab settings::tabs::StorageTab::build(SettingsScreen& screen) {
    using Tab = SettingsScreen::Tab;
    using SettingItem = SettingsScreen::SettingItem;
    using ItemType = SettingsScreen::ItemType;
    auto& i18n = nxui::I18n::instance();

    Tab t;
    t.name = i18n.tr("settings.tabs.storage", "Storage");
    // (this runs on a worker, one at a time: pollTabLoaders)
    if (!screen.m_storage) screen.m_storage = std::make_shared<StorageScan>();
    const auto scan = screen.m_storage;

    struct Game {
        std::uint64_t titleId = 0;
        std::string title;
        AppBytes bytes;
        bool measured = false;
    };
    auto games = std::make_shared<std::vector<Game>>();
    std::vector<Title> titles;
#ifndef SWITCHU_HOMEBREW
    std::vector<NsApplicationRecord> records(1024);
    s32 recordCount = 0;
    if (R_FAILED(nsListApplicationRecord(records.data(), static_cast<s32>(records.size()), 0, &recordCount))) recordCount = 0;
    for (s32 i = 0; i < recordCount; ++i) {
        const std::uint64_t id = records[static_cast<std::size_t>(i)].application_id;
        if (id == 0) continue;
        titles.push_back(titleOf(id));
        games->push_back({.titleId = id, .title = titles.back().name});
    }
#endif
    std::vector<std::uint64_t> ids;
    for (const Game& game : *games) ids.push_back(game.titleId);

    bool known = false;
    std::set<std::uint64_t> ticked;
    struct Folder {
        std::string name; // as in /switch; empty, the small ones and what is loose
        std::uint64_t bytes = 0;
        std::uint64_t titleId = 0; // one that opens it
        std::string title;         // their names
    };
    auto folders = std::make_shared<std::vector<Folder>>();
    int layout = 0;
    {
        std::lock_guard guard(scan->lock);
        scan->open();
        known = scan->known;
        layout = scan->layout;
        for (const auto& [name, bytes] : scan->folders)
            if (!name.empty() && bytes >= kListed) folders->push_back({.name = name, .bytes = bytes});
        for (Folder& folder : *folders)
            for (const Game& game : *games)
                if (const auto found = scan->games.find(game.titleId); found != scan->games.end() && found->second.folder == folder.name) {
                    if (folder.titleId == 0) folder.titleId = game.titleId;
                    folder.title += (folder.title.empty() ? "" : " \xC2\xB7 ") + game.title;
                }
        std::erase_if(scan->ticked, [&](std::uint64_t id) { return std::find(ids.begin(), ids.end(), id) == ids.end(); });
        ticked = scan->ticked;
        for (Game& game : *games)
            if (const auto found = scan->games.find(game.titleId); found != scan->games.end()) {
                game.bytes = found->second.bytes;
                game.measured = true;
            }
    }
    // What takes the most, first. One that is only on a game card takes nothing.
    std::erase_if(*games, [](const Game& game) { return game.measured && game.bytes.all() == 0; });
    std::stable_sort(games->begin(), games->end(), [](const Game& a, const Game& b) {
        return a.bytes.all() != b.bytes.all() ? a.bytes.all() > b.bytes.all() : a.title < b.title;
    });

    // The two storages, each with its bar.
    struct Storage {
        std::uint64_t total = 0, free = 0;
        std::vector<Part> parts; // the last one, what is free
    };
    const auto storages = std::make_shared<std::array<Storage, 2>>(); // microSD, the console's
    const nxui::Color kFolder(0.95f, 0.66f, 0.23f, 1.f), kOthers(0.55f, 0.60f, 0.68f, 1.f);
    const auto addStorage = [&](Storage& store, NcmStorageId id, const std::string& name, const std::string& missing) {
        SettingItem it;
        it.type = ItemType::Info;
        it.label = name;
        if (queryStorageSize(id, store.total, store.free) && store.total > 0) {
            it.infoText = fill(i18n.tr("settings.storage.free_of", "%s free of %s"),
                               {formatBytes(store.free), formatBytes(store.total)});
            it.extraHeight = kBarHeight + kLegendHeight + 8.f;
            it.drawExtra = [&screen, storages, known, at = &store](nxui::Renderer& ren, const nxui::Rect& rect,
                                                            const nxui::Theme& theme, float opacity) {
                auto parts = at->parts;
                if (!parts.empty()) parts[0].color = theme.cursorNormal;
                drawBar(ren, rect, screen.m_smallFont, parts, at->total, known, theme, opacity);
            };
        } else {
            it.description = missing;
        }
        t.items.push_back(std::move(it));
    };
    const std::string gamesName = i18n.tr("medals.tab_games", "Games"), others = i18n.tr("settings.storage.others", "Others"),
                      freeName = i18n.tr("settings.storage.free", "Free");
    addStorage((*storages)[0], NcmStorageId_SdCard, i18n.tr("settings.storage.sd", "microSD Card"),
               i18n.tr("settings.storage.sd_unavailable", "No microSD card detected or access denied."));
    addStorage((*storages)[1], NcmStorageId_BuiltInUser, i18n.tr("settings.storage.internal", "System Memory"),
               i18n.tr("settings.storage.internal_unavailable", "Unable to query internal storage."));
    (*storages)[0].parts = {{gamesName, 0, {}}, {i18n.tr("settings.storage.switch_folder", "switch folder"), 0, kFolder},
                            {others, 0, kOthers}, {freeName, (*storages)[0].free, {}}};
    (*storages)[1].parts = {{gamesName, 0, {}}, {others, 0, kOthers}, {freeName, (*storages)[1].free, {}}};

    {
        SettingItem it; it.label = i18n.tr("settings.display.album_storage", "Primary Album Storage"); it.type = ItemType::Selector;
        it.description = i18n.tr("settings.display.album_storage_desc", "Where screenshots and videos are saved.");
        it.options = {
            i18n.tr("settings.display.album_sd", "SD Card"),
            i18n.tr("settings.display.album_nand", "NAND")
        };
        SetSysPrimaryAlbumStorage storage = SetSysPrimaryAlbumStorage_SdCard;
        setsysGetPrimaryAlbumStorage(&storage);
        it.intVal = (storage == SetSysPrimaryAlbumStorage_SdCard) ? 0 : 1;
        it.onChange = [](SettingItem& self) {
            SetSysPrimaryAlbumStorage s = (self.intVal == 0)
                ? SetSysPrimaryAlbumStorage_SdCard
                : SetSysPrimaryAlbumStorage_Nand;
            setsysSetPrimaryAlbumStorage(s);
        };
        t.items.push_back(std::move(it));
    }

    if (ids.empty()) {
        SettingItem it;
        it.label = i18n.tr("settings.storage.empty_library", "No installed games found");
        it.type = ItemType::Info;
        t.items.push_back(std::move(it));
    }

    const std::size_t progress = t.items.size();
    {
        SettingItem it;
        it.label = i18n.tr("settings.storage.measuring", "Calculating...");
        it.type = ItemType::Progress;
        it.hidden = true;
        t.items.push_back(std::move(it));
    }

    // Until the sizes are known there is no order to put the games in.
    const std::size_t foldersAt = t.items.size() + 1;
    if (known && !folders->empty()) {
        std::stable_sort(folders->begin(), folders->end(), [](const Folder& a, const Folder& b) { return a.bytes > b.bytes; });
        folders->push_back({});
        SettingItem it;
        it.label = i18n.tr("settings.storage.switch_folder", "switch folder");
        it.description = i18n.tr("settings.storage.folders_desc", "How much each of its folders takes, from most to least.");
        it.type = ItemType::Action;
        it.onChange = [scan](SettingItem&) {
            std::lock_guard guard(scan->lock);
            scan->unfolded = !scan->unfolded;
            ++scan->version;
        };
        t.items.push_back(std::move(it));
        for (const Folder& folder : *folders) {
            SettingItem row;
            row.type = ItemType::Info;
            row.listed = true;
            row.hidden = true;
            row.label = folder.name.empty() ? others : folder.title.empty() ? folder.name : folder.title;
            row.description = folder.name.empty() ? "switch" : "switch/" + folder.name;
            row.picture = [&screen, id = folder.titleId](nxui::Renderer& ren, const nxui::Rect& at, float opacity) {
                if (id != 0 && screen.m_gamePictureCb) return screen.m_gamePictureCb(ren, id, at, opacity);
                if (screen.m_theme)
                    switchu::material::drawCentered(ren, screen.m_iconFont, 0xE2C7, {at.x + at.height * 0.5f, at.center().y},
                                                    screen.m_theme->textSecondary.withAlpha(opacity), 38.f);
            };
            t.items.push_back(std::move(row));
        }
    }

    const std::uint64_t openNow = screen.m_openTitleCb ? screen.m_openTitleCb() : 0;
    const std::size_t erase = t.items.size(), list = erase + 2;
    const auto ask = [&screen, scan, games]() {
        std::vector<std::pair<std::uint64_t, std::string>> chosen;
        std::uint64_t bytes = 0;
        {
            std::lock_guard guard(scan->lock);
            for (const Game& game : *games)
                if (scan->ticked.count(game.titleId)) {
                    chosen.emplace_back(game.titleId, game.title);
                    bytes += scan->games[game.titleId].bytes.all();
                }
        }
        auto& i18n = nxui::I18n::instance();
        if (chosen.empty()) {
            screen.requestToast(i18n.tr("settings.storage.tick_first", "First tick what you want to delete."), 2.8f);
            return;
        }
        constexpr std::size_t kNamed = 5;
        std::string text = i18n.tr("game.delete_confirmation", "The software will be deleted. Save data will remain.");
        for (std::size_t i = 0; i < std::min(chosen.size(), kNamed); ++i) text += "\n" + chosen[i].second;
        if (chosen.size() > kNamed) text += fmt::format("\n+{}", chosen.size() - kNamed);
        screen.requestDialog(fill(i18n.tr("settings.storage.delete_frees", "Delete %s · frees %s"),
                                  {std::to_string(chosen.size()), formatBytes(bytes)}), text,
            {{i18n.tr("button.cancel", "Cancel"), []() {}},
             {i18n.tr("button.delete", "Delete"), [&screen, chosen]() {
                  if (screen.m_softwareDeleteCb) screen.m_softwareDeleteCb(chosen);
              }}});
    };
    if (known && !games->empty()) {
        SettingItem it;
        it.label = i18n.tr("settings.storage.make_room", "Make room");
        it.description = i18n.tr("settings.storage.make_room_desc", "Tick what you no longer play and delete it all at once.");
        it.buttonLabel = i18n.tr("button.delete", "Delete");
        it.type = ItemType::Action;
        it.destructive = true;
        it.onChange = [ask](SettingItem&) { ask(); };
        t.items.push_back(std::move(it));
        t.plus = ask;

        addSection(t, i18n.tr("settings.storage.biggest", "What takes the most"));
        t.items.reserve(t.items.size() + games->size());
        for (const Game& game : *games) {
            SettingItem row;
            row.label = game.title;
            row.type = ItemType::Toggle;
            row.tick = true;
            row.boolVal = ticked.count(game.titleId) != 0;
            row.enabled = game.titleId != openNow;
            row.infoText = i18n.tr("settings.storage.measuring", "Calculating...");
            if (screen.m_gamePictureCb)
                row.picture = [&screen, id = game.titleId](nxui::Renderer& ren, const nxui::Rect& at, float opacity) {
                    screen.m_gamePictureCb(ren, id, at, opacity);
                };
            row.onChange = [scan, id = game.titleId](SettingItem& self) {
                std::lock_guard guard(scan->lock);
                if (self.boolVal) scan->ticked.insert(id);
                else scan->ticked.erase(id);
                ++scan->version;
            };
            t.items.push_back(std::move(row));
        }
    }

    // (one installed since the last time has no size yet)
    bool unmeasured = std::any_of(games->begin(), games->end(), [](const Game& game) { return !game.measured; });
    t.onUpdate = [&screen, scan, games, folders, storages, titles = std::move(titles), ids, known, unmeasured, layout, openNow,
                  progress, foldersAt, erase, list, shown = -1](Tab& tab, TabbedOverlayScreen&) mutable {
        auto& i18n = nxui::I18n::instance();
        const bool idle = !scan->work.valid() || scan->work.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        if (!ids.empty() && idle && (!scan->started || unmeasured)) { // now that it is looked at
            scan->started = true;
            unmeasured = false;
            scan->done.store(0);
            scan->total = static_cast<int>(ids.size());
            scan->work = std::async(std::launch::async, [raw = scan.get(), titles]() { raw->measure(titles); });
        }
        std::lock_guard guard(scan->lock);
        if (!known) {
            tab.items[progress].hidden = ids.empty();
            tab.items[progress].floatVal = static_cast<float>(scan->done.load()) / static_cast<float>(std::max(1, scan->total));
        }
        // Made again, with its lists.
        if (((scan->known && !known) || layout != scan->layout) && !ids.empty()
            && !screen.m_loadingTabs[static_cast<std::size_t>(screen.m_tabIndex)])
            screen.startAsyncTabLoad(screen.m_tabIndex);
        if (shown == scan->version) return;
        shown = scan->version;

        AppBytes all;
        for (const std::uint64_t id : ids)
            if (const auto found = scan->games.find(id); found != scan->games.end()) {
                all.sd += found->second.bytes.sd;
                all.internal += found->second.bytes.internal;
            }
        const auto rest = [](const Storage& store, std::uint64_t named) {
            const std::uint64_t used = store.total - std::min(store.total, store.free);
            return used - std::min(used, named);
        };
        auto& sd = (*storages)[0];
        sd.parts[0].bytes = all.sd;
        sd.parts[1].bytes = scan->folder;
        sd.parts[2].bytes = rest(sd, all.sd + scan->folder);
        auto& internal = (*storages)[1];
        internal.parts[0].bytes = all.internal;
        internal.parts[1].bytes = rest(internal, all.internal);

        if (known && !folders->empty()) {
            auto& head = tab.items[foldersAt - 1];
            head.buttonLabel = scan->unfolded ? i18n.tr("button.hide", "Hide") : i18n.tr("button.show", "Show");
            std::uint64_t left = scan->folder;
            for (std::size_t i = 0; i < folders->size(); ++i) {
                const auto found = scan->folders.find((*folders)[i].name);
                const bool named = !(*folders)[i].name.empty();
                const std::uint64_t bytes = !named ? left : found != scan->folders.end() ? found->second : 0;
                left -= std::min(left, bytes);
                tab.items[foldersAt + i].infoText = formatBytes(bytes);
                tab.items[foldersAt + i].hidden = !scan->unfolded || bytes == 0;
            }
        }
        if (tab.items.size() < list + games->size()) return;
        std::uint64_t frees = 0;
        int count = 0;
        for (std::size_t i = 0; i < games->size(); ++i) {
            const std::uint64_t id = (*games)[i].titleId;
            const auto found = scan->games.find(id);
            if (found == scan->games.end()) continue;
            const auto& game = found->second;
            auto& row = tab.items[list + i];
            row.infoText = formatBytes(game.bytes.all());
            std::string about = id == openNow ? i18n.tr("settings.storage.open_now", "Open now: close it to delete it.")
                : game.played > 0 ? i18n.tr("settings.storage.played", "Played") + " " + ago(game.played)
                : game.played == 0 ? i18n.tr("settings.storage.never_played", "Not played") : std::string();
            const auto before = [&about](const std::string& text) { about = about.empty() ? text : text + "  \xC2\xB7  " + about; };
            if (const auto opens = scan->folders.find(game.folder); !game.folder.empty() && opens != scan->folders.end())
                before("switch/" + game.folder + ": " + formatBytes(opens->second));
            if (game.bytes.internal > game.bytes.sd) before(i18n.tr("settings.storage.internal", "System Memory"));
            row.description = std::move(about);
            if (!scan->ticked.count(id)) continue;
            frees += game.bytes.all();
            ++count;
        }
        tab.plusHint = count == 0 ? std::string()
            : fill(i18n.tr("settings.storage.delete_frees", "Delete %s · frees %s"), {std::to_string(count), formatBytes(frees)});
        tab.items[erase].note = tab.plusHint;
    };

    return t;
}
