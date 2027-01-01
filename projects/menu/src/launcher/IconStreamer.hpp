#pragma once

#include <chrono>
#include "core/AppLayoutMode.hpp"
#include "core/Loop.hpp"
#include "core/RowPlace.hpp"
#include "CoverStore.hpp"
#include <nxui/core/Texture.hpp>
#include <nxui/core/GpuDevice.hpp>
#include <nxui/core/Renderer.hpp>
#include <nxui/core/ThreadPool.hpp>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <cstdint>
#include <functional>
#include <future>
#include <atomic>

class GlossyIcon;

// Streams icon textures on demand based on the currently visible page.
// Loaded textures are kept for a small window around the current page, so
// nearby navigation is instant without letting GPU memory grow unbounded.
class IconStreamer {
public:
    using IconDataLoader = std::function<std::vector<uint8_t>(uint64_t titleId)>;

    struct DecodedIcon {
        std::vector<uint8_t> rgba;
        int w = 0, h = 0;
        int color = -1; // of the whole of it, as a folder's (coverColor())
        // rgba holds BC7 blocks, from the cover's own file (CoverStore.hpp);
        // stamp is then what that file was made from.
        bool packed = false;
        std::uint64_t stamp = 0;
    };

    // CPU-only helper. Safe on a ThreadPool worker; upload stays on the UI thread.
    static DecodedIcon decodeIconData(const std::vector<uint8_t>& data);

    // A title's 2x1 card: its wide cover, or the hero with the logo on it. Empty
    // when it has neither. For a worker too.
    static DecodedIcon decodeWideCard(std::uint64_t titleId, int width, int height);

    // What a title's tile loads, from its baked cache. For a worker too.
    static DecodedIcon decodeTitle(std::uint64_t titleId, RowShape art, const IconDataLoader& loader,
                                   std::vector<uint8_t> compressed, const std::atomic<bool>& cancelled);

    // Prepare icon metadata for all apps after the app list has been fetched.
    void init(int appCount);
    void setIconDataLoader(IconDataLoader loader);
    // Which art the tiles take: Square, Tall or Wide, or Mixed when each title
    // has its own (the query says which). Every texture remembers the art it
    // holds: one of another kind stays on its tile only until its own arrives,
    // wherever it was meanwhile (another page, a folder). True when it changed.
    using ArtQuery = std::function<RowShape(std::uint64_t)>;
    void setArtQuery(ArtQuery query) { m_artQuery = std::move(query); }
    bool setArtShape(RowShape shape);
    RowShape artShape() const { return m_artShape; }
    void setThreadPool(nxui::ThreadPool* pool) { m_threadPool = pool; }
    void setTitleId(int appIndex, uint64_t titleId);
    void setIconData(int appIndex, std::vector<uint8_t> compressed);
    void resize(int appCount);
    void setPinnedIndex(int appIndex);
    void clearPinnedIndex();

    // Call when the visible page changes (or on first display).
    // Decodes + uploads textures for the new visible range and evicts
    // textures that are no longer needed.  Updates GlossyIcon texture
    // pointers directly.
    void onPageChanged(int currentPage, int iconsPerPage,
                       nxui::GpuDevice& gpu, nxui::Renderer& ren,
                       const std::vector<std::shared_ptr<GlossyIcon>>& allIcons);

    // Force-reload textures for the current page (e.g. after a theme change
    // that resets the GPU pool).
    void forceReload(int currentPage, int iconsPerPage,
                     nxui::GpuDevice& gpu, nxui::Renderer& ren,
                     const std::vector<std::shared_ptr<GlossyIcon>>& allIcons);

    // Reload one title in place (for an icon override) without destroying the
    // complete GPU pool or stalling on unrelated textures.
    void reloadTitle(uint64_t titleId, int currentPage, int iconsPerPage,
                     nxui::GpuDevice& gpu, nxui::Renderer& ren,
                     const std::vector<std::shared_ptr<GlossyIcon>>& allIcons);

    /// Drop cached compressed bytes for one title so the next page stream
    /// re-reads via the icon data loader (e.g. 2x3 grid tiles switching to poster).
    void invalidateTitleArt(uint64_t titleId);
    // Uninstalled: its covers go from the SD.
    void forgetGoneTitle(std::uint64_t titleId);

