#include "SteamGridDbBackdrop.hpp"

#include "steamgriddb/ArtworkCache.hpp"
#include "steamgriddb/SteamGridDbManager.hpp"
#include "core/DebugLog.hpp"
#include "launcher/Bc7.hpp"
#include "launcher/CoverStore.hpp"

#include <nxui/core/Renderer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>

namespace {

#ifdef NXUI_BACKEND_DEKO3D
constexpr bool kKeepsBlocks = true;
#else
constexpr bool kKeepsBlocks = false; // SDL2 reads no compressed textures
#endif

constexpr float kFadedIn = 0.97f; // (of m_fade) the other one is not seen any more

bool presentationEqual(const SteamGridDbManager::HeroPresentation& a,
                       const SteamGridDbManager::HeroPresentation& b) {
    constexpr float kEps = 0.0005f;
    return a.fill == b.fill
        && std::abs(a.focusX - b.focusX) <= kEps
        && std::abs(a.focusY - b.focusY) <= kEps
        && std::abs(a.activeZoom() - b.activeZoom()) <= kEps;
}

} // namespace

SteamGridDbBackdrop::SteamGridDbBackdrop(nxui::GpuDevice& gpu,
                                         nxui::Renderer& renderer,
                                         nxui::ThreadPool* threadPool)
    : m_gpu(gpu), m_renderer(renderer), m_threadPool(threadPool) {
    setRect({0.f, 0.f, 1280.f, 720.f});
    setFocusable(false);
    setFrameworkTouchEnabled(false);
    m_fade.setImmediate(1.f);
}

void SteamGridDbBackdrop::setEnabled(bool enabled) {
    m_enabled = enabled;
    if (!enabled && m_pendingDecode && m_pendingDecode->state)
        m_pendingDecode->state->cancelled.store(true);
    setVisible(enabled);
}

void SteamGridDbBackdrop::setHeroCanvas(int width, int height) {
    // 0×0 means Off: keep logos, skip hero decode and GPU hero slots.
    const int w = (width > 0 && height > 0) ? std::max(1, width) : 0;
    const int h = (width > 0 && height > 0) ? std::max(1, height) : 0;
    if (w == m_heroW && h == m_heroH)
        return;
    const bool hadDisplay = hasDisplayedHero() || m_sets[m_current].hasLogo;
    m_heroW = w;
    m_heroH = h;
    if (w == 0 || h == 0) {
        // Off: drop heroes entirely.
        releaseGpuArtwork();
        m_requestedTitleId = m_requestedLogoTitleId = 0; // the same game again: its logo
        m_waitForGpuBeforeUpload = true;
        return;
    }
    // Aspect / quality change: cancel the wrong-size job and forget warm CPU
    // caches, but keep the last GPU hero on screen until the new decode
    // uploads (Flip-Grip used to flash the theme background here).
    if (m_pendingDecode && m_pendingDecode->state)
        m_pendingDecode->state->cancelled.store(true);
    m_pendingDecode.reset();
    m_readyArtwork.reset();
    m_uploadStage = 0;
    invalidateArtworkCaches();
    m_requestedTitleId = 0;
    m_requestedLogoTitleId = 0;
    m_waitForGpuBeforeUpload = true;
    m_holdDisplayedHero = hadDisplay;
}

void SteamGridDbBackdrop::setHeroBlur(int amount) {
    const int next = std::clamp(amount, 0, 10);
    if (m_heroBlur == next)
        return;
    m_heroBlur = next;
    invalidateArtworkCaches();
}

void SteamGridDbBackdrop::setPortraitBackdrop(bool portrait) {
    if (m_portraitBackdrop == portrait)
        return;
    const std::uint64_t titleId = m_requestedTitleId;
    const bool prevPortrait = m_portraitBackdrop;
    m_portraitBackdrop = portrait;

    // Cancel work baked for the previous slot; keep GPU/CPU warms so a
    // prefetched opposite crop can swap in on the same frame as the rotate.
    if (m_pendingDecode && m_pendingDecode->state)
        m_pendingDecode->state->cancelled.store(true);
    m_pendingDecode.reset();
    m_readyArtwork.reset();
    m_uploadStage = 0;

    if (titleId != 0
        && (!SteamGridDbManager::hasHeroPresentation(titleId)
            || presentationEqual(SteamGridDbManager::heroPresentation(titleId, prevPortrait),
                                 SteamGridDbManager::heroPresentation(titleId, portrait)))) {
        // Same crop in both Customize Hero slots — retag and keep drawing.
        for (auto& set : m_sets) {
            if (set.titleId == titleId)
                set.portrait = portrait;
        }
        m_holdDisplayedHero = false;
        return;
    }

    if (titleId != 0 && tryApplyOrientationCaches(titleId))
        return;

    // Miss: hold the previous hero until showTitle reloads the new slot.
    m_holdDisplayedHero = hasDisplayedHero() || m_sets[m_current].hasLogo;
    m_requestedTitleId = 0;
    m_requestedLogoTitleId = 0;
    m_waitForGpuBeforeUpload = false;
}

void SteamGridDbBackdrop::invalidateArtworkCaches() {
    // Forget which title each uploaded set belongs to. No texture is released
    // here: a settings change can land mid-frame while the GPU still reads these
    // images, and clearing the title id is enough to miss the gpu-cache test so
    // the next decode overwrites the slot through the upload path that already
    // waits on the fence. The decoded and "missing artwork" lists go too: a
    // SteamGridDB download is exactly what turns one of the latter into art.
    m_oppositeWarmCheckedGen = ~std::uint64_t{0};
    for (auto& set : m_sets) {
        set.titleId = 0;
        set.logoTitleId = 0;
    }
    m_decodedCache.clear();
    m_missingArtworkTitleIds.clear();
    m_bakes.clear();
    stopBaking();
    m_baking.reset(); // (not to be tried again)
}

void SteamGridDbBackdrop::releaseGpuArtwork() {
    if (m_pendingDecode && m_pendingDecode->state)
        m_pendingDecode->state->cancelled.store(true);
    m_pendingDecode.reset();
    m_readyArtwork.reset();
    m_decodedCache.clear();
    m_missingArtworkTitleIds.clear();
    m_bakes.clear();
    m_preloadTitleIds.clear();
    for (auto& set : m_sets) {
        set.hero = nxui::Texture{};
        set.logo = nxui::Texture{};
        set.titleId = 0;
        set.hasHero = false;
        set.hasLogo = false;
        set.heroLuminance = -1.f;
    }
    m_uploadStage = 0;
    m_waitForGpuBeforeUpload = false;
    m_holdDisplayedHero = false;
    m_showPreviousDuringCrossfade = false;
}

bool SteamGridDbBackdrop::hasGpuArtwork(std::uint64_t titleId) const {
    return hasGpuArtwork(titleId, m_portraitBackdrop);
}

bool SteamGridDbBackdrop::hasGpuArtwork(std::uint64_t titleId, bool portrait) const {
    return std::any_of(m_sets.begin(), m_sets.end(),
                       [titleId, portrait](const ArtworkSet& set) {
        return set.titleId == titleId && set.portrait == portrait
            && (set.hasHero || set.hasLogo);
    });
}

