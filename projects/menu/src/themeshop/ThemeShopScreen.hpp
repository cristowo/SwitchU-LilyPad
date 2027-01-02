#pragma once

#include "ThemeCatalogClient.hpp"
#include "settings/TabbedOverlayScreen.hpp"
#include "settings/ArtworkPages.hpp"
#include "core/AppLayoutMode.hpp"
#include "core/Config.hpp"
#include "sidebar/StripLayout.hpp"
#include "steamgriddb/BulkPlan.hpp"
#include "widgets/AdaptiveIconLoad.hpp"
#include "widgets/GlossyIcon.hpp"

#include <nxui/core/Input.hpp>
#include <nxui/core/Texture.hpp>

#include <cstdint>
#include <algorithm>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class SettingsScreen;

namespace themeshop::tabs {
class InstalledTab;
class IconsTab;
class ThemeChangeTab;
class InterfaceTab;
class CoversTab;
class FoldersTab;
class ArtworkTab;
class LaunchTab;
class EffectsTab;
}

namespace nxui {
class GpuDevice;
class Renderer;
}

class ThemeShopScreen : public TabbedOverlayScreen {
public:
    struct ThemeShopEntry {
        std::string id;
        std::string name;
        std::string author;
        std::string version;
        std::string source;
        std::string soundPreset;
        std::string coverPath;
        bool active = false;
        bool removable = false;
        bool own = false; // made with the editor
        // Colour glyph pack (spectrum badge + custom tint controls in detail).
        bool colourPack = false;
        // Theme ships sidebar/chrome icons (Community/Installed badge).
        bool hasIcons = false;
        // Theme ships bundled BGM / SFX folders (Music / Sounds badges).
        bool hasMusic = false;
        bool hasSounds = false;
        // Icon packs: present on the console / shipped with SwitchU / online.
        bool installed = true;
        bool builtin = false;
        bool catalog = false;
        // Remote preview for catalog packs that are not installed yet.
        std::string coverUrl;
        std::string description;
        // Unix seconds for Newest sort (catalog stamps or local mtime).
        std::int64_t sortStamp = 0;
    };

    enum class CatalogSortMode : int {
        Newest = 0,
        NameAsc = 1,
    };

    ThemeShopScreen();
    ~ThemeShopScreen() override = default;

