#include "HeroCustomizeScreen.hpp"

#include "SettingItemWidgets.hpp"
#include "widgets/ProfileDrawing.hpp"

#include <nxui/core/I18n.hpp>
#include <nxui/core/ImageDecode.hpp>
#include <nxui/core/Renderer.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr float kEdge = 24.f, kPillH = 44.f, kGap = 10.f;
constexpr float kText = 0.88f;           // of the small font
constexpr float kZoomMin = 1.f, kZoomMax = 2.5f;
constexpr float kDead = 0.22f;           // of the sticks
constexpr float kMoveSpeed = 700.f;      // pixels a second, with the stick all the way
constexpr float kNudgeSpeed = 240.f;     // with the D-pad
constexpr float kZoomSpeed = 1.6f;       // a second

const nxui::Color kInk(1.f, 1.f, 1.f, 1.f); // over any picture, on its dark pills

} // namespace

HeroCustomizeScreen::HeroCustomizeScreen(nxui::GpuDevice& gpu, nxui::Renderer& renderer,
                                         nxui::ThreadPool& threadPool)
    : m_gpu(gpu), m_renderer(renderer), m_threadPool(threadPool) {
    setRect({0.f, 0.f, m_canvasW, m_canvasH});
    setVisible(false);
    setFocusable(true);
    setFrameworkTouchEnabled(false);
    setLiquidGlassEnabled(false);
    setBlurEnabled(false);
    setBaseColor({0.f, 0.f, 0.f, 0.f});
    setBorderColor({0.f, 0.f, 0.f, 0.f});

    const auto on = [this](nxui::Button button, std::function<void()> action) {
        addAction(static_cast<std::uint64_t>(button), std::move(action));
    };
    for (const auto button : {nxui::Button::DLeft, nxui::Button::DRight, nxui::Button::DUp, nxui::Button::DDown,
                              nxui::Button::LStickL, nxui::Button::LStickR, nxui::Button::LStickU, nxui::Button::LStickD})
        on(button, []() {}); // they move the picture (handleFrame), not the focus
    for (const auto& [button, does] : {std::pair(nxui::Button::L, Act::Previous), std::pair(nxui::Button::R, Act::Next),
                                       std::pair(nxui::Button::X, Act::Fit), std::pair(nxui::Button::Y, Act::Reset),
                                       std::pair(nxui::Button::A, Act::Save), std::pair(nxui::Button::B, Act::Leave)})
        on(button, [this, does]() { act({{}, does}); });
}

void HeroCustomizeScreen::setCanvasSize(float width, float height) {
    width = std::max(1.f, width);
    height = std::max(1.f, height);
    if (width == m_canvasW && height == m_canvasH) return;
    m_canvasW = width;
    m_canvasH = height;
    setRect({0.f, 0.f, m_canvasW, m_canvasH});
    m_hits.clear();
    m_tiles.clear(); // they were for the other way round
}

void HeroCustomizeScreen::show(std::uint64_t titleId, const std::string& title, std::vector<nxui::Rect> tiles) {
    auto& i18n = nxui::I18n::instance();
    m_slots.clear();
    for (const bool portrait : {false, true}) {
        const auto crop = SteamGridDbManager::heroPresentation(titleId, portrait);
        m_slots.push_back({portrait ? i18n.tr("game.steamgriddb.hero_slot_portrait", "Portrait")
                                    : i18n.tr("game.steamgriddb.hero_slot_landscape", "Landscape"),
                           SteamGridDbManager::heroPath(titleId), portrait ? 9.f / 16.f : 16.f / 9.f, Kind::Hero, crop, crop});
    }
    open(titleId, title, std::move(tiles), upright() ? 1 : 0);
}

void HeroCustomizeScreen::showCovers(std::uint64_t titleId, const std::string& title, Kind kind, Kind square) {
    auto& i18n = nxui::I18n::instance();
    m_slots.clear();
    int at = 0;
    const auto add = [&](Kind each, std::string name, float aspect) {
        if (each == kind) at = static_cast<int>(m_slots.size());
        const auto crop = SteamGridDbManager::coverCrop(titleId, each);
        m_slots.push_back({std::move(name), SteamGridDbManager::wholeCoverPath(titleId, each), aspect, each, crop, crop});
    };
    // In the order of the options.
    if (SteamGridDbManager::hasPoster(titleId)) add(Kind::Poster, i18n.tr("game.steamgriddb.poster", "Tall"), 600.f / 900.f);
    if (SteamGridDbManager::hasGridWide(titleId)) add(Kind::GridWide, i18n.tr("game.steamgriddb.poster_wide", "Wide"), 920.f / 430.f);
    if (SteamGridDbManager::hasSquare(titleId))
        add(square, i18n.tr("game.steamgriddb.square_cover", "Square"), 1.f);
    if (!m_slots.empty()) open(titleId, title, {}, at);
}

