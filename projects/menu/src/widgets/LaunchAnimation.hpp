#pragma once
#include "LaunchMotion.hpp"
#include "GlossyIcon.hpp"
#include <nxui/widgets/Widget.hpp>
#include <nxui/widgets/GlassPanel.hpp>
#include <nxui/core/Animation.hpp>
#include <nxui/core/Font.hpp>
#include <nxui/core/Texture.hpp>
#include <switch/services/acc.h>
#include <algorithm>
#include <functional>
#include <optional>
#include <string>


using LaunchCallback = std::function<void(uint64_t titleId, AccountUid uid)>;

class LaunchAnimation : public nxui::Widget {
public:
    LaunchAnimation() = default;

    // Of a game that HOME shows in a shell: `from` is all of it, `tex` its art.
    struct ShellLook {
        RowShape shape = RowShape::Cartridge;
        nxui::Color color;
        LaunchMotion motion = LaunchMotion::Fall; // (never Random, neither of them)
        LaunchClose close = LaunchClose::Circle;
        float turn = 0.f; // it leans this much as it starts (nxui::Tilt)
        ShellSpine spine; // of a box
        BoxInside inside = BoxInside::Cartridge;
        LaunchMotion out = LaunchMotion::Fall; // Open: what comes out does this,
        nxui::Color insideColor;               // and it is of this colour,
        const nxui::Texture* icon = nullptr;   // with this on it
        nxui::VoidCallback onClick;            // a cartridge is in
    };

    // Of a game that HOME shows flat: `from` is its tile as it is seen.
    struct TileLook {
        LaunchMotion motion = LaunchMotion::Middle; // (the zoom: it needs nothing else)
        std::function<void(nxui::Renderer&, const nxui::Rect&, float turn, float opacity)> draw; // the tile, there
        nxui::Color back;                       // of the card, when it turns over,
        nxui::Color mark;                       // and the lily pad on it
        void setBack(const nxui::Color& accent) {
            back = nxui::Color(accent.r * 0.26f, accent.g * 0.26f, accent.b * 0.26f, 1.f);
            mark = nxui::Color::lerp(accent, nxui::Color(1.f, 1.f, 1.f), 0.15f);
        }
    };

    // For Scene and its kind: the game's background, and what says which one it is.
    struct SceneLook {
        const nxui::Texture* picture = nullptr;
        const nxui::Texture* logo = nullptr;
        nxui::Rect logoFrom;       // where HOME has it, if it shows it
        std::string name;          // without a logo
        nxui::Font* font = nullptr;
    };

    void setCanvasSize(float width, float height) {
        m_canvasW = width > 1.f ? width : 1280.f;
        m_canvasH = height > 1.f ? height : 720.f;
    }

    // Cold launch: zoom to center, hold, fade, then black, then launch.
    // When preservePosterAspect is set, remap `from` to a 2:3 frame (same as
    // single-row posters) so grid 2x3 cells that are not exactly 2:3 don't
    // squash the art during the zoom.
    void start(const nxui::Rect& from, const nxui::Texture* tex, float cornerRadius,
               const nxui::Color& panelColor, const nxui::Color& borderColor,
               uint64_t titleId, AccountUid uid,
               LaunchCallback onLaunch, nxui::VoidCallback onDone,
               bool preservePosterAspect,
               std::optional<ShellLook> shell, TileLook tile, SceneLook scene);

    // Resume an already-open title: brief fade to black, then onDone.
    void startResume(nxui::VoidCallback onDone);

    bool isPlaying() const { return m_playing; }
    void stop() { m_playing = false; m_tex = nullptr; m_resume = false; m_shell.reset(); m_tile = {}; m_scene = {}; }
    // How far the other games are on their way out, 0 to 1, and from where.
    float parting() const;
    nxui::Vec2 partingFrom() const { return m_from.center(); }

