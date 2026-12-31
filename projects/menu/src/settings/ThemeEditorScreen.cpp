#include "ThemeEditorScreen.hpp"

#include "SettingItemWidgets.hpp"
#include "core/OwnTheme.hpp"
#include "core/PadLook.hpp"
#include "core/ThemeBackdrop.hpp"
#include "tabs/TabBuilders.hpp"
#include "widgets/ActionButton.hpp"
#include "widgets/FolderPalette.hpp"
#include "widgets/MaterialIcon.hpp"

#include <nxui/core/I18n.hpp>
#include <nxui/core/ImageDecode.hpp>
#include <nxui/core/Renderer.hpp>
#include <nxui/core/ThreadPool.hpp>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace {

using switchu::folders::colorForIndex;
using switchu::folders::packCustomColor;

std::string tr(const char* key, const char* english) { return nxui::I18n::instance().tr(key, english); }

constexpr float kCardLine = 112.f;
constexpr std::size_t kMaxUndo = 60;
constexpr int kLevels = 10, kUsualLevel = 4; // of speed and size: what each kind usually has

// Backgrounds that go well, from top to bottom (dark; a light theme has them pale).
struct Gradient { const char* key; const char* name; nxui::Color top, bottom; };
const Gradient kGradients[] = {
    {"themeedit.forest", "Forest", {0.043f, 0.184f, 0.169f, 1.f}, {0.078f, 0.341f, 0.294f, 1.f}},
    {"themeedit.night", "Night", {0.063f, 0.078f, 0.180f, 1.f}, {0.149f, 0.188f, 0.392f, 1.f}},
    {"themeedit.wine", "Wine", {0.173f, 0.059f, 0.110f, 1.f}, {0.361f, 0.125f, 0.216f, 1.f}},
    {"themeedit.ocean", "Ocean", {0.043f, 0.153f, 0.251f, 1.f}, {0.110f, 0.353f, 0.502f, 1.f}},
    {"themeedit.sunset", "Sunset", {0.227f, 0.110f, 0.180f, 1.f}, {0.659f, 0.333f, 0.227f, 1.f}},
    {"themeedit.graphite", "Graphite", {0.086f, 0.094f, 0.106f, 1.f}, {0.180f, 0.200f, 0.220f, 1.f}},
};
constexpr int kGradientCount = static_cast<int>(std::size(kGradients));

struct Hsl { float h = 0.f, s = 0.f, l = 0.f; };
Hsl hslOf(const nxui::Color& color) {
    Hsl out;
    color.toHSL(out.h, out.s, out.l);
    return out;
}
Hsl toneOf(const nxui::Color& dark, bool light, bool top) {
    Hsl out = hslOf(dark);
    if (light) {
        out.s *= 0.6f;
        out.l = top ? 0.9f : 0.79f;
    }
    return out;
}

void setOn(TabbedOverlayScreen::SettingItem& toggle, bool on) { // (the one just pressed moves by itself)
    if (toggle.boolVal == on) return;
    toggle.boolVal = on;
    toggle.anim01 = on ? 1.f : 0.f;
}

// The colour of a list that is that one, for the palette to show which; or the colour itself.
int listed(const nxui::Color& color) {
    const int own = packCustomColor(color);
    for (const auto& [value, name] : ColorPalette::withNamed({}))
        if (packCustomColor(colorForIndex(value)) == own) return value;
    return own;
}

void drawFitted(nxui::Renderer& ren, nxui::Font* font, const std::string& text, const nxui::Rect& box, float scale,
                const nxui::Color& color, bool centred = true) {
    if (!font || text.empty()) return;
    const std::string shown = settings::widgets::fitTextToWidth(font, text, scale, box.width);
    const nxui::Vec2 size = font->measure(shown);
    ren.drawText(shown, {centred ? box.center().x - size.x * scale * 0.5f : box.x,
                         box.center().y - size.y * scale * 0.5f}, font, color, scale);
}

} // namespace

ThemeEditorScreen::Decoded::~Decoded() { std::free(rgba); }

ThemeEditorScreen::ThemeEditorScreen()
    : TabbedOverlayScreen(ScreenMode::ThemeShop) { // it looks and moves like Customize
    m_preview.setRect({0.f, 0.f, 1280.f, 720.f});
}