bool SteamGridDbBackdrop::hasDecodedArtwork(std::uint64_t titleId, bool portrait) const {
    return std::any_of(m_decodedCache.begin(), m_decodedCache.end(),
                       [titleId, portrait](const DecodedArtwork& artwork) {
        return artwork.titleId == titleId && artwork.portrait == portrait;
    });
}

bool SteamGridDbBackdrop::tryApplyOrientationCaches(std::uint64_t titleId) {
    if (titleId == 0)
        return false;

    for (int i = 0; i < static_cast<int>(m_sets.size()); ++i) {
        const auto& cached = m_sets[static_cast<std::size_t>(i)];
        if (cached.titleId != titleId || cached.portrait != m_portraitBackdrop
            || (!cached.hasHero && !cached.hasLogo))
            continue;
        m_requestedTitleId = titleId;
        ++m_requestGeneration;
        m_appliedGeneration = m_requestGeneration;
        m_holdDisplayedHero = false;
        if (i != m_current) {
            m_showPreviousDuringCrossfade = true;
            beginCrossfade(i, titleId);
        } else {
            m_fade.setImmediate(1.f);
            m_artworkOpacity.setImmediate(1.f);
        }
        DebugLog::log("[steamgriddb-ui] orientation gpu hit title=%016llX portrait=%d",
                      static_cast<unsigned long long>(titleId),
                      m_portraitBackdrop ? 1 : 0);
        return true;
    }

    auto decoded = std::find_if(m_decodedCache.begin(), m_decodedCache.end(),
        [titleId, portrait = m_portraitBackdrop](const DecodedArtwork& artwork) {
            return artwork.titleId == titleId && artwork.portrait == portrait;
        });
    if (decoded == m_decodedCache.end())
        return false;

    m_requestedTitleId = titleId;
    ++m_requestGeneration;
    decoded->generation = m_requestGeneration;
    m_showPreviousDuringCrossfade =
        hasDisplayedHero() || m_sets[m_current].hasLogo;
    m_holdDisplayedHero = false;
    m_readyArtwork = std::move(*decoded);
    m_decodedCache.erase(decoded);
    m_uploadStage = 0;
    m_waitForGpuBeforeUpload = false;
    DebugLog::log("[steamgriddb-ui] orientation decoded hit title=%016llX portrait=%d",
                  static_cast<unsigned long long>(titleId),
                  m_portraitBackdrop ? 1 : 0);
    return true;
}

void SteamGridDbBackdrop::setPreloadTitles(std::vector<std::uint64_t> titleIds) {
    m_preloadTitleIds.clear();
    for (std::uint64_t titleId : titleIds) {
        if (titleId == 0 || titleId == m_requestedTitleId
            || std::find(m_preloadTitleIds.begin(), m_preloadTitleIds.end(), titleId)
                != m_preloadTitleIds.end())
            continue;
        m_preloadTitleIds.push_back(titleId);
        // Keep this in lockstep with the decoded-cache capacity. Queuing more
        // titles than can be retained makes the oldest entry get evicted and
        // immediately decoded again forever.
        if (m_preloadTitleIds.size() >= decodedCacheLimit())
            break;
    }
}

void SteamGridDbBackdrop::setPreloadMinInterval(float seconds) {
    m_preloadMinInterval = std::max(0.f, seconds);
}

void SteamGridDbBackdrop::setPreloadPaused(bool paused) {
    m_preloadPaused = paused;
}

bool SteamGridDbBackdrop::isArtworkBusy() const {
    return m_pendingDecode.has_value()
        || m_readyArtwork.has_value()
        || m_uploadStage > 0;
}

bool SteamGridDbBackdrop::settle() {
    m_decodeDebounce = 0.f;
    if (m_enabled && m_appliedGeneration != m_requestGeneration) {
        if (!m_pendingDecode && !m_readyArtwork)
            startPendingDecode(m_requestedTitleId, m_requestedLogoTitleId, m_portraitBackdrop);
        return true;
    }
    const auto& shown = m_sets[static_cast<std::size_t>(m_current)];
    if (shown.titleId != 0 && shown.titleId == m_requestedTitleId && (shown.hasHero || shown.hasLogo)) {
        m_showPreviousDuringCrossfade = false;
        m_fade.setImmediate(1.f);
        m_artworkOpacity.setImmediate(1.f);
    }
    return false;
}

void SteamGridDbBackdrop::showTitle(std::uint64_t titleId, bool forceReload) {
    showArtwork(titleId, titleId, forceReload);
}

