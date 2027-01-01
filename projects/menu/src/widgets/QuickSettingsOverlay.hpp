#pragma once

#include <nxui/widgets/Widget.hpp>
#include <nxui/core/Types.hpp>
#include <nxui/core/Font.hpp>
#include <nxui/core/Input.hpp>
#include <nxui/core/Texture.hpp>
#include <nxui/Theme.hpp>
#include "core/AudioManager.hpp"
#include "widgets/SelectionCursor.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>
#include <functional>
#include "usb/Mtp.hpp"
#include <cstdint>

namespace nxui {
class Renderer;
}

class QuickSettingsOverlay : public nxui::Widget {
public:
    // The panel's focus: its rows, and one of the columns of each.
    enum Row { RowSong, RowTransport, RowMusic, RowSounds, RowBrightness, RowTiles, RowPower = RowTiles + 3, RowCount };
    static constexpr int kTileColumns = 3;
    // On or off up to USB; from the controllers on they open something.
    enum class Tile { Wifi, Bluetooth, Airplane, Vibration, BatterySaver, Usb, Controllers, BluetoothAudio, Settings, Count };

    enum class MusicControl {
        Prev = 0,
        PlayPause,
        Next,
        Repeat,
        Shuffle,
        Playlist,
        Count
    };

    // The bottom row, as CardsNX has it.
    enum class PowerAction {
        Sleep = 0,
        Reboot,
        Shutdown,
        Hekate,
        Count
    };

    struct MusicUiState {
        std::string nowPlaying;
        bool playing = false;
        bool shuffle = false;
        MusicRepeatMode repeat = MusicRepeatMode::All;
        float volume = 0.4f;
        float positionSeconds = 0.f;
        float durationSeconds = 0.f;
        bool loading = false; // the next song is on its way
        int currentIndex = 0;
        bool hasAlbumFolders = false;
        std::vector<std::string> playlistTitles;
        std::vector<std::string> playlistOrderKeys;
        bool spotify = false;        // a streaming source: its pages, not our playlist
        int source = 0;              // 0 songs, 1 Spotify, 2 YouTube Music (the player: its tab)
        int playingSource = 0;       // the one whose song plays (its colour on the record)
        std::string coverKey;        // changes when the cover changes (Spotify)
        std::string playlistHeader;  // replaces "Playlist" when non-empty
        std::string listStatus;      // a service with no pages yet: why (A starts it)
        std::string title, subtitle; // the song, or the source's state (player)
        bool canGoBack = false;      // a streaming source's page below its menu
        int focusRow = -1;           // back on a page: the row it was left from (-1: the usual)
        std::string rowAction;       // what Y does to the chosen row (YouTube), empty: nothing
        std::vector<bool> rowActionRows; // the rows it does it to; empty: the page (no row glyph)
        bool canMove = false;        // YouTube's queue: Y moves its songs
        // A streaming page's links to its neighbours ("Next ...", "Previous ..."):
        // the player hides them and turns the page past its ends. -1: none.
        int pagePrev = -1, pageNext = -1;
        std::string pageLabel; // which page of how many: "2/8", "3/4+" (more to come)
        // What the player draws of each title (parallel to playlistTitles).
        struct Row {
            std::string name, detail; // two lines, or one
            std::string note;         // at its end: how long, how many
            std::string picture;      // a URL (onMusicPicture); none: its icon, or its number
            std::uint32_t icon = 0;
        };
        std::vector<Row> rows;
        bool menu = false;       // a service's menu: its first row is the search field
        std::string listAction;  // with listStatus: what A does about it
        bool listBusy = false;   // it is on its way
        std::string timer;       // what is left of the sleep timer; empty: off
        // The playlist vectors were left empty because the list did not change.
        bool listUnchanged = false;
    };

