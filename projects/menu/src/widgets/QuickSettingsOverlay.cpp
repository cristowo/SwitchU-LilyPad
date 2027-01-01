#include "QuickSettingsOverlay.hpp"
#include "MaterialIcon.hpp"
#include "ProfileDrawing.hpp"
#include "core/DebugLog.hpp"
#include "core/PerfProbe.hpp"
#include "core/Radios.hpp"
#include "icons/IconPackManager.hpp"
#include "screen_fit.hpp"
#include "settings/SettingItemWidgets.hpp"
#include "smi_commands.hpp"

#include <nxui/core/Renderer.hpp>
#include <nxui/core/I18n.hpp>
#include <nxui/core/ImageDecode.hpp>
#include <nxui/core/Animation.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

#ifdef __SWITCH__
#include <switch.h>
#include <switch/services/ts.h>
#include <switch/services/tc.h>
#endif

namespace {

constexpr float kPanelWidth = 440.f, kPanelTop = 16.f, kPanelMarginRight = 20.f;
constexpr float kAnimDuration = 0.25f;
constexpr float kPad = 18.f;  // the cards' sides
constexpr float kGap = 12.f;  // between the parts of the panel
constexpr float kTileGap = 8.f;
constexpr float kStatusY = 14.f, kStatusH = 32.f;
constexpr float kSongH = 56.f, kSongProgressY = 72.f, kTransportY = 84.f, kTransportH = 44.f;
constexpr float kMusicH = kTransportY + kTransportH + 8.f;
constexpr float kSliderH = 42.f, kSliderGap = 4.f, kSliderTrackH = 12.f;
constexpr float kTileH = 72.f;
constexpr float kPowerH = 58.f;

constexpr float kMusicY = kStatusY + kStatusH + kGap;
constexpr float kSlidersY = kMusicY + kMusicH + kGap;
constexpr float kTilesY = kSlidersY + 3.f * kSliderH + 2.f * kSliderGap + kGap;
constexpr float kPowerY = kTilesY + 3.f * kTileH + 2.f * kTileGap + kGap;
constexpr float kPanelHeight = kPowerY + kPowerH + kPad;
static_assert(kPanelTop + kPanelHeight <= 704.f);

constexpr float kMarqueeStartDelay = 0.40f, kMarqueeSpeedPx = 50.f, kMarqueeGapPx = 24.f;

static void drawFilledTriangle(nxui::Renderer& ren,
                               const nxui::Vec2& a, const nxui::Vec2& b, const nxui::Vec2& c,
                               const nxui::Color& color) {
    ren.drawTriangle(a, b, c, color);
}

static void drawRoundedBar(nxui::Renderer& ren, float x, float y, float w, float h,
                           const nxui::Color& color) {
    const float r = std::min(w, h) * 0.5f;
    ren.drawRoundedRect({x, y, w, h}, color, r);
}

static void drawArcStroke(nxui::Renderer& ren, nxui::Vec2 center, float radius,
                          float degStart, float degEnd, const nxui::Color& color,
                          float thickness, int steps = 16) {
    nxui::Vec2 prev;
    for (int i = 0; i <= steps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(steps);
        float deg = degStart + (degEnd - degStart) * t;
        float rad = deg * (3.14159265358979323846f / 180.f);
        nxui::Vec2 pt = {center.x + radius * std::cos(rad), center.y + radius * std::sin(rad)};
        if (i > 0)
            ren.drawLine(prev, pt, color, thickness);
        prev = pt;
    }
}

static void drawChevronHead(nxui::Renderer& ren, nxui::Vec2 tip, float dirX, float size,
                            const nxui::Color& color) {
    // Filled arrowhead pointing along +dirX (1 = right, -1 = left).
    const float dx = dirX;
    drawFilledTriangle(ren,
        tip,
        {tip.x - dx * size, tip.y - size * 0.72f},
        {tip.x - dx * size, tip.y + size * 0.72f},
        color);
}

static void drawMusicControlIconFallback(nxui::Renderer& ren,
                                         QuickSettingsOverlay::MusicControl control,
                                         const QuickSettingsOverlay::MusicUiState& music,
                                         const nxui::Rect& btn,
                                         const nxui::Color& color) {
    // Vector fallback if PNG assets are missing.
    const float cx = btn.x + btn.width * 0.5f;
    const float cy = btn.y + btn.height * 0.5f;
    const float s = std::min(btn.width, btn.height) * 0.24f;

    switch (control) {
        case QuickSettingsOverlay::MusicControl::Prev: {
            drawRoundedBar(ren, cx - s * 1.45f, cy - s * 1.15f, s * 0.42f, s * 2.3f, color);
            drawFilledTriangle(ren,
                {cx - s * 0.85f, cy},
                {cx + s * 1.25f, cy - s * 1.2f},
                {cx + s * 1.25f, cy + s * 1.2f},
                color);
            break;
        }
        case QuickSettingsOverlay::MusicControl::PlayPause: {
            if (music.playing) {
                const float barW = s * 0.58f;
                const float gap = s * 0.42f;
                drawRoundedBar(ren, cx - gap - barW, cy - s * 1.25f, barW, s * 2.5f, color);
                drawRoundedBar(ren, cx + gap, cy - s * 1.25f, barW, s * 2.5f, color);
            } else {
                drawFilledTriangle(ren,
                    {cx - s * 0.85f, cy - s * 1.3f},
                    {cx - s * 0.85f, cy + s * 1.3f},
                    {cx + s * 1.4f, cy},
                    color);
            }
            break;
        }
        case QuickSettingsOverlay::MusicControl::Next: {
            drawFilledTriangle(ren,
                {cx - s * 1.25f, cy - s * 1.2f},
                {cx - s * 1.25f, cy + s * 1.2f},
                {cx + s * 0.85f, cy},
                color);
            drawRoundedBar(ren, cx + s * 1.0f, cy - s * 1.15f, s * 0.42f, s * 2.3f, color);
            break;
        }
        case QuickSettingsOverlay::MusicControl::Repeat: {
            const float r = s * 1.2f;
            drawArcStroke(ren, {cx, cy}, r, 205.f, 355.f, color, 2.6f, 16);
            drawArcStroke(ren, {cx, cy}, r, 25.f, 175.f, color, 2.6f, 16);
            drawChevronHead(ren, {cx + r * 0.98f, cy - r * 0.52f}, 1.f, s * 0.58f, color);
            drawChevronHead(ren, {cx - r * 0.98f, cy + r * 0.52f}, -1.f, s * 0.58f, color);
            if (music.repeat == MusicRepeatMode::One) {
                drawRoundedBar(ren, cx - s * 0.1f, cy - s * 0.55f, s * 0.3f, s * 1.15f, color);
                drawRoundedBar(ren, cx - s * 0.4f, cy - s * 0.55f, s * 0.3f, s * 0.3f, color);
            }
            break;
        }
        case QuickSettingsOverlay::MusicControl::Shuffle: {
            const float x0 = cx - s * 1.4f;
            const float x1 = cx - s * 0.1f;
            const float x2 = cx + s * 1.4f;
            const float yTop = cy - s * 0.9f;
            const float yBot = cy + s * 0.9f;
            ren.drawLine({x0, yTop}, {x1, yTop}, color, 2.5f);
            ren.drawLine({x1, yTop}, {x2 - s * 0.4f, yBot}, color, 2.5f);
            ren.drawLine({x0, yBot}, {x1, yBot}, color, 2.5f);
            ren.drawLine({x1, yBot}, {x2 - s * 0.4f, yTop}, color, 2.5f);
            drawChevronHead(ren, {x2, yBot}, 1.f, s * 0.52f, color);
            drawChevronHead(ren, {x2, yTop}, 1.f, s * 0.52f, color);
            break;
        }
        case QuickSettingsOverlay::MusicControl::Playlist: {
            const float boxW = s * 2.4f;
            const float boxH = s * 2.2f;
            const nxui::Rect box{cx - boxW * 0.5f, cy - boxH * 0.5f, boxW, boxH};
            ren.drawRoundedRectOutline(box, color, s * 0.35f, 2.0f);
            const float lineL = box.x + s * 0.45f;
            const float lineW = boxW - s * 0.9f;
            for (int i = -1; i <= 1; ++i) {
                float y = cy + static_cast<float>(i) * s * 0.55f;
                drawRoundedBar(ren, lineL, y - 1.1f, lineW, 2.2f, color);
            }
            break;
        }
        default:
            break;
    }
}

} // namespace