bool ThemeEditorScreen::prepare(Host host, ThemePreset theme, std::string basedOn, std::vector<Picture> pictures,
                                std::vector<Sound> sounds) {
    m_host = std::move(host);
    m_pictures = std::move(pictures);
    m_sounds = std::move(sounds);
    m_saving = false;
    // HOME was pressed in the middle of it: what there was is not lost.
    const bool goesOn = dirty() && m_start.id == theme.id && m_basedOn == basedOn;
    if (!goesOn) {
        m_basedOn = std::move(basedOn);
        m_start = std::move(theme);
        m_draft = m_start;
        m_undo.clear();
    }
    m_lastEdit.clear();
    // What it has may be in no list (its own copy, or of a theme that is gone).
    if (pictureIndex() < 0)
        m_pictures.insert(m_pictures.begin(), {tr("themeedit.picture_own", "This theme's"), m_draft.background.imagePath,
            m_draft.background.imagePortraitPath, m_draft.background.imageFocusX, m_draft.background.imageFocusY,
            m_draft.background.imageCover});
    m_pictures.insert(m_pictures.begin(), {tr("themeedit.picture_none", "None"), {}, {}, 0.5f, 0.5f, true});
    if (std::none_of(m_sounds.begin(), m_sounds.end(), [this](const Sound& s) { return s.preset == m_draft.soundPreset; }))
        m_sounds.push_back({tr("themeedit.sound_other", "Another theme's"), m_draft.soundPreset});
    buildTabs();
    refreshPreview();
    return goesOn;
}

int ThemeEditorScreen::pictureIndex() const {
    const auto it = std::find_if(m_pictures.begin(), m_pictures.end(),
                                 [this](const Picture& p) { return p.path == m_draft.background.imagePath; });
    if (it == m_pictures.end()) return m_draft.background.imagePath.empty() ? 0 : -1;
    return static_cast<int>(it - m_pictures.begin());
}

void ThemeEditorScreen::show() {
    TabbedOverlayScreen::show();
    const auto on = [this](nxui::Button button, std::function<void()> act) {
        addAction(static_cast<std::uint64_t>(button), [this, act = std::move(act)]() {
            if (isFullyVisible() && !m_saving && !m_palette.isOpen() && !dropdownOpen()) act();
        });
    };
    on(nxui::Button::X, [this]() { undo(); });
    on(nxui::Button::Plus, [this]() { save(); });
}

bool ThemeEditorScreen::mayClose() {
    if (m_saving) return false;
    if (!dirty()) return true;
    m_host.askLeave();
    return false;
}

// ---- The theme ----

void ThemeEditorScreen::edit(const std::string& what, const std::function<void(ThemePreset&)>& change) {
    if (m_saving) return syncRows(); // the row as it was
    ThemePreset before = m_draft;
    change(m_draft);
    if (what != m_lastEdit || m_sinceEdit > 1.5f) {
        m_undo.push_back(std::move(before));
        if (m_undo.size() > kMaxUndo) m_undo.erase(m_undo.begin());
    }
    m_lastEdit = what;
    m_sinceEdit = 0.f;
    syncRows();
    refreshPreview();
}

void ThemeEditorScreen::undo() {
    if (m_undo.empty() || m_saving) return;
    m_draft = std::move(m_undo.back());
    m_undo.pop_back();
    m_lastEdit.clear();
    if (m_activateSfxCb) m_activateSfxCb();
    syncRows();
    clampContentIdx();
    scrollToFocused();
    refreshPreview();
    announceCurrentFocus();
}

void ThemeEditorScreen::setName(const std::string& name) {
    if (!name.empty() && name != m_draft.name) edit("name", [&](ThemePreset& t) { t.name = name; });
}

void ThemeEditorScreen::save() {
    if (m_saving) return;
    m_saving = true;
    if (m_activateSfxCb) m_activateSfxCb();
    requestToast(tr("themeedit.saving", "Saving..."), 8.f);
    m_host.save(m_draft);
}

void ThemeEditorScreen::saved(bool ok) {
    m_saving = false;
    if (ok) m_start = m_draft;
    else requestToast(tr("themeedit.save_failed", "It couldn't be saved: check the space left on the SD card."), 4.f);
}

ThemeBackgroundConfig ThemeEditorScreen::usual(Particles kind) {
    ThemeBackgroundConfig b;
    switch (kind) {
        case Particles::None: b.opacity = 0.f; break;
        case Particles::Lights:
            b.shapeSet = ThemeBackgroundShapeSet::Circle;
            b.shapeCount = 40;
            b.sizeMin = 2.5f; b.sizeMax = 6.f; b.speedMin = 2.f; b.speedMax = 9.f;
            b.wobble = 45.f; b.rotationSpeed = 0.f;
            b.twinkle = 0.95f; b.glow = 0.8f;
            break;
        case Particles::Rain:
            b.layout = ThemeBackgroundLayout::Rain;
            b.shapeCount = 120;
            b.sizeMin = 18.f; b.sizeMax = 44.f; b.speedMin = 480.f; b.speedMax = 820.f;
            b.wobble = 35.f; b.opacity = 0.6f;
            break;
        case Particles::Snow:
            b.layout = ThemeBackgroundLayout::Snowfall;
            b.shapeCount = 50;
            b.sizeMin = 6.f; b.sizeMax = 13.f; b.speedMin = 14.f; b.speedMax = 26.f;
            b.wobble = 14.f; b.opacity = 0.95f;
            break;
        default: b.opacity = 0.2f; break;
    }
    return b;
}