    void onActionHintStyleChange(IntCb cb) { m_actionHintStyleCb = std::move(cb); }
    void onSortLargeTilesChange(BoolCb cb) { m_sortLargeTilesCb = std::move(cb); }
    void onHiddenViewsChange(std::function<void(unsigned)> cb) { m_hiddenViewsCb = std::move(cb); }
    void onThemeColorsChange(BoolCb cb) { m_themeColorsCb = std::move(cb); }
    void onIconContrastAdaptChange(BoolCb cb) { m_iconContrastAdaptCb = std::move(cb); }
    void onThemeIconPackOverrideChange(BoolCb cb) {
        m_themeIconPackOverrideCb = std::move(cb);
    }
    void onThemeMusicOverrideChange(BoolCb cb) { m_themeMusicOverrideCb = std::move(cb); }
    void onThemeMusicAddToPlaylistChange(BoolCb cb) { m_themeMusicAddToPlaylistCb = std::move(cb); }
    void onThemeMusicPlayOnApplyChange(BoolCb cb) { m_themeMusicPlayOnApplyCb = std::move(cb); }
    using IconPackTintState = AppConfig::IconPackTint;
    using IconPackTintCb = std::function<void(const std::string& packId, const IconPackTintState& tint)>;
    void onIconPackTintChange(IconPackTintCb cb) { m_iconPackTintCb = std::move(cb); }
    bool detailOpen() const { return m_detailOpen; }
    // Leave the product sheet and return focus to the shelf grid.
    void closeDetailView() { closeDetail(); }
    void setInputSource(const nxui::Input* input) { m_input = input; }
    void onAutoThemeOpen(VoidCb cb) { m_autoThemeOpenCb = std::move(cb); }
    void onCursorMotionModeChange(IntCb cb) { m_cursorMotionModeCb = std::move(cb); }
    void onShowPageArrowsChange(BoolCb cb) { m_showPageArrowsCb = std::move(cb); }
    // Where the one-row view's side buttons go; the rest of the setup is only
    // what the preview draws.
    void setHomeStripState(const switchu::sidebar::StripSetup& setup) { m_homeStrip = setup; }
    using ShellColors = std::array<int, kRowShapes>;
    void setRowShapeState(RowShape shape, const ShellColors& colors) { m_rowShape = shape; m_shellColors = colors; }
    void onShellColorsChange(std::function<void(const ShellColors&)> cb) { m_shellColorsCb = std::move(cb); }
    void onRowShapeChange(std::function<void(RowShape)> cb) { m_rowShapeCb = std::move(cb); }
    // The Artwork tab (SteamGridDB), and the logo switch of the row view.
    void onBackgroundsChange(IntCb cb) { m_backgroundsCb = std::move(cb); } // (the bits of the config)
    void setBackgroundOpacity(const BackgroundOpacity& opacity) {
        m_backgroundOpacity = opacity;
        m_opacityShown = 100;
    }
    void onBackgroundOpacityChange(std::function<void(const BackgroundOpacity&)> cb) { m_backgroundOpacityCb = std::move(cb); }
    void onSteamGridDbLogoInLineChange(BoolCb cb) {
        m_steamGridDbLogoInLineCb = std::move(cb);
    }
    void onSteamGridDbHeroQualityChange(IntCb cb) {
        m_steamGridDbHeroQualityCb = std::move(cb);
    }
    void onSteamGridDbHeroBlurChange(IntCb cb) {
        m_steamGridDbHeroBlurCb = std::move(cb);
    }
    void onSteamGridDbApiKeyRequest(VoidCb cb) { m_steamGridDbApiKeyCb = std::move(cb); }
    void onSteamGridDbScrapeRequest(VoidCb cb) { m_steamGridDbScrapeCb = std::move(cb); }
    void onSteamGridDbScanKindsChange(std::function<void(const steamgriddb::ScrapeKinds&)> cb) {
        m_steamGridDbScanKindsCb = std::move(cb);
    }
    void onSteamGridDbClearDecodeCaches(VoidCb cb) {
        m_steamGridDbClearDecodeCachesCb = std::move(cb);
    }
    void onSteamGridDbClearUnused(VoidCb cb) { m_steamGridDbClearUnusedCb = std::move(cb); }
    void onSteamGridDbClearAll(VoidCb cb) { m_steamGridDbClearAllCb = std::move(cb); }
    void setSteamGridDbState(bool hasApiKey,
                             int backgrounds = kEveryBackground,
                             bool showLogoInDynamicLine = true,
                             int heroQuality = 2,
                             int heroBlur = 0,
                             const steamgriddb::ScrapeKinds& scan = {}) {
        m_steamGridDbHasApiKey = hasApiKey;
        m_backgrounds = backgrounds;
        m_steamGridDbShowLogoInDynamicLine = showLogoInDynamicLine;
        m_steamGridDbHeroQuality = std::clamp(heroQuality, 1, 3);
        m_steamGridDbHeroBlur = std::clamp(heroBlur, 0, 10);
        m_steamGridDbScan = scan;
    }
    void setSteamGridDbRunning(bool running) { m_steamGridDbRunning = running; }
    // What each game has, for what is missing to be counted; not known until it is read.
    void setSteamGridDbArt(std::vector<steamgriddb::TitleArt> art) {
        m_steamGridDbArt = std::move(art);
        ++m_steamGridDbArtVersion;
    }
    // Games that SteamGridDB did not know by their name: each can be looked for by another.
    using LostGames = std::vector<std::pair<std::uint64_t, std::string>>;
    void setSteamGridDbLost(LostGames games) { m_steamGridDbLost = std::move(games); }
    void onSteamGridDbFindLost(std::function<void(std::uint64_t)> cb) { m_steamGridDbFindLostCb = std::move(cb); }
    // HOME's background as it is now, for the preview of the blur.
    void setHeroPreview(std::function<const nxui::Texture*()> hero) { m_heroPreview = std::move(hero); }
    void onHomeStripChange(std::function<void(const switchu::sidebar::StripSetup&)> cb) {
        m_homeStripCb = std::move(cb);
    }
    void onGiftWrapNewInstallsChange(BoolCb cb) { m_giftWrapNewInstallsCb = std::move(cb); }
    void onPageTransitionModeChange(IntCb cb) { m_pageTransitionModeCb = std::move(cb); }
    void onEndlessScrollChange(BoolCb cb) { m_endlessScrollCb = std::move(cb); }
    // How a game leaves as it starts.
    void setLaunchState(const std::array<LaunchSet, kLaunchKinds>& motions, LaunchClose close) {
        m_launchMotions = motions;
        m_launchClose = close;
    }
    void onLaunchChange(VoidCb cb) { m_launchCb = std::move(cb); }
    const std::array<LaunchSet, kLaunchKinds>& launchMotions() const { return m_launchMotions; }
    LaunchClose launchClose() const { return m_launchClose; }
    // The game that its tab shows it with, null while it is read: asked for only there.
    struct LaunchSample {
        std::uint64_t titleId = 0;
        std::string name;
        const nxui::Texture *icon = nullptr, *cover = nullptr, *hero = nullptr, *logo = nullptr; // (the tall one; any may be missing)
        int color = -1; // the main one of its icon
        BoxInside inside = BoxInside::Disc;
        ShellSpine spine;
    };
    void setLaunchSample(std::function<const LaunchSample*()> sample) { m_launchSampleCb = std::move(sample); }
    void onRowSidesLowChange(BoolCb cb) { m_rowSidesLowCb = std::move(cb); }
    void onRowPlaceChange(std::function<void(RowPlace)> cb) { m_rowPlaceCb = std::move(cb); }
    void onRowSizeChange(IntCb cb)       { m_rowSizeCb = std::move(cb); }
    void onRowPlayTimeChange(BoolCb cb)  { m_rowPlayTimeCb = std::move(cb); }
    void onRowOpensChange(BoolCb cb)     { m_rowOpensCb = std::move(cb); }
    void onRowNoBordersChange(BoolCb cb) { m_rowNoBordersCb = std::move(cb); }
    void onLogoLookChange(std::function<void()> cb) { m_logoLookCb = std::move(cb); }
    const LogoLook& logoLook() const { return m_logoLook; }
    void setLogoLook(const LogoLook& look) { m_logoLook = look; }
    // HOME's saved looks, and which one is in use (-1: none).
    void setLooks(const std::vector<SavedLook>* looks, std::function<int()> inUse) {
        m_looks = looks;
        m_lookInUse = std::move(inUse);
    }
    void onLookSave(VoidCb cb)           { m_lookSaveCb = std::move(cb); }
    void onLookUse(IntCb cb)             { m_lookUseCb = std::move(cb); }
    void onLookDelete(IntCb cb)          { m_lookDeleteCb = std::move(cb); }
    void onNextTrack(VoidCb cb)          { m_nextTrackCb = std::move(cb); }
    void onThemeShopApply(StringCb cb)   { m_themeShopApplyCb = std::move(cb); }
    void onIconPackApply(StringCb cb)    { m_iconPackApplyCb = std::move(cb); }
    void onIconPackDownload(StringCb cb) { m_iconPackDownloadCb = std::move(cb); }
    void onIconPackDownloadApply(StringCb cb) { m_iconPackDownloadApplyCb = std::move(cb); }
    void onIconPackDelete(StringCb cb)   { m_iconPackDeleteCb = std::move(cb); }
    // An SD pack's quick editor: which picture each glyph uses (its pack.json).
    void onThemeEdit(StringCb cb)        { m_themeEditCb = std::move(cb); } // empty: a new one
    void onIconPackEdit(StringCb cb)     { m_iconPackEditCb = std::move(cb); }
    // Catalog icons finished (re)loading; the app rebuilds the pack list.
    void onIconCatalogUpdated(VoidCb cb) { m_iconCatalogUpdatedCb = std::move(cb); }
    void onThemeShopDelete(StringCb cb)  { m_themeShopDeleteCb = std::move(cb); }
    void onThemeShopDownload(StringCb cb) { m_themeShopDownloadCb = std::move(cb); }
    void onThemeShopDownloadInstall(StringCb cb) { m_themeShopDownloadInstallCb = std::move(cb); }
    void onNetConnectRequest(VoidCb cb)  { m_netConnectCb = std::move(cb); }
    void onSearchRequest(StringCb cb) { m_searchRequestCb = std::move(cb); }
    void setSearchQuery(std::string query);
    void clearSearchQuery();
    CatalogSortMode catalogSortMode() const { return m_catalogSortMode; }
    void cycleCatalogSortMode();