void QuickSettingsOverlay::invalidateMusicControlIcons() {
    m_iconsAhead.reset(); // another pack's
    m_modeIconsLoadAttempted = false;
    m_musicIconsLoadAttempted = false;
    m_iconPrev = nxui::Texture();
    m_iconNext = nxui::Texture();
    m_iconPlay = nxui::Texture();
    m_iconPause = nxui::Texture();
    m_iconRepeat = nxui::Texture();
    m_iconShuffle = nxui::Texture();
    m_iconPlaylist = nxui::Texture();
}

namespace {
constexpr const char* kFirstIcons[] = {"repeat.png", "shuffle.png"};
} // namespace

// What the player's first frame draws, read and decoded on a worker: done on
// that frame, it held the first opening back by a fifth of a second.
std::function<void()> QuickSettingsOverlay::predecodeIconsTask(std::string assetsBase, std::string packId) {
    auto ahead = m_iconsAhead = std::make_shared<IconsAhead>();
    return [ahead, assetsBase = std::move(assetsBase), packId = std::move(packId)]() {
        // Looking for them is SD work too: 80 ms of the frame HOME appeared on.
        const auto own = switchu::icons::resolveGlyphPaths(
            assetsBase, packId, {std::begin(kFirstIcons), std::end(kFirstIcons)});
        for (std::size_t i = 0; i < own.size(); ++i) {
            auto& icon = ahead->icons[i];
            // Homebrew embeds icons in romfs; sysmodule serves them from SD.
            for (const std::string& path : {own[i], std::string("romfs:/icons/default/") + kFirstIcons[i],
                                            std::string("sdmc:/switch/SwitchU/icons/default/") + kFirstIcons[i]}) {
                if (path.empty()) continue;
                icon.pixels.reset(nxui::image::decodeFile(path.c_str(), 128, icon.w, icon.h));
                if (icon.pixels) break;
            }
        }
        ahead->done.store(true);
    };
}

void QuickSettingsOverlay::loadIcon(nxui::Renderer& ren, nxui::Texture& tex, const char* file) {
    PerfProbe probe(file, 5);
    if (m_iconsAhead && m_iconsAhead->done.load())
        for (std::size_t i = 0; i < std::size(kFirstIcons); ++i) {
            const auto& icon = m_iconsAhead->icons[i];
            if (icon.pixels && !std::strcmp(kFirstIcons[i], file)
                && tex.loadFromPixels(ren.gpu(), ren, icon.pixels.get(), icon.w, icon.h))
                return;
        }
    std::string path;
    if (m_iconGlyphResolve)
        path = m_iconGlyphResolve(file);
    if (!path.empty() && tex.loadFromFile(ren.gpu(), ren, path, 128))
        return;
    if (tex.loadFromFile(ren.gpu(), ren, std::string("romfs:/icons/default/") + file, 128))
        return;
    tex.loadFromFile(ren.gpu(), ren,
                     std::string("sdmc:/switch/SwitchU/icons/default/") + file, 128);
}

void QuickSettingsOverlay::ensureModeIcons(nxui::Renderer& ren) {
    if (std::exchange(m_modeIconsLoadAttempted, true))
        return;
    loadIcon(ren, m_iconRepeat, "repeat.png");
    loadIcon(ren, m_iconShuffle, "shuffle.png");
}

// Only when the icon font can't draw them.
void QuickSettingsOverlay::ensureMusicControlIcons(nxui::Renderer& ren) {
    ensureModeIcons(ren);
    if (std::exchange(m_musicIconsLoadAttempted, true))
        return;
    loadIcon(ren, m_iconPrev, "prev.png");
    loadIcon(ren, m_iconNext, "next.png");
    loadIcon(ren, m_iconPlay, "play.png");
    loadIcon(ren, m_iconPause, "pause.png");
    loadIcon(ren, m_iconPlaylist, "playlist.png");
}

const nxui::Texture* QuickSettingsOverlay::musicControlIcon(MusicControl control,
                                                            bool playing) const {
    switch (control) {
        case MusicControl::Prev: return m_iconPrev.valid() ? &m_iconPrev : nullptr;
        case MusicControl::Next: return m_iconNext.valid() ? &m_iconNext : nullptr;
        case MusicControl::PlayPause:
            if (playing)
                return m_iconPause.valid() ? &m_iconPause : nullptr;
            return m_iconPlay.valid() ? &m_iconPlay : nullptr;
        case MusicControl::Repeat: return m_iconRepeat.valid() ? &m_iconRepeat : nullptr;
        case MusicControl::Shuffle: return m_iconShuffle.valid() ? &m_iconShuffle : nullptr;
        case MusicControl::Playlist: return m_iconPlaylist.valid() ? &m_iconPlaylist : nullptr;
        default: return nullptr;
    }
}

void QuickSettingsOverlay::drawMusicControlIcon(nxui::Renderer& ren,
                                                MusicControl control,
                                                const MusicUiState& music,
                                                const nxui::Rect& btn,
                                                const nxui::Color& color) {
    // Prev/next/play larger; playlist mid; curved PNG repeat/shuffle at
    // the original ~0.52 footprint so they don't overpower the row.
    float edgeFrac = 0.68f;
    switch (control) {
    case MusicControl::Prev:
    case MusicControl::Next:
    case MusicControl::PlayPause:
        edgeFrac = 0.80f;
        break;
    case MusicControl::Repeat:
    case MusicControl::Shuffle:
        edgeFrac = 0.52f;
        break;
    default:
        break;
    }
    const float edge = std::min(btn.width, btn.height) * edgeFrac;
    const float cx = btn.x + btn.width * 0.5f;
    const float cy = btn.y + btn.height * 0.5f;
    // Play triangles read optically left-heavy; nudge a hair to the right.
    const float biasX = (control == MusicControl::PlayPause && !music.playing) ? edge * 0.04f : 0.f;

    // Repeat/Shuffle keep the curved PNG glyphs — Material's loop/shuffle
    // read too angular next to them. Other transport stays on Material.
    bool drew = false;
    if (control == MusicControl::Repeat || control == MusicControl::Shuffle) {
        ensureModeIcons(ren);
        if (const nxui::Texture* tex = musicControlIcon(control, music.playing)) {
            ren.drawTexture(tex,
                            {cx - edge * 0.5f + biasX, cy - edge * 0.5f, edge, edge},
                            color);
            drew = true;
        }
    }
    if (!drew) {
        std::uint32_t cp = 0;
        switch (control) {
        case MusicControl::Prev: cp = 0xE045; break; // skip_previous
        case MusicControl::Next: cp = 0xE044; break; // skip_next
        case MusicControl::PlayPause:
            cp = music.playing ? 0xE034 : 0xE037; // pause / play_arrow
            break;
        case MusicControl::Repeat: cp = 0xE9D6; break; // PNG fallback only
        case MusicControl::Shuffle: cp = 0xE9E1; break;
        case MusicControl::Playlist: cp = 0xE03D; break; // queue_music
        default: break;
        }
        if (!switchu::material::drawCentered(ren, m_iconFont, cp,
                                             {cx + biasX, cy}, color, edge)) {
            ensureMusicControlIcons(ren);
            const nxui::Texture* tex = musicControlIcon(control, music.playing);
            if (!tex) {
                drawMusicControlIconFallback(ren, control, music, btn, color);
                return;
            }
            ren.drawTexture(tex,
                            {cx - edge * 0.5f + biasX, cy - edge * 0.5f, edge, edge},
                            color);
        }
    }

    // Repeat-one: clean white "1" over the glyph (no badge/shadow).
    if (control == MusicControl::Repeat && music.repeat == MusicRepeatMode::One && m_smallFont) {
        const char* one = "1";
        const float scale = 0.78f;
        nxui::Vec2 sz = m_smallFont->measure(one);
        const float tw = sz.x * scale;
        const float th = sz.y * scale;
        ren.drawText(one,
                     {cx - tw * 0.5f, cy - th * 0.55f},
                     m_smallFont,
                     nxui::Color(1.f, 1.f, 1.f, color.a),
                     scale);
    }
}