void SteamGridDbBackdrop::showArtwork(std::uint64_t heroTitleId,
                                      std::uint64_t logoTitleId,
                                      bool forceReload) {
    // Clearing (heroTitleId == 0) must run even when disabled so folder close /
    // view toggles never leave a stale hero on screen.
    if (!m_enabled && heroTitleId != 0) return;
    if (!forceReload && m_requestedTitleId == heroTitleId
        && m_requestedLogoTitleId == logoTitleId)
        return;
    const bool flying = m_sinceRequest < kFlyingSeconds;
    m_fadeSeconds = m_sinceRequest < kStrollingSeconds ? 0.28f : kFadeSeconds;
    m_sinceRequest = 0.f;

    // Folder override / fallback: the hero source is unchanged. Never
    // crossfade or re-decode it — that flashes the same backdrop. Snap to the
    // buffer that already holds this hero and only refresh the logo.
    if (!forceReload && heroTitleId != 0) {
        int heroSet = -1;
        for (int i = 0; i < static_cast<int>(m_sets.size()); ++i) {
            const auto& set = m_sets[static_cast<std::size_t>(i)];
            if (set.titleId == heroTitleId && set.hasHero
                && set.portrait == m_portraitBackdrop) {
                heroSet = i;
                break;
            }
        }
        if (heroSet >= 0) {
            if (heroSet != m_current) {
                m_current = heroSet;
                m_showPreviousDuringCrossfade = false;
                m_holdDisplayedHero = false;
                m_fade.setImmediate(1.f);
                m_artworkOpacity.setImmediate(1.f);
            }
            m_requestedTitleId = heroTitleId;
            m_requestedLogoTitleId = logoTitleId;
            if (m_sets[static_cast<std::size_t>(m_current)].logoTitleId == logoTitleId) {
                // Already showing this hero+logo pair — keep drawing, no fade.
                if (m_pendingDecode && m_pendingDecode->state)
                    m_pendingDecode->state->cancelled.store(true);
                m_readyArtwork.reset();
                m_uploadStage = 0;
                m_appliedGeneration = m_requestGeneration;
                m_showPreviousDuringCrossfade = false;
                m_holdDisplayedHero = false;
                m_fade.setImmediate(1.f);
                m_artworkOpacity.setImmediate(1.f);
                return;
            }
            if (m_pendingDecode && m_pendingDecode->state)
                m_pendingDecode->state->cancelled.store(true);
            m_readyArtwork.reset();
            m_uploadStage = 0;
            m_requestedLogoTitleId = logoTitleId;
            ++m_requestGeneration;
            m_decodeDebounce = 0.f;
            // No logo (or logos hidden): keep hero as-is with no worker work.
            if (logoTitleId == 0 || !m_showLogo) {
                m_sets[static_cast<std::size_t>(m_current)].logoTitleId = logoTitleId;
                m_sets[static_cast<std::size_t>(m_current)].hasLogo = false;
                m_appliedGeneration = m_requestGeneration;
                DebugLog::log("[steamgriddb-ui] same-hero hold hero=%016llX (no logo)",
                              static_cast<unsigned long long>(heroTitleId));
                return;
            }
            startPendingDecode(heroTitleId, logoTitleId, m_portraitBackdrop, true);
            DebugLog::log("[steamgriddb-ui] logo-only refresh hero=%016llX logo=%016llX",
                          static_cast<unsigned long long>(heroTitleId),
                          static_cast<unsigned long long>(logoTitleId));
            return;
        }
    }

    // A direct artwork-to-artwork change may crossfade from the current set.
    // Once focus has visited a title without artwork, the old set is stale and
    // must never be exposed again while the next image is decoded/uploaded.
    // Orientation hold: title ids were cleared but textures are still valid —
    // keep drawing them until the new-aspect upload crossfades in.
    // (One passed before its art came in does not make it stale: it is what is seen.)
    m_showPreviousDuringCrossfade = heroTitleId != 0
        && (m_sets[m_current].hasHero || m_sets[m_current].hasLogo)
        && m_artworkOpacity.value() > 0.002f
        && (m_holdDisplayedHero || m_artworkOpacity.target() > 0.5f);
    // What was fading in gives way to the next one, that takes the other set.
    if (m_fade.value() < kFadedIn) m_fade.set(1.f, 0.16f, nxui::Easing::outCubic);

    if (heroTitleId == 0) {
        if (m_pendingDecode && m_pendingDecode->state)
            m_pendingDecode->state->cancelled.store(true);
        m_readyArtwork.reset();
        m_uploadStage = 0;
        m_requestedTitleId = 0;
        m_requestedLogoTitleId = 0;
        ++m_requestGeneration;
        m_appliedGeneration = m_requestGeneration;
        m_showPreviousDuringCrossfade = false;
        if (forceReload) {
            // Instant wipe (folder close) — no fade of the previous hero.
            for (auto& set : m_sets) {
                set.titleId = 0;
                set.logoTitleId = 0;
                set.hasHero = false;
                set.hasLogo = false;
                set.heroLuminance = -1.f;
            }
            m_artworkOpacity.setImmediate(0.f);
            m_fade.setImmediate(1.f);
        } else {
            m_artworkOpacity.set(0.f, 0.22f, nxui::Easing::outCubic);
        }
        DebugLog::log("[steamgriddb-ui] artwork cleared: selection has no title");
        return;
    }

    const bool paired = (logoTitleId == 0 || logoTitleId == heroTitleId);
    // Cached presence: this runs on every focus move, and each uncached check
    // was an SD stat on the main thread.
    const bool hasFiles = (m_heroW > 0 && SteamGridDbManager::changesBackground(heroTitleId))
        || SteamGridDbManager::hasLogoFile(logoTitleId);

    if (forceReload) {
        m_waitForGpuBeforeUpload = true;
        // Evict only transient UI state. The disk cache fingerprints its source,
        // so a replaced asset invalidates itself while a freshly prepared cache
        // remains available for this reload. The uploaded sets too: a removed
        // hero stayed in its set and came back the next time the game was focused.
        invalidateArtworkCaches();
    }

    auto missingArtwork = std::find(m_missingArtworkTitleIds.begin(),
                                    m_missingArtworkTitleIds.end(), heroTitleId);
    if (!forceReload && paired && missingArtwork != m_missingArtworkTitleIds.end()
        && hasFiles) {
        // A SteamGridDB download may have completed since this title was
        // classified as missing. Revalidate the negative cache during the same
        // menu session instead of requiring a restart.
        m_missingArtworkTitleIds.erase(missingArtwork);
        missingArtwork = m_missingArtworkTitleIds.end();
        DebugLog::log("[steamgriddb-ui] artwork became available: title=%016llX",
                      static_cast<unsigned long long>(heroTitleId));
    }

    if (!forceReload && paired && missingArtwork != m_missingArtworkTitleIds.end()) {
        if (m_pendingDecode && m_pendingDecode->state)
            m_pendingDecode->state->cancelled.store(true);
        m_readyArtwork.reset();
        m_uploadStage = 0;
        m_requestedTitleId = heroTitleId;
        m_requestedLogoTitleId = logoTitleId;
        ++m_requestGeneration;
        m_appliedGeneration = m_requestGeneration;
        m_showPreviousDuringCrossfade = false;
        m_artworkOpacity.set(0.f, 0.22f, nxui::Easing::outCubic);
        DebugLog::log("[steamgriddb-ui] artwork cleared: title=%016llX has no assets",
                      static_cast<unsigned long long>(heroTitleId));
        return;
    }

    // A directory lookup is much cheaper than decoding an image and lets a
    // missing-artwork selection start fading immediately instead of retaining
    // the previous game's hero until the worker completes.
    if (!forceReload && !hasFiles) {
        if (m_pendingDecode && m_pendingDecode->state)
            m_pendingDecode->state->cancelled.store(true);
        m_readyArtwork.reset();
        m_uploadStage = 0;
        m_requestedTitleId = heroTitleId;
        m_requestedLogoTitleId = logoTitleId;
        ++m_requestGeneration;
        m_appliedGeneration = m_requestGeneration;
        if (paired
            && std::find(m_missingArtworkTitleIds.begin(), m_missingArtworkTitleIds.end(),
                         heroTitleId) == m_missingArtworkTitleIds.end()) {
            m_missingArtworkTitleIds.push_back(heroTitleId);
            if (m_missingArtworkTitleIds.size() > kMissingCacheLimit)
                m_missingArtworkTitleIds.erase(m_missingArtworkTitleIds.begin());
        }
        m_showPreviousDuringCrossfade = false;
        m_artworkOpacity.set(0.f, 0.22f, nxui::Easing::outCubic);
        DebugLog::log("[steamgriddb-ui] artwork fading out: title=%016llX has no files",
                      static_cast<unsigned long long>(heroTitleId));
        return;
    }

    if (!forceReload && heroTitleId != 0) {
        for (int i = 0; i < static_cast<int>(m_sets.size()); ++i) {
            const auto& cached = m_sets[i];
            if (cached.titleId != heroTitleId
                || cached.logoTitleId != logoTitleId
                || cached.portrait != m_portraitBackdrop
                || (!cached.hasHero && !cached.hasLogo))
                continue;

            if (m_pendingDecode && m_pendingDecode->state)
                m_pendingDecode->state->cancelled.store(true);
            m_readyArtwork.reset();
            m_uploadStage = 0;
            m_requestedTitleId = heroTitleId;
            m_requestedLogoTitleId = logoTitleId;
            ++m_requestGeneration;
            m_appliedGeneration = m_requestGeneration;
            m_holdDisplayedHero = false;
            if (i != m_current)
                beginCrossfade(i, heroTitleId);
            else {
                m_fade.setImmediate(1.f);
                m_artworkOpacity.set(1.f, 0.18f, nxui::Easing::outCubic);
            }
            DebugLog::log("[steamgriddb-ui] gpu cache hit title=%016llX logo=%016llX portrait=%d",
                          static_cast<unsigned long long>(heroTitleId),
                          static_cast<unsigned long long>(logoTitleId),
                          m_portraitBackdrop ? 1 : 0);
            return;
        }

        auto decoded = std::find_if(m_decodedCache.begin(), m_decodedCache.end(),
            [heroTitleId, logoTitleId, portrait = m_portraitBackdrop](const auto& artwork) {
                return artwork.titleId == heroTitleId
                    && artwork.logoTitleId == logoTitleId
                    && artwork.portrait == portrait
                    && !artwork.logoOnly;
            });
        if (decoded != m_decodedCache.end()) {
            if (m_pendingDecode && m_pendingDecode->state)
                m_pendingDecode->state->cancelled.store(true);
            m_requestedTitleId = heroTitleId;
            m_requestedLogoTitleId = logoTitleId;
            ++m_requestGeneration;
            decoded->generation = m_requestGeneration;
            m_readyArtwork = std::move(*decoded);
            m_decodedCache.erase(decoded);
            m_uploadStage = 0;
            m_holdDisplayedHero = false;
            DebugLog::log("[steamgriddb-ui] decoded cache hit title=%016llX logo=%016llX portrait=%d",
                          static_cast<unsigned long long>(heroTitleId),
                          static_cast<unsigned long long>(logoTitleId),
                          m_portraitBackdrop ? 1 : 0);
            return;
        }
    }

    m_requestedTitleId = heroTitleId;
    m_requestedLogoTitleId = logoTitleId;
    ++m_requestGeneration;
    // At once: kept, it takes 30 ms, and waiting here left the same background up for
    // whoever goes from game to game at an easy pace. But not while a direction is
    // held: the covers ahead are read from the same card.
    m_decodeDebounce = flying && !forceReload ? 0.20f : 0.f;
    stopBaking(); // the worker and the card are for this one
    m_readyArtwork.reset();
    m_uploadStage = 0;
    if (m_pendingDecode && m_pendingDecode->state) {
        auto& coming = m_pendingDecode->state->artwork;
        if (!forceReload && !coming.logoOnly && coming.titleId == heroTitleId && coming.logoTitleId == logoTitleId
            && coming.portrait == m_portraitBackdrop)
            coming.generation = m_requestGeneration; // it was being read ahead (its worker does not look at this)
        else
            m_pendingDecode->state->cancelled.store(true);
    }
    DebugLog::log("[steamgriddb-ui] cache miss title=%016llX logo=%016llX",
                  static_cast<unsigned long long>(heroTitleId),
                  static_cast<unsigned long long>(logoTitleId));
}

