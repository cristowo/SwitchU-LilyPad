#pragma once
// HOME's icons as decoded, all in one file: a return from a title reads that
// instead of opening, decoding and tinting thirty pictures (about a second).
// Zipped, not BC7 as the covers are: it spoils thin edges over nothing, and
// these come out smaller zipped. No libnx here, so the host test can check it.
#include <cstdint>
#include <string>
#include <vector>

namespace switchu::icons {

struct DecodedAdaptiveIcon {
    std::vector<std::uint8_t> rgba;
    std::vector<std::uint8_t> contrastMask; // empty when mono / unused
    int w = 0;
    int h = 0;
    bool adaptive = false;
    float meanLuma = 0.5f;
};

struct ReadyPicture {
    std::string name; // the file's in any pack
    std::string path; // where this pack has it; empty: nowhere
    bool tinted = false;
    DecodedAdaptiveIcon icon;
};

struct ReadyIcons {
    std::string key;         // the pack and the tint they were made for
    std::uint64_t stamp = 0; // the files they were made from
    std::vector<ReadyPicture> bar, glyphs, buttons, fixed;
    std::vector<std::string> animations; // the bar's, only where they are
};

// From what there is to decode: another file, or another size, and it changes.
std::uint64_t stampOf(const ReadyIcons& icons);

// All or nothing: written aside first.
bool writeReadyIcons(const std::string& path, const ReadyIcons& icons);
// false for another key, and for a file cut short or not ours.
bool readReadyIcons(const std::string& path, const std::string& key, ReadyIcons& out);
// Its stamp alone; 0 when it has another key.
std::uint64_t readReadyStamp(const std::string& path, const std::string& key);

} // namespace switchu::icons