QuickSettingsOverlay::QuickSettingsOverlay() {
    setRect({0.f, 0.f, m_canvasW, m_canvasH});
    setVisible(false);
    setFocusable(true);
    setFrameworkTouchEnabled(false);

    m_cursor.setBorderWidth(2.6f);
    m_cursor.setColor(nxui::Color(0.38f, 0.62f, 1.f, 1.f));

    setupNavigationActions();
}

QuickSettingsOverlay::~QuickSettingsOverlay() = default;

void QuickSettingsOverlay::setCanvasSize(float width, float height) {
    m_canvasW = width > 1.f ? width : 1280.f;
    m_canvasH = height > 1.f ? height : 720.f;
    // Keep the widget's hit/clip rect covering the full logical canvas so the
    // slide-in panel and scrim stay on-screen in portrait.
    if (!m_active)
        setRect({0.f, 0.f, m_canvasW, m_canvasH});
}

void QuickSettingsOverlay::setTheme(const nxui::Theme* t) {
    m_theme = t;
    if (m_theme) {
        m_cursor.setColor(m_theme->cursorNormal);
    }
}

void QuickSettingsOverlay::syncMusicFromCallbacks() {
    if (!m_callbacks.onMusicQueryState)
        return;

    MusicUiState next = m_callbacks.onMusicQueryState();
    const bool listChanged = !next.listUnchanged && (
        next.source != m_music.source
        || next.playlistOrderKeys != m_music.playlistOrderKeys
        || next.playlistTitles.size() != m_music.playlistTitles.size()
        || next.hasAlbumFolders != m_music.hasAlbumFolders);

    // Always refresh live playback fields; only swap heavy list data when needed.
    if (next.nowPlaying != m_music.nowPlaying) m_seekTarget = -1.f; // another song: its own time
    m_music.nowPlaying = std::move(next.nowPlaying);
    m_music.playing = next.playing;
    m_music.shuffle = next.shuffle;
    m_music.repeat = next.repeat;
    m_music.volume = next.volume;
    // The finger holds the bar till it lifts, and a seek it sent shows till the
    // song reports it: the old time came back for a moment in between.
    if (m_seekTarget >= 0.f && (std::fabs(next.positionSeconds - m_seekTarget) <= 2.f ||
                                std::chrono::steady_clock::now() - m_seekSentAt > std::chrono::milliseconds(1500)))
        m_seekTarget = -1.f;
    if (m_playerDrag != PlayerDrag::Seek && m_seekTarget < 0.f)
        m_music.positionSeconds = next.positionSeconds;
    m_music.durationSeconds = next.durationSeconds;
    m_music.loading = next.loading;
    m_music.currentIndex = next.currentIndex;
    m_music.spotify = next.spotify;
    m_music.source = next.source;
    m_music.playingSource = next.playingSource;
    m_music.playlistHeader = std::move(next.playlistHeader);
    m_music.listStatus = std::move(next.listStatus);
    m_music.listAction = std::move(next.listAction);
    m_music.listBusy = next.listBusy;
    m_music.timer = std::move(next.timer);
    m_music.menu = next.menu;
    m_music.title = std::move(next.title);
    m_music.subtitle = std::move(next.subtitle);
    m_music.canGoBack = next.canGoBack;
    m_music.rowAction = std::move(next.rowAction);
    m_music.rowActionRows = std::move(next.rowActionRows);
    m_music.canMove = next.canMove;
    m_music.pagePrev = next.pagePrev;
    m_music.pageNext = next.pageNext;
    m_music.pageLabel = std::move(next.pageLabel);
    if (listChanged) {
        m_music.hasAlbumFolders = next.hasAlbumFolders;
        m_music.playlistTitles = std::move(next.playlistTitles);
        m_music.playlistOrderKeys = std::move(next.playlistOrderKeys);
        m_music.rows = std::move(next.rows);
        m_playerRowH = m_music.menu ? 80.f
            : std::any_of(m_music.rows.begin(), m_music.rows.end(), [](const auto& row) {
                  return row.icon != 0 || !row.picture.empty(); }) ? 64.f : 52.f;
        // A new Spotify page (opened, loaded or went back) starts at its top.
        // (Not a song carried in YouTube's queue: each move is a new revision.)
        // Back on a page: the row it was left from.
        if (m_music.spotify && !m_playerMoving) {
            // (The player's rows leave the page links out: its row, not the index.)
            const auto rows = playerRows();
            const auto at = std::find(rows.begin(), rows.end(),
                                      next.focusRow);
            m_playerRow = at == rows.end() ? playerStartRow() : static_cast<int>(at - rows.begin());
            m_playerScroll = 0.f;
            m_playerManualScroll = false;
        }
        // A page turned from an end: the cursor lands on its first song
        // (going down) or its last (going up) once it has loaded.
        if (m_playerPageTurn != 0 && !m_music.playlistOrderKeys.empty() &&
            m_music.playlistOrderKeys[0].rfind("loading:", 0) != 0) {
            m_playerRow = m_playerPageTurn > 0 ? 0
                : std::max(0, static_cast<int>(playerRows().size()) - 1);
            m_playerPageTurn = 0;
            if (m_player) playerCursor(0.f);
        }
    }

    m_bgmVolume = std::clamp(m_music.volume, 0.0f, 1.0f);
    if (m_music.currentIndex != m_coverTrackIndex || next.coverKey != m_coverKey) {
        m_coverTrackIndex = m_music.currentIndex;
        m_coverKey = next.coverKey;
        m_coverLoadAttempted = false;
        m_coverTex = nxui::Texture{};
        m_coverBytes.clear();
        if (m_callbacks.onMusicQueryCoverArt)
            m_coverBytes = m_callbacks.onMusicQueryCoverArt();
    }
}

bool QuickSettingsOverlay::playlistReorderAllowed() const {
    // Spotify pages belong to Switify; only the local playlist is reorderable.
    return !m_music.hasAlbumFolders && !m_music.spotify;
}