void HeroCustomizeScreen::open(std::uint64_t titleId, const std::string& title, std::vector<nxui::Rect> tiles, int at) {
    m_titleId = titleId;
    m_title = title;
    m_tiles = std::move(tiles);
    m_touch = {{}, Act::None};
    m_pinch = 0.f;
    m_hits.clear();
    m_sourcePath.clear();
    goTo(at);
    m_active = true;
    setVisible(true);
}

void HeroCustomizeScreen::hide() {
    m_active = false;
    setVisible(false);
    m_picture.reset();
    m_source = nxui::Texture{};
    m_sourceReady = false;
    m_tiles.clear();
}

void HeroCustomizeScreen::loadSourceTexture() {
    m_sourceReady = false;
    m_source = nxui::Texture{};
    m_sourcePath = m_slots[static_cast<std::size_t>(m_at)].path;
    if (m_titleId == 0) return;
    m_picture = std::make_shared<Picture>();
    m_threadPool.submit([picture = m_picture, path = m_sourcePath]() {
        picture->rgba.reset(nxui::image::decodeFile(path.c_str(), 1280, picture->width, picture->height));
        picture->ready.store(true);
    }, true);
}

// ── What the player does ──

bool HeroCustomizeScreen::changed() const {
    return std::any_of(m_slots.begin(), m_slots.end(), [](const Slot& each) { return each.now != each.saved; });
}

void HeroCustomizeScreen::goTo(int slot) {
    m_at = std::clamp(slot, 0, static_cast<int>(m_slots.size()) - 1);
    if (m_sourcePath != m_slots[static_cast<std::size_t>(m_at)].path) loadSourceTexture();
}

void HeroCustomizeScreen::act(const Hit& hit) {
    switch (hit.act) {
    case Act::Previous: goTo(m_at - 1); break;
    case Act::Next: goTo(m_at + 1); break;
    case Act::Slot: goTo(hit.slot); break;
    case Act::Fit: slot().fill = !slot().fill; break;
    case Act::Reset: slot() = {}; break;
    case Act::Save: saveAndClose(); break;
    case Act::Leave:
        if (changed() && m_askLeaveCb) m_askLeaveCb();
        else close();
        break;
    default: break;
    }
}

void HeroCustomizeScreen::saveAndClose() {
    if (m_titleId != 0 && covers()) {
        for (const Slot& each : m_slots)
            if (each.now != each.saved && m_cropCoverCb) m_cropCoverCb(m_titleId, each.kind, each.now);
    } else if (m_titleId != 0 && changed()) {
        const Presentation landscape = m_slots[0].now, portrait = m_slots[1].now;
        if (landscape == Presentation{} && portrait == Presentation{}) { // as if never cropped
            SteamGridDbManager::clearHeroPresentation(m_titleId);
        } else {
            SteamGridDbManager::saveHeroPresentation(m_titleId, false, landscape);
            SteamGridDbManager::saveHeroPresentation(m_titleId, true, portrait);
        }
        m_threadPool.submit([id = m_titleId]() { SteamGridDbManager::clearHeroDecodeCaches(id); }, true);
        if (m_savedCb) m_savedCb(m_titleId);
    }
    close();
}

void HeroCustomizeScreen::close() {
    hide();
    if (m_closedCb) m_closedCb();
}

void HeroCustomizeScreen::move(float dx, float dy) {
    if (!m_sourceReady) return;
    const nxui::Rect area = frame(), picture = pictureRect();
    // Its place is a fraction of what is left over, that is negative when it is
    // the picture that is larger.
    const auto step = [](float& focus, float pixels, float room) {
        if (std::abs(room) >= 1.f) focus = std::clamp(focus + pixels / room, 0.f, 1.f);
    };
    step(slot().focusX, dx, area.width - picture.width);
    step(slot().focusY, dy, area.height - picture.height);
}

void HeroCustomizeScreen::zoomAt(float y) {
    const nxui::Rect bar = zoomBar();
    slot().setActiveZoom(kZoomMin + (kZoomMax - kZoomMin) * std::clamp((bar.bottom() - y) / bar.height, 0.f, 1.f));
}

