// HOME's own pictures (the bar's icons, the pack's glyphs, the arrows, the
// batteries) ahead of their first frame after a title: from one file with all of
// them decoded and tinted (ReadyIcons.hpp), made again on a worker while HOME is
// idle when the pack, the tint or a picture is another.
#include "WiiUMenuApp.hpp"
#include "DebugLog.hpp"
#include "icons/IconPackManager.hpp"
#include "icons/PackGlyphs.hpp"
#include "icons/ReadyIcons.hpp"

#include <nxui/third_party/stb/stb_image.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

#ifndef SWITCHU_VERSION
#define SWITCHU_VERSION "unknown"
#endif

namespace icons = switchu::icons;

namespace {

constexpr const char* kReadyIconsPath = "sdmc:/config/SwitchU/cache/icons.bin";

using Clock = std::chrono::steady_clock;
long msSince(Clock::time_point started) {
    return static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started).count());
}

// The memo's four lines: the custom icons dir, the bar's pack, the adjust and the pack.
struct Look {
    std::string custom, barPack, pack;
    icons::HslAdjust hsl;
    bool ok = false;
};

Look lookOf(const std::string& memo) {
    Look look;
    std::string hsl;
    std::istringstream lines(memo);
    std::getline(lines, look.custom);
    std::getline(lines, look.barPack);
    std::getline(lines, hsl);
    std::getline(lines, look.pack);
    int enabled = 0, flatten = 0, grayscale = 0;
    look.ok = std::sscanf(hsl.c_str(), "%d %f %f %f %d %d", &enabled, &look.hsl.hue, &look.hsl.sat,
                          &look.hsl.light, &flatten, &grayscale) == 6 && !look.pack.empty();
    look.hsl.enabled = enabled != 0;
    look.hsl.flatten = flatten != 0;
    look.hsl.grayscale = grayscale != 0;
    return look;
}

// (an update may bring other pictures, or decode them in another way)
std::string keyOf(const std::string& memo) { return memo + SWITCHU_VERSION; }

void findFixed(icons::ReadyIcons& out) {
    for (const char* file : {"gamecard.png", "page_arrow_left.png", "page_arrow_right.png",
                             "widget_battery_switch.png", "widget_battery_joycon_left.png",
                             "widget_battery_joycon_right.png", "widget_battery_pro.png", "gift.png"})
        out.fixed.push_back({file, std::string(SD_ASSETS) + "/icons/default/" + file, false, {}});
}

icons::ReadyIcons findLook(const Look& look) {
    icons::ReadyIcons out;
    SidebarManager::findIcons(SD_ASSETS, look.custom, look.barPack, look.hsl, out);
    out.glyphs = icons::findPackGlyphs(SD_ASSETS, look.pack, look.hsl, true);
    const std::vector<std::string> files{icons::kChangeViewFile, icons::kScreenRotateFile};
    auto paths = icons::resolveGlyphPaths(SD_ASSETS, look.pack, files);
    for (std::size_t i = 0; i < files.size(); ++i)
        out.buttons.push_back({files[i], std::move(paths[i]), look.hsl.enabled, {}});
    return out;
}

// false: told to stop.
bool decodeFound(icons::ReadyIcons& found, const icons::HslAdjust& hsl, const std::atomic<bool>* stop) {
    for (auto* group : {&found.bar, &found.glyphs, &found.buttons, &found.fixed}) {
        for (auto& picture : *group) {
            if (stop && stop->load()) return false;
            if (picture.path.empty()) continue;
            if (group != &found.fixed) {
                // The bar's and the buttons' come with the other copy, for their contrast.
                if (!icons::decodeMaybeAdaptiveIcon(picture.path, picture.icon, 128, picture.tinted ? &hsl : nullptr,
                                                    group != &found.glyphs))
                    picture.icon = {};
                continue;
            }
            int channels = 0;
            if (stbi_uc* pixels = stbi_load(picture.path.c_str(), &picture.icon.w, &picture.icon.h, &channels, 4)) {
                picture.icon.rgba.assign(pixels, pixels + static_cast<std::size_t>(picture.icon.w) * picture.icon.h * 4);
                stbi_image_free(pixels);
            } else {
                picture.icon = {};
            }
        }
        // One that failed is looked for again when it is its turn; one the pack does not have, no.
        std::erase_if(*group, [](const auto& picture) { return picture.icon.rgba.empty() && !picture.path.empty(); });
    }
    return true;
}

} // namespace

struct WiiUMenuApp::IconsJob {
    std::string memo;
    icons::ReadyIcons made; // empty: the file was fine
    std::uint64_t stamp = 0;
    std::atomic<bool> stop{false}, done{false};
};

// On a worker, or with none at it.
void WiiUMenuApp::takeIconsAhead(icons::ReadyIcons& found) {
    const std::string memo = found.key.substr(0, found.key.size() - std::min(found.key.size(), sizeof(SWITCHU_VERSION) - 1));
    const Look look = lookOf(memo);
    m_sidebar.takeIcons(found, look.custom, look.barPack, look.hsl);
    icons::takePackGlyphs(std::move(found.glyphs), look.pack, look.hsl);
    m_readyButtons = std::move(found.buttons);
    m_readyKey = memo;
    m_readyStamp = found.stamp;
}