void QuickSettingsOverlay::setMusicSource(int source) {
    if (source < 0 || source > 2 || m_music.source == source) return;
    if (m_callbacks.onMusicSetSource) m_callbacks.onMusicSetSource(source);
    if (m_callbacks.onActivateSfx) m_callbacks.onActivateSfx();
    syncMusicFromCallbacks();
    updateCursorTarget();
}

void QuickSettingsOverlay::refreshCoverTexture(nxui::Renderer& ren) {
    if (std::exchange(m_coverLoadAttempted, true))
        return;
    m_coverTex = nxui::Texture{};
    if (!m_coverBytes.empty()) // sharp on the player's record
        m_coverTex.loadFromMemory(ren.gpu(), ren, m_coverBytes.data(), m_coverBytes.size(), 536);
}

void QuickSettingsOverlay::seekFromProgressX(float x, const nxui::Rect& track) {
    if (track.width <= 1.f || m_music.durationSeconds <= 0.05f)
        return;
    // The drag only moves the bar: the song seeks once, where the finger lifts
    // (playerTouch). A seek a frame flooded the music service's queue and
    // restarted the stream at every one.
    float t = std::clamp((x - track.x) / track.width, 0.f, 1.f);
    m_music.positionSeconds = t * m_music.durationSeconds;
}

void QuickSettingsOverlay::commitSeek() {
    m_seekTarget = m_music.positionSeconds;
    m_seekSentAt = std::chrono::steady_clock::now();
    if (m_callbacks.onMusicSeek)
        m_callbacks.onMusicSeek(m_seekTarget);
}

void QuickSettingsOverlay::refreshMusicState() {
    syncMusicFromCallbacks();
}

void QuickSettingsOverlay::activateMusicControl() {
    switch (m_selectedMusicControl) {
        case MusicControl::Prev:
            if (m_callbacks.onMusicPrev) m_callbacks.onMusicPrev();
            break;
        case MusicControl::PlayPause:
            if (m_callbacks.onMusicPlayPause) m_callbacks.onMusicPlayPause();
            break;
        case MusicControl::Next:
            if (m_callbacks.onMusicNext) m_callbacks.onMusicNext();
            break;
        case MusicControl::Repeat:
            if (m_callbacks.onMusicCycleRepeat) m_callbacks.onMusicCycleRepeat();
            break;
        case MusicControl::Shuffle:
            if (m_callbacks.onMusicToggleShuffle) m_callbacks.onMusicToggleShuffle();
            break;
        default:
            break;
    }
    syncMusicFromCallbacks();
    if (m_callbacks.onActivateSfx) m_callbacks.onActivateSfx();
    updateCursorTarget();
}

bool QuickSettingsOverlay::wantsFastNavRepeat() const {
    // The player: its list (seek and volume repeat too).
    return m_active && (m_player || (m_row >= RowMusic && m_row <= RowBrightness));
}

void QuickSettingsOverlay::moveSelection(int dx, int dy) {
    if (dy != 0) {
        m_row = (m_row + dy + RowCount) % RowCount;
        // The one below or above where the cursor was, whatever each row holds.
        m_col = std::clamp(static_cast<int>(m_aim * static_cast<float>(columns(m_row))), 0, columns(m_row) - 1);
    } else if (float* value = sliderValue(m_row)) {
        setSlider(m_row, *value + 0.05f * static_cast<float>(dx));
        if (m_callbacks.onNavigateSfx) m_callbacks.onNavigateSfx();
        return;
    } else if (const int count = columns(m_row); count > 1) {
        m_col = (m_col + dx + count) % count;
        m_aim = (static_cast<float>(m_col) + 0.5f) / static_cast<float>(count);
    } else {
        return;
    }
    m_marqueeTime = 0.f;
    updateCursorTarget();
    if (m_callbacks.onNavigateSfx) m_callbacks.onNavigateSfx();
}

void QuickSettingsOverlay::activateSelection() {
    if (m_row == RowSong) {
        openPlayerFromPanel(m_music.source);
    } else if (m_row == RowTransport) {
        m_selectedMusicControl = static_cast<MusicControl>(m_col);
        activateMusicControl();
    } else if (m_row >= RowTiles && m_row < RowPower) {
        activateTile(static_cast<Tile>((m_row - RowTiles) * kTileColumns + m_col));
    } else if (m_row == RowPower) {
        triggerPowerAction(static_cast<PowerAction>(m_col));
    }
}

void QuickSettingsOverlay::setupNavigationActions() {
    const auto go = [this](nxui::FocusDirection direction, int dx, int dy) {
        addDirectionAction(direction, [this, dx, dy]() {
            if (!m_active) return;
            if (!m_player) moveSelection(dx, dy);
            else if (!playerRightStick()) playerNavigate(dx, dy);
        });
    };
    go(nxui::FocusDirection::UP, 0, -1);
    go(nxui::FocusDirection::DOWN, 0, 1);
    go(nxui::FocusDirection::LEFT, -1, 0);
    go(nxui::FocusDirection::RIGHT, 1, 0);

    addAction(static_cast<uint64_t>(nxui::Button::A), [this]() {
        if (!m_active || (m_callbacks.titleOverride && m_callbacks.titleOverride())) return;
        if (m_player) playerActivate();
        else activateSelection();
    });

    // The player: its filter, then back through a streaming source's pages,
    // then close.
    addAction(static_cast<uint64_t>(nxui::Button::B), [this]() {
        if (!m_active) return;
        if (m_player) playerBack();
        else if (m_callbacks.onClose) m_callbacks.onClose();
        else hide();
    });

    addAction(static_cast<uint64_t>(nxui::Button::Y), [this]() {
        if (!m_active || !m_player) return;
        if (!m_playerMoving && !playerCanMove() && !m_music.rowAction.empty()) {
            const auto rows = playerRows();
            if (m_playerRow >= 0 && m_playerRow < static_cast<int>(rows.size()) && m_callbacks.onMusicRowAction
                && playerRowActs(rows[static_cast<std::size_t>(m_playerRow)]))
                m_callbacks.onMusicRowAction(rows[static_cast<std::size_t>(m_playerRow)]);
            return;
        }
        playerToggleMove();
    });

    addAction(static_cast<uint64_t>(nxui::Button::X), [this]() {
        if (m_active && m_player && m_callbacks.onMusicSearch) m_callbacks.onMusicSearch();
    });

    // The music's buttons, the same as on the lock screen: L previous, R next,
    // ZR play/pause. (HOME's own ZL/ZR/R stay its pages and sort.)
    const auto step = [this](bool next) {
        if (!m_active) return;
        const auto& go = next ? m_callbacks.onMusicNext : m_callbacks.onMusicPrev;
        if (go) go();
        if (m_callbacks.onNavigateSfx) m_callbacks.onNavigateSfx();
        syncMusicFromCallbacks();
        updateCursorTarget();
    };
    addAction(static_cast<uint64_t>(nxui::Button::L), [step]() { step(false); });
    addAction(static_cast<uint64_t>(nxui::Button::R), [step]() { step(true); });
    addAction(static_cast<uint64_t>(nxui::Button::ZR), [this]() {
        if (!m_active) return;
        if (m_callbacks.onMusicPlayPause) m_callbacks.onMusicPlayPause();
        if (m_callbacks.onActivateSfx) m_callbacks.onActivateSfx();
        syncMusicFromCallbacks();
        updateCursorTarget();
    });

    // The player's own, drawn on its buttons: - shuffle, + repeat, the sleep
    // timer. (R3 is the global legend toggle.)
    const auto mode = [this](bool repeat) {
        if (!m_active || !m_player) return;
        const auto& go = repeat ? m_callbacks.onMusicCycleRepeat : m_callbacks.onMusicToggleShuffle;
        if (go) go();
        if (m_callbacks.onActivateSfx) m_callbacks.onActivateSfx();
        syncMusicFromCallbacks();
    };
    addAction(static_cast<uint64_t>(nxui::Button::Plus), [mode]() { mode(true); });
    addAction(static_cast<uint64_t>(nxui::Button::Minus), [mode]() { mode(false); });
    addAction(static_cast<uint64_t>(nxui::Button::LStick), [this]() {
        if (m_active && m_player && m_callbacks.onMusicTimer) m_callbacks.onMusicTimer(playerTimerRect());
    });
}