void HeroCustomizeScreen::handleFrame(nxui::Input& input) {
    if (!m_active) return;

    // The stick goes to a part of the picture; one with room to spare, that way.
    const auto look = [this](float dx, float dy) {
        const nxui::Rect area = frame(), picture = pictureRect();
        move(picture.width > area.width ? -dx : dx, picture.height > area.height ? -dy : dy);
    };
    const float lx = input.leftStickX(), ly = input.leftStickY();
    if (std::hypot(lx, ly) > kDead) look(lx * kMoveSpeed * m_dt, -ly * kMoveSpeed * m_dt);
    const float nudge = kNudgeSpeed * m_dt;
    look(nudge * static_cast<float>(input.isHeld(nxui::Button::DRight) - input.isHeld(nxui::Button::DLeft)),
         nudge * static_cast<float>(input.isHeld(nxui::Button::DDown) - input.isHeld(nxui::Button::DUp)));
    if (const float ry = input.rightStickY(); std::abs(ry) > kDead)
        slot().setActiveZoom(slot().activeZoom() + ry * kZoomSpeed * m_dt);

    if (input.touchCount() >= 2) {
        const float apart = std::hypot(input.touchPointX(1) - input.touchPointX(0),
                                       input.touchPointY(1) - input.touchPointY(0));
        if (m_pinch > 1.f && apart > 1.f) slot().setActiveZoom(slot().activeZoom() * apart / m_pinch);
        m_pinch = apart;
        m_touch = {{}, Act::None}; // the finger that stays does not move it
        return;
    }
    m_pinch = 0.f;
    const float x = input.touchX(), y = input.touchY();
    if (input.touchDown()) {
        m_touch = hitAt(x, y);
    } else if (m_touch.act == Act::Move && input.isTouching()) {
        move(x - m_touchX, y - m_touchY); // with the finger
    }
    if (m_touch.act == Act::Zoom && input.isTouching()) zoomAt(y);
    m_touchX = x;
    m_touchY = y;
    if (input.touchUp()) {
        const Hit pressed = std::exchange(m_touch, Hit{{}, Act::None});
        if (pressed.act != Act::Move && pressed.act != Act::Zoom && pressed == hitAt(x, y)) act(pressed);
    }
}

HeroCustomizeScreen::Hit HeroCustomizeScreen::hitAt(float x, float y) const {
    for (const Hit& hit : m_hits)
        if (hit.area.contains(x, y)) return hit;
    return {{}, covers() || frame().contains(x, y) ? Act::Move : Act::None};
}

void HeroCustomizeScreen::onUpdate(float dt) {
    if (!m_active) return;
    m_dt = std::min(dt, 0.05f);
    if (m_picture && m_picture->ready.load()) {
        m_sourceReady = m_picture->rgba
            && m_source.loadFromPixels(m_gpu, m_renderer, m_picture->rgba.get(),
                                       m_picture->width, m_picture->height);
        m_picture.reset();
    }
}

// ── How it looks ──

// The whole screen or, for the crop of the other way round, one of that shape. A cover's
// leaves room around it, for the rest of the picture.
nxui::Rect HeroCustomizeScreen::frame() const {
    if (wholeScreen()) return {0.f, 0.f, m_canvasW, m_canvasH};
    if (covers()) {
        constexpr float kPart = 0.62f;
        const float aspect = m_slots[static_cast<std::size_t>(m_at)].aspect;
        const float w = std::min(m_canvasW * kPart, m_canvasH * kPart * aspect), h = w / aspect;
        return {(m_canvasW - w) * 0.5f, (m_canvasH - h) * 0.5f, w, h};
    }
    const float margin = upright() ? 112.f : kEdge + kPillH + 16.f; // clear of the zoom bar, or the pills
    const float aspect = m_slots[static_cast<std::size_t>(m_at)].aspect;
    const float w = std::min(m_canvasW - 2.f * margin, (m_canvasH - 2.f * margin) * aspect), h = w / aspect;
    return {(m_canvasW - w) * 0.5f, (m_canvasH - h) * 0.5f, w, h};
}

nxui::Rect HeroCustomizeScreen::zoomBar() const {
    constexpr float kHeight = 220.f, kWidth = 6.f;
    return {m_canvasW - 72.f, (m_canvasH - kHeight) * 0.5f, kWidth, kHeight};
}

