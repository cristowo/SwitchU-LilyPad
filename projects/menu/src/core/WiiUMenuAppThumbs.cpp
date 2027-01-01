// Thumbnail atlases: every title's art, small, available the moment HOME opens.
// Missing entries are baked one at a time on a worker while the UI is idle.
#include "WiiUMenuApp.hpp"
#include "widgets/GlossyIcon.hpp"
#include "DebugLog.hpp"
#include "launcher/AppListLoader.hpp"
#include "launcher/IconStreamer.hpp"
#include "steamgriddb/ArtworkCache.hpp"
#include "steamgriddb/SteamGridDbManager.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <unordered_map>

namespace thumbs = switchu::thumbs;

struct WiiUMenuApp::ThumbFillJob {
    std::uint64_t titleId = 0;
    bool wantIcon = false;
    bool wantWide = false;
    bool wantLogo = false;
    std::vector<std::uint8_t> icon;
    std::vector<std::uint8_t> wide;
    std::vector<std::uint8_t> logo;
    std::atomic<bool> done{false};
};

namespace {

constexpr float kThumbFillIdleSeconds = 0.4f;
constexpr float kIconsStillSeconds = 3.f; // a tint being chosen changes them many times
constexpr float kWideCheckSeconds = 1.f;

std::vector<std::uint8_t> bakeIcon(std::uint64_t titleId, const thumbs::AtlasLayout& layout) {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
    if (const auto path = SteamGridDbManager::squareFacePath(titleId); !path.empty()) {
        // Also leaves the baked full-size cache the streamer reads later.
        auto decoded = steamgriddb::artwork::decodeFit(path, 320, 480);
        rgba = std::move(decoded.rgba);
        width = decoded.width;
        height = decoded.height;
    }
    if (rgba.empty()) {
        auto decoded = IconStreamer::decodeIconData(AppListLoader::loadIconData(titleId, false));
        rgba = std::move(decoded.rgba);
        width = decoded.w;
        height = decoded.h;
    }
    if (rgba.empty()) return {};
    std::vector<std::uint8_t> cell(layout.cellBytes());
    thumbs::scaleCover(rgba.data(), width, height, cell.data(),
                       layout.cellWidth, layout.cellHeight);
    return cell;
}

std::vector<std::uint8_t> bakeLogo(std::uint64_t titleId, const thumbs::AtlasLayout& layout) {
    const auto logo = steamgriddb::artwork::decode(SteamGridDbManager::logoPath(titleId), 384, 192, false);
    std::vector<std::uint8_t> cell(layout.cellBytes());
    if (logo.rgba.empty() || !thumbs::fitLogo(logo.rgba.data(), logo.width, logo.height, cell.data(),
                                              layout.cellWidth, layout.cellHeight))
        return {};
    return cell;
}

} // namespace

ShellSpine WiiUMenuApp::spineOf(std::uint64_t titleId) const {
    ShellSpine spine;
    if (m_logoThumbs.sourceRect(titleId, spine.source)) spine.logos = m_logoThumbs.texture();
    return spine;
}

void WiiUMenuApp::applyThumbnailsToIcon(GlossyIcon& icon) const {
    if (icon.entryKind() != GridEntryKind::Application) return;
    nxui::Rect iconSource{};
    nxui::Rect wideSource{};
    const bool hasIcon = m_iconThumbs.sourceRect(icon.titleId(), iconSource);
    const bool hasWide = m_wideThumbs.sourceRect(icon.titleId(), wideSource);
    icon.setThumbnails(hasIcon ? m_iconThumbs.texture() : nullptr, iconSource,
                       hasWide ? m_wideThumbs.texture() : nullptr, wideSource);
    icon.setSpine(spineOf(icon.titleId()));
}

void WiiUMenuApp::syncThumbnailsToIcons(std::uint64_t onlyTitleId) {
    if (!m_grid) return;
    for (const auto& icon : m_grid->allIcons()) {
        if (icon && (onlyTitleId == 0 || icon->titleId() == onlyTitleId))
            applyThumbnailsToIcon(*icon);
    }
}

void WiiUMenuApp::markThumbnailsStale(std::uint64_t titleId) {
    m_iconThumbs.markStale(titleId);
    m_wideThumbs.markStale(titleId);
    m_logoThumbs.markStale(titleId);
    // Nobody will remember it when they are read, another day.
    if (!m_logoThumbs.loadStarted()) m_logoThumbs.dropFile();
    m_thumbFillSkipped.erase(titleId);
    m_thumbFillCursor = 0;
}