void QuickSettingsOverlay::setInitialValues(float brightness, float bgmVolume, float sfxVolume) {
    m_brightness = std::clamp(brightness, 0.05f, 1.0f);
    m_bgmVolume = std::clamp(bgmVolume, 0.0f, 1.0f);
    m_sfxVolume = std::clamp(sfxVolume, 0.0f, 1.0f);
}

void QuickSettingsOverlay::setBatteryStatus(int percent, bool charging) {
    m_batteryPercent = percent;
    m_batteryCharging = charging;
}

void QuickSettingsOverlay::show() {
    m_active = true;
    m_animating = true;
    m_animProgress = 0.f;
    setVisible(true);
    setFocusable(true);
    m_row = RowTransport;
    m_col = static_cast<int>(MusicControl::PlayPause);
    m_aim = 0.5f;
    m_marqueeTime = 0.f;
    m_statusPollTimer = 0.f;
    m_dragRow = -1;
    m_player = false;
    m_playerMix = 0.f;

    refreshHardwareStatus();
    refreshMusicState();
    updateCursorTarget(true);
    DebugLog::log("[quicksettings] shown");
}

void QuickSettingsOverlay::hide() {
    if (!m_active) return;
    m_cursor.setVisible(false);
    m_active = false;
    m_animating = true;
    m_dragRow = -1;
    setFocusable(false);
    DebugLog::log("[quicksettings] hiding");
}

namespace {

#ifdef __SWITCH__
// Prefer the value applied to the panel so Tesla / stock overlays stay in sync.
// CurrentBrightnessSetting alone can lag when another process changed backlight.
bool readLiveBrightness(float& out) {
    float b = 0.5f;
    lblLoadCurrentSetting();
    if (R_SUCCEEDED(lblGetBrightnessSettingAppliedToBacklight(&b))
        || R_SUCCEEDED(lblGetCurrentBrightnessSetting(&b))) {
        out = std::clamp(b, 0.05f, 1.0f);
        return true;
    }
    return false;
}
#endif

} // namespace

// On the TV the controllers need the Bluetooth. Turning it on still works.
bool QuickSettingsOverlay::tileLocked(Tile tile) const {
    return switchu::menu::isConsoleDocked()
        && ((tile == Tile::Airplane && !m_airplaneMode) || (tile == Tile::Bluetooth && m_bluetoothEnabled));
}

void QuickSettingsOverlay::refreshHardwareStatus() {
#ifdef __SWITCH__
    // Don't yank the knob while the user is editing it (touch or D-pad).
    const bool editingBrightness =
        m_dragRow == RowBrightness || m_brightnessEditCooldown > 0.f;
    float b = m_brightness;
    if (!editingBrightness && readLiveBrightness(b)) {
        if (std::fabs(b - m_brightness) > 0.008f)
            m_brightness = b;
    }

    m_wifiEnabled = switchu::radios::wifiOn();
    m_bluetoothEnabled = switchu::radios::bluetoothOn();
    m_airplaneMode = !m_wifiEnabled && !m_bluetoothEnabled;
    m_vibration = switchu::radios::vibration() > 0.f;

    u32 pct = 0;
    if (R_SUCCEEDED(psmGetBatteryChargePercentage(&pct))) {
        m_batteryPercent = static_cast<int>(std::min(pct, 100u));
        PsmChargerType ct = PsmChargerType_Unconnected;
        if (R_SUCCEEDED(psmGetChargerType(&ct)))
            m_batteryCharging = (ct != PsmChargerType_Unconnected);
        if (m_batterySampledCb)
            m_batterySampledCb(m_batteryPercent, m_batteryCharging);
    }

    // The hotter of its two sensors; without them, the skin's.
    m_temperature = 0.f;
    if (R_SUCCEEDED(tsInitialize())) {
        for (const TsLocation where : {TsLocation_External, TsLocation_Internal})
            if (s32 degrees = 0; R_SUCCEEDED(tsGetTemperature(where, &degrees)))
                m_temperature = std::max(m_temperature, static_cast<float>(degrees));
        tsExit();
    }
    if (m_temperature <= 0.f && R_SUCCEEDED(tcInitialize())) {
        if (s32 skin = 0; R_SUCCEEDED(tcGetSkinTemperatureMilliC(&skin)))
            m_temperature = static_cast<float>(skin) / 1000.f;
        tcExit();
    }
#endif
}

float* QuickSettingsOverlay::sliderValue(int row) {
    return row == RowMusic ? &m_bgmVolume : row == RowSounds ? &m_sfxVolume
         : row == RowBrightness ? &m_brightness : nullptr;
}

void QuickSettingsOverlay::setSlider(int row, float value) {
    float* target = sliderValue(row);
    if (!target) return;
    *target = std::clamp(value, row == RowBrightness ? 0.05f : 0.f, 1.f);
    if (row == RowBrightness) {
#ifdef __SWITCH__
        // Daemon owns lbl — library-applet Apply does not move the panel.
        switchu::menu::smi_cmd::setBrightness(*target);
        m_brightnessEditCooldown = 0.40f;
#endif
    } else if (row == RowMusic) {
        m_music.volume = *target;
        if (m_callbacks.onBgmVolumeChanged) m_callbacks.onBgmVolumeChanged(*target);
    } else if (m_callbacks.onSfxVolumeChanged) {
        m_callbacks.onSfxVolumeChanged(*target);
    }
}

void QuickSettingsOverlay::activateTile(Tile tile) {
    const auto opens = [&](const std::function<void()>& open) { if (open) open(); };
    switch (tile) {
        case Tile::Controllers: return opens(m_callbacks.onControllers);
        case Tile::BluetoothAudio: return opens(m_callbacks.onBluetoothAudio);
        case Tile::Settings: return opens(m_callbacks.onSettings);
        default: break;
    }
    // The others are on or off: the sound says which it is now.
    const bool wanted = !tileOn(tile);
    bool done = !tileLocked(tile);
#ifdef __SWITCH__
    // Airplane mode is both radios off: Wi-Fi off alone is not.
    if (done && (tile == Tile::Wifi || tile == Tile::Airplane))
        done = R_SUCCEEDED(switchu::radios::setWifi(tile == Tile::Wifi ? wanted : !wanted));
    if (!tileLocked(tile) && (tile == Tile::Bluetooth || tile == Tile::Airplane))
        done = R_SUCCEEDED(switchu::radios::setBluetooth(tile == Tile::Bluetooth ? wanted : !wanted)) && done;
#endif
    if (tile == Tile::Vibration && m_callbacks.onVibrationToggled) m_callbacks.onVibrationToggled(wanted);
    if (tile == Tile::BatterySaver) {
        done = !m_frameTapLiteEngaged; // its viewer owns the lite mode
        if (done) {
            m_batterySaver = wanted;
            if (m_callbacks.onBatterySaverToggled) m_callbacks.onBatterySaverToggled(wanted);
        }
    }
    if (tile == Tile::Usb && m_callbacks.onUsbToggled) m_callbacks.onUsbToggled(wanted);
    refreshHardwareStatus();
    const auto& sound = done && wanted ? m_callbacks.onActivateSfx : m_callbacks.onToggleOffSfx;
    if (sound) sound();
}