// As SteamGridDbBackdrop and steamgriddb::cropPixels make it.
nxui::Rect HeroCustomizeScreen::pictureRect() const {
    const nxui::Rect area = frame();
    if (!m_source.valid()) return area;
    const auto& now = slot();
    const float scaleX = area.width / m_source.width(), scaleY = area.height / m_source.height();
    const float scale = (now.fill ? std::max(scaleX, scaleY) : std::min(scaleX, scaleY)) * now.activeZoom();
    const float w = m_source.width() * scale, h = m_source.height() * scale;
    return {area.x + (area.width - w) * now.focusX, area.y + (area.height - h) * now.focusY, w, h};
}

void HeroCustomizeScreen::drawPill(nxui::Renderer& ren, const nxui::Rect& pill, bool on, float opacity) const {
    ren.drawRoundedRect(pill, on ? m_theme->cursorNormal.withAlpha(0.95f * opacity)
                                 : nxui::Color(0.f, 0.f, 0.f, 0.58f * opacity), pill.height * 0.5f);
    if (!on) ren.drawRoundedRectOutline(pill, kInk.withAlpha(0.28f * opacity), pill.height * 0.5f, 1.f);
}

// What it is, and the crops it has.
void HeroCustomizeScreen::drawTop(nxui::Renderer& ren) {
    using settings::widgets::drawGlyphText;
    auto& i18n = nxui::I18n::instance();
    constexpr float kSide = 40.f;
    const int count = static_cast<int>(m_slots.size());
    float each = 130.f;
    for (const Slot& slot : m_slots) each = std::max(each, m_smallFont->measure(slot.name).x * kText + 36.f);
    each = std::min(each, (m_canvasW - 2.f * (kEdge + kSide + 4.f)) / static_cast<float>(count));
    const float allOfThem = each * static_cast<float>(count);
    const nxui::Rect tabs{(m_canvasW - allOfThem) * 0.5f, upright() ? kEdge + 64.f : kEdge, allOfThem, kPillH};
    drawPill(ren, tabs, false);
    for (int i = 0; i < count; ++i) {
        const nxui::Rect tab{tabs.x + each * static_cast<float>(i), tabs.y, each, kPillH};
        const bool on = m_at == i;
        if (on) drawPill(ren, tab.shrunk(4.f), true);
        drawGlyphText(ren, tab, nullptr, "", m_smallFont, m_slots[static_cast<std::size_t>(i)].name,
                      on ? switchu::ui::inkOn(m_theme->cursorNormal, 1.f) : kInk, kText, true);
        m_hits.push_back({tab, Act::Slot, i});
    }
    for (const bool next : {false, true}) {
        if (count < 2) break;
        const nxui::Rect side{next ? tabs.right() + 4.f : tabs.x - kSide - 4.f, tabs.y, kSide, kPillH};
        drawGlyphText(ren, side, m_buttonFont, glyph(next ? nxui::Button::R : nxui::Button::L), m_smallFont, "",
                      kInk.withAlpha(m_at == (next ? count - 1 : 0) ? 0.4f : 1.f), 1.1f, true);
        m_hits.push_back({side, next ? Act::Next : Act::Previous});
    }

    // Its name, in what is left beside them.
    const float room = (upright() ? m_canvasW : tabs.x - kSide - 20.f) - 2.f * kEdge;
    const std::string title = settings::widgets::fitTextToWidth(
        m_font, i18n.tr("game.steamgriddb.customize_hero", "Crop"), 0.9f, room);
    const std::string name = settings::widgets::fitTextToWidth(m_smallFont, m_title, 0.8f, room);
    const float width = std::max(m_font->measure(title).x * 0.9f, m_smallFont->measure(name).x * 0.8f);
    ren.drawRoundedRect({kEdge - 12.f, kEdge - 6.f, width + 24.f, 60.f}, nxui::Color(0.f, 0.f, 0.f, 0.45f), 14.f);
    ren.drawText(title, {kEdge, kEdge}, m_font, kInk, 0.9f);
    ren.drawText(name, {kEdge, kEdge + 28.f}, m_smallFont, kInk.withAlpha(0.8f), 0.8f);
}