void WiiUMenuApp::releaseThumbnailAtlases(const char* reason) {
    if (!m_iconThumbs.loadStarted() && !m_wideThumbs.loadStarted() && !m_logoThumbs.loadStarted()) return;
    // The icons must stop pointing at the textures before they go away.
    if (m_grid) {
        for (const auto& icon : m_grid->allIcons()) {
            if (!icon) continue;
            icon->setThumbnails(nullptr, {}, nullptr, {});
            icon->setSpine({});
        }
    }
    m_iconThumbs.unload();
    m_wideThumbs.unload();
    m_logoThumbs.unload();
    DebugLog::log("[thumbs] released (%s)", reason);
}

bool WiiUMenuApp::coversMissing() const {
    const bool line = m_appLayoutMode == AppLayoutMode::DynamicLine;
    return m_iconStreamer.needsVisibleLoads(line ? std::max(0, m_grid->focusedGlobalIndex()) : m_grid->currentPage(),
                                            line ? 1 : std::max(1, m_grid->iconsPerPage()));
}

void WiiUMenuApp::startNextThumbnails() {
    if (m_iconThumbs.loading() || m_wideThumbs.loading() || m_logoThumbs.loading()) return;
    // Back from a title the covers come from their pack, and the icons' wait; all of
    // them do for the covers in sight, that share the SD with them.
    if ((m_startFromGame || m_appletReturn) && coversMissing()) return;
    if (!m_startFromGame && !m_appletReturn && !m_iconThumbs.loadStarted()) return m_iconThumbs.startLoad(m_threadPool);
    if (!m_logoThumbs.loadStarted() && (m_previewsBoxes || m_grid->wearsBoxes()))
        return m_logoThumbs.startLoad(m_threadPool);
    // Most libraries have no wide tiles: only then pay for this atlas.
    if (!m_wideThumbs.loadStarted() && m_thumbWideCheckIn <= 0.f) {
        m_thumbWideCheckIn = kWideCheckSeconds;
        const bool anyWide = artShapeOf(m_config.rowShape) == RowShape::Wide || std::any_of(m_allApps.begin(), m_allApps.end(),
            [this](const AppEntry& entry) {
                return entry.isApplication() && switchu::widgets::isLandscapeWideGameTile(
                    gameFaceSize(entry.titleId));
            });
        if (anyWide) return m_wideThumbs.startLoad(m_threadPool);
    }
    m_iconThumbs.startLoad(m_threadPool);
}

