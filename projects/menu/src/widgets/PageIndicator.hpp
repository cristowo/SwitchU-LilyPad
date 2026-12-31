#pragma once
#include <nxui/widgets/GlassWidget.hpp>
#include <nxui/Theme.hpp>
#include <nxui/core/Font.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class PageIndicator : public nxui::GlassWidget {
public:
    PageIndicator();

    void setTheme(const nxui::Theme* theme) { m_theme = theme; }
    void setFont(nxui::Font* font) { m_font = font; }
    // Over the dots, or alone with one page: the groups of HOME between L and R,
    // the one on screen lit. Those that do not fit slide as they are gone through.
    struct Group { int id = -1; std::string name; bool operator==(const Group&) const = default; };
    void setGroups(std::vector<Group> groups, int current);
    void setButtons(nxui::Font* font, std::function<std::string(bool right)> glyph) {
        m_buttonFont = font;
        m_buttonGlyph = std::move(glyph);
    }
    static constexpr int kPrevious = -3, kNext = -2; // L and R
    std::optional<int> groupAt(float x, float y) const; // or the id of a group
    // How much higher it is than with one line.
    float raised() const { return !m_groups.empty() && m_total > 1 && !showingMaps() ? kDotsLine : 0.f; }
    void setPageCount(int total);
    void setCurrentPage(int page);
    // Keep the glass pill sized to the dots; only the canvas width / Y move.
    // Calling setRect() with a full-width strip stretches the pill until the
    // next setPageCount — orientation reflow must use this instead.
    void placeOnCanvas(float canvasWidth, float y);

    // Folder view tints the active dot with the folder colour.
    void setActiveColor(const nxui::Color& c) { m_activeColor = c; m_hasActiveColor = true; }
    void clearActiveColor() { m_hasActiveColor = false; }
    // A tile on a page map, in cells of the HOME grid.
    struct MiniTile {
        std::uint8_t column = 0, row = 0, columns = 1, rows = 1;
        bool folder = false, widget = false;
    };
    // A page being moved: the dots become a strip of page maps (tile shapes
    // only: far pages have no covers loaded), the moved one lit and breathing
    // with an arrow either side. The pill grows upward; its bottom stays.
    void setEditing(bool editing);
    void setPageMaps(int columns, int rows, std::vector<std::vector<MiniTile>> pages);

protected:
    void onContentRender(nxui::Renderer& ren) override;
    void onUpdate(float dt) override;
    nxui::Vec2 computeContentSize() const override;

private:
    void updateGeometryFromContent();
    bool showingMaps() const { return m_editing && !m_maps.empty(); }
    float miniWidth() const;
    void renderMaps(nxui::Renderer& ren);
    void layoutGroups();
    void renderGroups(nxui::Renderer& ren);
    int groupIndex() const;
    float groupGlide() const; // 0..1, from the one before
    float groupScroll(int index) const; // with that one in the middle, if it can be
    nxui::Rect groupsRect() const; // the names, between L and R

    // Soft pop on the newly active dot when the page changes, so the pill
    // echoes the sliding page instead of silently re-colouring.
    static constexpr float kDotPopDuration = 0.30f;
    float m_popT = kDotPopDuration;
    bool m_editing = false;
    int m_previous = 0; // the dot glides from here to m_current
    float m_editT = 0.f;

    int m_total   = 1;
    int m_current = 0;
    nxui::Color m_activeColor{};
    bool m_hasActiveColor = false;
    float m_layoutWidth = 1280.f;
    bool m_geometryReady = false;
    const nxui::Theme* m_theme = nullptr;
    nxui::Font* m_font = nullptr;
    nxui::Font* m_buttonFont = nullptr;
    std::function<std::string(bool)> m_buttonGlyph;
    std::vector<Group> m_groups;
    std::vector<nxui::Rect> m_groupCells; // from the start of the names
    int m_group = -1;
    float m_groupsShown = 0.f; // of the names' width
    float m_groupT = 1.f, m_groupFromX = 0.f, m_groupFromW = 0.f, m_groupFromScroll = 0.f;
    float m_bottom = 713.f;
    std::vector<std::vector<MiniTile>> m_maps;
    int m_mapColumns = 1;
    int m_mapRows = 1;

    static constexpr float kMiniMaxW = 64.f;   // 16:9 like HOME
    static constexpr float kMiniMinW = 26.f;
    static constexpr float kMiniGap = 8.f;
    static constexpr float kStripMaxW = 900.f;
    static constexpr float kLineH = 28.f;    // the pill, with one line
    static constexpr float kDotsLine = 10.f; // more, with the dots under the groups
    static constexpr float kNameScale = 0.72f;
    static constexpr float kNameMaxW = 150.f;
    static constexpr float kNamePad = 10.f;
    static constexpr float kNameGap = 2.f;
    static constexpr float kNameH = 20.f;
    static constexpr float kNamesMaxW = 480.f; // clear of the hints either side
    static constexpr float kShoulderW = 26.f;
    static constexpr float kGroupGlide = 0.22f;
};