    // The covers from their one file (CoverStore.hpp). At the very start those of the
    // screen HOME was left on, that go up together the first time their page is asked
    // for; the others once HOME has read its own pictures: together they made it late.
    // Only those of the shape HOME wears now: the pack keeps other shapes' too.
    void readLastScreen(nxui::ThreadPool& pool);
    void readOtherCovers(); // once: the calls after it do nothing
    bool coversArriving() const { return m_readOpen || !m_heldDone; } // onPageChanged() puts them up
    // For a worker, as HOME is left: writes down which ones those are.
    std::function<void()> noteScreen(int currentPage, int iconsPerPage) const;
    // While nothing else is going on: compresses the covers that are not yet,
    // one at a time, and checks those that were read ahead. Then, when `allIn` (all
    // that HOME has are up), the one file for the next start.
    void tendCovers(bool allIn);
    // A title is starting: HOME waits for its workers to close, so none of that.
    void setLeaving(bool leaving);

    // Temporarily allow more decodes and uploads per frame, e.g. right after a
    // fast HOME return so the visible page fills in at once instead of one icon
    // per frame. Reverts to the normal limits by itself.
    void startBurst(float seconds);

    // After splash handoff: keep single-row neighbor warming tight, then widen
    // gradually so radius does not jump 2→4 in one frame. Reverts by itself.
    void startSoftLanding(float tightSeconds, int tightRadius = 2,
                          float widenSeconds = 0.f, int widenRadius = 3);
    bool softLandingActive() const { return inSoftLanding(); }

    // GPU uploads performed during the last onPageChanged / pumpShadowPrefetch.
    int lastUploadsThisFrame() const { return m_lastUploadsThisFrame; }

    // Cap neighbor page radius while Frame Tap viewer light path is active.
    // Pass <0 to clear the cap (back to all that are seen).
    void setPageCacheRadiusCap(int radius);
    // Other pages, or the rest of the row, still have icons to load.
    bool needsNeighbourLoads(int currentPage, int iconsPerPage,
                             const nxui::GpuDevice& gpu) const;
    int pageCacheRadiusCap() const { return m_pageCacheRadiusCap; }

    // Single-row carousel: keep the visible ~5-up shelf (±2) warm even when
    // soft-landing / light-path caps would otherwise shrink radius.
    void setCarouselWarmFloor(bool enabled) { m_carouselWarmFloor = enabled; }
    // Endless row: the last games are the first one's neighbours.
    void setLoops(bool loops) { m_loops = loops; }
    // The tiles of a row that are seen: switchu::row::Frame's.
    void setRowView(int radius, int lead) { m_rowRadius = radius; m_rowLead = lead; }

    // Destroy GPU textures on free pool slots. onPageChanged normally keeps
    // them for reuse; Frame Tap needs the bytes returned to process free.
    void releaseUnusedGpuMemory();
    // Retire at most maxCount free-slot MemBlocks (1/frame idle drip).
    int releaseUnusedGpuMemoryDrip(int maxCount = 1);

    // Hard reclaim: destroy every pool texture except keepAppIndex (−1 = none).
    // Launch/resume path — soft eviction left ~25 MiB bound (soak 2026-10-27).
    void releaseAllGpuExcept(int keepAppIndex);

    // Off-screen art prefetch for layout transitions: decode destination art
    // (poster or icon) by titleId without touching textures already shown on
    // tiles. pumpShadowPrefetch() uploads a few GPU textures per frame so the
    // loader animation keeps running; installShadowPrefetch() only attaches.
    void cancelShadowPrefetch();
    void startShadowPrefetch(RowShape shape,
                             const std::vector<std::uint64_t>& titleIds);
    void pumpShadowPrefetch(nxui::GpuDevice& gpu, nxui::Renderer& ren);
    bool shadowPrefetchReady() const;
    void installShadowPrefetch(
        const std::vector<std::shared_ptr<GlossyIcon>>& allIcons);

    // Release everything (textures + compressed data).
    void clear();
    void cancelPending();

    // Keep internal compressed data and loaded-slot mappings aligned when
    // app entries are swapped in the grid model.
    bool swapIndices(int a, int b);

    // Update indices after a catalogue refresh while retaining textures for
    // titles that still exist. This avoids tearing down the complete GPU icon
    // cache just because one application was installed or removed.
    void reconcileTitleIds(const std::vector<uint64_t>& titleIds);
    void reconcileCatalog(IconStreamer&& catalog);

    int  iconCount()         const { return (int)m_appToSlot.size(); }
    bool hasData(int index)  const;
    bool needsVisibleLoads(int currentPage, int iconsPerPage, bool logMissing = false) const;

    // Soak inventory: bound slots vs free-with-MemBlock vs empty free.
    struct PoolInventory {
        int slots = 0;
        int bound = 0;
        int freeWithTex = 0;
        int freeEmpty = 0;
        std::size_t compressedBytes = 0;
        int pendingDecodes = 0;
    };
    PoolInventory poolInventory() const;

private:
    struct DecodeState {
        DecodedIcon decoded;
        bool failed = false;
        std::atomic<bool> cancelled{false};
    };