SteamGridDbBackdrop::DecodedImage SteamGridDbBackdrop::decodeImage(
    const std::string& path, int outputWidth, int outputHeight, bool fill,
    float focusX, float focusY, float zoom) {
    auto decoded = steamgriddb::artwork::decode(
        path, outputWidth, outputHeight, fill, focusX, focusY, zoom);
    DecodedImage out;
    out.rgba = std::move(decoded.rgba);
    out.width = decoded.width;
    out.height = decoded.height;
    return out;
}

void SteamGridDbBackdrop::blurHero(DecodedImage& image, int amount) {
    amount = std::clamp(amount, 0, 10);
    if (amount <= 0 || image.rgba.empty() || image.width <= 1 || image.height <= 1)
        return;

    const int outW = image.width;
    const int outH = image.height;
    // One unique radius per notch. Downsample only to keep the kernel cheap;
    // bilinear upsample so that is a stronger frost, not a nearest-neighbor jump.
    int radius = amount;
    const int iterations = amount >= 8 ? 3 : 2;

    std::vector<std::uint8_t> work = image.rgba;
    int workW = outW;
    int workH = outH;
    while (radius > 6 && workW >= 80 && workH >= 45) {
        const int nextW = std::max(1, workW / 2);
        const int nextH = std::max(1, workH / 2);
        std::vector<std::uint8_t> down(static_cast<std::size_t>(nextW) * nextH * 4u, 0);
        for (int y = 0; y < nextH; ++y) {
            const int y0 = std::min(workH - 1, y * 2);
            const int y1 = std::min(workH - 1, y0 + 1);
            for (int x = 0; x < nextW; ++x) {
                const int x0 = std::min(workW - 1, x * 2);
                const int x1 = std::min(workW - 1, x0 + 1);
                int r = 0, g = 0, b = 0, a = 0;
                const auto sample = [&](int sx, int sy) {
                    const std::uint8_t* p = work.data()
                        + (static_cast<std::size_t>(sy) * workW + sx) * 4u;
                    r += p[0]; g += p[1]; b += p[2]; a += p[3];
                };
                sample(x0, y0); sample(x1, y0); sample(x0, y1); sample(x1, y1);
                std::uint8_t* d = down.data()
                    + (static_cast<std::size_t>(y) * nextW + x) * 4u;
                d[0] = static_cast<std::uint8_t>(r / 4);
                d[1] = static_cast<std::uint8_t>(g / 4);
                d[2] = static_cast<std::uint8_t>(b / 4);
                d[3] = static_cast<std::uint8_t>(a / 4);
            }
        }
        work = std::move(down);
        workW = nextW;
        workH = nextH;
        radius = (radius + 1) / 2;
    }

    std::vector<std::uint8_t> tmp(work.size());
    auto pass = [&](const std::uint8_t* src, std::uint8_t* dst, bool horizontal) {
        for (int y = 0; y < workH; ++y) {
            for (int x = 0; x < workW; ++x) {
                int r = 0, g = 0, b = 0, a = 0, n = 0;
                for (int k = -radius; k <= radius; ++k) {
                    int xx = x;
                    int yy = y;
                    if (horizontal)
                        xx = std::clamp(x + k, 0, workW - 1);
                    else
                        yy = std::clamp(y + k, 0, workH - 1);
                    const std::uint8_t* p = src
                        + (static_cast<std::size_t>(yy) * workW + xx) * 4u;
                    r += p[0]; g += p[1]; b += p[2]; a += p[3];
                    ++n;
                }
                std::uint8_t* d = dst
                    + (static_cast<std::size_t>(y) * workW + x) * 4u;
                d[0] = static_cast<std::uint8_t>(r / n);
                d[1] = static_cast<std::uint8_t>(g / n);
                d[2] = static_cast<std::uint8_t>(b / n);
                d[3] = static_cast<std::uint8_t>(a / n);
            }
        }
    };
    std::uint8_t* src = work.data();
    std::uint8_t* dst = tmp.data();
    for (int i = 0; i < iterations; ++i) {
        pass(src, dst, true);
        pass(dst, src, false);
    }

    if (workW == outW && workH == outH) {
        image.rgba = std::move(work);
        return;
    }

    for (int y = 0; y < outH; ++y) {
        const float fy = (static_cast<float>(y) + 0.5f) * static_cast<float>(workH)
            / static_cast<float>(outH) - 0.5f;
        const int y0 = std::clamp(static_cast<int>(std::floor(fy)), 0, workH - 1);
        const int y1 = std::min(workH - 1, y0 + 1);
        const float ty = std::clamp(fy - static_cast<float>(y0), 0.f, 1.f);
        for (int x = 0; x < outW; ++x) {
            const float fx = (static_cast<float>(x) + 0.5f) * static_cast<float>(workW)
                / static_cast<float>(outW) - 0.5f;
            const int x0 = std::clamp(static_cast<int>(std::floor(fx)), 0, workW - 1);
            const int x1 = std::min(workW - 1, x0 + 1);
            const float tx = std::clamp(fx - static_cast<float>(x0), 0.f, 1.f);
            const auto sample = [&](int sx, int sy, int c) {
                return work[static_cast<std::size_t>(sy) * workW * 4u
                            + static_cast<std::size_t>(sx) * 4u
                            + static_cast<std::size_t>(c)];
            };
            std::uint8_t* d = image.rgba.data()
                + (static_cast<std::size_t>(y) * outW + x) * 4u;
            for (int c = 0; c < 4; ++c) {
                const float v00 = sample(x0, y0, c);
                const float v10 = sample(x1, y0, c);
                const float v01 = sample(x0, y1, c);
                const float v11 = sample(x1, y1, c);
                const float v0 = v00 + (v10 - v00) * tx;
                const float v1 = v01 + (v11 - v01) * tx;
                d[c] = static_cast<std::uint8_t>(v0 + (v1 - v0) * ty + 0.5f);
            }
        }
    }
}

