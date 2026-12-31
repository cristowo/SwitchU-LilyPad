#include "OwnTheme.hpp"

#include "Config.hpp"
#include "HomeOrder.hpp"

#include <nxui/core/ImageDecode.hpp>
#include <nxui/third_party/stb/stb_image_write.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <vector>

namespace switchu::own_theme {
namespace fs = std::filesystem;

namespace {

constexpr int kW = 1280, kH = 720; // painted at HOME's size, and kept at half of it

struct Canvas {
    std::vector<std::uint8_t> px = std::vector<std::uint8_t>(static_cast<std::size_t>(kW) * kH * 3);

    void blend(int x, int y, const nxui::Color& c, float a) {
        std::uint8_t* p = &px[(static_cast<std::size_t>(y) * kW + static_cast<std::size_t>(x)) * 3];
        const float to[3] = {c.r, c.g, c.b};
        for (int i = 0; i < 3; ++i)
            p[i] = static_cast<std::uint8_t>(std::clamp(p[i] + (to[i] * 255.f - p[i]) * a, 0.f, 255.f));
    }
    // Rounded; `line` > 0, only its edge. With as much radius as half of it, a circle.
    void box(const nxui::Rect& r, float radius, const nxui::Color& c, float line = 0.f, float soft = 1.f) {
        const nxui::Vec2 mid = r.center();
        for (int y = std::max(0, static_cast<int>(r.y - 2.f)); y < std::min(kH, static_cast<int>(r.bottom() + 3.f)); ++y)
            for (int x = std::max(0, static_cast<int>(r.x - 2.f)); x < std::min(kW, static_cast<int>(r.right() + 3.f)); ++x) {
                const float dx = std::max(0.f, std::fabs(static_cast<float>(x) + 0.5f - mid.x) - r.width * 0.5f + radius);
                const float dy = std::max(0.f, std::fabs(static_cast<float>(y) + 0.5f - mid.y) - r.height * 0.5f + radius);
                float out = std::sqrt(dx * dx + dy * dy) - radius;
                if (line > 0.f) out = std::fabs(out + line * 0.5f) - line * 0.5f;
                if (const float a = std::clamp(0.5f - out / soft, 0.f, 1.f) * c.a; a > 0.f) blend(x, y, c, a);
            }
    }
};

// Its card in Themes: the background, some of its particles and HOME over them.
bool paintCover(const ThemePreset& theme, const std::string& picture, const std::string& to) {
    const nxui::Theme look = theme.toTheme();
    const ThemeBackgroundConfig& b = theme.background;
    Canvas canvas;
    for (int y = 0; y < kH; ++y) {
        const auto row = nxui::Color::lerp(look.background, look.backgroundAccent, static_cast<float>(y) / kH);
        for (int x = 0; x < kW; ++x) canvas.blend(x, y, row, 1.f);
    }
    int w = 0, h = 0;
    if (std::uint8_t* image = picture.empty() ? nullptr : nxui::image::decodeFile(picture.c_str(), kW, w, h)) {
        const float sx = static_cast<float>(kW) / static_cast<float>(w), sy = static_cast<float>(kH) / static_cast<float>(h);
        const float k = b.imageCover ? std::max(sx, sy) : std::min(sx, sy);
        const float left = (kW - w * k) * (b.imageCover ? b.imageFocusX : 0.5f);
        const float top = (kH - h * k) * (b.imageCover ? b.imageFocusY : 0.5f);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const int u = static_cast<int>(std::floor((x - left) / k)), v = static_cast<int>(std::floor((y - top) / k));
                if (u < 0 || v < 0 || u >= w || v >= h) continue;
                const std::uint8_t* p = image + (static_cast<std::size_t>(v) * w + u) * 4;
                canvas.blend(x, y, {p[0] / 255.f, p[1] / 255.f, p[2] / 255.f, 1.f}, b.imageOpacity * p[3] / 255.f);
            }
        std::free(image);
    }
    // ponytail: every shape as a soft dot, streaks for the rain; the editor's preview is the exact one.
    std::uint32_t seed = 7;
    const auto random = [&seed]() { seed = seed * 1103515245u + 12345u; return static_cast<float>((seed >> 16) & 0x7FFF) / 32767.f; };
    const nxui::Color tone = look.shapeColor.withAlpha(1.f);
    for (int i = 0, n = std::min(b.shapeCount, 90); b.opacity > 0.001f && i < n; ++i) {
        const float x = random() * kW, y = random() * kH, size = b.sizeMin + (b.sizeMax - b.sizeMin) * random();
        if (b.layout == ThemeBackgroundLayout::Rain) {
            canvas.box({x, y, 3.f, size}, 1.5f, tone.withAlpha(b.opacity * 0.7f));
            continue;
        }
        if (b.glow > 0.f) canvas.box({x - size * 3.f, y - size * 3.f, size * 6.f, size * 6.f}, size * 3.f, tone.withAlpha(b.opacity * b.glow * 0.3f), 0.f, size * 3.f);
        canvas.box({x - size, y - size, size * 2.f, size * 2.f}, size, tone.withAlpha(b.opacity * 0.85f));
    }
    const nxui::Color panel = look.panelBase.withAlpha(0.92f), face = nxui::Color::lerp(look.panelBase, look.textSecondary, 0.28f).withAlpha(0.95f);
    canvas.box({540.f, 34.f, 200.f, 58.f}, 29.f, panel);
    canvas.box({596.f, 57.f, 88.f, 12.f}, 6.f, look.textPrimary);
    canvas.box({140.f, 250.f, 210.f, 210.f}, 22.f, face);
    canvas.box({930.f, 250.f, 210.f, 210.f}, 22.f, face);
    canvas.box({510.f, 225.f, 260.f, 260.f}, 26.f, face);
    canvas.box({496.f, 211.f, 288.f, 288.f}, 36.f, look.cursorNormal.withAlpha(1.f), 9.f);
    canvas.box({500.f, 600.f, 280.f, 60.f}, 30.f, panel);
    canvas.box({560.f, 624.f, 160.f, 12.f}, 6.f, look.cursorNormal.withAlpha(1.f));