ThemeEditorScreen::Particles ThemeEditorScreen::particles() const {
    const ThemeBackgroundConfig& b = m_draft.background;
    if (b.opacity <= 0.001f) return Particles::None;
    if (b.layout == ThemeBackgroundLayout::Rain) return Particles::Rain;
    if (b.layout == ThemeBackgroundLayout::Snowfall) return Particles::Snow;
    return b.layout == ThemeBackgroundLayout::Floating && b.shapeSet == ThemeBackgroundShapeSet::Circle && b.glow > 0.f
        ? Particles::Lights : Particles::Shapes;
}

void ThemeEditorScreen::setParticles(ThemeBackgroundConfig& background, Particles kind) {
    ThemeBackgroundConfig b = usual(kind);
    b.imagePath = background.imagePath;
    b.imagePortraitPath = background.imagePortraitPath;
    b.imageOpacity = background.imageOpacity;
    b.imageCover = background.imageCover;
    b.imageFocusX = background.imageFocusX;
    b.imageFocusY = background.imageFocusY;
    background = std::move(b);
}

// ---- Its rows ----

void ThemeEditorScreen::addRow(Tab& tab, int tabIndex, SettingItem item, std::function<void(SettingItem&)> sync) {
    if (sync) m_rows.push_back({tabIndex, tab.items.size(), std::move(sync)});
    tab.items.push_back(std::move(item));
}

void ThemeEditorScreen::syncRows() {
    for (const Row& row : m_rows) row.sync(m_tabs[static_cast<std::size_t>(row.tab)].items[row.item]);
}

void ThemeEditorScreen::buildTabs() {
    m_rows.clear();
    m_tabs.clear();
    m_tabs.push_back(colorsTab());
    m_tabs.push_back(backgroundTab());
    m_tabs.push_back(particlesTab());
    m_tabs.push_back(nameTab());
    syncRows();
}

void ThemeEditorScreen::addColor(Tab& tab, int tabIndex, std::string label, std::string title, std::string description,
                                 float ThemeColorSet::*h, float ThemeColorSet::*s, float ThemeColorSet::*l,
                                 std::function<std::string()> note) {
    const auto color = [this, h, s, l]() {
        const ThemeColorSet& c = m_draft.colors;
        return nxui::Color::fromHSL(c.*h, c.*s, c.*l, 1.f);
    };
    SettingItem it;
    it.type = ItemType::Action;
    it.label = label;
    it.description = std::move(description);
    it.swatch = color;
    it.onChange = [this, h, s, l, title, color](SettingItem&) {
        ColorPalette::Request ask;
        ask.title = title;
        ask.value = listed(color());
        ask.set = [this, h, s, l, title](int value) {
            const Hsl to = hslOf(colorForIndex(value));
            edit(title, [&](ThemePreset& t) {
                t.colors.*h = to.h;
                t.colors.*s = to.s;
                t.colors.*l = to.l;
                if (h == &ThemeColorSet::cursorH) { // one colour for both: the cursor, and what is on
                    t.colors.accentH = to.h;
                    t.colors.accentS = to.s;
                    t.colors.accentL = to.l;
                }
            });
        };
        ask.preview = [this](nxui::Renderer& ren, const nxui::Rect& area, const nxui::Theme&, float opacity) {
            const float width = std::min(area.width, area.height * 16.f / 9.f), height = width * 9.f / 16.f;
            drawPreview(ren, {area.center().x - width * 0.5f, area.center().y - height * 0.5f, width, height}, opacity);
        };
        openPalette(std::move(ask));
    };
    addRow(tab, tabIndex, std::move(it), [color, note = std::move(note)](SettingItem& self) {
        if (note) self.description = note();
        self.buttonLabel = ColorPalette::nameOf({}, listed(color()));
    });
}

void ThemeEditorScreen::addSlider(Tab& tab, int tabIndex, std::string label, int steps, std::function<float()> get,
                                  std::function<void(float)> set, std::function<std::string()> text,
                                  std::function<bool()> shown) {
    SettingItem it;
    it.type = ItemType::Slider;
    it.label = std::move(label);
    it.sliderSteps = steps;
    it.onChange = [set = std::move(set)](SettingItem& self) { set(self.floatVal); };
    addRow(tab, tabIndex, std::move(it), [get = std::move(get), text = std::move(text), shown = std::move(shown)](SettingItem& self) {
        self.hidden = !shown();
        const float to = std::clamp(get(), 0.f, 1.f);
        if (std::fabs(self.floatVal - to) > 0.001f) self.floatVal = self.anim01 = to;
        if (text) self.infoText = text();
    });
}