float SteamGridDbBackdrop::sampleLuminance(const DecodedImage& image) {
    if (image.rgba.empty() || image.width <= 0 || image.height <= 0)
        return -1.f;
    // Sparse grid (~32×18) — cheap enough for the decode worker thread.
    const int stepX = std::max(1, image.width / 32);
    const int stepY = std::max(1, image.height / 18);
    double sum = 0.0;
    int count = 0;
    for (int y = 0; y < image.height; y += stepY) {
        for (int x = 0; x < image.width; x += stepX) {
            const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width)
                                   + static_cast<std::size_t>(x)) * 4u;
            if (i + 2 >= image.rgba.size())
                continue;
            const float r = image.rgba[i] / 255.f;
            const float g = image.rgba[i + 1] / 255.f;
            const float b = image.rgba[i + 2] / 255.f;
            sum += 0.2126 * r + 0.7152 * g + 0.0722 * b;
            ++count;
        }
    }
    return count > 0 ? static_cast<float>(sum / count) : -1.f;
}

bool SteamGridDbBackdrop::useFullHeroOpacity() const {
    // Full-opacity heroes are single-row only; folder grid stays dimmed.
    return m_layoutMode == AppLayoutMode::DynamicLine;
}

const nxui::Texture* SteamGridDbBackdrop::displayedHero() const {
    if (!m_enabled || !isVisible())
        return nullptr;
    if (m_artworkOpacity.value() <= 0.05f)
        return nullptr;
    const auto& set = m_sets[m_current];
    return set.hasHero && set.hero.valid() ? &set.hero : nullptr;
}

float SteamGridDbBackdrop::displayedHeroLuminance() const {
    if (!hasDisplayedHero())
        return -1.f;
    return m_sets[m_current].heroLuminance;
}

void SteamGridDbBackdrop::startPendingDecode(std::uint64_t heroTitleId,
                                             std::uint64_t logoTitleId,
                                             bool portrait,
                                             bool logoOnly) {
    auto state = std::make_shared<DecodeState>();
    state->artwork.titleId = heroTitleId;
    state->artwork.logoTitleId = logoTitleId;
    state->artwork.portrait = portrait;
    state->artwork.logoOnly = logoOnly;
    // Focused current-orientation jobs carry the request generation; opposite
    // warm / neighbour prefetch stay generation 0 so they land in the cache.
    state->artwork.generation =
        (heroTitleId == m_requestedTitleId
         && logoTitleId == m_requestedLogoTitleId
         && portrait == m_portraitBackdrop)
            ? m_requestGeneration
            : 0;

    const int heroW = m_heroW;
    const int heroH = m_heroH;
    const int blur = m_heroBlur;
    auto work = [state, heroTitleId, logoTitleId, heroW, heroH, blur, portrait,
                 logoOnly]() {
        if (state->cancelled.load()) return; // gone by while it waited its turn
        const auto started = std::chrono::steady_clock::now();
        // Asked here, not on the UI thread: each is a metadata.json read, 10 to
        // 30 ms on every focus move. (A game whose background is off keeps its logo.)
        if (!logoOnly && heroTitleId != 0 && heroW > 0 && heroH > 0
            && SteamGridDbManager::changesBackground(heroTitleId)) {
            auto picture = heroPicture(heroTitleId, heroW, heroH, blur, portrait, state->cancelled);
            state->artwork.hero = std::move(picture.image);
            state->artwork.heroLuminance = picture.luminance;
            state->artwork.bake = std::move(picture.bake);
        }
        if (!state->cancelled.load() && logoTitleId != 0) {
            state->artwork.logo = decodeImage(
                SteamGridDbManager::logoPath(logoTitleId), 384, 192, false);
        }
        state->artwork.decodeMilliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count();
    };

    PendingDecode pending;
    pending.state = state;
    if (m_threadPool)
        // The focused one goes before the covers waiting; the neighbours after.
        pending.future = m_threadPool->submit(std::move(work), state->artwork.generation != 0);
    else
        pending.future = std::async(std::launch::async, std::move(work));
    m_pendingDecode = std::move(pending);
}

// Fixed canvases let both double-buffer slots reuse their existing MemBlocks.
// Per-title fill/focus come from metadata.json (Customize Hero); default is
// center fill.
SteamGridDbBackdrop::Picture SteamGridDbBackdrop::heroPicture(std::uint64_t titleId, int width, int height, int blur,
                                                              bool portrait, const std::atomic<bool>& cancelled) {
    const auto presentation = SteamGridDbManager::heroPresentation(titleId, portrait);
    return pictureOf(SteamGridDbManager::heroPath(titleId), width, height, blur, presentation.fill, presentation.focusX,
                     presentation.focusY, presentation.activeZoom(), cancelled);
}

const nxui::Texture* SteamGridDbBackdrop::heroOf(std::uint64_t titleId) const {
    const auto& set = m_sets[static_cast<std::size_t>(m_current)];
    return set.hasHero && set.titleId == titleId && set.portrait == m_portraitBackdrop && set.hero.valid() ? &set.hero : nullptr;
}

const nxui::Texture* SteamGridDbBackdrop::logoOf(std::uint64_t titleId) const {
    const auto& set = m_sets[static_cast<std::size_t>(m_current)];
    return set.hasLogo && set.logoTitleId == titleId && set.logo.valid() ? &set.logo : nullptr;
}

bool SteamGridDbBackdrop::showsHero(std::uint64_t titleId) const {
    const auto* hero = heroOf(titleId);
    return hero && hero == displayedHero() && m_fade.value() > 0.5f;
}

