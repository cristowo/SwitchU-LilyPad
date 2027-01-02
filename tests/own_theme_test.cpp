// The theme editor: what it saves is read back the same, needs no other theme, and a
// second save leaves nothing behind.
#undef NDEBUG
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "core/OwnTheme.hpp"

#include <nxui/core/ImageDecode.hpp>
#include <nxui/third_party/stb/stb_image_write.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;
namespace own = switchu::own_theme;

bool writeFileSwapped(const char* path, const char*, const std::string& text) { // Config.cpp's
    return static_cast<bool>(std::ofstream(path, std::ios::trunc) << text);
}

static void picture(const std::string& path, int tone) {
    std::vector<unsigned char> px(64 * 36 * 3);
    for (std::size_t i = 0; i < px.size(); ++i) px[i] = static_cast<unsigned char>(i % 3 == 1 ? 60 + i / 3 % 64 * 2 : tone);
    assert(stbi_write_png(path.c_str(), 64, 36, 3, px.data(), 64 * 3));
}

static std::size_t files(const std::string& folder) {
    return static_cast<std::size_t>(std::distance(fs::directory_iterator(folder), fs::directory_iterator{}));
}

int main(int argc, char** argv) {
    const fs::path home = fs::temp_directory_path() / ("own_theme_" + std::to_string(std::rand()) + std::to_string(::time(nullptr)));
    fs::create_directories(home);
    fs::current_path(home); // "sdmc:/..." is a folder here
    fs::create_directories(own::kPicturesDir);
    const std::string from = std::string(own::kPicturesDir) + "/one.png", other = std::string(own::kPicturesDir) + "/two.png";
    picture(from, 20);
    picture(other, 200);
    {   // Read from a file as stb does, and shrunk; a broken or missing one is not a picture.
        int w = 0, h = 0, sw = 0, sh = 0, ch = 0;
        std::uint8_t* const mine = nxui::image::decodeFile(from.c_str(), 0, w, h);
        std::uint8_t* const theirs = stbi_load(from.c_str(), &sw, &sh, &ch, 4);
        assert(mine && theirs && w == sw && h == sh && std::equal(mine, mine + w * h * 4, theirs));
        std::free(mine);
        std::free(theirs);
        std::uint8_t* const small = nxui::image::decodeFile(from.c_str(), 32, w, h);
        assert(small && w == 32 && h == 18);
        std::free(small);
        std::ofstream("broken.png") << "not a picture";
        assert(!nxui::image::decodeFile("broken.png", 0, w, h) && w == 0 && h == 0);
        assert(!nxui::image::decodeFile("nothing.png", 0, w, h) && !nxui::image::decodeFile(nullptr, 0, w, h));
    }

    assert(own::slug("  Mi Niño: ¡Él!  ") == "mi-nino-el" && own::slug("日本") == "theme");
    assert(own::freeName("A", [](const std::string& n) { return n == "A" || n == "A 2"; }) == "A 3");

    ThemePreset theme;
    theme.name = "Noche \"azul\"";
    theme.mode = nxui::ThemeMode::Light;
    theme.colors = {0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.12f, 0.22f, 0.32f, 0.42f, 0.52f, 0.62f, 0.13f, 0.23f, 0.33f, 0.14f, 0.24f, 0.84f};
    auto& b = theme.background;
    b.imagePath = from;
    b.imageOpacity = 0.75f;
    b.imageFocusX = 0.25f;
    b.layout = ThemeBackgroundLayout::Snowfall;
    b.shapeSet = ThemeBackgroundShapeSet::Hexagon;
    b.symmetry = ThemeBackgroundSymmetry::MirrorY;
    b.shapeCount = 45;
    b.sizeMin = 2.5f; b.sizeMax = 13.f;
    b.speedMin = 14.f; b.speedMax = 26.f;
    b.opacity = 0.95f; b.twinkle = 0.4f; b.glow = 0.8f;
    b.fixedOrientation = true; b.orientationDegrees = 45.f;
    theme.icons.packId = "lilypad";
    theme.soundPreset = "package:some-theme";

    assert(own::save(theme, kShopThemesDir));
    assert(theme.own && theme.id == "package:mine-noche-azul" && files(theme.installPath) == 3);
    const auto read = [&]() {
        const auto all = ThemePreset::loadInstalledPackages();
        const auto it = std::find_if(all.begin(), all.end(), [&](const ThemePreset& p) { return p.id == theme.id; });
        assert(it != all.end());
        return *it;
    };
    ThemePreset back = read();
    assert(back.toJson() == theme.toJson() && back.own && back.source == ThemePresetSource::InstalledPackage);
    assert(back.name == theme.name && back.soundPreset == "package:some-theme" && back.icons.packId == "lilypad");
    assert(back.background.layout == b.layout && back.background.symmetry == b.symmetry && back.mode == theme.mode);
    assert(std::fabs(back.colors.cursorL - 0.3f) < 1e-3f && std::fabs(back.background.sizeMin - 2.5f) < 1e-3f);
    assert(back.background.imagePath.find('/') == std::string::npos);

    // The menus' colour is its own: the background's does not move it, and it is always readable.
    assert(std::fabs(back.colors.panelL - 0.84f) < 1e-3f);
    const auto near = [](const nxui::Color& a, const nxui::Color& c) {
        return std::fabs(a.r - c.r) + std::fabs(a.g - c.g) + std::fabs(a.b - c.b) < 0.01f;
    };
    ThemePreset tones = back;
    tones.colors.bgH = 0.8f;
    assert(near(tones.toTheme().panelBase, back.toTheme().panelBase) && !near(tones.toTheme().background, back.toTheme().background));
    assert(near(back.toTheme().panelBase, nxui::Color::fromHSL(0.14f, 0.24f, 0.84f, 1.f)));
    tones.colors.panelL = 0.02f; // black windows, in a light theme
    assert(tones.toTheme().panelBase.g > 0.5f);
    tones.mode = nxui::ThemeMode::Dark;
    assert(near(tones.toTheme().panelBase, nxui::Color::fromHSL(0.14f, 0.24f, 0.02f, 1.f)));
    tones.colors.panelL = 1.f;
    assert(tones.toTheme().panelBase.r < 0.5f);
    tones.colors.panelH = -1.f; // a theme without one: as always
    const nxui::Color before = tones.toTheme().panelBase;
    tones.colors.bgH = 0.3f;
    assert(!near(before, tones.toTheme().panelBase));

    // Again, as the editor has it: its own picture by its whole path, and then another one.
    fs::remove(from);
    back.background.imagePath = back.installPath + "/" + back.background.imagePath;
    back.name = "Otra";
    assert(own::save(back, kShopThemesDir) && back.installPath == theme.installPath && files(back.installPath) == 3);
    assert(read().name == "Otra");
    back.background.imagePath = other;
    assert(own::save(back, kShopThemesDir) && files(back.installPath) == 3);
    back.background.imagePath.clear();
    back.background.layout = ThemeBackgroundLayout::Floating;
    assert(own::save(back, kShopThemesDir) && files(back.installPath) == 2);

    // The same name twice is two folders; a picture that is gone is none.
    ThemePreset twin = theme;
    twin.installPath.clear();
    twin.background.imagePath = from;
    assert(own::save(twin, kShopThemesDir) && twin.id != theme.id && twin.background.imagePath.empty());

    // Nowhere to write: nothing changes.
    std::ofstream("wall") << "x";
    ThemePreset lost = theme;
    lost.installPath.clear();
    assert(!own::save(lost, "wall/in") && lost.installPath.empty() && lost.id == theme.id);

    if (argc > 1) fs::copy(home, argv[1], fs::copy_options::recursive); // to look at the covers
    fs::current_path("/");
    fs::remove_all(home);
    return 0;
}