ThemeEditorScreen::Tab ThemeEditorScreen::colorsTab() {
    Tab tab;
    tab.name = tr("themeedit.colors", "Colors");
    tab.glyph = static_cast<TabGlyph>(0xE40A); // palette
    settings::tabs::addSection(tab, tr("themeedit.menu", "The menu"));
    using C = ThemeColorSet;
    addColor(tab, 0, tr("themeedit.main", "Main color"), tr("themeedit.main", "Main color"), tr("themeedit.main_desc", "The cursor and what is on."),
             &C::cursorH, &C::cursorS, &C::cursorL);
    const std::string menus = tr("themeedit.menus", "Menu color");
    addColor(tab, 0, menus, menus, tr("themeedit.menus_desc", "Windows and boxes. It is adjusted if the text couldn't be read."),
             &C::panelH, &C::panelS, &C::panelL);
    SettingItem light;
    light.type = ItemType::Toggle;
    light.label = tr("themeedit.light", "Light theme");
    light.description = tr("themeedit.light_desc", "Light windows and dark text.");
    light.onChange = [this](SettingItem& self) {
        const bool on = self.boolVal;
        edit("mode", [on](ThemePreset& t) {
            t.mode = on ? nxui::ThemeMode::Light : nxui::ThemeMode::Dark;
            // The text has to be read on it: a dark background turns as light, and back.
            for (float* l : {&t.colors.bgL, &t.colors.bgAccL, &t.colors.panelL})
                if ((*l < 0.5f) == on) *l = 1.f - *l;
        });
    };
    addRow(tab, 0, std::move(light), [this](SettingItem& self) {
        setOn(self, m_draft.mode == nxui::ThemeMode::Light);
    });
    const std::string background = tr("themeedit.background", "Background"), particles = tr("themeedit.particles", "Particles");
    const std::string top = tr("themeedit.top", "Top"), bottom = tr("themeedit.bottom", "Bottom"), color = tr("palette.color", "Color");
    settings::tabs::addSection(tab, background);
    const auto covered = [this]() {
        const ThemeBackgroundConfig& b = m_draft.background; // under a picture with no gap
        return b.imagePath.empty() || !b.imageCover || b.imageOpacity < 0.995f ? std::string()
            : tr("themeedit.covered", "Not seen with the picture's strength at 100%.");
    };
    addColor(tab, 0, top, background + " · " + top, {}, &C::bgH, &C::bgS, &C::bgL, covered);
    addColor(tab, 0, bottom, background + " · " + bottom, {}, &C::bgAccH, &C::bgAccS, &C::bgAccL, covered);
    settings::tabs::addSection(tab, particles);
    addColor(tab, 0, color, particles, {}, &C::shapeH, &C::shapeS, &C::shapeL);
    return tab;
}