    void setSortLargeTilesState(bool enabled) { m_sortLargeTiles = enabled; }
    void setHiddenViewsState(unsigned hidden) { m_hiddenViews = hidden; }
    void setThemeColorsState(bool enabled) { m_themeColors = enabled; }
    void setIconContrastAdaptState(bool enabled) { m_iconContrastAdapt = enabled; }
    void setThemeIconPackOverrideState(bool enabled) {
        m_themeIconPackOverride = enabled;
    }
    void setThemeMusicOverrideState(bool enabled) { m_themeMusicOverride = enabled; }
    void setThemeMusicAddToPlaylistState(bool enabled) { m_themeMusicAddToPlaylist = enabled; }
    void setThemeMusicPlayOnApplyState(bool enabled) { m_themeMusicPlayOnApply = enabled; }
    void setIconPackTintState(const std::unordered_map<std::string, IconPackTintState>& tints) {
        m_iconPackTints = tints;
    }
    // Theme accent used by Match theme (app refreshes on theme apply / shop open).
    void setThemeMatchAccent(float h, float s, float l) {
        m_themeMatchAccentH = h;
        m_themeMatchAccentS = s;
        m_themeMatchAccentL = l;
        m_themeMatchAccentValid = true;
    }
    // Soft-invalidate adaptive icon previews (optional cover-path filter).
    void invalidateIconPackPreviews(const std::string& coverPathFilter = {});
    // Cancel in-flight installed/icon decodes so Community can use the pool.
    void pauseInstalledPreviewDecodes();
    // Stop in-flight preview workers without destroying GPU textures (sleep-safe).
    void pausePreviewWorkForSleep();
    // Persist draft tint (Theme Shop → config/HOME). Call before Apply.
    void commitDraftIconPackTint();
    void setActionHintStyleState(const std::string& style) {
        m_actionHintStyle = style == "panel" ? 0 : 1;
    }
    void setAutoThemeSummary(std::string summary) {
        m_autoThemeSummary = std::move(summary);
    }
    void setCursorMotionModeState(int mode) {
        m_cursorMotionMode = std::clamp(mode, 0, 1);
    }
    void setShowPageArrowsState(bool enabled) {
        m_showPageArrows = enabled;
    }
    void setGiftWrapNewInstallsState(bool enabled) {
        m_giftWrapNewInstalls = enabled;
    }
    void setPageTransitionModeState(int mode) {
        m_pageTransitionMode = std::clamp(mode, 0, 4);
    }
    void setEndlessScrollState(bool enabled) { m_endlessScroll = enabled; }
    void setRowSidesLowState(bool enabled) { m_rowSidesLow = enabled; }
    void setRowState(RowPlace place, int size, int shellSize, bool playTime, bool opens, bool noBorders) {
        m_rowPlace = place;
        m_rowSize = size;
        m_shellSize = shellSize;
        m_rowPlayTime = playTime;
        m_rowOpens = opens;
        m_rowNoBorders = noBorders;
    }

