#pragma once

#include "TabbedOverlayScreen.hpp"
#include "core/ThemePreset.hpp"
#include "widgets/WaraWaraBackground.hpp"

#include <functional>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace nxui { class GpuDevice; class ThreadPool; }

// Makes a theme or changes one of the player's own: its parts on the left and, beside
// them, HOME with what it has now. X takes the last change back, + saves.
class ThemeEditorScreen final : public TabbedOverlayScreen {
public:
    // A picture that can go behind: the player's, or a theme's with how that one places it.
    struct Picture {
        std::string name, path, portrait;
        float focusX = 0.5f, focusY = 0.5f;
        bool cover = true;
    };
    struct Sound {
        std::string name, preset;
    };
    struct Host {
        nxui::GpuDevice* gpu = nullptr;
        nxui::Renderer* ren = nullptr;
        nxui::ThreadPool* pool = nullptr;
        nxui::Font* buttons = nullptr;                // the controller's glyphs
        std::function<void()> rename;                 // asks, and then calls setName
        std::function<void(const ThemePreset&)> save; // calls saved when it is done
        std::function<void()> askLeave;               // there is something to lose
    };

    ThemeEditorScreen();

    // `theme`: where it starts, its pictures by their whole path; `basedOn`, the name of the one it is
    // a copy of. True: it still had what was not saved of that one, and goes on with it.
    bool prepare(Host host, ThemePreset theme, std::string basedOn, std::vector<Picture> pictures,
                 std::vector<Sound> sounds);
    void setName(const std::string& name);
    const std::string& name() const { return m_draft.name; }
    void save();
    void saved(bool ok);
    void discard() { m_draft = m_start; } // leaves without it

    void show() override;
    void handleTouch(nxui::Input& input); // its two buttons, besides the base's

protected:
    void buildTabs() override;
    void onContentUpdate(float dt) override;
    float overlayTabWidth() const override { return 224.f; }
    float overlaySideWidth() const override { return kPreviewW + kSideGap; }
    float overlayHeaderHeight() const override;
    void drawOverlayHeader(nxui::Renderer& ren, const nxui::Rect& panel, float opacity) override;
    bool mayClose() override;

private:
    enum class Particles { None, Lights, Rain, Snow, Shapes, Count };
    static constexpr float kPreviewW = 376.f, kSideGap = 18.f, kButtonH = 46.f;

    struct Side {
        nxui::Rect preview, title, undo, save;
    };
    Side side(const nxui::Rect& panel) const;
    void drawPreview(nxui::Renderer& ren, const nxui::Rect& at, float opacity) const;
    void drawButton(nxui::Renderer& ren, const nxui::Rect& at, std::uint32_t glyph, const std::string& text,
                    bool on, float opacity) const;

    Tab colorsTab();
    Tab backgroundTab();
    Tab particlesTab();
    Tab nameTab();
    // Adds a row; `sync` writes in it what the theme has now.
    void addRow(Tab& tab, int tabIndex, SettingItem item, std::function<void(SettingItem&)> sync);
    void addColor(Tab& tab, int tabIndex, std::string label, std::string title, std::string description,
                  float ThemeColorSet::*h, float ThemeColorSet::*s, float ThemeColorSet::*l,
                  std::function<std::string()> note = {}); // a description that comes and goes
    void addSlider(Tab& tab, int tabIndex, std::string label, int steps, std::function<float()> get,
                   std::function<void(float)> set, std::function<std::string()> text, std::function<bool()> shown);
    void syncRows();

    // Every change goes through here: `what` it touches, for the ones in a row on the same to be taken back at once.
    void edit(const std::string& what, const std::function<void(ThemePreset&)>& change);
    void undo();
    void refreshPreview();
    void wantPicture();
    bool dirty() const { return m_draft.toJson() != m_start.toJson(); }
    Particles particles() const;
    static void setParticles(ThemeBackgroundConfig& background, Particles kind);
    static ThemeBackgroundConfig usual(Particles kind); // of each kind
    int pictureIndex() const;

    Host m_host;
    ThemePreset m_start, m_draft;
    std::string m_basedOn;
    std::vector<Picture> m_pictures;
    std::vector<Sound> m_sounds;

    struct Row { int tab; std::size_t item; std::function<void(SettingItem&)> sync; };
    std::vector<Row> m_rows;
    std::vector<ThemePreset> m_undo;
    std::string m_lastEdit;
    float m_sinceEdit = 0.f;
    bool m_saving = false;
    bool m_touchDown = false;

    mutable WaraWaraBackground m_preview; // (it puts back what it moves to draw) as large as HOME, drawn small
    nxui::Theme m_look;           // what the theme gives
    struct Decoded {
        std::string path;
        std::uint8_t* rgba = nullptr;
        int width = 0, height = 0;
        ~Decoded();
    };
    std::shared_ptr<Decoded> m_decoding;
    std::future<void> m_decode;
    std::string m_shownPicture;
};