    struct PendingDecode {
        uint64_t titleId = 0;
        RowShape art = RowShape::Square;
        std::shared_ptr<DecodeState> state;
        std::future<void> future;
    };

    // Transient compressed JPEG/PNG bytes, normally only used for prefetched
    // data. App icons are otherwise fetched on demand and released after upload.
    std::vector<std::vector<uint8_t>> m_compressed;
    std::vector<uint64_t> m_titleIds;
    RowShape m_artShape = RowShape::Square;
    ArtQuery m_artQuery;
    IconDataLoader m_iconLoader;
    nxui::ThreadPool* m_threadPool = nullptr;
    std::vector<PendingDecode> m_pendingDecodes;
    std::vector<uint64_t> m_failedTitleIds;

    // Pool of reusable GPU textures.
    struct TexSlot {
        nxui::Texture texture;
        int appIndex = -1;   // which app currently occupies this slot (-1 = free)
        // Art of a title that left the model (folder open/close); reattached
        // by reconcileTitleIds instead of reloading from the SD.
        uint64_t parkedTitle = 0;
        RowShape art = RowShape::Square;
        bool outdated = false; // its picture was changed since
        int color = -1;
        bool packed = false;
        bool settled = false; // its cover's file is up to date
        std::uint64_t stamp = 0;
    };

    struct ShadowPrefetchEntry {
        std::uint64_t titleId = 0;
        RowShape art = RowShape::Square;
        DecodedIcon decoded;
        std::unique_ptr<TexSlot> slot;
        bool failed = false;
        bool decodedReady = false;
        bool uploaded = false;
        std::shared_ptr<DecodeState> state;
        std::future<void> future;
    };
    std::vector<ShadowPrefetchEntry> m_shadowPrefetch;
    RowShape m_shadowArtShape = RowShape::Square;
    static constexpr int kShadowUploadsPerPump = 1;

    // What a title loads now, and whether its texture holds something else.
    RowShape wantedArt(std::uint64_t titleId, RowShape shape) const;
    bool isArtStale(int appIndex) const;
    void forgetParkedArt(std::uint64_t titleId);

    // Compressed icon bytes of titles that left the model, same reason.
    std::unordered_map<uint64_t, std::vector<uint8_t>> m_parkedCompressed;
    std::vector<std::unique_ptr<TexSlot>> m_pool;

    static DecodedIcon loadCover(std::uint64_t titleId, RowShape art, const IconDataLoader& loader,
                                 std::vector<uint8_t> compressed, bool renewed,
                                 const std::atomic<bool>& cancelled);
    static bool upload(TexSlot& slot, nxui::GpuDevice& gpu, nxui::Renderer& ren, const DecodedIcon& icon, RowShape art);
    int takeSlot(int appIndex, const nxui::GpuDevice& gpu, const std::vector<std::shared_ptr<GlossyIcon>>& allIcons);
    void forgetCover(std::uint64_t titleId);
    std::vector<int> appsOnScreen(int currentPage, int iconsPerPage) const;
    void takeArrived();
    int placeHeld(const std::vector<int>& apps, int most, std::uint64_t margin, nxui::GpuDevice& gpu,
                  nxui::Renderer& ren, const std::vector<std::shared_ptr<GlossyIcon>>& allIcons);
    void packCovers();

    struct ReadAhead {
        std::mutex lock; // of the first two
        std::vector<switchu::covers::Cover> has, arrived; // what the pack has, with no blocks; what is read
        std::atomic<int> reading{0}; // jobs
        std::atomic<bool> stop{false};
        // On a worker. The first time, with nothing wanted: the last screen's.
        void read(switchu::covers::Screen wanted, bool first);
    };
    std::shared_ptr<ReadAhead> m_read = std::make_shared<ReadAhead>();
    bool m_readOpen = false; // not all of it taken yet
    bool m_othersAsked = false;
    // By coverId(): read and not up, and still to be read.
    std::unordered_map<std::uint64_t, switchu::covers::Cover> m_held;
    std::unordered_set<std::uint64_t> m_toArrive;
    using Stamps = std::map<switchu::covers::Screen::value_type, std::uint64_t>; // by title and art
    Stamps m_packStamps; // what the pack has
    bool m_heldDone = true;   // those left are for titles, or art, not in sight
    bool m_packTried = false; // written at most once a session, but for a change of art
    bool m_packOld = false;   // some art changed since it was written
    int m_aheadUp = 0;
    static constexpr int kAheadPerFrame = 4;
    static constexpr std::size_t kPackCovers = 128; // ponytail: 19 MB at most; the first ones of a larger library
    struct CoverJob {
        std::uint64_t titleId = 0;
        RowShape art = RowShape::Square;
        enum class Result { Failed, Fresh, Written } result = Result::Failed;
        std::atomic<bool> cancelled{false};
        std::atomic<bool> outdated{false}; // its art changed meanwhile
        Stamps packed; // with titleId 0, the pack: what it has now
        std::future<void> future;
    };
    std::shared_ptr<CoverJob> m_coverJob;
    // Title and art already tried: once a session each, whatever came of it.
    static std::uint64_t coverId(std::uint64_t titleId, RowShape art) {
        return titleId ^ (static_cast<std::uint64_t>(art) + 1) << 56;
    }
    std::unordered_set<std::uint64_t> m_coverTried;
    // Changed this session: their file, if it is still there, is the old one.
    std::unordered_set<std::uint64_t> m_coverRenewed;
    bool m_leaving = false;
    // For the log: how a page was filled.
    struct PageFill { bool open = false; int fromScreen = 0, packed = 0, plain = 0; std::chrono::steady_clock::time_point since{}; } m_fill;