bool QuickSettingsOverlay::tileOn(Tile tile) const {
    switch (tile) {
        case Tile::Wifi: return m_wifiEnabled;
        case Tile::Bluetooth: return m_bluetoothEnabled;
        case Tile::Airplane: return m_airplaneMode;
        case Tile::Vibration: return m_vibration;
        case Tile::BatterySaver: return m_batterySaver || m_frameTapLiteEngaged;
        case Tile::Usb: return m_usb != switchu::usb::Link::Off;
        default: return false;
    }
}

void QuickSettingsOverlay::triggerPowerAction(PowerAction action) {
    switch (action) {
        case PowerAction::Sleep:
            if (m_callbacks.onSleepRequested) m_callbacks.onSleepRequested();
            break;
        case PowerAction::Hekate:
            if (m_callbacks.onHekateRequested) m_callbacks.onHekateRequested();
            break;
        case PowerAction::Reboot:
            if (m_callbacks.onRebootRequested) m_callbacks.onRebootRequested();
            break;
        case PowerAction::Shutdown:
            if (m_callbacks.onShutdownRequested) m_callbacks.onShutdownRequested();
            break;
        default:
            break;
    }
}

nxui::Rect QuickSettingsOverlay::computePanelRect() const {
    const float width = std::min(kPanelWidth, m_canvasW - 2.f * kPanelMarginRight);
    const float shownX = m_canvasW - width - kPanelMarginRight;
    const float x = m_canvasW + (shownX - m_canvasW) * nxui::Easing::outCubic(m_animProgress);
    const bool portrait = m_canvasH > m_canvasW + 0.5f;
    return {x, portrait ? (m_canvasH - kPanelHeight) * 0.5f : kPanelTop, width, kPanelHeight};
}

int QuickSettingsOverlay::columns(int row) {
    if (row == RowTransport) return 3;
    if (row >= RowTiles && row < RowPower) return kTileColumns;
    return row == RowPower ? static_cast<int>(PowerAction::Count) : 1;
}

nxui::Rect QuickSettingsOverlay::itemRect(int row, int col) const {
    const nxui::Rect panel = computePanelRect();
    const float x = panel.x + kPad, w = panel.width - 2.f * kPad;
    const auto cell = [&](float y, float height, float left, float width) {
        const float count = static_cast<float>(columns(row));
        const float cellW = (width - (count - 1.f) * kTileGap) / count;
        return nxui::Rect{left + static_cast<float>(col) * (cellW + kTileGap), panel.y + y, cellW, height};
    };
    if (row == RowSong) return {x + 6.f, panel.y + kMusicY + 6.f, w - 12.f, kSongH};
    if (row == RowTransport) return cell(kMusicY + kTransportY, kTransportH, x + 8.f, w - 16.f);
    if (row <= RowBrightness)
        return {x, panel.y + kSlidersY + static_cast<float>(row - RowMusic) * (kSliderH + kSliderGap), w, kSliderH};
    if (row < RowPower) return cell(kTilesY + static_cast<float>(row - RowTiles) * (kTileH + kTileGap), kTileH, x, w);
    return cell(kPowerY, kPowerH, x, w);
}

nxui::Rect QuickSettingsOverlay::sliderTrack(int row) const {
    const nxui::Rect r = itemRect(row, 0);
    return {r.x + 46.f, r.y + (r.height - kSliderTrackH) * 0.5f, r.width - 46.f - 64.f, kSliderTrackH};
}

void QuickSettingsOverlay::updateCursorTarget(bool instant) {
    const float duration = instant ? 0.f : 0.15f;
    if (m_player) {
        playerCursor(duration);
        return;
    }
    m_cursor.setVisible(true);
    m_cursor.moveTo(itemRect(m_row, m_col), m_row == RowSong || m_row == RowTransport ? 10.f : 12.f, duration);
}

void QuickSettingsOverlay::update(float dt) {
    if (!isVisible()) return;

    setRect(computePanelRect());

    if (m_animating) {
        m_animProgress = std::clamp(m_animProgress + (m_active ? dt : -dt) / kAnimDuration, 0.f, 1.f);
        if (m_animProgress == (m_active ? 1.f : 0.f)) {
            m_animating = false;
            if (!m_active) setVisible(false);
        }
        if (m_active) updateCursorTarget();
    }

    m_brightnessEditCooldown = std::max(0.f, m_brightnessEditCooldown - dt);

    if (isFullyVisible()) {
        m_statusPollTimer += dt;
        // Brightness can change under us via Tesla / system overlay — poll often.
        if (m_statusPollTimer >= 0.45f) {
            m_statusPollTimer = 0.f;
            refreshHardwareStatus();
        }
        syncMusicFromCallbacks();

        if (m_input && !(m_callbacks.isCovered && m_callbacks.isCovered())) {
            if (m_player) playerTouch(*m_input);
            else handleTouch(*m_input);
        }
        m_marqueeTime += dt;
    }

    if (m_player) playerUpdate(dt);
    // Panel <-> player: one goes as the other comes (render borrows the open animation).
    const float mixStep = dt / kAnimDuration;
    m_playerMix = std::clamp(m_playerMix + (m_player ? mixStep : -mixStep), 0.f, 1.f);
    m_cursor.update(dt);
}

void QuickSettingsOverlay::handleTouch(nxui::Input& input) {
    const float x = input.touchX(), y = input.touchY();
    const auto drag = [&]() {
        const nxui::Rect track = sliderTrack(m_dragRow);
        setSlider(m_dragRow, (x - track.x) / track.width);
    };
    if (!input.touchDown()) {
        if (m_dragRow >= 0 && input.isTouching()) drag();
        else m_dragRow = -1; // lifted, or its release was missed
        return;
    }
    m_dragRow = -1;
    if (!computePanelRect().contains(x, y)) {
        if (m_callbacks.onClose) m_callbacks.onClose();
        else hide();
        return;
    }
    for (int row = 0; row < RowCount; ++row)
        for (int col = 0; col < columns(row); ++col) {
            if (!itemRect(row, col).contains(x, y)) continue;
            m_row = row;
            m_col = col;
            m_aim = (static_cast<float>(col) + 0.5f) / static_cast<float>(columns(row));
            m_marqueeTime = 0.f;
            updateCursorTarget();
            if (sliderValue(row)) {
                m_dragRow = row;
                drag();
            } else {
                activateSelection();
            }
            return;
        }
}

