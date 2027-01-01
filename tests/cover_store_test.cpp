// Covers on the SD: one or a screen of them, whole or not at all.
#include "launcher/Bc7.hpp"
#include "launcher/CoverStore.hpp"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace switchu;
namespace fs = std::filesystem;

static covers::Cover make(std::uint64_t title, int art, int w, int h) {
    covers::Cover c;
    c.titleId = title; c.stamp = title * 3; c.art = art; c.color = 0x00AABBCC; c.w = w; c.h = h;
    c.blocks.assign(bc7::bytesFor(w, h), static_cast<std::uint8_t>(title));
    return c;
}

int main() {
    const std::string dir = (fs::temp_directory_path() / "switchu-covers-test").string();
    fs::remove_all(dir);
    const std::string last = dir + "/some.bc7";
    assert(covers::read(last).empty()); // none yet

    std::vector<covers::Cover> screen{make(0x0100F2C0115B6000, 0, 256, 256), make(2, 1, 320, 480), make(3, 2, 460, 216)};
    assert(covers::write(last, screen)); // (makes the folder)
    const auto back = covers::read(last);
    assert(back.size() == 3);
    for (std::size_t i = 0; i < 3; ++i)
        assert(back[i].titleId == screen[i].titleId && back[i].stamp == screen[i].stamp && back[i].art == screen[i].art
               && back[i].color == screen[i].color && back[i].w == screen[i].w && back[i].h == screen[i].h
               && back[i].blocks == screen[i].blocks);

    // The screen it was left on: a list; and one that is not ours is nothing.
    const covers::Screen tiles{{0x0100F2C0115B6000, 0}, {0xFFFFFFFFFFFFFFFF, 2}, {10, 1}};
    assert(covers::readScreen(dir).empty());
    assert(covers::writeScreen(dir, tiles) && covers::readScreen(dir) == tiles);
    assert(covers::write(dir + "/last-screen.bin", screen) && covers::readScreen(dir).empty()); // (2.4.0's)
    assert(covers::writeScreen(dir, {}) && covers::readScreen(dir).empty());
    fs::remove(dir + "/last-screen.bin");

    // Cut short (the battery went), or not ours, or with a size the GPU cannot take.
    fs::resize_file(last, fs::file_size(last) - 1);
    assert(covers::read(last).empty());
    fs::resize_file(last, 20);
    assert(covers::read(last).empty());
    std::ofstream(last, std::ios::binary) << "something else entirely, longer than the head";
    assert(covers::read(last).empty());
    auto odd = screen;
    odd[0].w = 255;
    assert(covers::write(last, odd) && covers::read(last).empty());
    assert(covers::write(last, {}) && covers::read(last).empty());

    // The pack: those of the screen, and the others; it ends when told to.
    const std::string pack = covers::packPath(dir);
    const auto readPack = [&](const covers::Screen& wanted, std::size_t most) {
        std::vector<covers::Cover> got;
        covers::readPack(pack, wanted, [](const auto&) {}, [&](covers::Cover&& c) { got.push_back(std::move(c)); return got.size() < most; });
        return got;
    };
    const covers::Screen all{{screen[0].titleId, 0}, {2, 1}, {3, 2}};
    assert(readPack(all, 9).empty()); // none yet
    assert(covers::write(pack, screen));
    std::size_t known = 0;
    covers::readPack(pack, all, [&](const auto& has) { known = has.size(); assert(has[1].titleId == 2 && has[1].blocks.empty()); },
                     [&](covers::Cover&&) { return false; });
    assert(known == 3);
    const auto got = readPack({{3, 2}, {2, 0}}, 9), ends = readPack({all[0], all[2]}, 9); // (the 2 has another art)
    assert(got.size() == 1 && got[0].titleId == 3 && got[0].blocks == screen[2].blocks);
    assert(ends.size() == 2 && ends[0].blocks == screen[0].blocks && ends[1].blocks == screen[2].blocks); // over the one in between
    assert(readPack(all, 9).size() == 3 && readPack(all, 1).size() == 1 && readPack({}, 9).empty());
    fs::resize_file(pack, fs::file_size(pack) - 1); // cut short: what is whole of it
    assert(readPack(all, 9).size() == 2);
    const std::atomic<bool> stop{true};
    assert(!covers::write(pack, screen, &stop) && readPack(all, 9).size() == 2 && !fs::exists(pack + ".tmp")); // the one there stays
    assert(covers::forgetGone(dir, 99) == 0 && fs::exists(pack));
    covers::forget(dir, 99);
    assert(!fs::exists(pack)); // any title's change takes it away

    // A title's files go together, and only its own; then all of them.
    for (const auto& c : screen) assert(covers::write(covers::pathOf(dir, c.titleId, c.art), {c}));
    assert(covers::write(covers::pathOf(dir, 2, 0), {make(2, 0, 64, 64)}));
    assert(covers::write(pack, screen) && covers::writeScreen(dir, all));
    assert(covers::forgetAllBut(dir, {2, 3}) == 1 && covers::forgetAllBut(dir, {2, 3}) == 0);
    assert(covers::read(covers::pathOf(dir, screen[0].titleId, 0)).empty() && fs::exists(pack) && covers::readScreen(dir) == all);
    fs::remove(dir + "/last-screen.bin");
    assert(covers::write(covers::pathOf(dir, screen[0].titleId, 0), {screen[0]}));
    assert(covers::forget(dir, 2) == 2);
    assert(covers::read(covers::pathOf(dir, 2, 1)).empty() && covers::read(covers::pathOf(dir, 3, 2)).size() == 1);
    assert(covers::forget(dir, 0) == 3 && fs::is_empty(dir));
    assert(covers::forget(dir + "-none", 0) == 0);
    fs::remove_all(dir);
    std::puts("covers ok");
}
