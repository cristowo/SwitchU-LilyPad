#pragma once

// Covers as the GPU takes them (Bc7.hpp), on the SD: a file for each title and
// kind of art, all of them again in one (the pack), which is read in a fraction of
// the time, and a list of those on the screen HOME was left on. No libnx here, so
// the host test can check it.

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace switchu::covers {

inline constexpr const char* kDir = "sdmc:/config/SwitchU/covers";

struct Cover {
    std::uint64_t titleId = 0;
    std::uint64_t stamp = 0; // of the pictures it was made from
    int art = 0;             // RowShape
    int color = -1;          // the cover's main one
    int w = 0, h = 0;
    std::vector<std::uint8_t> blocks;
};

std::string pathOf(const std::string& dir, std::uint64_t titleId, int art);

// All or nothing: written aside first. false when the SD has no room, or when
// `stop` says so meanwhile.
bool write(const std::string& path, const std::vector<Cover>& covers, const std::atomic<bool>* stop = nullptr);
// What is whole and makes sense of the file; nothing if it is not one of ours.
std::vector<Cover> read(const std::string& path);

// Title and art of each tile on the screen HOME was left on. A few bytes: it is
// written as a title starts, when nothing may hold it back.
using Screen = std::vector<std::pair<std::uint64_t, int>>;
bool writeScreen(const std::string& dir, const Screen& screen);
Screen readScreen(const std::string& dir);

// The pack: first what it has, with no blocks yet, and then each cover of those
// that are `wanted`. It ends when `each` returns false.
std::string packPath(const std::string& dir);
void readPack(const std::string& path, const Screen& wanted, const std::function<void(const std::vector<Cover>&)>& has,
              const std::function<bool(Cover&&)>& each);

// A title's files, when its art changes, and the pack, that has it too. With
// titleId 0, every one. How many, but for the pack.
int forget(const std::string& dir, std::uint64_t titleId);
// The files of a title that is gone. The pack stays, and drops it when it is next
// made: nobody asks for it meanwhile.
int forgetGone(const std::string& dir, std::uint64_t titleId);
// Those of every title that is not one of `installed`.
int forgetAllBut(const std::string& dir, const std::vector<std::uint64_t>& installed);

} // namespace switchu::covers
