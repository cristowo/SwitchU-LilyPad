#pragma once

#include "steamgriddb/SteamGridDbManager.hpp"

#include <nxui/Theme.hpp>
#include <nxui/core/Font.hpp>
#include <nxui/core/Input.hpp>
#include <nxui/core/Texture.hpp>
#include <nxui/core/ThreadPool.hpp>
#include <nxui/widgets/GlassWidget.hpp>

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/// Crop of a picture: the sticks and the touch screen move it and zoom at once. Of a
/// background, on the whole screen as HOME shows it: one crop lying down, another upright.
/// Of a game's covers, in the shape of each, with the rest of the picture around it.
class HeroCustomizeScreen final : public nxui::GlassWidget {
public:
    using Presentation = SteamGridDbManager::HeroPresentation;
    using Kind = SteamGridDbManager::ArtworkKind;

    HeroCustomizeScreen(nxui::GpuDevice& gpu, nxui::Renderer& renderer, nxui::ThreadPool& threadPool);

    void setFont(nxui::Font* font) { m_font = font; }
    void setSmallFont(nxui::Font* font) { m_smallFont = font; }
    void setButtons(nxui::Font* font, std::string (*glyph)(nxui::Button)) { m_buttonFont = font; m_glyph = glyph; }
    void setTheme(const nxui::Theme* theme) { m_theme = theme; }
    void setCanvasSize(float width, float height);
    /// Draws the title's logo where HOME has it.
    void setLogo(std::function<void(nxui::Renderer&, std::uint64_t titleId, float opacity)> logo) {
        m_logo = std::move(logo);
    }

    /// `tiles`: where HOME's are, to see what they cover.
    void show(std::uint64_t titleId, const std::string& title, std::vector<nxui::Rect> tiles);
    /// The covers it has, on that one. `square`: the one it shows, a cover or an icon.
    void showCovers(std::uint64_t titleId, const std::string& title, Kind kind, Kind square);
    void hide();
    bool isActive() const { return m_active; }
    std::uint64_t titleId() const { return m_titleId; }

    void onClosed(std::function<void()> cb) { m_closedCb = std::move(cb); }
    void onSaved(std::function<void(std::uint64_t)> cb) { m_savedCb = std::move(cb); }
    /// What makes the crop of a cover (SteamGridDbManager::cropCover).
    void onCropCover(std::function<void(std::uint64_t, Kind, const Presentation&)> cb) { m_cropCoverCb = std::move(cb); }
    /// B with something changed: saveAndClose(), close() or neither.
    void onAskLeave(std::function<void()> cb) { m_askLeaveCb = std::move(cb); }
    void saveAndClose();
    void close();

    /// Sticks, D-pad and touch. Call every frame while active.
    void handleFrame(nxui::Input& input);

protected:
    void onUpdate(float dt) override;
    void onRender(nxui::Renderer& renderer) override;

private:
    enum class Act { None, Previous, Next, Slot, Fit, Reset, Leave, Save, Zoom, Move };
    struct Hit {
        nxui::Rect area;
        Act act;
        int slot = 0;
        bool operator==(const Hit& other) const { return act == other.act && slot == other.slot; }
    };
    // Each of the crops, and what it is of.
    struct Slot {
        std::string name, path;
        float aspect = 1.f;
        Kind kind = Kind::Hero;
        Presentation now, saved;
    };

    Presentation& slot() { return m_slots[static_cast<std::size_t>(m_at)].now; }
    const Presentation& slot() const { return m_slots[static_cast<std::size_t>(m_at)].now; }
    bool changed() const;
    bool covers() const { return !m_slots.empty() && m_slots.front().kind != Kind::Hero; }
    void open(std::uint64_t titleId, const std::string& title, std::vector<nxui::Rect> tiles, int at);
    void goTo(int slot);
    void loadSourceTexture();
    void act(const Hit& hit);
    void move(float dx, float dy); // the picture, in pixels
    void zoomAt(float y);          // of the bar
    bool upright() const { return m_canvasH > m_canvasW + 0.5f; }
    bool wholeScreen() const { return !covers() && (m_at == 1) == upright(); }
    nxui::Rect frame() const; // where the background is
    nxui::Rect zoomBar() const;
    nxui::Rect pictureRect() const;
    Hit hitAt(float x, float y) const;
    std::string glyph(nxui::Button button) const { return m_glyph ? m_glyph(button) : std::string(); }
    void drawPill(nxui::Renderer& ren, const nxui::Rect& pill, bool on, float opacity = 1.f) const;
    void drawTop(nxui::Renderer& ren);
    void drawFoot(nxui::Renderer& ren);
    void drawArrows(nxui::Renderer& ren) const;

    nxui::GpuDevice& m_gpu;
    nxui::Renderer& m_renderer;
    nxui::ThreadPool& m_threadPool;
    nxui::Font* m_font = nullptr;
    nxui::Font* m_smallFont = nullptr;
    nxui::Font* m_buttonFont = nullptr;
    std::string (*m_glyph)(nxui::Button) = nullptr;
    const nxui::Theme* m_theme = nullptr;

    bool m_active = false;
    std::vector<Slot> m_slots; // a background's: lying down, upright
    int m_at = 0;
    std::uint64_t m_titleId = 0;
    std::string m_title;
    std::vector<nxui::Rect> m_tiles;
    struct Picture { // read on a worker: 0.1 to 0.3 s
        std::unique_ptr<std::uint8_t, decltype(&std::free)> rgba{nullptr, &std::free};
        int width = 0;
        int height = 0;
        std::atomic<bool> ready{false};
    };
    std::shared_ptr<Picture> m_picture; // while it comes
    std::string m_sourcePath;           // what m_source is, or will be, of
    nxui::Texture m_source;
    bool m_sourceReady = false;
    float m_canvasW = 1280.f;
    float m_canvasH = 720.f;
    float m_dt = 1.f / 60.f;

    std::vector<Hit> m_hits;   // the buttons, as last drawn
    Hit m_touch{{}, Act::None}; // what the finger went down on
    float m_touchX = 0.f, m_touchY = 0.f;
    float m_pinch = 0.f;       // between two fingers, the last frame (0: there are not)

    std::function<void(nxui::Renderer&, std::uint64_t, float)> m_logo;
    std::function<void()> m_closedCb;
    std::function<void(std::uint64_t)> m_savedCb;
    std::function<void(std::uint64_t, Kind, const Presentation&)> m_cropCoverCb;
    std::function<void()> m_askLeaveCb;
};