    // Holds the lock screen, glass and orientation values. Set once, before the first tab.
    void setConsoleSettings(SettingsScreen* settings) { m_console = settings; }
    // `color` is a folder's own, for the previews.
    void setFolderState(int style, int view, bool showCover, bool caseOpen, int caseShell, int color) {
        m_folderStyle = style; m_folderView = view; m_folderShowCover = showCover;
        m_folderCaseOpen = caseOpen; m_folderCaseShell = caseShell; m_folderColor = color;
    }
    void onFolderCaseChange(std::function<void(bool open, int shell)> cb) { m_folderCaseCb = std::move(cb); }
    void onFolderStyleChange(IntCb cb) { m_folderStyleCb = std::move(cb); }
    void onFolderViewChange(IntCb cb) { m_folderViewCb = std::move(cb); }
    void onFolderCoverChange(BoolCb cb) { m_folderCoverCb = std::move(cb); }

    void setThreadPool(nxui::ThreadPool* pool);
    void setRenderContext(nxui::GpuDevice* gpu, nxui::Renderer* renderer);
    void show() override;
    // The tab it opens on next (a CustomizeTab).
    void selectTab(int tab) { m_tabIndex = tab; }
    void refreshCommunityCatalog(bool forceNetwork = false);
    void requestRenderDiagnostics(int frames = 6) {
        if (frames > m_renderDebugFrames)
            m_renderDebugFrames = frames;
    }
    enum class ShelfMode {
        Installed = 0,
        Shop = 1,
    };

    bool showsCatalogRefresh() const;
    ShelfMode activeShelfMode() const;
    void setActiveShelfMode(ShelfMode mode);
    std::string shelfName(int shelf) const;
    void chooseShelf(int shelf);
    void enterShelf();
    bool stepRailFocus(int delta);
    // For the legend: a shelf of themes or icons is on show, and its pages
    // (ZL/ZR turn them when > 1).
    bool onShelf() const { return usesCustomContentLayout(); }
    int shelfPageCount() const { return groupedTab() ? groupedTab()->groupCount() : onShelf() && !m_detailOpen ? pageCount() : 1; }