void QuickSettingsOverlay::render(nxui::Renderer& ren) {
    if (!isVisible() || m_animProgress <= 0.001f) return;
    // ponytail: the panel and the player cross by sharing the open animation:
    // the panel slides back out while the card rises in (and the other way).
    const float open = m_animProgress;
    // What a slow draw went on: text, icons (loadIcon has its own) or the rest.
    const auto started = std::chrono::steady_clock::now();
    const auto rasters = nxui::Font::s_renderCount;
    const auto rasterUs = nxui::Font::s_renderMicros;
    // As the settings do: while it slides in, a few new strings a frame.
    if (m_active && open < 1.f)
        nxui::Font::s_newTextBudget = 6;
    if (m_playerMix < 0.999f) {
        m_animProgress = open * (1.f - m_playerMix);
        renderPanel(ren);
    }
    if (m_playerMix > 0.001f) {
        m_animProgress = open * m_playerMix;
        renderPlayer(ren);
    }
    m_animProgress = open;
    nxui::Font::s_newTextBudget = -1;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count();
    if (ms >= 30)
        DebugLog::log("[perf] quicksettings draw: %ld ms, %u new text rasters (%.1f ms)",
                      static_cast<long>(ms), static_cast<unsigned>(nxui::Font::s_renderCount - rasters),
                      static_cast<double>(nxui::Font::s_renderMicros - rasterUs) / 1000.0);
}