ThemeEditorScreen::Tab ThemeEditorScreen::backgroundTab() {
    Tab tab;
    tab.name = tr("themeedit.background", "Background");
    tab.glyph = static_cast<TabGlyph>(0xE3F4); // image
    SettingItem which;
    which.type = ItemType::Selector;
    which.label = tr("themeedit.picture", "Picture");
    which.description = tr("themeedit.picture_desc", "Of your themes, or yours: put them on the SD card in config/SwitchU/wallpapers.");
    for (const auto& picture : m_pictures) which.options.push_back(picture.name);
    which.onChange = [this](SettingItem& self) {
        const Picture& p = m_pictures[static_cast<std::size_t>(std::clamp(self.intVal, 0, static_cast<int>(m_pictures.size()) - 1))];
        if (p.path == m_draft.background.imagePath) return;
        edit("picture", [&p](ThemePreset& t) {
            ThemeBackgroundConfig& b = t.background;
            b.imagePath = p.path;
            b.imagePortraitPath = p.portrait;
            b.imageFocusX = p.focusX;
            b.imageFocusY = p.focusY;
            b.imageCover = p.cover;
            if (b.imageOpacity <= 0.05f) b.imageOpacity = 1.f;
        });
    };
    addRow(tab, 1, std::move(which), [this](SettingItem& self) { self.intVal = std::max(0, pictureIndex()); });
    const auto pictured = [this]() { return !m_draft.background.imagePath.empty(); };
    addSlider(tab, 1, tr("themeedit.strength", "Strength"), 20, [this]() { return m_draft.background.imageOpacity; },
              [this](float v) { edit("strength", [v](ThemePreset& t) { t.background.imageOpacity = std::max(0.05f, v); }); }, {}, pictured);
    SettingItem fill;
    fill.type = ItemType::Toggle;
    fill.label = tr("themeedit.fill", "Fill the screen");
    fill.description = tr("themeedit.fill_desc", "Off, the whole picture is seen.");
    fill.onChange = [this](SettingItem& self) {
        const bool on = self.boolVal;
        edit("fill", [on](ThemePreset& t) { t.background.imageCover = on; });
    };
    addRow(tab, 1, std::move(fill), [this, pictured](SettingItem& self) {
        self.hidden = !pictured();
        setOn(self, m_draft.background.imageCover);
    });

    settings::tabs::addSection(tab, tr("themeedit.tones", "Colors behind it"));
    SettingItem tones;
    tones.type = ItemType::Toggle;
    tones.label = tr("themeedit.ready", "Ready to use");
    tones.description = tr("themeedit.ready_desc", "Seen through the picture, or alone without one.");
    for (const auto& gradient : kGradients) tones.options.push_back(tr(gradient.key, gradient.name));
    tones.checkGlyphs.resize(kGradientCount);
    tones.checkColumns = 3;
    tones.extraHeight = kCardLine * 2.f;
    const auto toneAt = [this](int index, bool top) {
        const Gradient& g = kGradients[index];
        return toneOf(top ? g.top : g.bottom, m_draft.mode == nxui::ThemeMode::Light, top);
    };
    tones.drawCard = [toneAt](nxui::Renderer& ren, const nxui::Rect& area, int index, bool, const nxui::Theme&, float opacity) {
        const Hsl top = toneAt(index, true), bottom = toneAt(index, false);
        ren.drawRoundedGradient(area, nxui::Color::fromHSL(top.h, top.s, top.l, opacity),
                                nxui::Color::fromHSL(bottom.h, bottom.s, bottom.l, opacity), 8.f);
    };
    tones.onChange = [this, toneAt](SettingItem& self) {
        const int index = std::countr_zero(static_cast<unsigned>(self.intVal));
        if (index >= kGradientCount) return;
        const Hsl top = toneAt(index, true), bottom = toneAt(index, false);
        edit("tones", [&](ThemePreset& t) {
            ThemeColorSet& c = t.colors;
            c.bgH = top.h; c.bgS = top.s; c.bgL = top.l;
            c.bgAccH = bottom.h; c.bgAccS = bottom.s; c.bgAccL = bottom.l;
        });
    };
    addRow(tab, 1, std::move(tones), [this, toneAt](SettingItem& self) {
        self.intVal = 0;
        const ThemeColorSet& c = m_draft.colors;
        const auto same = [](float h, float s, float l, const Hsl& to) {
            return std::fabs(h - to.h) + std::fabs(s - to.s) + std::fabs(l - to.l) < 0.01f;
        };
        for (int i = 0; i < kGradientCount; ++i)
            if (same(c.bgH, c.bgS, c.bgL, toneAt(i, true)) && same(c.bgAccH, c.bgAccS, c.bgAccL, toneAt(i, false)))
                self.intVal = 1 << i;
    });
    return tab;
}