void WiiUMenuApp::decodeIconsAhead(const std::string& memo) {
    const Look look = lookOf(memo);
    if (!look.ok) return;
    icons::ReadyIcons found = findLook(look);
    found.key = keyOf(memo); // (no stamp: they are as the files are)
    decodeFound(found, look.hsl, nullptr);
    takeIconsAhead(found);
}

// At the very start of a return from a title, with the pack and tint of last time.
void WiiUMenuApp::readIconsAhead() {
    {
        std::ifstream memo(kSidebarMemoPath);
        m_sidebarMemoText.assign(std::istreambuf_iterator<char>(memo), std::istreambuf_iterator<char>());
    }
    m_earlyAssets = m_threadPool.submit([this, memo = m_sidebarMemoText]() {
        const auto started = Clock::now();
        icons::ReadyIcons ready;
        const bool read = lookOf(memo).ok && icons::readReadyIcons(kReadyIconsPath, keyOf(memo), ready);
        if (read) {
            m_preTextures = std::move(ready.fixed);
            takeIconsAhead(ready);
        } else {
            icons::ReadyIcons fixed;
            findFixed(fixed);
            decodeFound(fixed, {}, nullptr);
            m_preTextures = std::move(fixed.fixed);
            decodeIconsAhead(memo);
        }
        DebugLog::log("[icons] ready in %ldms, from their file=%d", msSince(started), read ? 1 : 0);
    }).share();
}

// What the next return reads (readIconsAhead). True: it changed.
bool WiiUMenuApp::saveSidebarMemo(const std::string& packId) {
    const std::string custom = iconsDirectoryForPack(packId);
    const std::string fallback = icons::isThemePackId(packId) ? std::string(icons::kDefaultPackId) : packId;
    const icons::HslAdjust& hsl = m_sidebar.iconHslAdjust();
    char hslLine[96];
    std::snprintf(hslLine, sizeof(hslLine), "%d %.9g %.9g %.9g %d %d", hsl.enabled ? 1 : 0,
                  hsl.hue, hsl.sat, hsl.light, hsl.flatten ? 1 : 0, hsl.grayscale ? 1 : 0);
    const std::string memo = custom + "\n" + fallback + "\n" + hslLine + "\n" + packId + "\n";
    if (memo == m_sidebarMemoText)
        return false;
    m_sidebarMemoText = memo;
    std::ofstream(kSidebarMemoPath, std::ios::trunc) << memo;
    return true;
}

// HOME waits for its workers to close.
void WiiUMenuApp::stopReadyIcons() {
    if (m_iconsJob) m_iconsJob->stop.store(true);
}

// A picture of the pack changed here: a title opened at once must not bring the old one back.
void WiiUMenuApp::forgetReadyIcons() {
    stopReadyIcons();
    if (m_threadPool.acceptingTasks()) (void)m_threadPool.submit([]() { std::remove(kReadyIconsPath); });
}

// While HOME is idle, once after each time the icons are loaded: is the file as
// the pictures are now? It costs a look at each, and making it again only then.
void WiiUMenuApp::tendReadyIcons() {
    if (m_iconsJob) {
        if (!m_iconsJob->done.load()) return;
        const auto job = std::move(m_iconsJob);
        m_iconsJob.reset();
        if (job->stop.load()) m_iconsCheck = true; // the title did not open
        // HOME came up with the file's, and a picture had changed since: those now.
        // (The arrows and the batteries only come with a version, that has another key.)
        if (!job->made.key.empty() && job->memo == m_sidebarMemoText && m_iconsShownStamp != 0
            && m_iconsShownStamp != job->stamp) {
            DebugLog::log("[icons] a picture of the pack changed: loaded again");
            takeIconsAhead(job->made);
            icons::forgetPackGlyphs();
            reloadSidebarIcons();
        }
        return;
    }
    if (!m_iconsCheck || m_sidebarMemoText.empty() || !m_threadPool.acceptingTasks()) return;
    m_iconsCheck = false;
    m_iconsJob = std::make_shared<IconsJob>();
    m_iconsJob->memo = m_sidebarMemoText;
    m_threadPool.submitQuiet([job = m_iconsJob]() {
        struct Done {
            std::atomic<bool>& flag;
            ~Done() { flag.store(true); }
        } done{job->done};
        const auto started = Clock::now();
        const Look look = lookOf(job->memo);
        if (!look.ok) return;
        icons::ReadyIcons found = findLook(look);
        findFixed(found);
        found.key = keyOf(job->memo);
        job->stamp = found.stamp = icons::stampOf(found);
        if (icons::readReadyStamp(kReadyIconsPath, found.key) == found.stamp) {
            DebugLog::log("[icons] their file is up to date: looked in %ldms", msSince(started));
            return;
        }
        if (!decodeFound(found, look.hsl, &job->stop)) return;
        const bool ok = icons::writeReadyIcons(kReadyIconsPath, found);
        DebugLog::log("[icons] their file made again: %zu pictures, saved=%d in %ldms",
                      found.bar.size() + found.glyphs.size() + found.buttons.size() + found.fixed.size(), ok ? 1 : 0,
                      msSince(started));
        found.fixed.clear();
        job->made = std::move(found);
    });
}