void QuickSettingsOverlay::renderPanel(nxui::Renderer& ren) {
    if (!m_theme || !m_font || !m_smallFont) return;
    const auto& i18n = nxui::I18n::instance();
    const nxui::Theme& theme = *m_theme;
    const float alpha = m_animProgress;
    const bool light = theme.mode == nxui::ThemeMode::Light;

    // Prefer logical layout size so portrait scrim covers 720×1280, not FB.
    ren.drawRect({0.f, 0.f, ren.layoutWidth() > 1.f ? ren.layoutWidth() : m_canvasW,
                  ren.layoutHeight() > 1.f ? ren.layoutHeight() : m_canvasH},
                 nxui::Color::lerp(theme.background, nxui::Color::black(), light ? 0.20f : 0.65f)
                     .withAlpha((light ? 0.14f : 0.25f) * alpha));

    const nxui::Rect panel = computePanelRect();
    const nxui::Color primary = theme.textPrimary.withAlpha(alpha);
    const nxui::Color secondary = theme.textSecondary.withAlpha(0.92f * alpha);
    const nxui::Color border = theme.panelBorder.withAlpha(theme.panelBorder.a * alpha);
    const nxui::Color accent = theme.cursorNormal.withAlpha(alpha);
    const nxui::Color cardFill = light ? nxui::Color::white().withAlpha(0.86f * alpha)
                                       : theme.panelHighlight.withAlpha(0.10f * alpha);
    const nxui::Color trackFill = light ? nxui::Color(0.12f, 0.14f, 0.18f, 0.18f * alpha)
                                        : nxui::Color(0.05f, 0.08f, 0.12f, 0.75f * alpha);
    ren.drawRoundedRect(panel, theme.panelBase.withAlpha((light ? 0.97f : 0.94f) * alpha), theme.panelCornerRadius);
    ren.drawRoundedRectOutline(panel, theme.panelBorder.withAlpha((light ? 0.48f : 0.28f) * alpha),
                               theme.panelCornerRadius, 1.2f);
    ren.drawRoundedRectOutline(panel.shrunk(1.f), theme.panelHighlight.withAlpha((light ? 0.32f : 0.08f) * alpha),
                               std::max(0.f, theme.panelCornerRadius - 1.f), 1.f);

    const auto card = [&](const nxui::Rect& r) {
        ren.drawRoundedRect(r, cardFill, 12.f);
        ren.drawRoundedRectOutline(r, border, 12.f, 1.f);
    };
    // Filled with the accent, the cursor's colour too: under it, a gap between the two.
    const auto lit = [&](int row, int col, float strength, float radius) {
        const nxui::Rect r = itemRect(row, col);
        const float gap = !m_player && row == m_row && col == m_col ? 5.f : 0.f;
        ren.drawRoundedRect(r.shrunk(gap), accent.withAlpha(alpha * strength), radius - gap * 0.6f);
    };
    const auto glyph = [&](std::uint32_t cp, nxui::Vec2 at, float size, const nxui::Color& color) {
        switchu::material::drawCentered(ren, m_iconFont, cp, at, color, size);
    };
    // A long translation shrinks to its place, and is cut only past that.
    const auto centered = [&](const std::string& text, float cx, float cy, float maxWidth, float scale,
                              const nxui::Color& color) {
        const float width = m_smallFont->measure(text).x;
        if (width > 0.f) scale = std::max(0.56f, std::min(scale, maxWidth / width));
        const std::string shown = settings::widgets::fitTextToWidth(m_smallFont, text, scale, maxWidth + 1.f);
        const nxui::Vec2 size = m_smallFont->measure(shown);
        ren.drawText(shown, {cx - size.x * scale * 0.5f, cy - size.y * scale * 0.5f}, m_smallFont, color, scale);
    };

    // The time, and from the right the battery and the temperature.
    {
        const float mid = panel.y + kStatusY + kStatusH * 0.5f;
        const std::string time = m_callbacks.clock ? m_callbacks.clock() : std::string{};
        ren.drawText(time, {panel.x + kPad + 4.f, mid - m_font->measure(time).y * 0.5f}, m_font, primary, 1.f);
        float right = panel.right() - kPad - 4.f;
        const auto status = [&](std::uint32_t cp, const std::string& text, const nxui::Color& color) {
            constexpr float kScale = 0.84f;
            const nxui::Vec2 size = m_smallFont->measure(text);
            right -= size.x * kScale;
            ren.drawText(text, {right, mid - size.y * kScale * 0.5f}, m_smallFont, primary, kScale);
            right -= 15.f;
            glyph(cp, {right, mid}, 22.f, color);
            right -= 26.f;
        };
        const nxui::Color warn(0.95f, 0.62f, 0.16f, alpha);
        if (m_batteryPercent >= 0)
            status(m_batteryCharging ? 0xE1A3 : m_batteryPercent <= 15 ? 0xE19C : 0xE1A4, // battery_charging_full, _alert, _full
                   std::to_string(m_batteryPercent) + " %",
                   m_batteryCharging ? nxui::Color(0.20f, 0.78f, 0.42f, alpha)
                                     : m_batteryPercent <= 15 ? warn : secondary);
        if (m_temperature > 0.f)
            status(0xE1FF, std::to_string(static_cast<int>(std::lround(m_temperature))) + "\u00B0", // thermostat
                   m_temperature > 65.f ? warn : secondary);
    }

    // The song: A opens the player.
    refreshCoverTexture(ren);
    {
        const nxui::Rect song = itemRect(RowSong, 0);
        const nxui::Rect music{panel.x + kPad, panel.y + kMusicY, panel.width - 2.f * kPad, kMusicH};
        card(music);
        const nxui::Rect cover{song.x + 6.f, song.y + 5.f, song.height - 10.f, song.height - 10.f};
        if (m_coverTex.valid()) {
            ren.drawTextureRounded(&m_coverTex, cover, 8.f, nxui::Color::white().withAlpha(alpha));
        } else {
            ren.drawRoundedRect(cover, theme.textPrimary.withAlpha(0.10f * alpha), 8.f);
            glyph(0xE3A1, cover.center(), 26.f, secondary); // music_note
        }
        const std::string sources[3] = {i18n.tr("quicksettings.source_local", "Songs"),
                                        i18n.tr("quicksettings.source_spotify", "Spotify"),
                                        i18n.tr("quicksettings.source_youtube", "YouTube")};
        const std::string& title = !m_music.title.empty() ? m_music.title : m_music.nowPlaying;
        const std::string shownTitle = title.empty() ? i18n.tr("quicksettings.music_idle", "Not playing") : title;
        const std::string detail = (m_music.subtitle.empty() ? std::string{} : m_music.subtitle + " \u00B7 ")
            + sources[std::clamp(m_music.playingSource, 0, 2)];
        const float textX = cover.right() + 12.f;
        const float textW = song.right() - 34.f - textX;
        const auto line = [&](const std::string& text, float y, float scale, const nxui::Color& color) {
            const float width = m_smallFont->measure(text).x * scale;
            const float past = m_marqueeTime - kMarqueeStartDelay;
            if (m_row != RowSong || width <= textW || past <= 0.f) {
                ren.drawText(settings::widgets::fitTextToWidth(m_smallFont, text, scale, textW), {textX, y},
                             m_smallFont, color, scale);
                return;
            }
            const float cycle = width + kMarqueeGapPx;
            const float scroll = std::fmod(past * kMarqueeSpeedPx, cycle);
            ren.pushClipRect({textX, song.y, textW, song.height});
            ren.drawText(text, {textX - scroll, y}, m_smallFont, color, scale);
            ren.drawText(text, {textX - scroll + cycle, y}, m_smallFont, color, scale);
            ren.popClipRect();
        };
        line(shownTitle, song.y + 7.f, 0.86f, primary);
        line(detail, song.y + 31.f, 0.70f, secondary);
        glyph(0xE5CC, {song.right() - 16.f, song.y + song.height * 0.5f}, 26.f, secondary); // chevron_right

        const nxui::Rect bar{music.x + 14.f, music.y + kSongProgressY, music.width - 28.f, 4.f};
        ren.drawRoundedRect(bar, trackFill, 2.f);
        if (m_music.durationSeconds > 0.05f)
            if (const float played = std::clamp(m_music.positionSeconds / m_music.durationSeconds, 0.f, 1.f); played > 0.f)
                ren.drawRoundedRect({bar.x, bar.y, std::max(4.f, bar.width * played), bar.height}, accent, 2.f);

        static constexpr std::uint32_t kButton[] = {0xE0E4, 0xE0E7, 0xE0E5}; // L, ZR, R, as in the player
        for (int i = 0; i < columns(RowTransport); ++i) {
            const auto control = static_cast<MusicControl>(i);
            const nxui::Rect button = itemRect(RowTransport, i);
            const bool main = control == MusicControl::PlayPause && m_music.playing;
            if (main) lit(RowTransport, i, 1.f, 10.f);
            else ren.drawRoundedRect(button, theme.textPrimary.withAlpha(0.08f * alpha), 10.f);
            const nxui::Color ink = main ? switchu::ui::inkOn(theme.cursorNormal, alpha) : primary;
            drawMusicControlIcon(ren, control, m_music, button, ink);
            drawButtonGlyph(ren, kButton[i], {button.right() - 14.f, button.bottom() - 11.f}, 0.42f,
                            ink.withAlpha(0.7f * alpha));
        }
    }

    static constexpr std::uint32_t kSliderGlyph[] = {0xE3A1, 0xE050, 0xE430}; // music_note, volume_up, wb_sunny
    for (int row = RowMusic; row <= RowBrightness; ++row) {
        const nxui::Rect r = itemRect(row, 0);
        const float value = *sliderValue(row), mid = r.y + r.height * 0.5f;
        card(r);
        glyph(kSliderGlyph[row - RowMusic], {r.x + 23.f, mid}, 24.f, primary);
        const nxui::Rect track = sliderTrack(row);
        const float filled = track.width * std::clamp(value, 0.f, 1.f);
        ren.drawRoundedRect(track, trackFill, kSliderTrackH * 0.5f);
        if (filled > 0.f)
            ren.drawRoundedRect({track.x, track.y, std::max(kSliderTrackH, filled), track.height}, accent,
                                kSliderTrackH * 0.5f);
        ren.drawCircle({track.x + filled, mid}, 10.f, nxui::Color::white().withAlpha(alpha));
        centered(std::to_string(static_cast<int>(std::lround(value * 100.f))) + " %", r.right() - 30.f, mid, 48.f,
                 0.78f, secondary);
    }

    const struct { std::uint32_t glyph; std::string name; } tiles[] = {
        {0xE63E, i18n.tr("quicksettings.wifi", "Wi-Fi")},
        {0xE1A7, i18n.tr("settings.bluetooth.bluetooth", "Bluetooth")},
        {0xE195, i18n.tr("quicksettings.airplane_mode_short", "Airplane")},
        {0xE62D, i18n.tr("settings.controllers.vibration", "Vibration")},
        {0xEB3E, m_frameTapLiteEngaged ? i18n.tr("quicksettings.frame_tap_engaged", "Frame Tap Engaged")
                                       : i18n.tr("quicksettings.battery_saver", "Battery Saver")},
        {0xE1E0, m_usb == switchu::usb::Link::Waiting ? i18n.tr("quicksettings.usb_waiting", "Connect the cable")
               : m_usb == switchu::usb::Link::Connected ? i18n.tr("quicksettings.usb_connected", "On the PC")
               : m_usb == switchu::usb::Link::Moving ? i18n.tr("quicksettings.usb_moving", "Copying...")
                                                     : i18n.tr("quicksettings.usb", "USB connection")},
        {0xE30F, i18n.tr("sidebar.controllers", "Controllers")},
        {0xE60F, i18n.tr("quicksettings.bluetooth_audio", "Bluetooth audio")},
        {0xE8B8, i18n.tr("sidebar.settings", "Settings")},
    };
    static_assert(std::size(tiles) == static_cast<std::size_t>(Tile::Count));
    for (int i = 0; i < static_cast<int>(Tile::Count); ++i) {
        const auto tile = static_cast<Tile>(i);
        const nxui::Rect r = itemRect(RowTiles + i / kTileColumns, i % kTileColumns);
        const bool on = tileOn(tile);
        const float dim = tileLocked(tile) ? 0.45f : 1.f;
        const nxui::Color ink = on ? switchu::ui::inkOn(theme.cursorNormal, alpha * dim) : primary.withAlpha(alpha * dim);
        if (on) lit(RowTiles + i / kTileColumns, i % kTileColumns, dim, 12.f);
        else card(r);
        glyph(tiles[i].glyph, {r.x + r.width * 0.5f, r.y + 27.f}, 28.f, ink);
        centered(tiles[i].name, r.x + r.width * 0.5f, r.y + 54.f, r.width - 12.f, 0.72f, ink);
        if (tile >= Tile::Controllers) // these open something: the song's mark
            glyph(0xE5CC, {r.right() - 13.f, r.y + 14.f}, 18.f, secondary);
    }

    const struct { std::uint32_t glyph; std::string name; } power[] = {
        {0xE3A8, i18n.tr("power.sleep", "Sleep")},       // brightness_3
        {0xF053, i18n.tr("power.reboot", "Restart")},    // restart_alt
        {0xE8AC, i18n.tr("power.shutdown", "Power off")}, // power_settings_new
        {0xE30D, i18n.tr("quicksettings.hekate", "Hekate")}, // developer_board
    };
    static_assert(std::size(power) == static_cast<std::size_t>(PowerAction::Count));
    for (int i = 0; i < columns(RowPower); ++i) {
        const nxui::Rect r = itemRect(RowPower, i);
        card(r);
        glyph(power[i].glyph, {r.x + r.width * 0.5f, r.y + 21.f}, 24.f, primary);
        centered(power[i].name, r.x + r.width * 0.5f, r.y + 43.f, r.width - 10.f, 0.68f, secondary);
    }

    if (!m_player) m_cursor.render(ren); // the player's own while it comes in
}