    struct Callbacks {
        std::function<void(float)> onBgmVolumeChanged;
        std::function<void(float)> onSfxVolumeChanged;
        std::function<void(bool)>  onVibrationToggled;
        std::function<void()>      onControllers, onBluetoothAudio, onSettings; // the panel closes
        std::function<std::string()> clock; // the time, as HOME writes it
        std::function<void(bool)>  onBatterySaverToggled;
        std::function<void(bool)>  onUsbToggled;
        std::function<void()>      onSleepRequested;
        std::function<void()>      onHekateRequested;
        std::function<void()>      onRebootRequested;
        std::function<void()>      onShutdownRequested;
        std::function<void()>      onClose;
        std::function<bool()>      titleOverride; // A with R down since HOME: not for this window
        std::function<void()>      onNavigateSfx;
        std::function<void()>      onActivateSfx;
        std::function<void()>      onToggleOffSfx;
        std::function<void()>      onMusicPlayPause;
        std::function<void()>      onMusicPrev;
        std::function<void()>      onMusicNext;
        std::function<void()>      onMusicToggleShuffle;
        std::function<void()>      onMusicCycleRepeat;
        std::function<void(int)>   onMusicSelectTrack;
        std::function<void(int, int)> onMusicMoveTrack;
        std::function<void(float)> onMusicSeek;
        std::function<void(int source)> onMusicSetSource;
        /// B inside the playlist sheet. True when it navigated back instead of
        /// leaving (Spotify browser), so the sheet stays open.
        std::function<bool()> onMusicBrowseBack;
        std::function<MusicUiState()> onMusicQueryState;
        std::function<std::vector<uint8_t>()> onMusicQueryCoverArt;
        /// The player: X searches (streaming sources); the bars (32 levels).
        std::function<void()> onMusicSearch;
        // A row's picture, once it is here (asking for it is what fetches it).
        std::function<const nxui::Texture*(const std::string& url)> onMusicPicture;
        std::function<void(int row)> onMusicRowAction; // Y, when rowAction says what
        std::function<void(const nxui::Rect& anchor)> onMusicTimer; // its choices, by the moon
        // Something on top (the keyboard): its taps are not "outside the panel".
        std::function<bool()> isCovered;
        std::function<const float*()> onMusicBars;
        std::function<bool()> isTurntable3d; // the player's record on its turntable
    };

    QuickSettingsOverlay();
    ~QuickSettingsOverlay() override;

    void setFont(nxui::Font* f)      { m_font = f; }
    void setSmallFont(nxui::Font* f) { m_smallFont = f; }
    void setIconFont(nxui::Font* f)  { m_iconFont = f; }
    void setButtonFont(nxui::Font* f) { m_buttonFont = f; }
    void setTheme(const nxui::Theme* t);
    // Logical canvas (1280×720 landscape, 720×1280 portrait). Panel slide
    // and cover-fs chrome key off these instead of FB dimensions.
    void setCanvasSize(float width, float height);
    void setInstantCursorMotion(bool instant) { m_cursor.setInstantMotion(instant); }
    void setInput(nxui::Input* input) { m_input = input; }
    void setCallbacks(const Callbacks& cb) { m_callbacks = cb; }
    // Resolve music transport glyphs from the active icon pack (fallback default).
    /// For a worker, once HOME is up: the icons the first frame draws.
    std::function<void()> predecodeIconsTask(std::string assetsBase, std::string packId);
    void setIconGlyphResolver(std::function<std::string(const char* fileName)> resolve) {
        m_iconGlyphResolve = std::move(resolve);
        invalidateMusicControlIcons();
    }
    void invalidateMusicControlIcons();

    void show();
    // After show(): the music player (CardsNX's layout) instead of the panel.
    void showPlayer();
    // A loading spinner: dots chasing round c (the player and the lock screen).
    static void drawLoadingComet(nxui::Renderer& ren, nxui::Vec2 c, float r, float angle, nxui::Color color);
    bool isPlayerMode() const { return m_player; }
    // Songs: X's search narrows the player's list to what matches (B clears it).
    void setPlayerFilter(const std::string& filter);
    void hide();
    bool isActive() const { return m_active || m_animating; }
    bool isFullyVisible() const { return m_active && !m_animating; }

    void setBatteryStatus(int percent, bool charging);
    void onBatterySampled(std::function<void(int, bool)> cb) {
        m_batterySampledCb = std::move(cb);
    }
    void setUsbLink(switchu::usb::Link link) { m_usb = link; }
    void setBatterySaver(bool enabled) { m_batterySaver = enabled; }
    bool batterySaver() const { return m_batterySaver; }
    // When Frame Tap's viewer holds lite, lock the Battery Saver row ON and
    // relabel it — preference underneath is unchanged.
    void setFrameTapLiteEngaged(bool engaged) { m_frameTapLiteEngaged = engaged; }
    bool frameTapLiteEngaged() const { return m_frameTapLiteEngaged; }
    void setInitialValues(float brightness, float bgmVolume, float sfxVolume);
    void refreshMusicState();