ThemeEditorScreen::Tab ThemeEditorScreen::particlesTab() {
    Tab tab;
    tab.name = tr("themeedit.particles", "Particles");
    tab.glyph = static_cast<TabGlyph>(0xE3A5); // grain
    static constexpr std::uint32_t kGlyphs[] = {0xE14B, 0xE65F, 0xE798, 0xEB3B, 0xE574}; // block, sparkles, drop, flake, shapes
    SettingItem kinds;
    kinds.type = ItemType::Toggle;
    kinds.label = tr("themeedit.kind", "What moves behind");
    kinds.options = {tr("themeedit.none", "Nothing"), tr("themeedit.lights", "Lights"), tr("themeedit.rain", "Rain"),
                     tr("themeedit.snow", "Snow"), tr("themeedit.shapes", "Shapes")};
    kinds.checkGlyphs.resize(static_cast<std::size_t>(Particles::Count));
    kinds.checkColumns = 3;
    kinds.extraHeight = kCardLine * 2.f;
    kinds.drawCard = [this](nxui::Renderer& ren, const nxui::Rect& area, int index, bool on, const nxui::Theme& theme, float opacity) {
        switchu::material::drawCentered(ren, m_iconFont, kGlyphs[index], area.center(),
                                        (on ? theme.cursorNormal : theme.textSecondary).withAlpha(opacity), 34.f);
    };
    kinds.onChange = [this](SettingItem& self) {
        const int index = std::countr_zero(static_cast<unsigned>(self.intVal));
        if (index >= static_cast<int>(Particles::Count) || index == static_cast<int>(particles())) return;
        edit("kind", [index](ThemePreset& t) { setParticles(t.background, static_cast<Particles>(index)); });
    };
    addRow(tab, 2, std::move(kinds), [this](SettingItem& self) { self.intVal = 1 << static_cast<int>(particles()); });

    const auto some = [this]() { return particles() != Particles::None; };
    const auto shapes = [this]() { return particles() == Particles::Shapes; };
    const auto inGrid = [this]() { return m_draft.background.layout == ThemeBackgroundLayout::Grid; };
    SettingItem shape;
    shape.type = ItemType::Selector;
    shape.label = tr("themeedit.shape", "Shape");
    shape.options = {tr("themeedit.mixed", "Mixed"), tr("themeedit.circles", "Circles"), tr("themeedit.triangles", "Triangles"),
                     tr("themeedit.squares", "Squares"), tr("themeedit.diamonds", "Diamonds"), tr("themeedit.hexagons", "Hexagons")};
    shape.onChange = [this](SettingItem& self) {
        const auto to = static_cast<ThemeBackgroundShapeSet>(std::clamp(self.intVal, 0, 5));
        edit("shape", [to](ThemePreset& t) {
            t.background.shapeSet = to;
            t.background.glow = 0.f; // (circles that glow are the lights)
        });
    };
    addRow(tab, 2, std::move(shape), [this, shapes](SettingItem& self) {
        self.hidden = !shapes();
        self.intVal = static_cast<int>(m_draft.background.shapeSet);
    });
    SettingItem grid;
    grid.type = ItemType::Toggle;
    grid.label = tr("themeedit.grid", "In rows");
    grid.onChange = [this](SettingItem& self) {
        const auto to = self.boolVal ? ThemeBackgroundLayout::Grid : ThemeBackgroundLayout::Floating;
        edit("grid", [to](ThemePreset& t) { t.background.layout = to; });
    };
    addRow(tab, 2, std::move(grid), [this, shapes, inGrid](SettingItem& self) {
        self.hidden = !shapes();
        setOn(self, inGrid());
    });

    // Many more drops than shapes fit in a frame.
    const auto most = [this]() {
        const Particles kind = particles();
        return kind == Particles::Rain || kind == Particles::Snow ? 160 : 80;
    };
    addSlider(tab, 2, tr("themeedit.amount", "Amount"), 16,
              [this, most]() { return static_cast<float>(m_draft.background.shapeCount) / static_cast<float>(most()); },
              [this, most](float v) {
                  const int count = std::max(1, static_cast<int>(std::lround(v * static_cast<float>(most()))));
                  edit("amount", [count](ThemePreset& t) { t.background.shapeCount = count; });
              },
              [this]() { return std::to_string(m_draft.background.shapeCount); },
              [some, inGrid]() { return some() && !inGrid(); });

    // From 1 to 10 of what that kind usually has; what one theme has between its least and its most stays.
    using B = ThemeBackgroundConfig;
    const auto level = [this](float B::*max) {
        const float normal = usual(particles()).*max;
        if (normal <= 0.f) return 1; // (that kind has none: not shown)
        return std::clamp(static_cast<int>(std::lround(m_draft.background.*max / normal * kUsualLevel)), 1, kLevels);
    };
    const auto addLevel = [&](const char* what, std::string label, float B::*min, float B::*max, std::function<bool()> shown) {
        addSlider(tab, 2, std::move(label), kLevels - 1,
                  [level, max]() { return static_cast<float>(level(max) - 1) / (kLevels - 1); },
                  [this, what, min, max](float v) {
                      const B normal = usual(particles());
                      const float to = (1.f + std::round(v * (kLevels - 1))) / kUsualLevel;
                      edit(what, [&](ThemePreset& t) {
                          B& b = t.background;
                          const float most = normal.*max * to;
                          if (min != max) b.*min = b.*max > 0.01f ? b.*min / b.*max * most : normal.*min * to;
                          b.*max = most;
                      });
                  },
                  [level, max]() { return std::to_string(level(max)); }, std::move(shown));
    };
    addLevel("speed", tr("themeedit.speed", "Speed"), &B::speedMin, &B::speedMax, [some, inGrid]() { return some() && !inGrid(); });
    addLevel("spin", tr("themeedit.spin", "Turning"), &B::rotationSpeed, &B::rotationSpeed, inGrid);
    addLevel("size", tr("themeedit.size", "Size"), &B::sizeMin, &B::sizeMax, some);
    addSlider(tab, 2, tr("themeedit.strength", "Strength"), 20, [this]() { return m_draft.background.opacity; },
              [this](float v) { edit("opacity", [v](ThemePreset& t) { t.background.opacity = std::max(0.05f, v); }); }, {}, some);
    addSlider(tab, 2, tr("themeedit.twinkle", "Twinkling"), 20, [this]() { return m_draft.background.twinkle; },
              [this](float v) { edit("twinkle", [v](ThemePreset& t) { t.background.twinkle = v; }); }, {},
              [this, shapes]() { return shapes() || particles() == Particles::Lights; });
    return tab;
}