    float musicFadeProgress() const { // between 0 and 1, where 0 is the initial state
        if (!m_playing) return 1.f;
        const float duration = m_resume ? kResumeTotalDur : total() - kBlackHold;
        return std::min(m_timer / duration, 1.f);
    }

protected:
    void onUpdate(float dt) override;
    void onRender(nxui::Renderer& ren) override;

private:
    bool  m_playing  = false;
    bool  m_resume   = false;
    float m_timer    = 0.f;

    static constexpr float kZoomDur   = 0.45f;
    static constexpr float kHoldDur   = 0.35f;
    static constexpr float kFadeDur   = 0.25f;
    static constexpr float kBlackDur  = 0.30f;
    static constexpr float kBlackHold = 0.10f;
    static constexpr float kPostLaunchBlackHold = 0.15f;
    static constexpr float kTotalDur  = kZoomDur + kHoldDur + kFadeDur
                                      + kBlackDur + kBlackHold;
    LaunchMotion motion() const { return m_shell ? m_shell->motion : m_tile.motion; }
    LaunchKind kind() const { return m_shell ? launchKindOf(m_shell->shape) : LaunchKind::Flat; }
    LaunchTimes times() const { return launchTimes(motion(), m_shell ? m_shell->out : LaunchMotion::Fall, kind()); }
    bool flat() const { return !m_shell && m_tile.motion != LaunchMotion::Middle; }
    float total() const { return m_shell || flat() ? times().total : kTotalDur; }

    // Resume: soft blackout only — no zoom or icon flare.
    static constexpr float kResumeFadeDur = 0.16f;
    static constexpr float kResumeHoldDur = 0.06f;
    static constexpr float kResumeTotalDur = kResumeFadeDur + kResumeHoldDur;

    // One of them on its way out, and where the circle closes around it.
    struct Piece { RowShape shape; nxui::Color color; const nxui::Texture* art; nxui::Rect from; float turn; };
    struct Eye { nxui::Vec2 at; float open = 268.f; }; // (it waits this open)
    nxui::Rect placeFor(const nxui::Rect& from) const;
    void renderShell(nxui::Renderer& ren) const;
    void renderTile(nxui::Renderer& ren) const;
    void renderShown(nxui::Renderer& ren) const;
    void dim(nxui::Renderer& ren, float alpha) const;
    void drawPiece(nxui::Renderer& ren, const Piece& piece, const nxui::Rect& body, float turn, float angle) const;
    void drawTile(nxui::Renderer& ren, const nxui::Rect& body, float turn) const;
    void openScene(nxui::Renderer& ren, const nxui::Rect& from, float radius, float t) const;
    void openSceneOfShell(nxui::Renderer& ren) const;
    void drawSceneLogo(nxui::Renderer& ren, float t) const;
    nxui::Rect logoPlace() const;
    void drawLogo(nxui::Renderer& ren, const nxui::Rect& at, float alpha) const;
    void drawScene(nxui::Renderer& ren, const nxui::Rect& window, float radius, float zoom, float alpha) const;
    void drawCardBack(nxui::Renderer& ren, const nxui::Rect& body, float radius, float turn) const;
    static float arrival(LaunchMotion motion, float t); // to the middle, 0 to 1
    void drawLeaving(nxui::Renderer& ren, const Piece& piece, LaunchMotion motion, float t, Eye& eye) const;
    void drawBox(nxui::Renderer& ren, const nxui::Rect& body, float turn, float open, bool full) const;
    void drawInside(nxui::Renderer& ren, const nxui::Vec2& centre, float boxWidth) const;

    std::optional<ShellLook> m_shell;
    TileLook m_tile;
    SceneLook m_scene;
    nxui::Rect     m_from;
    nxui::Rect     m_target;
    float    m_cornerRadius = 24.f;
    const nxui::Texture* m_tex = nullptr;
    nxui::Color   m_panelColor;
    nxui::Color   m_borderColor;
    uint64_t m_titleId = 0;
    AccountUid m_uid = {};
    LaunchCallback m_onLaunch;
    nxui::VoidCallback m_onDone;
    bool    m_launched = false;
    bool    m_doneCalled = false;
    bool    m_postLaunchHold = false;
    float   m_canvasW = 1280.f;
    float   m_canvasH = 720.f;
};
