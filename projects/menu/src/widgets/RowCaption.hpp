#pragma once
// What the row says of the chosen game, beside or over it (core/RowPlace.hpp):
// its name, when no logo says it, and a line under it.

#include <nxui/core/Animation.hpp>
#include <nxui/core/Font.hpp>
#include <nxui/widgets/Widget.hpp>

#include <string>

class RowCaption : public nxui::Widget {
public:
    // Room for the line, under the name or the logo.
    static constexpr float kDetailH = 32.f;

    void setFonts(nxui::Font* name, nxui::Font* detail) { m_nameFont = name; m_detailFont = detail; }
    // `side`: 1 against the left of its rect, -1 the right, 0 in the middle.
    // `y`: where the line is; the name, just over it.
    void place(const nxui::Rect& area, int side, float y) { setRect(area); m_side = side; m_y = y; }
    void show(const std::string& name, const std::string& detail);
    void setTextColor(const nxui::Color& color) { m_color = color; }
    float nameHeight() const;

protected:
    void onRender(nxui::Renderer& ren) override;

private:
    void line(nxui::Renderer& ren, const std::string& text, nxui::Font* font, float scale, float y, float alpha) const;

    nxui::Font* m_nameFont = nullptr;
    nxui::Font* m_detailFont = nullptr;
    std::string m_name, m_detail;
    nxui::Color m_color{1.f, 1.f, 1.f, 1.f};
    nxui::AnimatedFloat m_nameIn{1.f}, m_detailIn{1.f};
    int m_side = 0;
    float m_y = 0.f;
};