    void setThemeShopState(const std::vector<ThemeShopEntry>& entries,
                           const std::string& activeId);
    void setIconPackState(const std::vector<ThemeShopEntry>& entries,
                          const std::string& activeId);
    void setShelvesComing(bool coming) { m_shelvesComing = coming; } // those two, still being read
    void setPackageTransferState(const ThemeTransferState& state,
                                 std::string themeId,
                                 bool installMode);
    const ThemeShopEntry* selectedThemeShopEntry() const;
    const ThemeCatalogClient::Entry* selectedCommunityThemeEntry() const;
    const ThemeCatalogClient::Entry* findCommunityThemeEntry(const std::string& themeId) const;
    const std::vector<ThemeCatalogClient::IconEntry>& catalogIconEntries() const {
        return m_catalogIconEntries;
    }
    const std::string& communityCatalogUrl() const {
        return m_catalogClient.catalogUrl();
    }

protected:
    void buildTabs() override;
    bool usesCustomContentLayout() const override { return m_tabIndex < 2; }
    void drawCustomContent(nxui::Renderer& ren, const nxui::Rect& panel, const nxui::Rect& content, float opacity) override;
    void updateCustomContent(float dt) override;
    bool handleCustomPressA() override;
    bool handleCustomPressB() override;
    bool handleCustomPressX() override;
    bool handleCustomNavUp() override;
    bool handleCustomNavDown() override;
    bool handleCustomNavLeft() override;
    bool handleCustomNavRight() override;
    bool handleCustomTouch(nxui::Input& input, const nxui::Rect& panel, const nxui::Rect& tabs, const nxui::Rect& content) override;
    bool railUsesPeerSlots() const override { return true; }
    std::string railGroupTitle(int slot) const override;
    int topRailFocusIndex() const override;
    void activateTopRailSlot(int slot) override;
    int railSlotTab(int slot) const override;
    void addSearchLinks(Tab& tab) override;
    int shelfGridCols() const;
    int shelfVisibleRows() const;
    int shelfEntriesPerPage() const;
    void currentAccessibilityParts(std::string& context,
                                   std::string& position,
                                   std::string& summary,
                                   bool& forceRepeat) const override;
    std::string currentAccessibilitySummary() const override;

private:
    friend class themeshop::tabs::InstalledTab;
    friend class themeshop::tabs::IconsTab;
    friend class themeshop::tabs::ThemeChangeTab;
    friend class themeshop::tabs::FoldersTab;
    friend class themeshop::tabs::LaunchTab;
    friend class themeshop::tabs::EffectsTab;
    friend class themeshop::tabs::InterfaceTab;
    friend class themeshop::tabs::CoversTab;
    friend class themeshop::tabs::ArtworkTab;

    enum class PreviewPhase {
        Idle,
        Loading,
        Downloaded,
        Ready,
        Failed,
    };

    struct PreviewImageState {
        std::mutex mutex;
        PreviewPhase phase = PreviewPhase::Idle;
        int failureCount = 0;
        bool cancelled = false;
        bool adaptiveRequested = false; // load via AdaptiveIconLoad
        bool adaptive = false;          // mono result -> tint with chrome
        bool hasContrastMask = false;   // colour pack coverage twin for chrome follow
        std::uint32_t hslKey = 0;       // custom-tint fingerprint for cache reuse
        int maxSide = 0;                // decode budget used for this slot
        int pixelW = 0;
        int pixelH = 0;
        std::string url;
        std::vector<std::uint8_t> bytes;       // compressed community download
        std::vector<std::uint8_t> pixels;      // decoded RGBA (installed/icons)
        std::vector<std::uint8_t> maskPixels;  // optional contrast twin
        std::future<void> future;
        nxui::Texture texture;
        nxui::Texture contrastMask;
    };

    enum class ThemeTouchTarget {
        None,
        Shelf,
        Search,
        Sort,
        ClearSearch,
        Refresh,
        PageDots,
        GridCard,
        DetailPreviewControl,
        DetailButton,
        DetailTintToggle,
        DetailMatchThemeToggle,
        DetailFlattenToggle,
        DetailGrayscaleToggle,
        FullscreenPreview,
        DetailBackdrop,
    };

    enum class DetailFocusArea {
        Preview,
        TintToggle,
        MatchThemeToggle,
        FlattenToggle,
        GrayscaleToggle,
        Buttons,
    };

    enum class ContentFocusArea {
        Grid,
        Header,
        Pager,
    };