ThemeEditorScreen::Tab ThemeEditorScreen::nameTab() {
    Tab tab;
    tab.name = tr("themeedit.name_sound", "Name and sound");
    tab.glyph = static_cast<TabGlyph>(0xE3C9); // pencil
    SettingItem name;
    name.type = ItemType::Action;
    name.label = tr("themeedit.name", "Name");
    name.buttonLabel = tr("button.rename", "Rename");
    name.onChange = [this](SettingItem&) { m_host.rename(); };
    addRow(tab, 3, std::move(name), [this](SettingItem& self) { self.description = m_draft.name; });
    SettingItem sound;
    sound.type = ItemType::Selector;
    sound.label = tr("themeedit.sound", "Music and sounds");
    sound.description = tr("themeedit.sound_desc", "They come on when it is applied, if themes can replace your playlist.");
    for (const auto& option : m_sounds) sound.options.push_back(option.name);
    sound.onChange = [this](SettingItem& self) {
        const std::string to = m_sounds[static_cast<std::size_t>(std::clamp(self.intVal, 0, static_cast<int>(m_sounds.size()) - 1))].preset;
        if (to != m_draft.soundPreset) edit("sound", [&to](ThemePreset& t) { t.soundPreset = to; });
    };
    addRow(tab, 3, std::move(sound), [this](SettingItem& self) {
        for (std::size_t i = 0; i < m_sounds.size(); ++i)
            if (m_sounds[i].preset == m_draft.soundPreset) self.intVal = static_cast<int>(i);
    });
    return tab;
}

// ---- HOME, beside them ----

void ThemeEditorScreen::refreshPreview() {
    m_look = m_draft.toTheme();
    m_preview.setAccentColor(m_look.backgroundAccent);
    m_preview.setSecondaryColor(m_look.background);
    m_preview.setShapeColor(m_look.shapeColor);
    // (its particles are made again: only when they are others, not at each step of a colour)
    const WaraWaraBackground::Config to = themeBackdropConfig(m_draft.background);
    if (!(to == m_preview.config())) m_preview.setConfig(to);
    wantPicture();
}

void ThemeEditorScreen::wantPicture() {
    const std::string& path = m_draft.background.imagePath;
    if (path == m_shownPicture || m_decode.valid() || !m_host.pool) return;
    if (path.empty()) {
        m_preview.clearImage();
        m_shownPicture.clear();
        return;
    }
    m_decoding = std::make_shared<Decoded>();
    m_decoding->path = path;
    m_decode = m_host.pool->submit([to = m_decoding]() {
        to->rgba = nxui::image::decodeFile(to->path.c_str(), 640, to->width, to->height);
    });
}

void ThemeEditorScreen::onContentUpdate(float dt) {
    TabbedOverlayScreen::onContentUpdate(dt);
    m_sinceEdit += dt;
    if (m_decode.valid() && m_decode.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        m_decode.get();
        m_shownPicture = m_decoding->path;
        if (!m_decoding->rgba || !m_preview.loadImagePixels(*m_host.gpu, *m_host.ren, m_decoding->rgba, m_decoding->width, m_decoding->height))
            m_preview.clearImage();
        m_decoding.reset();
        wantPicture(); // it may be another one by now
    }
    if (!m_active) { // closed: its picture goes
        m_preview.clearImage();
        m_shownPicture.clear();
        return;
    }
    m_preview.update(dt);
}

float ThemeEditorScreen::overlayHeaderHeight() const {
    return useTopTabRail() ? kPreviewW * 9.f / 16.f + 44.f + kButtonH + 24.f : 0.f; // upright, over them
}

ThemeEditorScreen::Side ThemeEditorScreen::side(const nxui::Rect& panel) const {
    const float height = kPreviewW * 9.f / 16.f;
    Side out;
    out.preview = {useTopTabRail() ? panel.center().x - kPreviewW * 0.5f : panel.right() - kInnerPad - kPreviewW,
                   panel.y + kInnerPad, kPreviewW, height};
    out.title = {out.preview.x, out.preview.bottom() + 6.f, kPreviewW, useTopTabRail() ? 32.f : 62.f};
    const float half = (kPreviewW - 12.f) * 0.5f;
    out.undo = {out.preview.x, out.title.bottom() + 6.f, half, kButtonH};
    out.save = {out.preview.right() - half, out.undo.y, half, kButtonH};
    return out;
}

