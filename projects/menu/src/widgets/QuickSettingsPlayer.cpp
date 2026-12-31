// The music player: the record, the song and its buttons on one side; the list,
// the full height of the card, on the other (console upright: under it). In
// Quick Settings' colours, cursor and icons. It is a mode of Quick Settings so
// it shares its input, focus and music callbacks; the music icon in the top bar
// opens it.
//
// The controller: the list is the only focus (up/down), left/right its source
// tabs, and every other job has its own button, drawn beside the control it
// works. The music's buttons are the lock screen's: L previous, R next, ZR
// play/pause; - shuffle, + repeat, the right stick the volume, L3 the sleep
// timer, A play the row, X search, B back or close. A tab only looks: the song keeps playing
// until one from another tab starts.
#include "QuickSettingsOverlay.hpp"
#include "WidgetFace.hpp"
#include "core/PadLook.hpp"
#include "icons/PackGlyphs.hpp"
#include "MaterialIcon.hpp"

#include <nxui/core/I18n.hpp>
#include <nxui/core/Renderer.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr float kCardW = 1060.f;
constexpr float kCardH = 628.f;
constexpr float kRecordR = 122.f;
constexpr float kLabelR = 56.f;
// From the card's corner. The song's column (all of it centred), then the list's.
constexpr float kSongX = 50.f, kSongW = 440.f, kSplit = 522.f;
constexpr float kListX = 546.f, kListW = 474.f, kListTop = 128.f, kListBottom = 548.f;
constexpr float kHeadY = 100.f, kVolumeY = 588.f;
constexpr float kTimerW = 116.f; // the sleep timer, after the volume
constexpr float kFootH = 32.f; // under the list: its pages, or what Y does to it
// Upright: the song goes this much lower (the tabs take a line), the list under it.
constexpr float kTallShift = 52.f, kTallHeadY = 665.f, kTallListTop = 692.f;
constexpr int kBands = 32;
constexpr QuickSettingsOverlay::MusicControl kButtons[5] = {
    QuickSettingsOverlay::MusicControl::Shuffle, QuickSettingsOverlay::MusicControl::Prev,
    QuickSettingsOverlay::MusicControl::PlayPause, QuickSettingsOverlay::MusicControl::Next,
    QuickSettingsOverlay::MusicControl::Repeat};
enum LegendAction { kShuffle = 4, kRepeat = 5 }; // - and +
// The controller's glyphs (the system font's, as in the hint bar).
constexpr std::uint32_t kGlyphY = 0xE0E3;
constexpr std::uint32_t kGlyphA = 0xE0E0, kGlyphB = 0xE0E1, kGlyphX = 0xE0E2, kGlyphL = 0xE0E4,
                        kGlyphR = 0xE0E5, kGlyphZL = 0xE0E6, kGlyphZR = 0xE0E7, kGlyphPlus = 0xE0F1, kGlyphMinus = 0xE0F2,
                        kGlyphRStick = 0xE0C5, kGlyphLStick = 0xE0C4;
constexpr std::uint32_t kButtonGlyphs[5] = {kGlyphMinus, kGlyphL, kGlyphZR, kGlyphR, kGlyphPlus};

// Lower case without accents, for the song filter: "cancion" finds "Canción".
// ponytail: Latin-1 letters only (U+00C0-00FF); other scripts compare as they are.
std::string lower(const std::string& text) {
    // U+00C0..U+00FF ("\xC3\x80".."\xC3\xBF"); '.' keeps the character.
    static constexpr char kBase[] =
        "aaaaaaaceeeeiiiidnooooo.ouuuuy..aaaaaaaceeeeiiiidnooooo.ouuuuy.y";
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        if (ch == 0xC3 && i + 1 < text.size()) {
            const unsigned char next = static_cast<unsigned char>(text[i + 1]);
            if (next >= 0x80 && next <= 0xBF && kBase[next - 0x80] != '.') {
                out += kBase[next - 0x80];
                ++i;
                continue;
            }
        }
        out += (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : static_cast<char>(ch);
    }
    return out;
}

// A long row title scrolls once the cursor has rested on it this long.
constexpr float kMarqueeDelay = 1.f, kMarqueeSpeed = 50.f, kMarqueeGap = 32.f;

float easeOut(float t) { return 1.f - (1.f - t) * (1.f - t) * (1.f - t); }

std::string clock(float seconds) {
    const int total = std::max(0, static_cast<int>(seconds + 0.5f));
    char text[16];
    std::snprintf(text, sizeof(text), "%d:%02d", total / 60, total % 60);
    return text;
}

// Cut to a width at whole UTF-8 characters, with "...".
std::string fit(nxui::Font* font, const std::string& text, float width, float scale) {
    if (!font || font->measure(text).x * scale <= width) return text;
    std::string out = text;
    while (!out.empty() && font->measure(out + "...").x * scale > width) {
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80)
            out.pop_back();
        if (!out.empty()) out.pop_back();
    }
    return out + "...";
}

// The square of a picture that is its cover (YouTube's 4:3 has bands around it).
nxui::Rect coverSquare(const nxui::Texture& picture) {
    const float w = static_cast<float>(picture.width()), h = static_cast<float>(picture.height());
    const float side = w > h ? std::min(w, h * 0.75f) : std::min(w, h);
    return {(w - side) * 0.5f, (h - side) * 0.5f, side, side};
}

// Text whose middle sits at y.
void textMid(nxui::Renderer& ren, nxui::Font* font, const std::string& text, float x, float y,
             const nxui::Color& color, float scale) {
    if (!font || text.empty()) return;
    ren.drawText(text, {x, y - font->measure("Ag").y * scale * 0.5f}, font, color, scale);
}

// And at x too, cut to a width.
void textCentred(nxui::Renderer& ren, nxui::Font* font, const std::string& text, nxui::Vec2 c, float width,
                 const nxui::Color& color, float scale) {
    if (!font) return;
    const std::string shown = fit(font, text, width, scale);
    textMid(ren, font, shown, c.x - font->measure(shown).x * scale * 0.5f, c.y, color, scale);
}

} // namespace

void QuickSettingsOverlay::drawLoadingComet(nxui::Renderer& ren, nxui::Vec2 c, float r, float angle,
                                            nxui::Color color) {
    constexpr int kDots = 12;
    for (int i = 0; i < kDots; ++i) {
        const float t = static_cast<float>(i) / (kDots - 1); // tail -> head
        const float th = angle - (1.f - t) * 2.4f;
        ren.drawCircle({c.x + std::cos(th) * r, c.y + std::sin(th) * r}, 2.f + 3.f * t,
                       color.withAlpha(color.a * (0.15f + 0.85f * t)), 16);
    }
}

void QuickSettingsOverlay::showPlayer() {
    m_player = true;
    m_playerFromPanel = false;
    m_playerMoving = false;
    m_playerDrag = PlayerDrag::None;
    m_playerZone = PlayerList;
    m_playerFilter.clear();
    m_playerRow = playerStartRow();
    m_playerScroll = 0.f;
    m_playerManualScroll = false;
    m_playerMix = 1.f; // straight from HOME: the card's own rise
    m_playerTabSlide = 0.f;
    m_playerTabPos = static_cast<float>(m_music.source);
    playerCursor(0.f);
}

void QuickSettingsOverlay::setPlayerFilter(const std::string& filter) {
    m_playerFilter = filter;
    m_playerRow = 0;
    m_playerScroll = 0.f;
    m_playerManualScroll = false;
    playerCursor(0.f);
}

std::vector<int> QuickSettingsOverlay::playerRows() const {
    std::vector<int> rows;
    const std::string want = lower(m_playerFilter);
    for (std::size_t i = 0; i < m_music.playlistTitles.size(); ++i)
        if (static_cast<int>(i) != m_music.pagePrev && static_cast<int>(i) != m_music.pageNext &&
            (want.empty() || lower(m_music.playlistTitles[i]).find(want) != std::string::npos))
            rows.push_back(static_cast<int>(i));
    return rows;
}