nxui::Rect SteamGridDbBackdrop::logoRectOf(std::uint64_t titleId) const {
    const auto* logo = logoOf(titleId);
    if (!logo || !showsHero(titleId) || !m_showLogo || m_layoutMode != AppLayoutMode::DynamicLine
        || m_fade.value() * m_artworkOpacity.value() < 0.98f) return {};
    return containRect(*logo, m_logoArea, m_logoAlign);
}

bool SteamGridDbBackdrop::Scene::upload(const DecodedImage& image, nxui::Texture& into, nxui::GpuDevice& gpu,
                                        nxui::Renderer& renderer) {
    if (image.rgba.empty()) return false;
    return image.blocks ? into.loadFromBlocks(gpu, renderer, image.rgba.data(), image.rgba.size(), image.width, image.height)
                        : into.loadFromPixels(gpu, renderer, image.rgba.data(), image.width, image.height);
}

std::function<void()> SteamGridDbBackdrop::sceneReader(std::uint64_t titleId, std::shared_ptr<Scene> into) const {
    const bool portrait = m_portraitBackdrop, sized = m_heroW > 0 && m_heroH > 0; // (not where HOME goes without them)
    const int width = sized ? m_heroW : portrait ? 360 : 640, height = sized ? m_heroH : portrait ? 640 : 360;
    return [titleId, into = std::move(into), portrait, width, height, blur = m_heroBlur]() {
        if (!SteamGridDbManager::changesBackground(titleId)) return;
        const std::atomic<bool> never{false};
        into->hero = heroPicture(titleId, width, height, blur, portrait, never).image;
        if (!into->hero.rgba.empty()) into->logo = decodeImage(SteamGridDbManager::logoPath(titleId), 384, 192, false);
    };
}

SteamGridDbBackdrop::Picture SteamGridDbBackdrop::pictureOf(const std::string& source, int width, int height, int blur,
                                                            bool fill, float focusX, float focusY, float zoom,
                                                            const std::atomic<bool>& cancelled) {
    Picture out;
    steamgriddb::artwork::Baked place;
    const auto placeNow = [=]() {
        return steamgriddb::artwork::bakedOf(source, width, height, blur, fill, focusX, focusY, zoom);
    };
    if (kKeepsBlocks) {
        // Ready since the last time: the blur was half of the wait.
        place = placeNow();
        auto kept = place.stamp != 0 ? switchu::covers::read(place.path) : std::vector<switchu::covers::Cover>{};
        if (kept.size() == 1 && kept[0].stamp == place.stamp && kept[0].w == (width & ~3) && kept[0].h == (height & ~3)) {
            out.image = {std::move(kept[0].blocks), kept[0].w, kept[0].h, true};
            out.luminance = static_cast<float>(kept[0].color) / 1000.f;
            return out;
        }
    }
    const auto decoded = [=](const std::atomic<bool>& stop) {
        if (stop.load()) return DecodedImage{};
        auto image = decodeImage(source, width, height, fill, focusX, focusY, zoom);
        if (blur > 0 && !stop.load()) blurHero(image, blur);
        return image;
    };
    out.image = decoded(cancelled);
    if (cancelled.load() || out.image.rgba.empty()) return out;
    out.luminance = sampleLuminance(out.image);
    if (place.stamp == 0) return out;
    out.bake = std::make_shared<Bake>();
    out.bake->image = [decoded, placeNow, stamp = place.stamp](const std::atomic<bool>& stop) {
        return placeNow().stamp == stamp ? decoded(stop) : DecodedImage{}; // (another picture by now)
    };
    out.bake->place = std::move(place);
    out.bake->luminance = out.luminance;
    return out;
}

void SteamGridDbBackdrop::keep(std::shared_ptr<Bake> bake) {
    if (!bake || std::any_of(m_bakes.begin(), m_bakes.end(), [&](const auto& other) {
            return other->place.path == bake->place.path;
        }))
        return;
    if (m_bakes.size() >= kBakesWaiting) m_bakes.erase(m_bakes.begin());
    m_bakes.push_back(std::move(bake));
}

// While the game stays the same: what it showed as the GPU takes it, for the next time.
void SteamGridDbBackdrop::tendBakes(float dt, bool active) {
    m_stillFor = active ? 0.f : m_stillFor + dt;
    if (m_baking) {
        if (!m_baking->done.load()) return;
        if (m_baking->stop.load()) {
            m_baking->stop.store(false);
            m_baking->done.store(false);
            keep(std::move(m_baking));
        }
        m_baking.reset();
    }
    if (m_bakes.empty() || m_stillFor < kBakeAfterSeconds || m_pendingDecode || m_readyArtwork || m_preloadPaused
        || !m_threadPool || !m_threadPool->acceptingTasks())
        return;
    m_baking = std::move(m_bakes.front());
    m_bakes.erase(m_bakes.begin());
    m_threadPool->submitQuiet([bake = m_baking]() {
        const auto started = std::chrono::steady_clock::now();
        switchu::covers::Cover kept;
        kept.stamp = bake->place.stamp;
        kept.color = static_cast<int>(std::lround(bake->luminance * 1000.f));
        const DecodedImage image = bake->image(bake->stop);
        if (!image.rgba.empty() && !bake->stop.load())
            kept.blocks = switchu::bc7::encode(image.rgba.data(), image.width, image.height, kept.w, kept.h, &bake->stop);
        if (!kept.blocks.empty()) {
            std::vector<switchu::covers::Cover> one;
            one.push_back(std::move(kept));
            const bool saved = switchu::covers::write(bake->place.path, one, &bake->stop);
            DebugLog::log("[steamgriddb-ui] picture kept: saved=%d in %ldms path=%s", saved ? 1 : 0,
                          static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - started).count()), bake->place.path.c_str());
        }
        bake->done.store(true);
    });
}

void SteamGridDbBackdrop::beginCrossfade(int nextSet, std::uint64_t titleId) {
    m_sets[nextSet].titleId = titleId;
    m_sets[nextSet].logoTitleId = m_requestedLogoTitleId;
    m_current = nextSet;
    m_holdDisplayedHero = false;
    m_fade.setImmediate(0.f);
    m_fade.set(1.f, m_fadeSeconds, nxui::Easing::outCubic);
    m_artworkOpacity.set(1.f, 0.18f, nxui::Easing::outCubic);
}

nxui::Rect SteamGridDbBackdrop::fillRect(const nxui::Texture& texture,
                                         const nxui::Rect& area,
                                         float focusX, float focusY) {
    if (!texture.valid()) return area;
    focusX = std::clamp(focusX, 0.f, 1.f);
    focusY = std::clamp(focusY, 0.f, 1.f);
    const float scale = std::max(area.width / texture.width(), area.height / texture.height());
    const float w = texture.width() * scale;
    const float h = texture.height() * scale;
    return {area.x + (area.width - w) * focusX, area.y + (area.height - h) * focusY, w, h};
}

nxui::Rect SteamGridDbBackdrop::containRect(const nxui::Texture& texture,
                                            const nxui::Rect& area, const nxui::Vec2& align) {
    if (!texture.valid()) return area;
    const float scale = std::min(area.width / texture.width(), area.height / texture.height());
    const float w = texture.width() * scale;
    const float h = texture.height() * scale;
    return {area.x + (area.width - w) * align.x, area.y + (area.height - h) * align.y, w, h};
}