// The buttons, for the touch screen too: what they do to the picture at the left,
// the way out at the right and the sticks between them.
void HeroCustomizeScreen::drawFoot(nxui::Renderer& ren) {
    using settings::widgets::drawGlyphText;
    auto& i18n = nxui::I18n::instance();
    struct Button { nxui::Button button; Act act; std::string text; float width = 0.f; };
    Button buttons[] = {
        {nxui::Button::X, Act::Fit, slot().fill ? i18n.tr("game.steamgriddb.crop_whole", "Whole")
                                                : i18n.tr("game.steamgriddb.crop_fill", "Fill")},
        {nxui::Button::Y, Act::Reset, i18n.tr("hint.reset", "Reset")},
        {nxui::Button::B, Act::Leave, i18n.tr("hint.back", "Back")},
        {nxui::Button::A, Act::Save, i18n.tr("button.save", "Save")}};
    const Button sticks[] = {{nxui::Button::LStick, Act::None, i18n.tr("hint.pan", "Pan")},
                             {nxui::Button::RStick, Act::None, i18n.tr("hint.zoom", "Zoom")}};
    constexpr float kPad = 16.f, kBetween = 20.f;
    const auto widthOf = [&](const Button& b, float scale) {
        return drawGlyphText(ren, {}, m_buttonFont, glyph(b.button), m_smallFont, b.text, {}, scale, false);
    };
    float words = 0.f;
    for (const auto& b : buttons) words += widthOf(b, 1.f);
    const float sticksWords = widthOf(sticks[0], 1.f) + widthOf(sticks[1], 1.f);
    const bool above = upright(); // the sticks, for want of room beside
    const float room = m_canvasW - 2.f * kEdge - 8.f * kPad - 2.f * kGap - (above ? kBetween : 2.f * kPad + 3.f * kBetween);
    const float scale = std::min(kText, room / (above ? words : words + sticksWords));
    for (auto& b : buttons) b.width = widthOf(b, scale) + 2.f * kPad;

    const float y = m_canvasH - kEdge - kPillH;
    const float right = m_canvasW - kEdge - buttons[3].width;
    const float xs[] = {kEdge, kEdge + buttons[0].width + kGap, right - kGap - buttons[2].width, right};
    for (int i = 0; i < 4; ++i) {
        const auto& b = buttons[i];
        const nxui::Rect pill{xs[i], y, b.width, kPillH};
        const bool save = b.act == Act::Save, can = b.act != Act::Reset || slot() != Presentation{};
        drawPill(ren, pill, save);
        drawGlyphText(ren, pill, m_buttonFont, glyph(b.button), m_smallFont, b.text,
                      (save ? switchu::ui::inkOn(m_theme->cursorNormal, 1.f) : kInk).withAlpha(can ? 1.f : 0.4f), scale, true);
        m_hits.push_back({pill, b.act});
    }
    const float moves = widthOf(sticks[0], scale), zooms = widthOf(sticks[1], scale);
    const float all = moves + kBetween + zooms + 2.f * kPad;
    const float from = xs[1] + buttons[1].width, to = xs[2];
    const nxui::Rect said{above ? (m_canvasW - all) * 0.5f : (from + to - all) * 0.5f, above ? y - kGap - kPillH : y, all, kPillH};
    drawPill(ren, said, false, 0.8f);
    drawGlyphText(ren, {said.x + kPad, said.y, moves, said.height}, m_buttonFont, glyph(sticks[0].button), m_smallFont,
                  sticks[0].text, kInk, scale, true);
    drawGlyphText(ren, {said.right() - kPad - zooms, said.y, zooms, said.height}, m_buttonFont, glyph(sticks[1].button),
                  m_smallFont, sticks[1].text, kInk, scale, true);
}

// Toward where it can still go.
void HeroCustomizeScreen::drawArrows(nxui::Renderer& ren) const {
    const nxui::Rect area = frame(), picture = pictureRect();
    const auto& now = slot();
    const auto arrow = [&](nxui::Vec2 tip, nxui::Vec2 dir) {
        const nxui::Vec2 side{-dir.y, dir.x};
        const auto end = [&](float way) {
            return nxui::Vec2{tip.x - dir.x * 11.f + side.x * 13.f * way, tip.y - dir.y * 11.f + side.y * 13.f * way};
        };
        for (const auto& [color, thick] : {std::pair(nxui::Color(0.f, 0.f, 0.f, 0.5f), 8.f), std::pair(kInk, 4.f)}) {
            ren.drawLine(end(-1.f), tip, color, thick);
            ren.drawLine(tip, end(1.f), color, thick);
        }
    };
    // Clear of the buttons over it.
    const bool whole = wholeScreen();
    const float top = whole ? kEdge + kPillH + (upright() ? 64.f : 0.f) + 18.f : 16.f;
    const float bottom = whole ? kEdge + kPillH + (upright() ? kGap + kPillH : 0.f) + 18.f : 16.f;
    const nxui::Vec2 c = area.center();
    constexpr float kEnd = 0.001f;
    if (std::abs(area.width - picture.width) >= 1.f) {
        if (now.focusX > kEnd) arrow({area.x + 16.f, c.y}, {-1.f, 0.f});
        if (now.focusX < 1.f - kEnd) arrow({area.right() - 16.f, c.y}, {1.f, 0.f});
    }
    if (std::abs(area.height - picture.height) >= 1.f) {
        if (now.focusY > kEnd) arrow({c.x, area.y + top}, {0.f, -1.f});
        if (now.focusY < 1.f - kEnd) arrow({c.x, area.bottom() - bottom}, {0.f, 1.f});
    }
}