int QuickSettingsOverlay::playerStartRow() const {
    const auto rows = playerRows();
    const auto at = std::find(rows.begin(), rows.end(), m_music.currentIndex);
    if (at != rows.end()) return static_cast<int>(at - rows.begin());
    return m_music.menu && rows.size() > 1 ? 1 : 0; // A by habit must not open the keyboard
}

QuickSettingsOverlay::MusicUiState::Row QuickSettingsOverlay::playerRow(int index) const {
    const auto at = static_cast<std::size_t>(index);
    if (index >= 0 && at < m_music.rows.size() && m_music.rows.size() == m_music.playlistTitles.size())
        return m_music.rows[at];
    return {index >= 0 && at < m_music.playlistTitles.size() ? m_music.playlistTitles[at] : std::string{}};
}

QuickSettingsOverlay::PlayerNotice QuickSettingsOverlay::playerNotice() const {
    if (m_music.playlistOrderKeys.size() != 1) return PlayerNotice::None;
    const std::string& key = m_music.playlistOrderKeys[0];
    return key.rfind("loading:", 0) == 0 ? PlayerNotice::Loading
         : key.rfind("error:", 0) == 0 ? PlayerNotice::Error : PlayerNotice::None;
}

bool QuickSettingsOverlay::playerRightStick() const {
    if (!m_input) return false;
    using B = nxui::Button;
    const bool right = m_input->isHeld(B::RStickU) || m_input->isHeld(B::RStickD)
        || m_input->isHeld(B::RStickL) || m_input->isHeld(B::RStickR);
    const bool other = m_input->isHeld(B::DUp) || m_input->isHeld(B::DDown)
        || m_input->isHeld(B::DLeft) || m_input->isHeld(B::DRight)
        || m_input->isHeld(B::LStickU) || m_input->isHeld(B::LStickD)
        || m_input->isHeld(B::LStickL) || m_input->isHeld(B::LStickR);
    return right && !other;
}

void QuickSettingsOverlay::playerPlayPause() {
    m_nowPlayingFocused = false;
    m_selectedMusicControl = MusicControl::PlayPause;
    activateMusicControl();
}

void QuickSettingsOverlay::openPlayerFromPanel(int source) {
    showPlayer();
    m_playerMix = 0.f; // from the panel: they cross over
    m_playerFromPanel = true;
    playerSetSource(std::clamp(source, 0, 2));
    if (m_callbacks.onActivateSfx) m_callbacks.onActivateSfx();
}

// Moving songs (the panel's old playlist had it): the songs' own list only.
bool QuickSettingsOverlay::playerCanMove() const {
    return ((m_music.source == 0 && playlistReorderAllowed()) || m_music.canMove)
        && m_playerFilter.empty() && !m_music.playlistTitles.empty();
}

bool QuickSettingsOverlay::playerRowActs(int index) const {
    if (m_music.rowAction.empty()) return false;
    return m_music.rowActionRows.empty() // the page's (the open playlist)
        || (index >= 0 && index < static_cast<int>(m_music.rowActionRows.size())
            && m_music.rowActionRows[static_cast<std::size_t>(index)]);
}

void QuickSettingsOverlay::playerToggleMove() {
    if (!m_playerMoving && !playerCanMove()) return;
    m_playerMoving = !m_playerMoving;
    if (m_callbacks.onActivateSfx) m_callbacks.onActivateSfx();
}

void QuickSettingsOverlay::playerBack() {
    if (m_playerMoving) {
        playerToggleMove();
        return;
    }
    if (!m_playerFilter.empty()) {
        setPlayerFilter({});
    } else if (m_callbacks.onMusicBrowseBack && m_callbacks.onMusicBrowseBack()) {
        syncMusicFromCallbacks(); // the page it goes to sets the cursor (its row, if it was left from one)
    } else if (m_playerFromPanel) { // back to the panel it came from
        m_player = false;
        m_playerFromPanel = false;
        updateCursorTarget(true);
    } else {
        if (m_callbacks.onClose) m_callbacks.onClose(); else hide();
        return;
    }
    if (m_callbacks.onNavigateSfx) m_callbacks.onNavigateSfx();
}

nxui::Color QuickSettingsOverlay::sourceColor(int source) const {
    switch (source) {
        case 1: return {0.118f, 0.843f, 0.376f, 1.f}; // Spotify green
        case 2: return {1.f, 0.f, 0.2f, 1.f};         // YouTube red
        default: return m_theme ? m_theme->cursorNormal : nxui::Color(0.38f, 0.62f, 1.f, 1.f);
    }
}

// The source's mark, size wide, centred on c: a note in the theme's colour,
// Spotify's three arcs, YouTube's play button. (Drawn, so no image files.)
void QuickSettingsOverlay::drawSourceLogo(nxui::Renderer& ren, int source, nxui::Vec2 c,
                                          float size, float alpha) const {
    // The icon pack's own marks, when it brings them.
    {
        using switchu::icons::PackSlot;
        const PackSlot slot = source == 1 ? PackSlot::Spotify
                            : source == 2 ? PackSlot::YouTube : PackSlot::Music;
        if (const auto* g = switchu::icons::packGlyph(slot)) {
            const float side = size * 1.25f; // artwork carries its own margin
            switchu::icons::drawPackGlyph(ren, *g, {c.x - side * 0.5f, c.y - side * 0.5f, side, side},
                                          sourceColor(source).withAlpha(alpha));
            return;
        }
    }
    const nxui::Color mark = sourceColor(source).withAlpha(alpha);
    const float r = size * 0.5f;
    if (source == 2) {
        const float h = size * 0.7f;
        ren.drawRoundedRect({c.x - r, c.y - h * 0.5f, size, h}, mark, h * 0.28f);
        ren.drawTriangle({c.x - r * 0.28f, c.y - h * 0.24f}, {c.x - r * 0.28f, c.y + h * 0.24f},
                         {c.x + r * 0.36f, c.y}, nxui::Color(1.f, 1.f, 1.f, alpha));
        return;
    }
    ren.drawCircle(c, r, mark, 32);
    if (source == 0) {
        switchu::material::drawCentered(ren, m_iconFont, 0xE405, c, nxui::Color(1.f, 1.f, 1.f, alpha), size * 0.72f);
        return;
    }
    // Three arcs, the widest on top, bowing down.
    const nxui::Color ink(0.07f, 0.07f, 0.07f, alpha);
    const float widths[3] = {0.62f, 0.52f, 0.42f}, rises[3] = {-0.30f, 0.02f, 0.30f};
    for (int k = 0; k < 3; ++k) {
        const float w = widths[k] * r, y = c.y + rises[k] * r;
        constexpr int kSteps = 8;
        nxui::Vec2 prev{};
        for (int i = 0; i <= kSteps; ++i) {
            const float t = static_cast<float>(i) / kSteps * 2.f - 1.f; // -1..1
            const nxui::Vec2 pt{c.x + t * w, y - (1.f - t * t) * r * 0.16f + t * r * 0.05f};
            if (i) ren.drawLine(prev, pt, ink, std::max(1.5f, size * (0.10f - 0.012f * k)));
            prev = pt;
        }
    }
}

nxui::Rect QuickSettingsOverlay::playerCard() const {
    const float w = std::min(kCardW, m_canvasW - 40.f);
    const float h = std::min(playerTall() ? 1180.f : kCardH, m_canvasH - 40.f);
    const float rise = (1.f - easeOut(m_animProgress)) * 24.f;
    return {(m_canvasW - w) * 0.5f, (m_canvasH - h) * 0.5f + rise, w, h};
}

nxui::Rect QuickSettingsOverlay::playerButtonRect(int col) const {
    const nxui::Rect card = playerCard();
    const float d = col == 2 ? 68.f : 50.f;
    const float cx = playerProgressRect().center().x + 78.f * static_cast<float>(col - 2);
    const float cy = card.y + 520.f + (playerTall() ? kTallShift : 0.f);
    return {cx - d * 0.5f, cy - d * 0.5f, d, d};
}