    constexpr int kOutW = kW / 2, kOutH = kH / 2;
    std::vector<std::uint8_t> half(static_cast<std::size_t>(kOutW) * kOutH * 3);
    for (int y = 0; y < kOutH; ++y)
        for (int x = 0; x < kOutW * 3; ++x) {
            const std::size_t at = static_cast<std::size_t>(y) * 2 * kW * 3 + static_cast<std::size_t>(x / 3) * 6 + static_cast<std::size_t>(x % 3);
            half[static_cast<std::size_t>(y) * kOutW * 3 + static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(
                (canvas.px[at] + canvas.px[at + 3] + canvas.px[at + kW * 3] + canvas.px[at + kW * 3 + 3] + 2) / 4);
        }
    return stbi_write_jpg(to.c_str(), kOutW, kOutH, 3, half.data(), 90) != 0;
}

bool copyFile(const std::string& from, const std::string& to) {
    std::ifstream in(from, std::ios::binary);
    std::ofstream out(to, std::ios::binary | std::ios::trunc);
    if (!in || !out) return false;
    std::vector<char> chunk(256 * 1024);
    while (in) {
        in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        out.write(chunk.data(), in.gcount());
    }
    out.flush();
    return in.eof() && out.good();
}

std::string stamp() { return "-" + std::to_string(std::time(nullptr)); } // never the name of the one before: that is in memory

std::string freeFile(const std::string& folder, const std::string& stem, const std::string& extension) {
    std::error_code ec;
    for (int n = 1;; ++n) {
        const std::string name = stem + (n > 1 ? "-" + std::to_string(n) : std::string()) + extension;
        if (!fs::exists(folder + "/" + name, ec)) return name;
    }
}

} // namespace

std::string slug(const std::string& name) {
    std::string out;
    for (const char ch : foldText(name)) {
        const auto c = static_cast<unsigned char>(ch);
        if (c < 0x80 && std::isalnum(c)) out += ch;
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    if (out.size() > 40) out.resize(40);
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? "theme" : out;
}

std::string freeName(const std::string& name, const std::function<bool(const std::string&)>& taken) {
    std::string out = name;
    for (int n = 2; taken(out); ++n) out = name + " " + std::to_string(n);
    return out;
}

bool save(ThemePreset& theme, const std::string& root) {
    std::error_code ec;
    ThemePreset out = theme;
    const bool isNew = out.installPath.empty();
    if (isNew) {
        fs::create_directories(root, ec);
        const std::string folder = freeFile(root, "mine-" + slug(out.name), "");
        out.installPath = root + "/" + folder;
        out.id = "package:" + folder;
        out.source = ThemePresetSource::InstalledPackage;
        out.builtIn = false;
        out.own = true;
        if (!fs::create_directory(out.installPath, ec)) return false;
    }
    std::vector<std::string> added; // by this save
    const auto undo = [&]() {
        for (const auto& name : added) fs::remove(out.installPath + "/" + name, ec);
        if (isNew) fs::remove(out.installPath, ec);
        return false;
    };
    const auto bring = [&](std::string& path, const char* stem) {
        if (path.empty() || path.find(":/") == std::string::npos) return true;
        if (path.rfind(out.installPath + "/", 0) == 0) { // its own already
            path.erase(0, out.installPath.size() + 1);
            return true;
        }
        if (!fs::is_regular_file(path, ec)) { // gone, with the theme it was of
            path.clear();
            return true;
        }
        added.push_back(freeFile(out.installPath, stem + stamp(), fs::path(path).extension().string()));
        const bool copied = copyFile(path, out.installPath + "/" + added.back());
        path = added.back();
        return copied;
    };
    const std::string picture = out.background.imagePath;
    if (out.fonts.smallPath == out.fonts.regularPath) out.fonts.smallPath.clear(); // the reader takes that one
    if (!bring(out.background.imagePath, "background") || !bring(out.background.imagePortraitPath, "background-portrait")
        || !bring(out.fonts.regularPath, "font") || !bring(out.fonts.smallPath, "font-small"))
        return undo();
    if (out.fonts.smallPath.empty()) out.fonts.smallPath = out.fonts.regularPath;

    added.push_back(freeFile(out.installPath, "cover" + stamp(), ".jpg"));
    const std::string cover = added.back();
    if (!paintCover(out, out.background.imagePath.empty() ? std::string() : picture, out.installPath + "/" + cover))
        return undo();
    const std::string manifest = out.installPath + "/theme.json";
    if (!writeFileSwapped(manifest.c_str(), (manifest + ".bak").c_str(), out.toJson(cover))) return undo();

    // What only the one before used.
    std::vector<fs::path> stale;
    for (fs::directory_iterator it(out.installPath, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        const bool ours = name.rfind("background", 0) == 0 || name.rfind("cover", 0) == 0 || name.rfind("font", 0) == 0;
        if (ours && name != cover && name != out.background.imagePath && name != out.background.imagePortraitPath
            && name != out.fonts.regularPath && name != out.fonts.smallPath && it->is_regular_file(ec))
            stale.push_back(it->path());
    }
    for (const auto& path : stale) fs::remove(path, ec);
    theme = std::move(out);
    return true;
}

} // namespace switchu::own_theme