void HeroCustomizeScreen::onRender(nxui::Renderer& ren) {
    if (!m_active || !m_theme || !m_font || !m_smallFont) return;
    m_hits.clear();
    const bool whole = wholeScreen();
    const nxui::Rect area = frame();
    ren.drawRect(rect(), whole ? nxui::Color(0.f, 0.f, 0.f, 1.f) : m_theme->panelBase.withAlpha(1.f));
    if (!whole && !covers()) ren.drawRect(area, nxui::Color(0.f, 0.f, 0.f, 1.f));
    if (m_sourceReady && covers()) { // what is left out, darker
        ren.drawTexture(&m_source, pictureRect(), nxui::Color::white());
        const nxui::Color shade = m_theme->panelBase.withAlpha(0.72f);
        ren.drawRect({0.f, 0.f, m_canvasW, area.y}, shade);
        ren.drawRect({0.f, area.bottom(), m_canvasW, m_canvasH - area.bottom()}, shade);
        ren.drawRect({0.f, area.y, area.x, area.height}, shade);
        ren.drawRect({area.right(), area.y, m_canvasW - area.right(), area.height}, shade);
    } else if (m_sourceReady) {
        ren.pushClipRect(area);
        ren.drawTexture(&m_source, pictureRect(), nxui::Color::white());
        ren.popClipRect();
    } else if (!m_picture) {
        settings::widgets::drawGlyphText(ren, area, nullptr, "", m_smallFont, nxui::I18n::instance().tr(
            "game.steamgriddb.hero_missing", "No hero image"), kInk, kText, true);
    }
    if (covers()) ren.drawRoundedRectOutline(area.expanded(3.f), m_theme->cursorNormal, 6.f, 3.f);
    if (whole) { // what HOME has over it
        ren.drawGradientRect(area, nxui::Color(0.f, 0.f, 0.f, 0.04f), nxui::Color(0.f, 0.f, 0.f, 0.46f));
        for (const auto& tile : m_tiles) {
            const float radius = std::min(tile.width, tile.height) * 0.08f;
            ren.drawRoundedRect(tile, kInk.withAlpha(0.16f), radius);
            ren.drawRoundedRectOutline(tile, kInk.withAlpha(0.7f), radius, 1.5f);
        }
        if (m_logo) m_logo(ren, m_titleId, 0.75f);
    }
    if (m_sourceReady) drawArrows(ren);

    const nxui::Rect bar = zoomBar();
    const nxui::Rect back{bar.center().x - 32.f, bar.y - 50.f, 64.f, bar.height + 70.f};
    const float t = (slot().activeZoom() - kZoomMin) / (kZoomMax - kZoomMin), y = bar.bottom() - bar.height * t;
    ren.drawRoundedRect(back, nxui::Color(0.f, 0.f, 0.f, 0.45f), 18.f);
    settings::widgets::drawGlyphText(ren, {back.x, back.y + 6.f, back.width, 30.f}, nullptr, "", m_smallFont,
        std::to_string(static_cast<int>(std::lround(slot().activeZoom() * 100.f))) + "%", kInk, 0.8f, true);
    ren.drawRoundedRect(bar, kInk.withAlpha(0.35f), 3.f);
    ren.drawRoundedRect({bar.x, y, bar.width, bar.bottom() - y}, m_theme->cursorNormal, 3.f);
    ren.drawCircle({bar.center().x, y}, 11.f, kInk);
    m_hits.push_back({back, Act::Zoom});

    drawTop(ren);
    drawFoot(ren);
}