nxui::Rect QuickSettingsOverlay::playerProgressRect() const {
    const nxui::Rect card = playerCard();
    if (playerTall()) return {card.x + (card.width - kSongW) * 0.5f, card.y + 440.f + kTallShift, kSongW, 6.f};
    return {card.x + kSongX, card.y + 440.f, kSongW, 6.f};
}

nxui::Rect QuickSettingsOverlay::playerVolumeRect() const {
    const nxui::Rect card = playerCard(), list = playerListRect();
    const float x = playerTall() ? list.x : card.x + kListX; // (the list slides, it does not)
    return {x + 40.f, playerTall() ? card.bottom() - 40.f : card.y + kVolumeY,
            list.width - 40.f - (playerTurntable() ? 124.f : 96.f) - kTimerW - 8.f, 8.f};
}

nxui::Rect QuickSettingsOverlay::playerTimerRect() const {
    const nxui::Rect vol = playerVolumeRect();
    return {vol.x - 40.f + playerListRect().width - kTimerW, vol.y + 4.f - 17.f, kTimerW, 34.f};
}

nxui::Rect QuickSettingsOverlay::playerListRect() const {
    const nxui::Rect card = playerCard();
    const float slide = 44.f * m_playerTabSlide * std::fabs(m_playerTabSlide); // eases in
    float foot = 0.f;
    if (m_playerFilter.empty() && (m_music.pagePrev >= 0 || m_music.pageNext >= 0)) foot += kFootH;
    if (!m_music.rowAction.empty()) foot += kFootH;
    if (playerTall())
        return {card.x + 32.f + slide, card.y + kTallListTop, card.width - 64.f,
                card.height - kTallListTop - 76.f - foot};
    return {card.x + kListX + slide, card.y + kListTop, kListW, kListBottom - kListTop - foot};
}

nxui::Rect QuickSettingsOverlay::playerRowRect(int row) const {
    const nxui::Rect list = playerListRect();
    const nxui::Rect whole{list.x, list.y + static_cast<float>(row) * m_playerRowH - m_playerScroll,
                           list.width, m_playerRowH - 6.f};
    if (!m_music.menu || row != 0) return whole;
    return {whole.x, whole.y + 9.f, whole.width, whole.height - 18.f}; // the search field
}

std::string QuickSettingsOverlay::playerBackLabel() const {
    auto& i18n = nxui::I18n::instance();
    return playerCanGoBack() ? i18n.tr("music.legend.back", "Back") : i18n.tr("music.legend.close", "Close");
}

nxui::Rect QuickSettingsOverlay::playerBackRect() const {
    const nxui::Rect card = playerCard();
    nxui::Font* big = m_font ? m_font : m_smallFont;
    const float title = big ? big->measure(nxui::I18n::instance().tr("music.title", "Music")).x * 0.9f : 80.f;
    const float label = m_smallFont ? m_smallFont->measure(playerBackLabel()).x * 0.66f : 50.f;
    return {card.x + 72.f + title + 10.f, card.y + 26.f, label + 44.f, 40.f};
}

nxui::Rect QuickSettingsOverlay::playerSearchRect() const {
    const nxui::Rect card = playerCard(), list = playerListRect();
    const bool nothing = m_music.spotify && m_music.playlistTitles.empty(); // no service to ask
    if (m_music.menu || nothing) return {};
    const float label = m_smallFont
        ? m_smallFont->measure(nxui::I18n::instance().tr("music.legend.search", "Search")).x * 0.66f : 50.f;
    const float w = std::min(label + 76.f, list.width * 0.5f);
    return {list.right() - w, card.y + (playerTall() ? kTallHeadY : kHeadY) - 17.f, w, 34.f};
}

nxui::Rect QuickSettingsOverlay::playerHeadingRect() const {
    const nxui::Rect card = playerCard(), list = playerListRect(), search = playerSearchRect();
    return {list.x, card.y + (playerTall() ? kTallHeadY : kHeadY) - 17.f,
            list.width - (search.width > 0.f ? search.width + 12.f : 0.f), 34.f};
}

nxui::Rect QuickSettingsOverlay::playerSourceRect(int segment) const {
    const nxui::Rect card = playerCard();
    constexpr float kTabW = 150.f, kGap = 6.f;
    constexpr float kWhole = kTabW * 3.f + kGap * 2.f; // over the list; upright, on a line of their own
    const float middle = playerTall() ? card.width * 0.5f : kListX + kListW * 0.5f;
    const nxui::Rect whole{card.x + middle - kWhole * 0.5f, card.y + (playerTall() ? 76.f : 26.f), kWhole, 40.f};
    if (segment < 0) return whole;
    return {whole.x + (kTabW + kGap) * static_cast<float>(segment), whole.y, kTabW, whole.height};
}

void QuickSettingsOverlay::playerCursor(float duration) {
    const int rows = static_cast<int>(playerRows().size());
    const bool shown = rows > 0 && playerNotice() == PlayerNotice::None;
    m_cursor.setVisible(shown);
    if (!shown) return;
    const nxui::Rect row = playerRowRect(std::clamp(m_playerRow, 0, rows - 1));
    m_cursor.moveTo(row, m_music.menu && m_playerRow == 0 ? row.height * 0.5f : 12.f, duration);
}

void QuickSettingsOverlay::playerSetSource(int source) {
    if (source < 0 || source > 2 || source == m_music.source) return;
    m_playerTabSlide = source > m_music.source ? 1.f : -1.f;
    setMusicSource(source);
    m_playerFilter.clear();
    m_playerRow = playerStartRow();
    m_playerScroll = 0.f;
    m_playerManualScroll = false;
    playerCursor(0.15f);
}

void QuickSettingsOverlay::playerNavigate(int dx, int dy) {
    if (m_playerMoving) { // the chosen song goes up or down
        const int count = static_cast<int>(m_music.playlistTitles.size());
        const int to = std::clamp(m_playerRow + dy, 0, count - 1);
        if (dy == 0 || to == m_playerRow || !m_callbacks.onMusicMoveTrack) return;
        m_callbacks.onMusicMoveTrack(m_playerRow, to);
        syncMusicFromCallbacks();
        m_playerRow = to;
        m_playerManualScroll = false;
        if (m_callbacks.onNavigateSfx) m_callbacks.onNavigateSfx();
        return;
    }
    if (dx != 0) { // the tabs, one step at a time (held, it walks slowly)
        if (m_playerTabWait > 0.f) return;
        m_playerTabWait = 0.20f;
        playerSetSource(std::clamp(m_music.source + dx, 0, 2));
        return;
    }
    const int rows = static_cast<int>(playerRows().size());
    if (rows == 0 || m_playerTabWait > 0.f) return;
    m_playerTabWait = 0.15f; // held, it walks row by row (it shot past)
    // Past the first or last song: the page before or after, no link to press.
    const int link = dy > 0 ? m_music.pageNext : m_music.pagePrev;
    const int want = m_playerRow + dy;
    if ((want < 0 || want >= rows) && link >= 0 && m_playerFilter.empty() &&
        m_callbacks.onMusicSelectTrack) {
        playerTurnPage(dy);
        return;
    }
    const int before = m_playerRow;
    m_playerRow = std::clamp(m_playerRow + dy, 0, rows - 1);
    m_playerManualScroll = false;
    if (m_playerRow != before && m_callbacks.onNavigateSfx) m_callbacks.onNavigateSfx();
    playerCursor(0.15f);
}

void QuickSettingsOverlay::playerTurnPage(int dy) {
    const int link = dy > 0 ? m_music.pageNext : m_music.pagePrev;
    if (link < 0 || !m_callbacks.onMusicSelectTrack) return;
    m_playerPageTurn = dy;
    m_callbacks.onMusicSelectTrack(link);
    if (m_callbacks.onNavigateSfx) m_callbacks.onNavigateSfx();
    syncMusicFromCallbacks();
}