void ThemeEditorScreen::drawPreview(nxui::Renderer& ren, const nxui::Rect& at, float opacity) const {
    ren.pushClipRect(at);
    m_preview.renderInto(ren, at, opacity);
    const float k = at.width / 1280.f;
    const auto place = [&](float x, float y, float w, float h) {
        return nxui::Rect{at.x + x * k, at.y + y * k, w * k, h * k};
    };
    const nxui::Color panel = m_look.panelBase.withAlpha(m_look.panelBase.a * opacity);
    const auto tile = [&](float x, float side, bool here) {
        const nxui::Rect r = place(x - side * 0.5f, 350.f - side * 0.5f, side, side);
        ren.drawRoundedRect(r, nxui::Color::lerp(m_look.panelBase, m_look.textSecondary, 0.28f).withAlpha(0.95f * opacity), 24.f * k);
        if (here) ren.drawRoundedRectOutline(r.expanded(13.f * k), m_look.cursorNormal.withAlpha(opacity), 36.f * k, std::max(2.5f, 9.f * k));
    };
    tile(245.f, 210.f, false);
    tile(1035.f, 210.f, false);
    tile(640.f, 260.f, true);
    const nxui::Rect clock = place(530.f, 30.f, 220.f, 72.f), title = place(450.f, 590.f, 380.f, 80.f);
    ren.drawRoundedRect(clock, panel, clock.height * 0.5f);
    ren.drawRoundedRect(title, panel, title.height * 0.5f);
    const float ink = 50.f * k / 18.f; // of an 18 px font
    drawFitted(ren, m_smallFont, "12:30", clock, ink, m_look.textPrimary.withAlpha(opacity));
    drawFitted(ren, m_smallFont, tr("themeedit.game", "My game"), title.shrunk(6.f * k), ink, m_look.cursorNormal.withAlpha(opacity));
    ren.popClipRect();
    if (m_theme) ren.drawRoundedRectOutline(at, m_theme->panelBorder.withAlpha(0.6f * opacity), 6.f, 1.5f);
}

void ThemeEditorScreen::drawButton(nxui::Renderer& ren, const nxui::Rect& at, std::uint32_t glyph, const std::string& text,
                                   bool on, float opacity) const {
    constexpr float kGlyph = 1.f, kText = 0.9f, kGap = 10.f;
    const float ink = opacity * (on ? 1.f : 0.45f);
    ActionButton::drawChrome(ren, at, 12.f, m_theme, ink, 0.f, 1.f, false);
    if (!m_smallFont || !m_host.buttons) return;
    const std::string sign = switchu::material::utf8(switchu::pads::glyph(glyph));
    const nxui::Vec2 signSize = m_host.buttons->measure(sign) * kGlyph;
    const std::string shown = settings::widgets::fitTextToWidth(m_smallFont, text, kText, at.width - 24.f - signSize.x - kGap);
    const nxui::Vec2 textSize = m_smallFont->measure(shown) * kText;
    const float x = at.center().x - (signSize.x + kGap + textSize.x) * 0.5f;
    const nxui::Color color = m_theme->textPrimary.withAlpha(ink);
    ren.drawText(sign, {x, at.center().y - signSize.y * 0.5f}, m_host.buttons, color, kGlyph);
    ren.drawText(shown, {x + signSize.x + kGap, at.center().y - textSize.y * 0.5f}, m_smallFont, color, kText);
}

void ThemeEditorScreen::drawOverlayHeader(nxui::Renderer& ren, const nxui::Rect& panel, float opacity) {
    if (!m_theme || !m_font) return;
    const Side at = side(panel);
    drawPreview(ren, at.preview, opacity);
    const bool upright = useTopTabRail();
    const std::string from = m_basedOn.empty() ? std::string()
        : nxui::I18n::instance().tr("themeedit.based", "From {0}");
    std::string based = from;
    if (const auto hole = based.find("{0}"); hole != std::string::npos) based.replace(hole, 3, m_basedOn);
    drawFitted(ren, m_font, upright && !based.empty() ? m_draft.name + " · " + based : m_draft.name,
               {at.title.x, at.title.y, at.title.width, 32.f}, 0.94f, m_theme->textPrimary.withAlpha(opacity));
    if (!upright)
        drawFitted(ren, m_smallFont, based, {at.title.x, at.title.y + 32.f, at.title.width, 26.f}, 0.82f, m_theme->textSecondary.withAlpha(opacity));
    drawButton(ren, at.undo, 0xE0E2, tr("themeedit.undo", "Undo"), !m_undo.empty() && !m_saving, opacity);
    drawButton(ren, at.save, 0xE0F1, tr("button.save", "Save"), !m_saving, opacity);
}

void ThemeEditorScreen::handleTouch(nxui::Input& input) {
    if (isFullyVisible() && !m_saving && !m_palette.isOpen() && !dropdownOpen()) {
        const Side at = side(panelRect());
        const nxui::Vec2 finger{input.touchX(), input.touchY()};
        const bool here = at.undo.contains(finger.x, finger.y) || at.save.contains(finger.x, finger.y);
        if (input.touchDown() && here) m_touchDown = true;
        if (m_touchDown) {
            if (!input.touchUp()) return;
            m_touchDown = false;
            if (at.undo.contains(finger.x, finger.y)) undo();
            else if (at.save.contains(finger.x, finger.y)) save();
            return;
        }
    }
    TabbedOverlayScreen::handleTouch(input);
}