    bool pollCommunityCatalog();
    void syncCommunityCatalog(const ThemeCatalogClient::Snapshot& snapshot);
    // Warm catalog + shelf covers while still on Installed so Community
    // first-focus / page flips do not pay disk/HTTP bootstrap on the focus frame.
    void ensureCommunityCatalogWarm();
    // First shelf + last Community scroll neighborhood (±1 page).
    void prefetchCommunityShelfNeighborhood();
    bool isThemesTab() const;
    bool isCommunityTab() const; // Themes tab + Shop shelf
    bool isIconsTab() const;
    bool isInstalledTab() const; // Themes tab + Installed shelf
    bool isIconsShopMode() const;
    bool isIconsInstalledMode() const;
    int currentEntryCount() const;
    int currentSelectedIndex() const;
    void setCurrentSelectedIndex(int idx);
    int currentPage() const;
    int pageCount() const;
    void setCurrentPage(int page);
    void stepPage(int delta);
    ImageStep stepShelf(int dx, int dy); // as the pictures of Artwork
    void applySearchFilter();
    bool promptSearchQuery();
    int detailScreenshotCount() const;
    std::string currentDetailCommunityPreviewPath() const;
    void clampDetailScreenshotIndex();
    void stepDetailScreenshot(int delta);
    int& currentScrollRowRef();
    void ensureSelectionVisible();
    void openDetail();
    void closeDetail();
    int detailButtonCount() const;
    void activateDetailButton(int buttonIndex);
    int hitTestGridCard(const nxui::Rect& content, float x, float y) const;
    std::string resolveCommunityPreviewUrl(const std::string& previewPath) const;
    std::string resolveCommunityPreviewUrl(const ThemeCatalogClient::Entry& entry) const;
    std::shared_ptr<PreviewImageState> communityPreviewState(const std::string& previewPath) const;
    std::shared_ptr<PreviewImageState> communityPreviewState(const ThemeCatalogClient::Entry& entry) const;
    PreviewPhase communityPreviewPhase(const std::string& previewPath) const;
    PreviewPhase communityPreviewPhase(const ThemeCatalogClient::Entry& entry) const;
    const nxui::Texture* communityPreviewTexture(const std::string& previewPath) const;
    const nxui::Texture* communityPreviewTexture(const ThemeCatalogClient::Entry& entry) const;
    std::string installedPreviewCacheKey(const std::string& previewPath,
                                         bool adaptiveLoad,
                                         const std::string& iconPackId,
                                         const switchu::icons::HslAdjust* hslOverride = nullptr) const;
    PreviewPhase installedPreviewPhase(const std::string& previewPath,
                                       bool adaptiveLoad = false,
                                       const std::string& iconPackId = {},
                                       const switchu::icons::HslAdjust* hslOverride = nullptr) const;
    const nxui::Texture* installedPreviewTexture(const std::string& previewPath,
                                                 bool adaptiveLoad = false,
                                                 const std::string& iconPackId = {},
                                                 const switchu::icons::HslAdjust* hslOverride = nullptr) const;
    bool installedPreviewAdaptive(const std::string& previewPath,
                                  bool adaptiveLoad = false,
                                  const std::string& iconPackId = {},
                                  const switchu::icons::HslAdjust* hslOverride = nullptr) const;
    const nxui::Texture* installedPreviewContrastMask(const std::string& previewPath,
                                                      bool adaptiveLoad = false,
                                                      const std::string& iconPackId = {},
                                                      const switchu::icons::HslAdjust* hslOverride = nullptr) const;
    void primeInstalledPreview(const std::string& previewPath,
                               bool adaptiveLoad = false,
                               const std::string& iconPackId = {},
                               const switchu::icons::HslAdjust* hslOverride = nullptr,
                               int maxSide = 0);
    void syncFinishedInstalledPreviewLoads();
    void trimInstalledPreviewCache();
    // Drop all installed/Icons GPU frames + CPU pixels (Frame Tap Applet headroom).
    void clearInstalledPreviewCache();
    bool selectedIconPackIsColour() const;
    // Installed Icons-tab pack: Custom tint / Flatten / Grayscale controls.
    bool showSelectedIconTintControls() const;
    IconPackTintState iconPackTintFor(const std::string& packId) const;
    IconPackTintState& selectedIconPackTint();
    const IconPackTintState& selectedIconPackTint() const;
    bool selectedIconCustomTint() const { return selectedIconPackTint().enabled; }
    void beginIconPackTintDraft();
    void discardIconPackTintDraft();
    static constexpr int kNoIconTint = -1;
    int iconTintColor() const; // as a folder's free one, or none
    void setIconTintColor(int color);
    void openIconTintPalette();
    void setIconMatchThemeEnabled(bool enabled);
    void setIconFlattenEnabled(bool enabled);
    void setIconGrayscaleEnabled(bool enabled);
    bool applyMatchThemePivotsToTint(IconPackTintState& tint,
                                     const std::string& meanSamplePath) const;
    static void tintTowards(IconPackTintState& tint, const std::string& samplePath, float h, float s, float l, bool exact);
    void retint(IconPackTintState& tint);
    void emitIconPackTint(const std::string& packId, const IconPackTintState& tint);
    switchu::icons::HslAdjust hslAdjustForPack(const std::string& packId) const;
    switchu::icons::HslAdjust hslAdjustFromTint(const IconPackTintState& tint) const;
    void primeCommunityPreview(const std::string& previewPath);
    void primeCommunityPreview(const ThemeCatalogClient::Entry& entry);
    void primeVisibleCommunityPreviews();
    void primeVisibleInstalledPreviews();
    void syncFinishedCommunityPreviewLoads();
    void clearCommunityPreviewCache();
    // Hard-drop community + installed preview GPU on hide so Frame Tap can
    // remount (~30–40 MB Applet free). Catalog/disk cache stay warm.
    void releasePreviewCachesOnHide();
    /* pressure=true: reclaim screenshots / excess covers while browsing under
     * GPU pressure. Hide path uses releasePreviewCachesOnHide() instead. */
    void trimCommunityPreviewCache(bool pressure = false);
    int previewUploadsBudgetThisFrame() const;