void QuickSettingsOverlay::playerActivate() {
    if (m_playerMoving) { // A puts it down
        playerToggleMove();
        return;
    }
    const auto rows = playerRows();
    // A service with no pages yet (not started, signing in): A starts it.
    if (rows.empty() && m_music.spotify && m_playerFilter.empty()) {
        if (m_callbacks.onMusicSelectTrack) m_callbacks.onMusicSelectTrack(-1);
        if (m_callbacks.onActivateSfx) m_callbacks.onActivateSfx();
        return;
    }
    if (m_playerRow < 0 || m_playerRow >= static_cast<int>(rows.size()))
        return;
    const int index = rows[static_cast<std::size_t>(m_playerRow)];
    // The song that is playing: A pauses it instead of starting it again.
    if (index == m_music.currentIndex && m_music.durationSeconds > 0.05f) {
        playerPlayPause();
        return;
    }
    if (m_callbacks.onMusicSelectTrack) m_callbacks.onMusicSelectTrack(index);
    if (m_callbacks.onActivateSfx) m_callbacks.onActivateSfx();
    syncMusicFromCallbacks();
}

void QuickSettingsOverlay::drawButtonGlyph(nxui::Renderer& ren, std::uint32_t glyph, nxui::Vec2 c,
                                           float scale, const nxui::Color& color) const {
    if (!m_buttonFont) return;
    const std::string text = switchu::material::utf8(switchu::pads::glyph(glyph));
    const nxui::Vec2 size = m_buttonFont->measure(text);
    ren.drawText(text, {c.x - size.x * scale * 0.5f, c.y - size.y * scale * 0.5f}, m_buttonFont, color, scale);
}

void QuickSettingsOverlay::playerUpdate(float dt) {
    m_playerTabWait = std::max(0.f, m_playerTabWait - dt);
    const float slideStep = dt / 0.22f;
    m_playerTabSlide = m_playerTabSlide > 0.f ? std::max(0.f, m_playerTabSlide - slideStep)
                                              : std::min(0.f, m_playerTabSlide + slideStep);
    m_playerTabPos += (static_cast<float>(m_music.source) - m_playerTabPos) * std::min(1.f, dt * 14.f);
    if (m_music.playing) m_playerSpin = std::fmod(m_playerSpin + dt * 1.9f, 6.2831853f);
    m_playerLoad += ((m_music.loading ? 1.f : 0.f) - m_playerLoad) * std::min(1.f, dt * 8.f);
    m_playerPulse += dt;
    float bass = 0.f;
    if (const float* bars = m_callbacks.onMusicBars ? m_callbacks.onMusicBars() : nullptr)
        for (int i = 0; i < 8; ++i) bass += bars[i] / 8.f;
    m_playerBass += (bass - m_playerBass) * std::min(1.f, dt * 15.f);

    // The right stick: the volume, smoothly. With the turntable it turns that,
    // and the volume with ZL held.
    const bool deck = playerTurntable(), volume = !deck || (m_input && m_input->isHeld(nxui::Button::ZL));
    m_playerArm += ((m_music.playing && !m_music.loading ? 1.f : 0.f) - m_playerArm) * std::min(1.f, dt * 3.f);
    const bool turning = m_input && m_active && !volume;
    m_playerDeckLean = switchu::widgets::turntableLean(m_playerDeckLean, turning ? m_input->rightStickX() : 0.f,
                                                       turning ? m_input->rightStickY() : 0.f, dt);
    if (m_input && m_active && volume && std::fabs(m_input->rightStickY()) > 0.3f) {
        m_bgmVolume = std::clamp(m_bgmVolume + m_input->rightStickY() * dt * 0.6f, 0.f, 1.f);
        m_music.volume = m_bgmVolume;
        if (m_callbacks.onBgmVolumeChanged) m_callbacks.onBgmVolumeChanged(m_bgmVolume);
    }

    // The list follows the cursor, unless a finger moved it.
    const std::vector<int> shown = playerRows();
    const int rows = static_cast<int>(shown.size());
    if (m_playerRow >= rows) m_playerRow = std::max(0, rows - 1); // the list got shorter
    // Resting on a row (same title, not carrying it) runs its marquee clock.
    const int restIndex = rows > 0 ? shown[static_cast<std::size_t>(m_playerRow)] : -1;
    const std::string restTitle = playerRow(restIndex).name;
    if (m_playerMoving || restTitle != m_playerMarqueeTitle) {
        m_playerMarqueeTitle = restTitle;
        m_playerMarqueeTime = 0.f;
    } else {
        m_playerMarqueeTime += dt;
    }
    const float listH = playerListRect().height;
    const float maxScroll = std::max(0.f, rows * m_playerRowH - 6.f - listH);
    if (!m_playerManualScroll) {
        const float want = std::clamp(m_playerRow * m_playerRowH - listH * 0.5f + m_playerRowH * 0.5f, 0.f, maxScroll);
        m_playerScroll += (want - m_playerScroll) * std::min(1.f, dt * 15.f);
    }
    m_playerScroll = std::clamp(m_playerScroll, 0.f, maxScroll);
    playerCursor(0.f);
}

void QuickSettingsOverlay::playerTouch(nxui::Input& input) {
    const float x = input.touchX(), y = input.touchY();
    const auto setVolume = [this](float tx) {
        const nxui::Rect vol = playerVolumeRect();
        m_bgmVolume = std::clamp((tx - vol.x) / vol.width, 0.f, 1.f);
        m_music.volume = m_bgmVolume;
        if (m_callbacks.onBgmVolumeChanged) m_callbacks.onBgmVolumeChanged(m_bgmVolume);
    };
    const auto padded = [](nxui::Rect r) { return nxui::Rect{r.x - 10.f, r.y - 16.f, r.width + 20.f, r.height + 32.f}; };
    // A drag whose release was missed (the keyboard took it) must not seek on the next tap.
    if (!input.touchDown() && !input.isTouching() && !input.touchUp()) m_playerDrag = PlayerDrag::None;

    if (input.touchDown()) {
        if (!playerCard().contains(x, y)) {
            if (m_callbacks.onClose) m_callbacks.onClose(); else hide();
            return;
        }
        for (int segment = 0; segment < 3; ++segment)
            if (playerSourceRect(segment).contains(x, y)) {
                playerSetSource(segment);
                return;
            }
        // The buttons, the time and the volume are for the finger only.
        for (int col = 0; col < 5; ++col)
            if (playerButtonRect(col).contains(x, y)) {
                m_nowPlayingFocused = false;
                m_selectedMusicControl = kButtons[col];
                activateMusicControl();
                return;
            }
        if (padded(playerProgressRect()).contains(x, y) && m_music.durationSeconds > 0.05f) {
            m_playerDrag = PlayerDrag::Seek;
            seekFromProgressX(x, playerProgressRect());
            return;
        }
        if (const nxui::Rect timer = playerTimerRect(); timer.expanded(6.f).contains(x, y)) {
            if (m_callbacks.onMusicTimer) m_callbacks.onMusicTimer(timer);
            return;
        }
        if (padded(playerVolumeRect()).contains(x, y)) {
            m_playerDrag = PlayerDrag::Volume;
            setVolume(x);
            return;
        }
        // What B, X and the ends of the list do, for the finger.
        if (playerBackRect().contains(x, y) || (playerCanGoBack() && playerHeadingRect().contains(x, y))) {
            playerBack();
            return;
        }
        if (playerSearchRect().contains(x, y)) {
            if (m_callbacks.onMusicSearch) m_callbacks.onMusicSearch();
            return;
        }
        if (const nxui::Rect list = playerListRect(); m_playerFilter.empty() && !m_playerMoving
            && nxui::Rect{list.x, list.bottom(), list.width, kFootH}.contains(x, y)
            && (m_music.pagePrev >= 0 || m_music.pageNext >= 0)) {
            if (x < list.x + list.width * 0.33f) playerTurnPage(-1);
            else if (x > list.x + list.width * 0.67f) playerTurnPage(1);
            return;
        }
        if (playerListRect().contains(x, y)) {
            m_playerDrag = PlayerDrag::List;
            m_playerDragScroll = m_playerScroll;
        }
        return;
    }

    if (input.isTouching()) {
        if (m_playerDrag == PlayerDrag::Seek) seekFromProgressX(x, playerProgressRect());
        else if (m_playerDrag == PlayerDrag::Volume) setVolume(x);
        else if (m_playerDrag == PlayerDrag::List && std::fabs(input.touchDeltaY()) > 12.f) {
            m_playerManualScroll = true;
            m_playerScroll = m_playerDragScroll - input.touchDeltaY();
        }
    }

    if (input.touchUp()) {
        // The song goes where the bar was let go (seekFromProgressX only moves it).
        if (m_playerDrag == PlayerDrag::Seek) commitSeek();
        // A tap on the list (not a drag): that row.
        if (m_playerDrag == PlayerDrag::List && std::fabs(input.touchDeltaY()) <= 12.f) {
            const nxui::Rect list = playerListRect();
            const int row = static_cast<int>((input.touchStartY() - list.y + m_playerScroll) / m_playerRowH);
            if (playerRows().empty()) playerActivate(); // "Start"
            else if (row >= 0 && row < static_cast<int>(playerRows().size())) {
                m_playerRow = row;
                playerActivate();
                playerCursor(0.15f);
            }
        }
        m_playerDrag = PlayerDrag::None;
    }
}