    void handleTouch(nxui::Input& input);
    void update(float dt) override;
    void render(nxui::Renderer& ren) override;
    bool wantsFastNavRepeat() const override;

private:
    void setupNavigationActions();
    // The music player (QuickSettingsPlayer.cpp). Zones: the five buttons,
    // the volume, the list, the progress bar, the source pill.
    enum PlayerZone { PlayerButtons, PlayerVolume, PlayerList, PlayerProgress, PlayerSource };
    // The list is the only focus: these are its rows (indices into the
    // playlist), all of them or the filter's matches.
    std::vector<int> playerRows() const;
    void playerPlayPause();
    void playerBack();
    bool playerRightStick() const; // the right stick is the volume, not a direction
    bool playerCanGoBack() const { return !m_playerFilter.empty() || m_music.canGoBack; }
    // A controller button's glyph, centred at c (beside the control it works).
    void drawButtonGlyph(nxui::Renderer& ren, std::uint32_t glyph, nxui::Vec2 c, float scale,
                         const nxui::Color& color) const;
    void drawSourceLogo(nxui::Renderer& ren, int source, nxui::Vec2 c, float size, float alpha) const;
    nxui::Color sourceColor(int source) const;
    std::string m_playerFilter;
    int m_playerPageTurn = 0; // 1 / -1: a page asked for from an end; where the cursor lands
    float m_playerTabWait = 0.f; // the list repeats fast; the tabs wait between steps
    bool m_playerFromPanel = false; // opened from the panel: B goes back to it
    bool m_playerMoving = false;    // Y: up/down carries the chosen song
    float m_playerMix = 0.f;      // 0 the panel, 1 the player: they cross over
    float m_playerTabSlide = 0.f; // a new tab's list slides in from its side (+1 right, -1 left)
    float m_playerTabPos = 0.f;   // the chosen tab's mark, sliding to it
    void renderPanel(nxui::Renderer& ren);
    // The panel's music opens the player (one player, one set of buttons).
    void openPlayerFromPanel(int source);
    bool playerCanMove() const;
    bool playerRowActs(int index) const; // Y does rowAction on this row
    void playerToggleMove();
    void playerNavigate(int dx, int dy);
    void playerActivate();
    void playerSetSource(int source);
    void playerUpdate(float dt);
    void playerTouch(nxui::Input& input);
    void playerCursor(float duration);
    void renderPlayer(nxui::Renderer& ren);
    bool playerTall() const { return m_canvasW < 1000.f; } // the console upright: the list under the song
    // The list is a message instead: a page loading, or one that failed.
    enum class PlayerNotice { None, Loading, Error };
    PlayerNotice playerNotice() const;
    MusicUiState::Row playerRow(int index) const;
    int playerStartRow() const; // where a list opens: its song, or past the search field
    void playerTurnPage(int dy);
    std::string playerBackLabel() const;
    nxui::Rect playerBackRect() const;    // B, beside the title
    nxui::Rect playerHeadingRect() const; // the page's name
    nxui::Rect playerSearchRect() const;  // X, at its other end (empty: not here)
    nxui::Rect playerCard() const;
    nxui::Rect playerButtonRect(int col) const;
    nxui::Rect playerProgressRect() const;
    nxui::Rect playerVolumeRect() const;
    nxui::Rect playerTimerRect() const; // the moon, at the volume's end
    nxui::Rect playerListRect() const;
    nxui::Rect playerRowRect(int row) const;
    nxui::Rect playerSourceRect(int segment) const;
    bool m_player = false;
    int m_playerZone = PlayerButtons;
    int m_playerRow = 0;
    float m_playerRowH = 52.f; // by what the rows show (syncMusicFromCallbacks)
    float m_playerScroll = 0.f;
    // The chosen row's title and how long the cursor has rested on it: a long
    // one scrolls after kMarqueeDelay (QuickSettingsPlayer.cpp).
    std::string m_playerMarqueeTitle;
    float m_playerMarqueeTime = 0.f;
    bool m_playerManualScroll = false;
    float m_playerSpin = 0.f;
    float m_playerLoad = 0.f; // 0..1: the record into its sleeve while a song loads
    float m_playerBass = 0.f;
    float m_playerArm = 0.f;      // the turntable's: 0 lifted, 1 on the record
    nxui::Vec2 m_playerDeckLean;  // how the right stick holds it
    bool playerTurntable() const { return m_callbacks.isTurntable3d && m_callbacks.isTurntable3d(); }
    float m_playerPulse = 0.f;
    enum class PlayerDrag { None, List, Seek, Volume } m_playerDrag = PlayerDrag::None;
    float m_playerDragScroll = 0.f;
    void refreshHardwareStatus();
    static int columns(int row);
    nxui::Rect itemRect(int row, int col) const;
    nxui::Rect sliderTrack(int row) const;
    void moveSelection(int dx, int dy);
    void activateSelection();
    float* sliderValue(int row); // null: that row is not one
    void setSlider(int row, float value);
    void activateTile(Tile tile);
    bool tileOn(Tile tile) const;
    bool tileLocked(Tile tile) const;
    void triggerPowerAction(PowerAction action);
    void updateCursorTarget(bool instant = false);
    void activateMusicControl();
    void setMusicSource(int source);
    bool playlistReorderAllowed() const;
    void refreshCoverTexture(nxui::Renderer& ren);
    void seekFromProgressX(float x, const nxui::Rect& track);
    void commitSeek(); // the song to m_music.positionSeconds; the bar holds there till it reports it
    nxui::Rect computePanelRect() const;
    void syncMusicFromCallbacks();
    void loadIcon(nxui::Renderer& ren, nxui::Texture& tex, const char* file);
    void ensureModeIcons(nxui::Renderer& ren);
    void ensureMusicControlIcons(nxui::Renderer& ren);
    const nxui::Texture* musicControlIcon(MusicControl control, bool playing) const;
    void drawMusicControlIcon(nxui::Renderer& ren, MusicControl control,
                              const MusicUiState& music, const nxui::Rect& btn,
                              const nxui::Color& color);