    IntCb m_actionHintStyleCb;
    BoolCb m_sortLargeTilesCb;
    std::function<void(unsigned)> m_hiddenViewsCb;
    BoolCb m_themeColorsCb;
    BoolCb m_iconContrastAdaptCb;
    BoolCb m_themeIconPackOverrideCb;
    BoolCb m_themeMusicOverrideCb;
    BoolCb m_themeMusicAddToPlaylistCb;
    BoolCb m_themeMusicPlayOnApplyCb;
    IconPackTintCb m_iconPackTintCb;
    VoidCb m_autoThemeOpenCb;
    SettingsScreen* m_console = nullptr;
    int m_folderStyle = 0;
    int m_folderView = 0;
    bool m_folderShowCover = false;
    bool m_folderCaseOpen = true;
    int m_folderCaseShell = 1;
    int m_folderColor = 0;
    std::function<void(bool, int)> m_folderCaseCb;
    IntCb m_folderStyleCb;
    IntCb m_folderViewCb;
    BoolCb m_folderCoverCb;
    IntCb m_cursorMotionModeCb;
    BoolCb m_showPageArrowsCb;
    std::function<void(const switchu::sidebar::StripSetup&)> m_homeStripCb;
    std::function<void(RowShape)> m_rowShapeCb;
    IntCb m_backgroundsCb;
    std::function<void(const BackgroundOpacity&)> m_backgroundOpacityCb;
    BoolCb m_steamGridDbLogoInLineCb;
    IntCb m_steamGridDbHeroQualityCb;
    IntCb m_steamGridDbHeroBlurCb;
    VoidCb m_steamGridDbApiKeyCb;
    VoidCb m_steamGridDbScrapeCb;
    std::function<void(const steamgriddb::ScrapeKinds&)> m_steamGridDbScanKindsCb;
    VoidCb m_steamGridDbClearDecodeCachesCb;
    VoidCb m_steamGridDbClearUnusedCb;
    VoidCb m_steamGridDbClearAllCb;
    std::function<void(std::uint64_t)> m_steamGridDbFindLostCb;
    std::function<const nxui::Texture*()> m_heroPreview;
    BoolCb m_giftWrapNewInstallsCb;
    IntCb m_pageTransitionModeCb;
    BoolCb m_endlessScrollCb;
    BoolCb m_rowSidesLowCb;
    std::function<void(RowPlace)> m_rowPlaceCb;
    IntCb m_rowSizeCb, m_lookUseCb, m_lookDeleteCb;
    BoolCb m_rowPlayTimeCb, m_rowOpensCb, m_rowNoBordersCb;
    std::function<void()> m_logoLookCb;
    VoidCb m_lookSaveCb;
    std::function<int()> m_lookInUse;
    VoidCb m_nextTrackCb;
    StringCb m_themeShopApplyCb;
    StringCb m_iconPackApplyCb;
    StringCb m_iconPackDownloadCb;
    StringCb m_iconPackDownloadApplyCb;
    StringCb m_iconPackDeleteCb;
    StringCb m_themeEditCb;
    StringCb m_iconPackEditCb;
    VoidCb m_iconCatalogUpdatedCb;
    StringCb m_themeShopDeleteCb;
    StringCb m_themeShopDownloadCb;
    StringCb m_themeShopDownloadInstallCb;
    VoidCb m_netConnectCb;
    StringCb m_searchRequestCb;