void WiiUMenuApp::pollThumbnailAtlases(float dt) {
    // Frame Tap counts every MiB; thumbnails come back when it is done.
    if (m_frameTapLightActive || m_iconStreamer.pageCacheRadiusCap() == 0 || !m_grid) return;

    // One at a time, and after what the splash waits for: the three together kept
    // every worker, and the game's background came in after HOME.
    m_thumbWideCheckIn -= dt;
    if (m_leaveSplashPhase != LeaveSplashPhase::Hold) startNextThumbnails();

    // Not only while nobody touches anything: in short visits, or with a menu open,
    // the file was never made, and each return decoded them all again.
    if (m_deferredInitialAssetFrames == 0 && !leaveSplashActive() && (m_iconsStill += dt) >= kIconsStillSeconds)
        tendReadyIcons();

    // One large upload per frame, and never in HOME's first deferred frames.
    if (m_deferredInitialAssetFrames == 0) {
        if (m_iconThumbs.poll(app().gpu(), app().renderer()) ||
            m_wideThumbs.poll(app().gpu(), app().renderer()) ||
            m_logoThumbs.poll(app().gpu(), app().renderer())) {
            syncThumbnailsToIcons(0);
            m_thumbFillCursor = 0; // what this one lacks
        }
    }

    if (m_thumbFillJob && m_thumbFillJob->done.load()) {
        const auto job = std::move(m_thumbFillJob);
        m_thumbFillJob.reset();
        bool changed = false;
        // A full atlas keeps the titles first in the library (NS lists the
        // most recently used first); uninstalled ones go before any of them.
        std::unordered_map<std::uint64_t, std::size_t> order;
        const auto rank = [&](std::uint64_t titleId) {
            if (order.empty()) {
                for (std::size_t i = 0; i < m_allApps.size(); ++i)
                    order.emplace(m_allApps[i].titleId, i);
            }
            const auto it = order.find(titleId);
            return it == order.end() ? SIZE_MAX : it->second;
        };
        std::uint64_t evicted[3] = {0, 0, 0};
        if (job->wantIcon) {
            if (job->icon.empty()) {
                m_thumbFillSkipped.insert(job->titleId);
            } else {
                evicted[0] = m_iconThumbs.makeRoom(job->titleId, rank);
                changed = m_iconThumbs.put(job->titleId, std::move(job->icon), m_threadPool);
                // Ranked last in a full atlas: not baked again this session.
                if (!changed && m_iconThumbs.ready()) m_thumbFillSkipped.insert(job->titleId);
            }
        }
        if (job->wantWide) {
            if (job->wide.empty()) {
                // The art was removed, or there never was any.
                m_wideThumbs.erase(job->titleId, m_threadPool);
                m_thumbFillSkipped.insert(job->titleId);
                changed = true;
            } else {
                evicted[1] = m_wideThumbs.makeRoom(job->titleId, rank);
                const bool put = m_wideThumbs.put(job->titleId, std::move(job->wide), m_threadPool);
                if (!put && m_wideThumbs.ready()) m_thumbFillSkipped.insert(job->titleId);
                changed = put || changed;
            }
        }
        if (job->wantLogo) {
            if (job->logo.empty()) {
                m_logoThumbs.erase(job->titleId, m_threadPool);
                m_thumbFillSkipped.insert(job->titleId);
                changed = true;
            } else {
                evicted[2] = m_logoThumbs.makeRoom(job->titleId, rank);
                const bool put = m_logoThumbs.put(job->titleId, std::move(job->logo), m_threadPool);
                if (!put && m_logoThumbs.ready()) m_thumbFillSkipped.insert(job->titleId);
                changed = put || changed;
            }
        }
        if (changed) syncThumbnailsToIcons(job->titleId);
        for (const std::uint64_t titleId : evicted) {
            if (titleId) syncThumbnailsToIcons(titleId);
        }
    }

    m_thumbIdleSeconds = app().input().hasUserActivity() ? 0.f : m_thumbIdleSeconds + dt;
    if (m_thumbFillJob || m_thumbIdleSeconds < kThumbFillIdleSeconds ||
        m_grid->isTransitioning() || leaveSplashActive() ||
        m_deferredInitialAssetFrames > 0 || !m_iconThumbs.ready())
        return;
    // Thumbnails are a nicety: what is on screen gets the SD and the workers first.
    if (m_appLayoutMode != AppLayoutMode::DynamicLine &&
        m_iconStreamer.needsVisibleLoads(m_grid->currentPage(), m_grid->iconsPerPage()))
        return;

    // Look at a bounded number of titles per frame, however large the library.
    constexpr std::size_t kTitlesScannedPerFrame = 16;
    for (std::size_t scanned = 0;
         scanned < kTitlesScannedPerFrame && m_thumbFillCursor < m_allApps.size();
         ++scanned, ++m_thumbFillCursor) {
        const AppEntry& entry = m_allApps[m_thumbFillCursor];
        if (!entry.isApplication() || entry.titleId == 0 ||
            m_thumbFillSkipped.count(entry.titleId))
            continue;
        const bool wantIcon = m_iconThumbs.needsBake(entry.titleId);
        const bool wantWide = m_wideThumbs.needsBake(entry.titleId) &&
            (artShapeOf(m_config.rowShape) == RowShape::Wide || switchu::widgets::isLandscapeWideGameTile(
                gameFaceSize(entry.titleId)));
        const bool wantLogo = m_logoThumbs.needsBake(entry.titleId) // (one gone leaves its cell)
            && (SteamGridDbManager::hasLogoFile(entry.titleId) || spineOf(entry.titleId).logos);
        if (!wantIcon && !wantWide && !wantLogo)
            continue;
        auto job = std::make_shared<ThumbFillJob>();
        job->titleId = entry.titleId;
        job->wantIcon = wantIcon;
        job->wantWide = wantWide;
        job->wantLogo = wantLogo;
        m_thumbFillJob = job;
        m_threadPool.submit([job, iconLayout = m_iconThumbs.layout(),
                             wideLayout = m_wideThumbs.layout(), logoLayout = m_logoThumbs.layout()]() {
            if (job->wantIcon) job->icon = bakeIcon(job->titleId, iconLayout);
            if (job->wantWide) 
                job->wide = IconStreamer::decodeWideCard(job->titleId, wideLayout.cellWidth,
                                                         wideLayout.cellHeight).rgba;
            if (job->wantLogo) job->logo = bakeLogo(job->titleId, logoLayout);
            job->done.store(true);
        });
        return;
    }
    // Then the covers themselves, compressed for the next time.
    const bool line = m_appLayoutMode == AppLayoutMode::DynamicLine;
    const int page = line ? std::max(0, m_grid->focusedGlobalIndex()) : m_grid->currentPage();
    const int perPage = line ? 1 : std::max(1, m_grid->iconsPerPage());
    if (!m_iconStreamer.needsVisibleLoads(page, perPage))
        m_iconStreamer.tendCovers(m_openFolderId == 0 && !m_iconStreamer.softLandingActive()
                                  && !m_iconStreamer.needsNeighbourLoads(page, perPage, app().gpu()));
}