    // Maps app index → pool slot index (-1 = not loaded).
    std::vector<int> m_appToSlot;

    // Indices of free pool slots.
    std::vector<int> m_freeSlots;

    int m_lastPage = -1;
    int m_lastIconsPerPage = -1;
    int m_pinnedIndex = -1;

    static constexpr int kGridPageCacheRadius = 1;
    // Base decode cap per side; portraits may use up to 2× / 3× (see decodeIconData).
    static constexpr int kIconSize        = 160;
    static constexpr int kUploadsPerFrame = 1;
    static constexpr int kMaxPendingDecodes = 4;
    static constexpr int kBurstUploadsPerFrame = 4;
    static constexpr int kBurstMaxPendingDecodes = 16;
    // Soft-land keeps a calm GPU cadence even if a burst window is open.
    static constexpr int kSoftLandingUploadsPerFrame = 2;
    static constexpr int kSoftLandingMaxPendingDecodes = 4;
    std::chrono::steady_clock::time_point m_burstUntil{};
    bool inBurst() const { return std::chrono::steady_clock::now() < m_burstUntil; }
    int uploadsPerFrame() const;
    int maxPendingDecodes() const;
    bool m_carouselWarmFloor = false;
    bool m_loops = false;
    int m_rowRadius = 4, m_rowLead = 0;
    int rowMiddle(int focus, int radius, int iconsPerPage) const { // of the window of that radius
        return iconsPerPage == 1 ? focus + switchu::row::shiftOf(radius, m_rowLead) : focus;
    }
    bool rowCloses(int iconsPerPage) const {
        return m_loops && iconsPerPage == 1 && static_cast<int>(m_appToSlot.size()) >= switchu::loop::leastRow(m_rowRadius);
    }
    mutable int m_lastUploadsThisFrame = 0;
    std::chrono::steady_clock::time_point m_softLandingUntil{};
    std::chrono::steady_clock::time_point m_softLandingWidenUntil{};
    int m_softLandingRadius = 0;
    int m_softLandingWidenRadius = 0;
    bool inSoftLanding() const {
        const auto now = std::chrono::steady_clock::now();
        return now < m_softLandingUntil || now < m_softLandingWidenUntil;
    }
    int pageCacheRadius() const {
        const auto now = std::chrono::steady_clock::now();
        const int steady = m_rowRadius;
        auto clampRadius = [this, steady](int radius) {
            if (radius <= 0)
                return 0;
            int capped = radius < steady ? radius : steady;
            // Shelf-protected: never drop below the visible ~5-up (±2).
            if (m_carouselWarmFloor)
                capped = std::max(capped, 2);
            if (m_pageCacheRadiusCap >= 0 && capped > m_pageCacheRadiusCap)
                capped = m_pageCacheRadiusCap;
            return capped;
        };
        if (now < m_softLandingUntil)
            return clampRadius(m_softLandingRadius);
        if (now < m_softLandingWidenUntil)
            return clampRadius(m_softLandingWidenRadius);
        return clampRadius(steady);
    }
    int m_pageCacheRadiusCap = -1;
    bool canWarmGridNeighbours(int iconsPerPage, const nxui::GpuDevice& gpu) const;
    // How many pages (or tiles, in a row) each side to load ahead: the near
    // ones, or all while memory is ample.
    int warmRadius(int totalPages, int iconsPerPage, const nxui::GpuDevice& gpu) const;
    static constexpr std::uint64_t kNeighbourWarmMargin = 12u * 1024u * 1024u;
    static constexpr std::uint64_t kFarWarmMargin = 24u * 1024u * 1024u;
    static constexpr std::uint64_t kGpuImageReserve = 4u * 1024u * 1024u;
};