bool SteamGridDbBackdrop::showsLogo(std::uint64_t titleId) const {
    if (!m_enabled || !m_showLogo || titleId == 0 || !SteamGridDbManager::hasLogoFile(titleId)) return false;
    // Once it is read, only if it could be.
    return m_requestedLogoTitleId != titleId || m_appliedGeneration != m_requestGeneration
        || m_sets[static_cast<std::size_t>(m_current)].hasLogo;
}

void SteamGridDbBackdrop::drawSet(nxui::Renderer& renderer,
                                  const ArtworkSet& set,
                                  float alpha) const {
    if (alpha <= 0.002f) return;
    const nxui::Rect screen = rect();

    if (set.hasHero && set.hero.valid()) {
        const bool fullHero = useFullHeroOpacity();
        const float heroAlpha = fullHero ? 0.94f : 0.24f;
        // Decode already applied per-title crop onto the hero canvas — stretch
        // to the screen rect (center) so we do not double-bias the focus.
        renderer.pushClipRect(screen);
        renderer.drawTexture(&set.hero, fillRect(set.hero, screen, 0.5f, 0.5f),
                             nxui::Color::white().withAlpha(alpha * heroAlpha));
        renderer.popClipRect();
        // Soft bottom scrim so chrome stays legible over bright/dark heroes.
        if (fullHero) {
            renderer.drawGradientRect(
                screen,
                nxui::Color(0.f, 0.f, 0.f, 0.04f * alpha),
                nxui::Color(0.f, 0.f, 0.f, 0.46f * alpha));
        }
    }

    drawLogo(renderer, set, alpha);
}

void SteamGridDbBackdrop::drawLogoOf(nxui::Renderer& renderer, std::uint64_t titleId, float alpha) const {
    const auto& set = m_sets[static_cast<std::size_t>(m_current)];
    if (m_enabled && titleId != 0 && set.logoTitleId == titleId) drawLogo(renderer, set, alpha);
}

void SteamGridDbBackdrop::drawLogo(nxui::Renderer& renderer, const ArtworkSet& set, float alpha) const {
    if (m_layoutMode != AppLayoutMode::DynamicLine || (m_hiddenLogo != 0 && set.logoTitleId == m_hiddenLogo)) return;

    if (m_showLogo && set.hasLogo && set.logo.valid()) {
        // containRect constrains the logo inside its band.
        renderer.drawTexture(&set.logo, containRect(set.logo, m_logoArea, m_logoAlign),
                             nxui::Color::white().withAlpha(0.96f * alpha));
    }
}

