#include "RowCaption.hpp"
#include "settings/SettingItemWidgets.hpp"

#include <nxui/core/Renderer.hpp>

namespace {
constexpr float kNameScale = 1.2f;
constexpr float kFade = 0.22f;
}

void RowCaption::show(const std::string& name, const std::string& detail) {
    const auto change = [](std::string& text, const std::string& to, nxui::AnimatedFloat& in) {
        if (text == to) return;
        text = to;
        in.setImmediate(0.f);
        in.set(1.f, kFade, nxui::Easing::outCubic);
    };
    change(m_name, name, m_nameIn);
    change(m_detail, detail, m_detailIn);
}

float RowCaption::nameHeight() const {
    return m_nameFont && !m_name.empty() ? m_nameFont->measure(m_name).y * kNameScale : 0.f;
}

void RowCaption::line(nxui::Renderer& ren, const std::string& text, nxui::Font* font, float scale,
                      float y, float alpha) const {
    if (!font || text.empty() || alpha <= 0.f) return;
    const std::string fitted = settings::widgets::fitTextToWidth(font, text, scale, m_rect.width);
    const float free = m_rect.width - font->measure(fitted).x * scale;
    const float x = m_rect.x + (m_side > 0 ? 0.f : m_side < 0 ? free : free * 0.5f);
    // Over the game's own art: an edge of the other tone.
    const bool light = m_color.r + m_color.g + m_color.b > 1.5f;
    const nxui::Color edge = light ? nxui::Color(0.f, 0.f, 0.f, 0.55f * alpha) : nxui::Color(1.f, 1.f, 1.f, 0.45f * alpha);
    ren.drawText(fitted, {x + 1.f, y + 1.5f}, font, edge, scale);
    ren.drawText(fitted, {x, y}, font, m_color.withAlpha(alpha), scale);
}

void RowCaption::onRender(nxui::Renderer& ren) {
    line(ren, m_name, m_nameFont, kNameScale, m_y - nameHeight() - 4.f, m_opacity * m_nameIn.value());
    line(ren, m_detail, m_detailFont, 1.f, m_y + 4.f, m_opacity * m_detailIn.value() * 0.85f);
}