void QuickSettingsOverlay::renderPlayer(nxui::Renderer& ren) {
    auto& i18n = nxui::I18n::instance();
    const float a = easeOut(m_animProgress);
    const bool light = m_theme && m_theme->mode == nxui::ThemeMode::Light;
    const nxui::Color ink = m_theme ? m_theme->textPrimary.withAlpha(a) : nxui::Color(0.96f, 0.97f, 0.99f, a);
    const nxui::Color quiet = m_theme ? m_theme->textSecondary.withAlpha(0.85f * a)
                                      : nxui::Color(0.70f, 0.73f, 0.80f, 0.85f * a);
    // The colour of the source whose song plays: Spotify green, YouTube red,
    // the theme's for songs (the tabs keep their own).
    const nxui::Color accent = sourceColor(m_music.playingSource);
    const nxui::Color border = m_theme ? m_theme->panelBorder.withAlpha(m_theme->panelBorder.a * a)
                                       : nxui::Color(1.f, 1.f, 1.f, 0.14f * a);
    const nxui::Color tile = m_theme
        ? (light ? nxui::Color::white().withAlpha(0.86f * a) : m_theme->panelHighlight.withAlpha(0.10f * a))
        : nxui::Color(1.f, 1.f, 1.f, 0.07f * a);
    const nxui::Color track = light ? nxui::Color(0.f, 0.f, 0.f, 0.12f * a) : nxui::Color(1.f, 1.f, 1.f, 0.16f * a);
    const auto hue = [&](float alpha) { return accent.withAlpha(alpha); };

    // Dim the HOME behind, then the card.
    const float sw = ren.layoutWidth() > 1.f ? ren.layoutWidth() : m_canvasW;
    const float sh = ren.layoutHeight() > 1.f ? ren.layoutHeight() : m_canvasH;
    ren.drawRect({0.f, 0.f, sw, sh}, nxui::Color(0.f, 0.f, 0.f, (light ? 0.28f : 0.45f) * a));
    const nxui::Rect card = playerCard();
    const float radius = std::max(24.f, m_theme ? m_theme->panelCornerRadius : 18.f);
    ren.drawRoundedRect({card.x + 4.f, card.y + 8.f, card.width, card.height},
                        nxui::Color(0.f, 0.f, 0.f, 0.25f * a), radius);
    ren.drawRoundedRect(card, m_theme ? m_theme->panelBase.withAlpha((light ? 0.97f : 0.95f) * a)
                                      : nxui::Color(0.12f, 0.13f, 0.16f, 0.95f * a), radius);
    ren.drawRoundedRectOutline(card, border, radius, 1.2f);

    // The header: the note, "Music", the source.
    switchu::material::drawCentered(ren, m_iconFont, 0xE405, {card.x + 46.f, card.y + 46.f}, ink, 30.f);
    textMid(ren, m_font ? m_font : m_smallFont, i18n.tr("music.title", "Music"),
            card.x + 72.f, card.y + 46.f, ink, 0.9f);
    {
        // The sources as tabs, each with its mark; the d-pad's left and right
        // either side. The one whose song plays has little bars.
        const std::string labels[3] = {
            i18n.tr("quicksettings.source_local", "Songs"),
            i18n.tr("quicksettings.source_spotify", "Spotify"),
            i18n.tr("quicksettings.source_youtube", "YouTube"),
        };
        const nxui::Rect whole = playerSourceRect(-1);
        const float mid = whole.y + whole.height * 0.5f;
        switchu::material::drawCentered(ren, m_iconFont, 0xE5CB, {whole.x - 18.f, mid},
                                        m_music.source > 0 ? ink : quiet.withAlpha(0.3f * a), 26.f);
        switchu::material::drawCentered(ren, m_iconFont, 0xE5CC, {whole.right() + 18.f, mid},
                                        m_music.source < 2 ? ink : quiet.withAlpha(0.3f * a), 26.f);
        const float* tabBars = m_callbacks.onMusicBars ? m_callbacks.onMusicBars() : nullptr;
        for (int segment = 0; segment < 3; ++segment) {
            const nxui::Rect r = playerSourceRect(segment);
            ren.drawRoundedRect(r, tile, 12.f);
            ren.drawRoundedRectOutline(r, border, 12.f, 1.f);
        }
        { // the chosen tab's mark slides over to it, changing colour on the way
            const int lo = std::clamp(static_cast<int>(m_playerTabPos), 0, 1);
            const float t = std::clamp(m_playerTabPos - static_cast<float>(lo), 0.f, 1.f);
            const nxui::Rect r0 = playerSourceRect(lo), r1 = playerSourceRect(lo + 1);
            const nxui::Rect r{r0.x + (r1.x - r0.x) * t, r0.y, r0.width, r0.height};
            const nxui::Color col = nxui::Color::lerp(sourceColor(lo), sourceColor(lo + 1), t);
            ren.drawRoundedRect(r, col.withAlpha(0.22f * a), 12.f);
            ren.drawRoundedRectOutline(r, col.withAlpha(a), 12.f, 2.f);
        }
        for (int segment = 0; segment < 3; ++segment) {
            const nxui::Rect r = playerSourceRect(segment);
            const bool on = segment == m_music.source;
            drawSourceLogo(ren, segment, {r.x + 24.f, mid}, 24.f, on ? a : 0.75f * a);
            const bool playsHere = segment == m_music.playingSource && m_music.playing;
            const std::string text = fit(m_smallFont, labels[segment], r.width - (playsHere ? 74.f : 52.f), 0.72f);
            textMid(ren, m_smallFont, text, r.x + 44.f, mid, on ? ink : quiet, 0.72f);
            if (playsHere)
                for (int k = 0; k < 3; ++k) {
                    const float level = tabBars ? tabBars[4 + k * 9] : 0.3f;
                    const float h = 5.f + 11.f * level;
                    ren.drawRoundedRect({r.right() - 24.f + k * 6.f, mid + 7.f - h, 4.f, h},
                                        sourceColor(segment).withAlpha(a), 2.f);
                }
        }
        // B beside the title: back through the pages, or close.
        const float bx = playerBackRect().x + 16.f;
        drawButtonGlyph(ren, kGlyphB, {bx, card.y + 46.f}, 0.62f, quiet);
        textMid(ren, m_smallFont, playerBackLabel(), bx + 16.f, card.y + 46.f, quiet, 0.66f);
    }

    // The record: it turns while the music plays, its glow beats with the bass.
    refreshCoverTexture(ren);
    const float* bars = m_callbacks.onMusicBars ? m_callbacks.onMusicBars() : nullptr;
    const nxui::Rect bar = playerProgressRect();
    const float down = bar.y - 440.f; // the column's top
    const nxui::Vec2 c{bar.center().x, down + 226.f};
    // The music's bars, the same at both sides of it.
    constexpr int kSide = 4;
    for (int i = 0; i < kSide; ++i) {
        float level = 0.f; // i 0: the nearest, the bass
        for (int k = 0; k < kBands / kSide; ++k)
            level = std::max(level, bars ? std::clamp(bars[i * (kBands / kSide) + k], 0.f, 1.f) : 0.f);
        const float h = 6.f + 130.f * level, off = 158.f + 17.f * static_cast<float>(i);
        const nxui::Color col = nxui::Color::lerp(accent, m_theme ? m_theme->textPrimary : nxui::Color::white(), level * 0.45f)
                                    .withAlpha((0.55f + 0.45f * level) * a);
        for (const float side : {-1.f, 1.f})
            ren.drawRoundedRect({c.x + side * off - 5.f, down + 330.f - h, 10.f, h}, col, 5.f);
    }
    ren.drawCircle(c, kRecordR + 10.f + 26.f * m_playerBass, hue((0.10f + 0.22f * m_playerBass) * a), 64);
    if (playerTurntable()) {
        switchu::widgets::WidgetFace face;
        face.accent = accent;
        face.light = light;
        switchu::widgets::FaceLive live;
        live.songCover = m_coverTex.valid() ? &m_coverTex : nullptr;
        live.songProgress = m_music.durationSeconds > 0.05f ? m_music.positionSeconds / m_music.durationSeconds : 0.f;
        live.songPlaying = m_music.playing;
        live.discAngle = m_playerSpin;
        live.arm = m_playerArm;
        switchu::widgets::drawTurntable3d(ren, face, live, c, 280.f, m_playerDeckLean, m_playerLoad,
                                          m_playerPulse * 6.f, a);
    } else {
        ren.drawCircle(c, kRecordR + 4.f, nxui::Color(1.f, 1.f, 1.f, 0.10f * a), 64);
        ren.drawCircle(c, kRecordR, nxui::Color(0.03f, 0.03f, 0.05f, 0.96f * a), 64);
        for (float g = kRecordR - 8.f; g > kLabelR + 3.f; g -= 9.f) // its grooves
            ren.drawRoundedRectOutline({c.x - g, c.y - g, g * 2.f, g * 2.f},
                                       nxui::Color(1.f, 1.f, 1.f, 0.05f * a), g, 1.f);
        for (int k = 0; k < 2; ++k) { // light on it, turning
            const float th = m_playerSpin + 3.14159265f * static_cast<float>(k);
            const float r = kRecordR - 6.f;
            ren.drawTriangle(c, {c.x + std::cos(th - 0.28f) * r, c.y + std::sin(th - 0.28f) * r},
                             {c.x + std::cos(th + 0.28f) * r, c.y + std::sin(th + 0.28f) * r},
                             nxui::Color(1.f, 1.f, 1.f, 0.07f * a));
        }
        ren.drawCircle(c, kLabelR, hue(a), 48);
        // No picture (yet): a blank sleeve in the theme's own grey, not a tinted one.
        const nxui::Color blank = light ? nxui::Color(0.86f, 0.87f, 0.89f, 1.f) : nxui::Color(0.17f, 0.18f, 0.20f, 1.f);
        const nxui::Color blankInk = light ? nxui::Color(0.45f, 0.47f, 0.52f, 1.f) : nxui::Color(0.78f, 0.80f, 0.84f, 1.f);
        if (m_coverTex.valid()) {
            ren.drawTextureCircle(&m_coverTex, c, kLabelR - 1.f, m_playerSpin, nxui::Color(1.f, 1.f, 1.f, a));
        } else {
            ren.drawCircle(c, kLabelR - 6.f, blank.withAlpha(a), 48);
            ren.drawCircle({c.x + std::cos(m_playerSpin) * 40.f, c.y + std::sin(m_playerSpin) * 40.f}, 5.f,
                           blankInk.withAlpha(0.6f * a), 16);
            switchu::material::drawCentered(ren, m_iconFont, 0xE405, c, blankInk.withAlpha(a), 46.f);
        }
        ren.drawCircle(c, 4.f, nxui::Color(0.03f, 0.03f, 0.05f, a), 16);
        // A song change (any source): dots turn round the record until it plays.
        if (m_playerLoad > 0.01f)
            drawLoadingComet(ren, c, kRecordR + 24.f, m_playerPulse * 6.f, hue(a * m_playerLoad));
    }

    // The song.
    nxui::Font* big = m_font ? m_font : m_smallFont;
    const std::string title = m_music.title.empty() ? m_music.nowPlaying : m_music.title;
    if (big)
        textCentred(ren, big, title, {c.x, down + 380.f}, kSongW, ink,
                    std::clamp(kSongW / std::max(1.f, big->measure(title).x), 0.7f, 0.95f));
    textCentred(ren, m_smallFont, m_music.subtitle, {c.x, down + 412.f}, kSongW, quiet, 0.76f);
    const float length = m_music.durationSeconds;
    const float done = length > 0.05f ? std::clamp(m_music.positionSeconds / length, 0.f, 1.f) : 0.f;
    ren.drawRoundedRect(bar, track, 3.f);
    ren.drawRoundedRect({bar.x, bar.y, bar.width * done, bar.height}, hue(a), 3.f);
    if (length > 0.05f) ren.drawCircle({bar.x + bar.width * done, bar.y + 3.f}, 7.f, ink, 20);
    textMid(ren, m_smallFont, clock(m_music.positionSeconds), bar.x, bar.y + 26.f, quiet, 0.66f);
    const std::string total = length > 0.05f ? clock(length) : std::string("-:--");
    textMid(ren, m_smallFont, total, bar.x + bar.width - (m_smallFont ? m_smallFont->measure(total).x * 0.66f : 0.f),
            bar.y + 26.f, quiet, 0.66f);

    // Its buttons: Quick Settings' icons, the middle one filled.
    for (int col = 0; col < 5; ++col) {
        const nxui::Rect b = playerButtonRect(col);
        const nxui::Vec2 centre{b.x + b.width * 0.5f, b.y + b.height * 0.5f};
        const bool on = (col == 0 && m_music.shuffle) || (col == 4 && m_music.repeat != MusicRepeatMode::Off);
        ren.drawCircle(centre, b.width * 0.5f, col == 2 ? hue(a) : on ? hue(0.35f * a) : tile, 40);
        const nxui::Color glyph = col == 2 ? (light ? nxui::Color(1.f, 1.f, 1.f, a) : nxui::Color(0.04f, 0.05f, 0.07f, a)) : ink;
        drawMusicControlIcon(ren, kButtons[col], m_music, b.shrunk(col == 2 ? 10.f : 6.f), glyph);
        if (col == 4 && m_music.repeat == MusicRepeatMode::One)
            textMid(ren, m_smallFont, "1", b.x + b.width - 12.f, b.y + 12.f, hue(a), 0.55f);
        // Its controller button under it.
        drawButtonGlyph(ren, kButtonGlyphs[col], {centre.x, b.y + b.height + 16.f}, 0.55f, quiet);
    }

    // The volume.
    const nxui::Rect vol = playerVolumeRect();
    switchu::material::drawCentered(ren, m_iconFont, m_bgmVolume > 0.001f ? 0xE050 : 0xE04F,
                                    {vol.x - 26.f, vol.y + 4.f}, ink, 24.f);
    ren.drawRoundedRect(vol, track, 4.f);
    ren.drawRoundedRect({vol.x, vol.y, vol.width * m_bgmVolume, vol.height}, hue(a), 4.f);
    ren.drawCircle({vol.x + vol.width * m_bgmVolume, vol.y + 4.f}, 9.f, ink, 24);
    textMid(ren, m_smallFont, std::to_string(static_cast<int>(m_bgmVolume * 100.f + 0.5f)) + "%",
            vol.x + vol.width + 18.f, vol.y + 4.f, quiet, 0.7f);
    const float volumeKeys = vol.x + vol.width + 74.f;
    if (playerTurntable()) {
        drawButtonGlyph(ren, kGlyphZL, {volumeKeys, vol.y + 4.f}, 0.55f, quiet);
        drawButtonGlyph(ren, kGlyphRStick, {volumeKeys + 28.f, vol.y + 4.f}, 0.55f, quiet);
    } else {
        drawButtonGlyph(ren, kGlyphRStick, {volumeKeys, vol.y + 4.f}, 0.55f, quiet);
    }
    { // the sleep timer: a moon, and what is left
        const nxui::Rect timer = playerTimerRect();
        const bool on = !m_music.timer.empty();
        const float mid = timer.center().y;
        ren.drawRoundedRect(timer, on ? hue(0.22f * a) : tile, timer.height * 0.5f);
        ren.drawRoundedRectOutline(timer, on ? hue(a) : border, timer.height * 0.5f, 1.f);
        switchu::material::drawCentered(ren, m_iconFont, 0xE3A8, {timer.x + 20.f, mid}, on ? hue(a) : ink, 20.f);
        textCentred(ren, m_smallFont, on ? m_music.timer : i18n.tr("music.timer.off", "Off"),
                    {timer.center().x, mid}, timer.width - 66.f, on ? ink : quiet, 0.66f);
        drawButtonGlyph(ren, kGlyphLStick, {timer.right() - 19.f, mid}, 0.55f, quiet);
    }

    // The list: the songs, or the streaming source's pages. A new tab's fades
    // in as it slides (playerListRect moves it).
    const float fade = 1.f - std::fabs(m_playerTabSlide);
    const nxui::Color lInk = ink.withAlpha(ink.a * fade), lQuiet = quiet.withAlpha(quiet.a * fade);
    const nxui::Color lTile = tile.withAlpha(tile.a * fade), lBorder = border.withAlpha(border.a * fade);
    const nxui::Color own = sourceColor(m_music.source); // the tab's, for what is its own
    const auto lHue = [&](float alpha) { return accent.withAlpha(alpha * fade); };
    const nxui::Rect list = playerListRect();
    if (playerTall())
        ren.drawRect({card.x + 32.f, card.y + kTallHeadY - 32.f, card.width - 64.f, 1.f}, border);
    else
        ren.drawRect({card.x + kSplit, card.y + 86.f, 1.f, card.height - 86.f - 34.f}, border);

    // Its heading: the page, or what the songs were narrowed to. Below the
    // first page the arrow says there is a way back.
    const bool filtered = !m_playerFilter.empty();
    const nxui::Rect head = playerHeadingRect(), search = playerSearchRect();
    const float headY = head.center().y;
    if (playerCanGoBack())
        switchu::material::drawCentered(ren, m_iconFont, 0xE5CB, {head.x + 12.f, headY}, lInk, 28.f);
    else
        drawSourceLogo(ren, m_music.source, {head.x + 13.f, headY}, 24.f, a * fade);
    const std::string heading = filtered ? "\"" + m_playerFilter + "\""
        : !m_music.playlistHeader.empty() ? m_music.playlistHeader
        : m_music.source == 1 ? "Spotify" : m_music.source == 2 ? "YouTube Music"
        : i18n.tr("quicksettings.playlist", "Playlist");
    textMid(ren, m_smallFont, fit(m_smallFont, heading, head.width - 36.f, 0.84f), head.x + 34.f, headY, lInk, 0.84f);
    if (search.width > 0.f) { // X, a small field
        ren.drawRoundedRect(search, lTile, search.height * 0.5f);
        ren.drawRoundedRectOutline(search, filtered ? lHue(a) : lBorder, search.height * 0.5f, 1.f);
        switchu::material::drawCentered(ren, m_iconFont, 0xE8B6, {search.x + 20.f, headY}, filtered ? lHue(a) : lInk, 20.f);
        textMid(ren, m_smallFont, fit(m_smallFont, i18n.tr("music.legend.search", "Search"), search.width - 70.f, 0.66f),
                search.x + 36.f, headY, lInk, 0.66f);
        drawButtonGlyph(ren, kGlyphX, {search.right() - 19.f, headY}, 0.55f, lQuiet);
    }

    const std::vector<int> shown = playerRows();
    const int rows = static_cast<int>(shown.size());
    const PlayerNotice notice = playerNotice();
    if (rows == 0 || notice != PlayerNotice::None) {
        // Nothing to list: why, in its middle, and what A does about it.
        const bool service = rows == 0 && m_music.spotify && !filtered;
        const nxui::Vec2 mid{list.center().x, list.center().y - 24.f};
        const bool busy = notice == PlayerNotice::Loading || (service && m_music.listBusy);
        if (service) drawSourceLogo(ren, m_music.source, {mid.x, mid.y - 34.f}, 62.f, a * fade);
        else if (!busy)
            switchu::material::drawCentered(ren, m_iconFont, notice == PlayerNotice::Error ? 0xE000 : filtered ? 0xE8B6 : 0xE405,
                                            {mid.x, mid.y - 34.f}, lQuiet, 54.f);
        if (busy) drawLoadingComet(ren, {mid.x, mid.y - 34.f}, service ? 48.f : 26.f, m_playerPulse * 6.f, own.withAlpha(a * fade));
        const std::string text = service ? m_music.listStatus
            : notice != PlayerNotice::None ? playerRow(0).name
            : filtered ? i18n.tr("music.filter_empty", "No songs match")
                       : i18n.tr("quicksettings.playlist_empty", "No tracks");
        textCentred(ren, m_smallFont, text, {mid.x, mid.y + 36.f}, list.width - 24.f, lInk, 0.76f);
        if (service && !m_music.listAction.empty() && m_smallFont) {
            const float w = m_smallFont->measure(m_music.listAction).x * 0.74f + 74.f;
            const nxui::Rect button{mid.x - w * 0.5f, mid.y + 62.f, w, 44.f};
            ren.drawRoundedRect(button, own.withAlpha(0.22f * a * fade), 22.f);
            ren.drawRoundedRectOutline(button, own.withAlpha(a * fade), 22.f, 2.f);
            drawButtonGlyph(ren, kGlyphA, {button.x + 26.f, button.center().y}, 0.6f, lInk);
            textMid(ren, m_smallFont, m_music.listAction, button.x + 46.f, button.center().y, lInk, 0.74f);
        }
    }

    ren.pushClipRect({list.x - 6.f, list.y, list.width + 12.f, list.height});
    for (int i = 0; i < rows && notice == PlayerNotice::None; ++i) {
        const nxui::Rect row = playerRowRect(i);
        if (row.bottom() < list.y || row.y > list.bottom()) continue;
        const int index = shown[static_cast<std::size_t>(i)];
        const MusicUiState::Row what = playerRow(index);
        const bool current = index == m_music.currentIndex;
        const bool chosen = m_playerRow == i;
        const float cy = row.center().y;
        const nxui::Color lit = light ? nxui::Color(0.f, 0.f, 0.f, (chosen ? 0.08f : 0.04f) * a * fade)
                                      : nxui::Color(1.f, 1.f, 1.f, (chosen ? 0.12f : 0.06f) * a * fade);
        if (m_music.menu && i == 0) { // the search field
            const float round = row.height * 0.5f;
            ren.drawRoundedRect(row, chosen ? lit : lTile, round);
            ren.drawRoundedRectOutline(row, lBorder, round, 1.2f);
            switchu::material::drawCentered(ren, m_iconFont, what.icon, {row.x + 32.f, cy}, lInk, 26.f);
            textMid(ren, m_smallFont, fit(m_smallFont, what.name, row.width - 104.f, 0.76f), row.x + 56.f, cy, lQuiet, 0.76f);
            drawButtonGlyph(ren, kGlyphX, {row.right() - 28.f, cy}, 0.6f, lQuiet);
            continue;
        }
        if (current || chosen) ren.drawRoundedRect(row, lit, 12.f);
        else if (m_music.menu) ren.drawRoundedRect(row, lTile, 12.f);
        if (chosen && m_playerMoving) // carried: outlined, up/down arrows
            ren.drawRoundedRectOutline(row, lHue(a), 12.f, 2.f);

        // Its start: its picture, its icon, or its number.
        float x = row.x + 44.f;
        if (what.icon != 0 || !what.picture.empty()) {
            const float side = m_music.menu ? 50.f : 46.f;
            const nxui::Rect box{row.x + (m_music.menu ? 12.f : 6.f), cy - side * 0.5f, side, side};
            const nxui::Texture* picture = !what.picture.empty() && m_callbacks.onMusicPicture
                ? m_callbacks.onMusicPicture(what.picture) : nullptr;
            if (picture && picture->valid()) {
                ren.drawTextureSubRounded(picture, coverSquare(*picture), box, 8.f, nxui::Color(1.f, 1.f, 1.f, a * fade));
            } else {
                ren.drawRoundedRect(box, own.withAlpha((light ? 0.14f : 0.20f) * a * fade), m_music.menu ? 14.f : 8.f);
                switchu::material::drawCentered(ren, m_iconFont, what.icon ? what.icon : 0xE405, box.center(),
                                                light ? lInk : nxui::Color::lerp(own, nxui::Color::white(), 0.35f).withAlpha(a * fade),
                                                m_music.menu ? 28.f : 24.f);
            }
            x = box.right() + 14.f;
        } else {
            textMid(ren, m_smallFont, std::to_string(index + 1), row.x + 10.f, cy, lQuiet.withAlpha(0.7f * a * fade), 0.6f);
        }

        // Its end, from the edge inwards: what is happening to it or what A
        // does, what Y does, and its note.
        float end = row.right() - 12.f;
        if (chosen && m_playerMoving) {
            switchu::material::drawCentered(ren, m_iconFont, 0xE8D5, {end - 10.f, cy}, lHue(a), 24.f);
            end -= 32.f;
        } else if (current) { // little bars that move with it
            for (int k = 0; k < 3; ++k) {
                const float level = bars && m_music.playing ? bars[4 + k * 9] : 0.15f;
                const float h = 6.f + 14.f * level;
                ren.drawRoundedRect({end - 21.f + k * 8.f, cy + 9.f - h, 5.f, h}, lHue(a), 2.f);
            }
            end -= 34.f;
        } else if (chosen) {
            drawButtonGlyph(ren, kGlyphA, {end - 10.f, cy}, 0.55f, lQuiet);
            end -= 32.f;
        } else if (what.icon != 0) { // it opens
            switchu::material::drawCentered(ren, m_iconFont, 0xE5CC, {end - 10.f, cy}, lQuiet.withAlpha(0.6f * a * fade), 24.f);
            end -= 32.f;
        }
        if (chosen && !m_playerMoving
            && (playerCanMove() || (!m_music.rowActionRows.empty() && playerRowActs(index)))) {
            drawButtonGlyph(ren, kGlyphY, {end - 10.f, cy}, 0.55f, lQuiet);
            end -= 30.f;
        }
        if (!what.note.empty() && m_smallFont) {
            const float w = m_smallFont->measure(what.note).x * 0.62f;
            textMid(ren, m_smallFont, what.note, end - w, cy, lQuiet, 0.62f);
            end -= w + 12.f;
        }

        const float nameW = std::max(20.f, end - x), nameS = m_music.menu ? 0.8f : 0.72f;
        const bool two = !what.detail.empty();
        const float nameY = two ? cy - (m_music.menu ? 13.f : 10.f) : cy;
        const nxui::Color nameInk = current ? lHue(a) : lInk;
        const float scrolled = chosen && !m_playerMoving && m_smallFont
            ? std::max(0.f, m_playerMarqueeTime - kMarqueeDelay) * kMarqueeSpeed : 0.f;
        const float fullW = scrolled > 0.f ? m_smallFont->measure(what.name).x * nameS : 0.f;
        if (fullW > nameW) { // the whole title goes by, then comes around again
            const float cycle = fullW + kMarqueeGap;
            const float from = x - std::fmod(scrolled, cycle);
            ren.pushClipRect({x, row.y, nameW, row.height});
            textMid(ren, m_smallFont, what.name, from, nameY, nameInk, nameS);
            textMid(ren, m_smallFont, what.name, from + cycle, nameY, nameInk, nameS);
            ren.popClipRect();
        } else {
            textMid(ren, m_smallFont, fit(m_smallFont, what.name, nameW, nameS), x, nameY, nameInk, nameS);
        }
        if (two)
            textMid(ren, m_smallFont, fit(m_smallFont, what.detail, nameW, 0.6f), x, cy + (m_music.menu ? 14.f : 12.f),
                    lQuiet, 0.6f);
    }
    ren.popClipRect();

    // Under it, the page bar: which page this is, and the ones each side. Past
    // the first or last song turns to them; the side that would is lit.
    float footY = list.bottom() + kFootH * 0.5f + 2.f;
    if (!filtered && (m_music.pagePrev >= 0 || m_music.pageNext >= 0)) {
        ren.drawRect({list.x, list.bottom() + 2.f, list.width, 1.f}, lBorder);
        constexpr float kScale = 0.62f;
        if (m_music.pagePrev >= 0) {
            const nxui::Color c = rows > 0 && m_playerRow == 0 ? lHue(a) : lQuiet;
            switchu::material::drawCentered(ren, m_iconFont, 0xE5CE, {list.x + 12.f, footY}, c, 22.f);
            textMid(ren, m_smallFont, i18n.tr("music.page_prev", "Previous"), list.x + 28.f, footY, c, kScale);
        }
        if (m_music.pageNext >= 0) {
            const nxui::Color c = rows > 0 && m_playerRow == rows - 1 ? lHue(a) : lQuiet;
            const std::string next = i18n.tr("music.page_next", "Next");
            const float w = m_smallFont ? m_smallFont->measure(next).x * kScale : 40.f;
            textMid(ren, m_smallFont, next, list.right() - 28.f - w, footY, c, kScale);
            switchu::material::drawCentered(ren, m_iconFont, 0xE5CF, {list.right() - 12.f, footY}, c, 22.f);
        }
        if (!m_music.pageLabel.empty())
            textCentred(ren, m_smallFont, i18n.tr("music.page", "Page") + " " + m_music.pageLabel,
                        {list.center().x, footY}, list.width * 0.4f, lInk, kScale);
        footY += kFootH;
    }
    // And what Y does here (YouTube: save a playlist, edit yours).
    if (!m_music.rowAction.empty() && rows > 0 && notice == PlayerNotice::None) {
        drawButtonGlyph(ren, kGlyphY, {list.x + 14.f, footY}, 0.55f, lQuiet);
        textMid(ren, m_smallFont, fit(m_smallFont, m_music.rowAction, list.width - 34.f, 0.66f),
                list.x + 32.f, footY, lQuiet, 0.66f);
    }

    // The cursor last, only inside the list.
    ren.pushClipRect({list.x - 6.f, list.y - 4.f, list.width + 12.f, list.height + 8.f});
    if (m_active && m_player) m_cursor.render(ren); // the panel's while it goes back
    ren.popClipRect();
}