    bool m_shelvesComing = false;
    int m_actionHintStyle = 1;
    bool m_sortLargeTiles = true;
    unsigned m_hiddenViews = 0; // homeViewBit
    bool m_themeColors = false;
    bool m_iconContrastAdapt = true;
    bool m_themeIconPackOverride = true;
    bool m_themeMusicOverride = true;
    bool m_themeMusicAddToPlaylist = true;
    bool m_themeMusicPlayOnApply = true;
    bool m_themeMatchAccentValid = false;
    float m_themeMatchAccentH = 0.f;
    float m_themeMatchAccentS = 0.55f;
    float m_themeMatchAccentL = 0.55f;
    // Committed tints (match config / HOME / Icons grid cards).
    std::unordered_map<std::string, IconPackTintState> m_iconPackTints;
    // Live HSL edit while the detail sheet is open - preview only until Apply.
    bool m_draftTintActive = false;
    std::string m_draftTintPackId;
    IconPackTintState m_draftTint;
    const nxui::Input* m_input = nullptr;
    std::string m_autoThemeSummary;
    int m_cursorMotionMode = 0;
    bool m_showPageArrows = true;
    switchu::sidebar::StripSetup m_homeStrip;
    RowShape m_rowShape = RowShape::Tall;
    ShellColors m_shellColors{};
    std::array<LaunchSet, kLaunchKinds> m_launchMotions{};
    LaunchClose m_launchClose = LaunchClose::Circle;
    VoidCb m_launchCb;
    std::function<const LaunchSample*()> m_launchSampleCb;
    std::function<void(const ShellColors&)> m_shellColorsCb;
    int m_backgrounds = kEveryBackground;
    BackgroundOpacity m_backgroundOpacity = kUsualOpacity;
    int m_opacityShown = 100; // in the preview: whole, until one of them is moved
    bool m_steamGridDbShowLogoInDynamicLine = true;
    int m_steamGridDbHeroQuality = 2;
    int m_steamGridDbHeroBlur = 0;
    steamgriddb::ScrapeKinds m_steamGridDbScan;
    bool m_steamGridDbHasApiKey = false;
    bool m_steamGridDbRunning = false;
    std::optional<std::vector<steamgriddb::TitleArt>> m_steamGridDbArt;
    int m_steamGridDbArtVersion = 0;
    LostGames m_steamGridDbLost;
    std::array<int, 2> m_steamGridDbWhich{}; // of wide and square tiles, the picture that is chosen, ticked or not
    bool m_giftWrapNewInstalls = true;
    int m_pageTransitionMode = 0;
    bool m_endlessScroll = false;
    bool m_rowSidesLow = false;
    RowPlace m_rowPlace = RowPlace::Middle;
    int m_rowSize = 100, m_shellSize = 100;
    int& sizeOfRow() { return isShell(m_rowShape) ? m_shellSize : m_rowSize; }
    bool m_rowPlayTime = false, m_rowOpens = false, m_rowNoBorders = false;
    LogoLook m_logoLook;
    const std::vector<SavedLook>* m_looks = nullptr;
    std::string m_searchQuery;
    CatalogSortMode m_catalogSortMode = CatalogSortMode::Newest;
    std::vector<ThemeShopEntry> m_allThemeShopEntries;
    std::vector<ThemeShopEntry> m_themeShopEntries;
    std::string m_themeShopSelectedId;
    std::vector<ThemeShopEntry> m_allIconPackEntries;
    std::vector<ThemeShopEntry> m_iconPackEntries;
    std::string m_iconPackSelectedId;

    nxui::ThreadPool* m_threadPool = nullptr;
    nxui::GpuDevice* m_gpu = nullptr;
    nxui::Renderer* m_renderer = nullptr;
    ThemeCatalogClient m_catalogClient;
    ThemeTransferState m_communityTransferState;
    ThemeTransferState m_packageTransferState;
    std::unordered_map<std::string, std::shared_ptr<PreviewImageState>> m_communityPreviewCache;
    std::unordered_map<std::string, std::shared_ptr<PreviewImageState>> m_installedPreviewCache;
    std::vector<ThemeCatalogClient::Entry> m_allCommunityEntries;
    std::vector<ThemeCatalogClient::Entry> m_communityEntries;
    std::vector<ThemeCatalogClient::IconEntry> m_catalogIconEntries;
    std::string m_communitySelectedId;
    std::string m_packageTransferThemeId;
    bool m_packageTransferInstallMode = false;
    bool m_hasPendingCommunityPreviewWork = false;
    bool m_hasPendingInstalledPreviewWork = false;
    std::uint64_t m_communityRevision = 0;
    // Set on each Theme Shop open so Community/Icons re-pull index.json even
    // when a disk cache already exists (renames, new themes, badge flags).
    bool m_catalogNeedsNetworkRefresh = true;
    bool m_detailOpen = false;
    bool m_detailFullscreen = false;
    // Snap blue ring to grid selection after detail close (no Apply->card lerp).
    bool m_snapGridFocus = false;
    ContentFocusArea m_contentFocusArea = ContentFocusArea::Grid;
    DetailFocusArea m_detailFocusArea = DetailFocusArea::Buttons;
    int m_headerButtonIndex = 0;
    int m_detailButtonIndex = 0;
    int m_detailPreviewButtonIndex = 0;
    int m_detailScreenshotIndex = 0;
    nxui::AnimatedFloat m_detailSheetAnim{0.f};
    nxui::AnimatedFloat m_detailFullscreenAnim{0.f};
    // Soft eShop page flip: 1 → 0 after stepPage (sign in m_pageSlideFrom).
    nxui::AnimatedFloat m_pageSlideAnim{0.f};
    float m_pageSlideFrom = 0.f;
    bool m_previewPausedWhileHidden = false;
    int m_installedScrollRow = 0;
    int m_communityScrollRow = 0;
    int m_iconPackScrollRow = 0;
    ShelfMode m_themesShelfMode = ShelfMode::Installed;
    ShelfMode m_iconsShelfMode = ShelfMode::Installed;
    int m_lastCustomTabIndex = -1;
    std::string m_lastPreviewPrimeKey;
    ThemeTouchTarget m_themeTouchTarget = ThemeTouchTarget::None;
    int m_themeTouchIndex = -1;
    float m_themeTouchStartX = 0.f;
    float m_themeTouchStartY = 0.f;
    int m_renderDebugFrames = 0;
};