    nxui::Font*        m_font = nullptr;
    nxui::Font*        m_smallFont = nullptr;
    nxui::Font*        m_iconFont = nullptr;
    nxui::Font*        m_buttonFont = nullptr; // A, B, L, R... (the hint bar's glyphs)
    const nxui::Theme* m_theme = nullptr;
    nxui::Input*       m_input = nullptr;
    Callbacks          m_callbacks;

    bool  m_active = false;
    bool  m_animating = false;
    float m_animProgress = 0.f;
    float m_canvasW = 1280.f;
    float m_canvasH = 720.f;

    int   m_row = RowTransport, m_col = 1;
    float m_aim = 0.5f;         // where across the row (0..1): kept from row to row
    float m_marqueeTime = 0.f;  // how long the cursor has been where it is
    int   m_dragRow = -1;       // the slider under the finger
    MusicControl m_selectedMusicControl = MusicControl::PlayPause; // what activateMusicControl does

    SelectionCursor m_cursor;

    float m_brightness = 0.5f;
    float m_bgmVolume = 0.5f;
    float m_sfxVolume = 0.5f;
    bool  m_airplaneMode = false;
    bool  m_wifiEnabled = true;
    bool  m_bluetoothEnabled = true;
    bool  m_vibration = true;
    bool  m_batterySaver = false;
    switchu::usb::Link m_usb = switchu::usb::Link::Off;
    bool  m_frameTapLiteEngaged = false;

    MusicUiState m_music;

    nxui::Texture m_coverTex;
    std::vector<uint8_t> m_coverBytes;
    int   m_coverTrackIndex = -1;
    std::string m_coverKey;
    bool  m_coverLoadAttempted = false;
    float m_seekTarget = -1.f;   // a seek sent, shown till the song reports it (or a moment passes)
    std::chrono::steady_clock::time_point m_seekSentAt{};

    // PNG transport icons (white+alpha masks — tinted per theme).
    nxui::Texture m_iconPrev;
    nxui::Texture m_iconNext;
    nxui::Texture m_iconPlay;
    nxui::Texture m_iconPause;
    nxui::Texture m_iconRepeat;
    nxui::Texture m_iconShuffle;
    nxui::Texture m_iconPlaylist;
    struct IconsAhead {
        struct Icon {
            std::unique_ptr<std::uint8_t, void (*)(void*)> pixels{nullptr, std::free};
            int w = 0, h = 0;
        };
        std::array<Icon, 2> icons;
        std::atomic<bool> done{false};
    };
    std::shared_ptr<IconsAhead> m_iconsAhead;
    bool  m_modeIconsLoadAttempted = false;
    bool  m_musicIconsLoadAttempted = false;
    std::function<std::string(const char*)> m_iconGlyphResolve;

    int   m_batteryPercent = -1;
    bool  m_batteryCharging = false;
    std::function<void(int, bool)> m_batterySampledCb;
    float m_temperature = 0.f; // the hotter sensor; 0: not known
    float m_statusPollTimer = 0.f;

    // After we write brightness, ignore hardware polls briefly so we don't fight ourselves.
    float     m_brightnessEditCooldown = 0.f;
};
