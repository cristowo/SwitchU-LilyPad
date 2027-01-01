// The icons file: what goes in comes out, and nothing else does.
#include "icons/ReadyIcons.hpp"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace switchu::icons;

static ReadyPicture picture(const std::string& name, const std::string& path, int w, int h, bool mask) {
    ReadyPicture p{name, path, mask, {}};
    p.icon.w = w;
    p.icon.h = h;
    p.icon.adaptive = !mask;
    p.icon.meanLuma = 0.25f * static_cast<float>(w % 4);
    for (int i = 0; i < w * h * 4; ++i) p.icon.rgba.push_back(static_cast<std::uint8_t>(i * 7 + w));
    if (mask) p.icon.contrastMask.assign(p.icon.rgba.rbegin(), p.icon.rgba.rend());
    return p;
}

static bool same(const std::vector<ReadyPicture>& a, const std::vector<ReadyPicture>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].name != b[i].name || a[i].path != b[i].path || a[i].tinted != b[i].tinted || a[i].icon.rgba != b[i].icon.rgba
            || a[i].icon.contrastMask != b[i].icon.contrastMask || a[i].icon.w != b[i].icon.w || a[i].icon.h != b[i].icon.h
            || a[i].icon.adaptive != b[i].icon.adaptive || a[i].icon.meanLuma != b[i].icon.meanLuma)
            return false;
    return true;
}

int main() {
    const std::string dir = (fs::temp_directory_path() / "switchu_ready_icons").string();
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::string source = dir + "/album.png", file = dir + "/cache/icons.bin";
    std::ofstream(source) << "12345";

    ReadyIcons icons;
    icons.key = "pack\ntint";
    icons.bar = {picture("album.png", source, 128, 128, true), picture("power.png", dir + "/gone.png", 33, 7, false)};
    icons.glyphs = {picture("wifi.png", "", 0, 0, false)}; // the pack has none
    icons.fixed = {picture("gift.png", "", 549, 563, false)};
    icons.animations = {"", "a.webp"};
    icons.stamp = stampOf(icons);

    ReadyIcons got;
    assert(!readReadyIcons(file, icons.key, got) && readReadyStamp(file, icons.key) == 0); // none yet
    assert(writeReadyIcons(file, icons) && !fs::exists(file + ".tmp"));
    assert(readReadyIcons(file, icons.key, got));
    assert(got.key == icons.key && got.stamp == icons.stamp && got.animations == icons.animations);
    assert(same(got.bar, icons.bar) && same(got.glyphs, icons.glyphs) && same(got.buttons, icons.buttons) && same(got.fixed, icons.fixed));
    assert(readReadyStamp(file, icons.key) == icons.stamp);
    assert(!readReadyIcons(file, "pack\nother", got) && !readReadyIcons(file, "pack", got) && readReadyStamp(file, "pack\ntinT") == 0);

    // The stamp: another size, another file or one that is gone.
    std::ofstream(source) << "123456";
    assert(stampOf(got) != icons.stamp);
    std::ofstream(source) << "abcde";
    assert(stampOf(got) == icons.stamp);
    got.glyphs[0].path = source;
    assert(stampOf(got) != icons.stamp);
    got = {};
    assert(stampOf(got) != 0);

    // Cut short anywhere, or with a byte changed: nothing of it, and nothing breaks.
    std::string whole;
    {
        std::ifstream in(file, std::ios::binary);
        whole.assign(std::istreambuf_iterator<char>(in), {});
    }
    const auto with = [&](const std::string& bytes) {
        std::ofstream(file, std::ios::binary | std::ios::trunc) << bytes;
        return readReadyIcons(file, icons.key, got);
    };
    for (std::size_t n = 0; n < whole.size(); n += n < 64 ? 1 : 997) assert(!with(whole.substr(0, n)));
    for (std::size_t at : {std::size_t{0}, std::size_t{4}, std::size_t{20}, std::size_t{24}, std::size_t{34}, whole.size() / 2, whole.size() - 1}) {
        std::string bad = whole;
        bad[at] = static_cast<char>(bad[at] ^ 0x55);
        assert(!with(bad));
    }
    assert(with(whole));
    fs::remove_all(dir);
    std::puts("ready icons ok");
}