void SteamGridDbBackdrop::onUpdate(float dt) {
    m_fade.update(std::min(dt, 0.04f));
    m_artworkOpacity.update(std::min(dt, 0.04f));
    m_sinceRequest += dt;
    if (m_preloadGapSec > 0.f)
        m_preloadGapSec = std::max(0.f, m_preloadGapSec - dt);

    if (m_pendingDecode
        && m_pendingDecode->future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            m_pendingDecode->future.get();
        } catch (...) {
        }
        auto state = std::move(m_pendingDecode->state);
        m_pendingDecode.reset();
        if (state && !state->cancelled.load()) keep(std::move(state->artwork.bake));
        if (state && !state->cancelled.load()
            && state->artwork.titleId == m_requestedTitleId
            && state->artwork.logoTitleId == m_requestedLogoTitleId
            && state->artwork.portrait == m_portraitBackdrop
            && state->artwork.generation == m_requestGeneration) {
            DebugLog::log("[steamgriddb-ui] decoded title=%016llX logo=%016llX in %ldms hero=%d %dx%d kept=%d blur=%d logo=%d portrait=%d",
                          static_cast<unsigned long long>(state->artwork.titleId),
                          static_cast<unsigned long long>(state->artwork.logoTitleId),
                          state->artwork.decodeMilliseconds,
                          state->artwork.hero.rgba.empty() ? 0 : 1,
                          state->artwork.hero.width, state->artwork.hero.height,
                          state->artwork.hero.blocks ? 1 : 0, m_heroBlur,
                          state->artwork.logo.rgba.empty() ? 0 : 1,
                          state->artwork.portrait ? 1 : 0);
            const bool hasArtwork = state->artwork.logoOnly
                                 || !state->artwork.hero.rgba.empty()
                                 || !state->artwork.logo.rgba.empty();
            if (hasArtwork) {
                m_readyArtwork = std::move(state->artwork);
                m_uploadStage = 0;
            } else {
                m_missingArtworkTitleIds.push_back(state->artwork.titleId);
                if (m_missingArtworkTitleIds.size() > kMissingCacheLimit)
                    m_missingArtworkTitleIds.erase(m_missingArtworkTitleIds.begin());
                m_appliedGeneration = m_requestGeneration;
                m_artworkOpacity.set(0.f, 0.22f, nxui::Easing::outCubic);
            }
        } else if (state && !state->cancelled.load()
                   && !state->artwork.logoOnly
                   && (!state->artwork.hero.rgba.empty()
                       || !state->artwork.logo.rgba.empty())
                   && (std::find(m_preloadTitleIds.begin(), m_preloadTitleIds.end(),
                                 state->artwork.titleId) != m_preloadTitleIds.end()
                       // Opposite-orientation warm for the focused title.
                       || (state->artwork.titleId == m_requestedTitleId
                           && state->artwork.portrait != m_portraitBackdrop))) {
            DebugLog::log("[steamgriddb-ui] prefetched title=%016llX in %ldms hero=%d %dx%d blur=%d logo=%d portrait=%d",
                          static_cast<unsigned long long>(state->artwork.titleId),
                          state->artwork.decodeMilliseconds,
                          state->artwork.hero.rgba.empty() ? 0 : 1,
                          state->artwork.hero.width, state->artwork.hero.height,
                          m_heroBlur,
                          state->artwork.logo.rgba.empty() ? 0 : 1,
                          state->artwork.portrait ? 1 : 0);
            m_decodedCache.erase(
                std::remove_if(m_decodedCache.begin(), m_decodedCache.end(),
                    [&state](const auto& artwork) {
                        return artwork.titleId == state->artwork.titleId
                            && artwork.logoTitleId == state->artwork.logoTitleId
                            && artwork.portrait == state->artwork.portrait;
                    }),
                m_decodedCache.end());
            if (state->artwork.hero.blocks) m_preloadGapSec *= 0.25f; // a quarter of the read
            m_decodedCache.push_back(std::move(state->artwork));
            if (m_decodedCache.size() > decodedCacheLimit())
                m_decodedCache.erase(m_decodedCache.begin());
        } else if (state && !state->cancelled.load()
                   && std::find(m_preloadTitleIds.begin(), m_preloadTitleIds.end(),
                                state->artwork.titleId) != m_preloadTitleIds.end()
                   && state->artwork.hero.rgba.empty()
                   && state->artwork.logo.rgba.empty()) {
            if (std::find(m_missingArtworkTitleIds.begin(),
                          m_missingArtworkTitleIds.end(), state->artwork.titleId)
                == m_missingArtworkTitleIds.end()) {
                m_missingArtworkTitleIds.push_back(state->artwork.titleId);
                if (m_missingArtworkTitleIds.size() > kMissingCacheLimit)
                    m_missingArtworkTitleIds.erase(m_missingArtworkTitleIds.begin());
            }
        }
    }

    if (m_readyArtwork && m_readyArtwork->generation != m_requestGeneration) {
        m_readyArtwork.reset();
        m_uploadStage = 0;
    }

    if (m_readyArtwork) {
        auto& decoded = *m_readyArtwork;
        if (decoded.logoOnly) {
            // Keep the on-screen hero; swap logo on the current set only.
            // Never touch m_fade / m_artworkOpacity — that is what made override
            // scrubbing flash the shared folder hero.
            auto& target = m_sets[m_current];
            if (m_uploadStage == 0) {
                if (!decoded.logo.rgba.empty()) {
                    target.hasLogo = target.logo.loadFromPixels(
                        m_gpu, m_renderer, decoded.logo.rgba.data(),
                        decoded.logo.width, decoded.logo.height);
                } else {
                    target.hasLogo = false;
                }
                target.logoTitleId = decoded.logoTitleId;
                target.titleId = decoded.titleId;
                decoded.logo.rgba.clear();
                m_appliedGeneration = decoded.generation;
                m_readyArtwork.reset();
                m_uploadStage = 0;
                m_showPreviousDuringCrossfade = false;
                m_holdDisplayedHero = false;
                m_fade.setImmediate(1.f);
                m_artworkOpacity.setImmediate(1.f);
            }
            return;
        }

        auto& target = m_sets[1 - m_current];
        if (m_uploadStage == 0) {
            if (m_showPreviousDuringCrossfade && m_fade.value() < kFadedIn) return; // it is still seen, on its way out
            target.titleId = 0; // what it had is no more
            if (m_waitForGpuBeforeUpload) {
                // The inactive set may still be referenced by an in-flight
                // crossfade command buffer. Replacing its image storage before
                // the queue drains causes a GPU read page fault.
                DebugLog::log("[steamgriddb-ui] draining GPU before forced backdrop upload title=%016lX",
                              static_cast<unsigned long>(decoded.titleId));
                m_gpu.waitIdle();
#ifdef NXUI_BACKEND_DEKO3D
                m_renderer.reclaimReleasedTextureSlotsAfterIdle();
#endif
                m_waitForGpuBeforeUpload = false;
            }
            target.portrait = decoded.portrait;
            target.logoTitleId = decoded.logoTitleId;
            const DecodedImage& hero = decoded.hero;
            target.hasHero = Scene::upload(hero, target.hero, m_gpu, m_renderer);
            target.heroLuminance = target.hasHero ? decoded.heroLuminance : -1.f;
            decoded.hero.rgba.clear();
        } else if (m_uploadStage == 1) {
            target.hasLogo = !decoded.logo.rgba.empty()
                && target.logo.loadFromPixels(m_gpu, m_renderer, decoded.logo.rgba.data(),
                                              decoded.logo.width, decoded.logo.height);
            decoded.logo.rgba.clear();
        }
        ++m_uploadStage;
        if (m_uploadStage >= 2) {
            const int next = 1 - m_current;
            const std::uint64_t titleId = decoded.titleId;
            m_appliedGeneration = decoded.generation;
            m_readyArtwork.reset();
            m_uploadStage = 0;
            beginCrossfade(next, titleId);
        }
        return; // Strictly cap artwork uploads to one per frame.
    }

    if (!m_pendingDecode && m_appliedGeneration != m_requestGeneration) {
        m_decodeDebounce = std::max(0.f, m_decodeDebounce - dt);
        if (m_decodeDebounce <= 0.f)
            startPendingDecode(m_requestedTitleId, m_requestedLogoTitleId,
                               m_portraitBackdrop);
    } else if (!m_pendingDecode && !m_readyArtwork
               && !m_preloadPaused && m_preloadGapSec <= 0.f
               && m_sinceRequest >= kFlyingSeconds) {
        // Warm the opposite Customize Hero slot for the focused title so Flip-
        // Grip / landscape rotates can swap crops without a post-flip hitch.
        if (m_requestedTitleId != 0
            && m_appliedGeneration == m_requestGeneration
            && !(m_oppositeWarmCheckedGen == m_requestGeneration
                 && m_oppositeWarmCheckedPortrait == m_portraitBackdrop)) {
            const bool opposite = !m_portraitBackdrop;
            // Most titles have no Customize Hero entry (cached check): skip
            // the two metadata.json reads on every focus move.
            const bool differs = SteamGridDbManager::hasHeroPresentation(m_requestedTitleId)
                && !presentationEqual(
                       SteamGridDbManager::heroPresentation(m_requestedTitleId,
                                                            m_portraitBackdrop),
                       SteamGridDbManager::heroPresentation(m_requestedTitleId, opposite));
            if (differs
                && !hasGpuArtwork(m_requestedTitleId, opposite)
                && !hasDecodedArtwork(m_requestedTitleId, opposite)) {
                DebugLog::log("[steamgriddb-ui] orientation warm title=%016llX portrait=%d",
                              static_cast<unsigned long long>(m_requestedTitleId),
                              opposite ? 1 : 0);
                startPendingDecode(m_requestedTitleId, m_requestedLogoTitleId, opposite);
                m_preloadGapSec = m_preloadMinInterval;
                return;
            }
            // Nothing to warm for this request: don't re-read the metadata
            // files until a new request (or a cache invalidation) arrives.
            m_oppositeWarmCheckedGen = m_requestGeneration;
            m_oppositeWarmCheckedPortrait = m_portraitBackdrop;
        }
        for (std::uint64_t titleId : m_preloadTitleIds) {
            const bool decoded = hasDecodedArtwork(titleId, m_portraitBackdrop);
            const bool missing = std::find(m_missingArtworkTitleIds.begin(),
                                           m_missingArtworkTitleIds.end(), titleId)
                != m_missingArtworkTitleIds.end();
            if (!decoded && !missing && !hasGpuArtwork(titleId, m_portraitBackdrop)) {
                DebugLog::log("[steamgriddb-ui] prefetch scheduled title=%016llX",
                              static_cast<unsigned long long>(titleId));
                startPendingDecode(titleId, titleId, m_portraitBackdrop);
                m_preloadGapSec = m_preloadMinInterval;
                break;
            }
        }
    }
}

void SteamGridDbBackdrop::onRender(nxui::Renderer& renderer) {
    if (!m_enabled || opacity() <= 0.002f) return;
    const float t = std::clamp(m_fade.value(), 0.f, 1.f);
    const float artworkOpacity = std::clamp(m_artworkOpacity.value(), 0.f, 1.f)
                               * opacity();
    if (m_showPreviousDuringCrossfade)
        drawSet(renderer, m_sets[1 - m_current], (1.f - t) * artworkOpacity);
    drawSet(renderer, m_sets[m_current], t * artworkOpacity);
}
