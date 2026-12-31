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

/// Crop of a background, on the whole screen as HOME shows it: the sticks and the
/// touch screen move it and zoom at once. One crop lying down, another upright.
class HeroCustomizeScreen final : public nxui::GlassWidget {
public:
    using Presentation = SteamGridDbManager::HeroPresentation;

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
    void hide();
    bool isActive() const { return m_active; }
    std::uint64_t titleId() const { return m_titleId; }

    void onClosed(std::function<void()> cb) { m_closedCb = std::move(cb); }
    void onSaved(std::function<void(std::uint64_t)> cb) { m_savedCb = std::move(cb); }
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
    enum class Act { None, Landscape, Portrait, Fit, Reset, Leave, Save, Zoom, Move };
    struct Hit { nxui::Rect area; Act act; };

    Presentation& slot() { return m_portraitSlot ? m_portrait : m_landscape; }
    const Presentation& slot() const { return m_portraitSlot ? m_portrait : m_landscape; }
    bool changed() const { return m_landscape != m_savedLandscape || m_portrait != m_savedPortrait; }
    void loadSourceTexture();
    void act(Act act);
    void move(float dx, float dy); // the picture, in pixels
    void zoomAt(float y);          // of the bar
    bool upright() const { return m_canvasH > m_canvasW + 0.5f; }
    bool wholeScreen() const { return m_portraitSlot == upright(); }
    nxui::Rect frame() const; // where the background is
    nxui::Rect zoomBar() const;
    nxui::Rect pictureRect() const;
    Act hitAt(float x, float y) const;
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
    bool m_portraitSlot = false;
    std::uint64_t m_titleId = 0;
    std::string m_title;
    Presentation m_landscape{}, m_portrait{};
    Presentation m_savedLandscape{}, m_savedPortrait{};
    std::vector<nxui::Rect> m_tiles;
    struct Picture { // read on a worker: 0.1 to 0.3 s
        std::unique_ptr<std::uint8_t, decltype(&std::free)> rgba{nullptr, &std::free};
        int width = 0;
        int height = 0;
        std::atomic<bool> ready{false};
    };
    std::shared_ptr<Picture> m_picture; // while it comes
    nxui::Texture m_source;
    bool m_sourceReady = false;
    float m_canvasW = 1280.f;
    float m_canvasH = 720.f;
    float m_dt = 1.f / 60.f;

    std::vector<Hit> m_hits;   // the buttons, as last drawn
    Act m_touch = Act::None;   // what the finger went down on
    float m_touchX = 0.f, m_touchY = 0.f;
    float m_pinch = 0.f;       // between two fingers, the last frame (0: there are not)

    std::function<void(nxui::Renderer&, std::uint64_t, float)> m_logo;
    std::function<void()> m_closedCb;
    std::function<void(std::uint64_t)> m_savedCb;
    std::function<void()> m_askLeaveCb;
};
