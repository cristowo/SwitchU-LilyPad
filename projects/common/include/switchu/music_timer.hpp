#pragma once

#include <cstdint>
#include <cstdlib>

// The music's sleep timer. The daemon counts it, for a game closes the menu, and
// quiets Spotify and YouTube; the menu shows it and quiets its own songs, which
// only play while it is up. (Free of libnx: tests/music_timer_test.cpp.)
namespace switchu::musictimer {

// When it ends: a second since the console started (both read the same clock).
inline constexpr std::uint32_t kOff = 0;
inline constexpr std::uint32_t kSongEnd = 0xFFFFFFFF; // with the song that plays
inline constexpr std::int64_t kFadeMs = 10'000;       // it goes quiet over its last seconds
// A service is paused this long before its song ends: its pause is a fade, and
// the next song must not start.
inline constexpr std::int64_t kSongTailMs = 1'000;

// How loud with this long to go, 1 to 0.
inline float level(std::int64_t leftMs) {
    return leftMs >= kFadeMs ? 1.f : leftMs <= 0 ? 0.f
        : static_cast<float>(leftMs) / static_cast<float>(kFadeMs);
}

// "When this song ends", from what a service says now and then.
struct SongEnd {
    std::int64_t left = -1; // -1: nothing playing, or no length

    // True once it is time to pause.
    bool step(bool playing, std::int64_t position, std::int64_t duration) {
        const std::int64_t before = left;
        left = playing && duration > 0 ? duration - position : -1;
        // It was about to end and there is another song, or none: missed by a bit.
        if (before >= 0 && before < 4'000 && (left < 0 || left > before + 500)) return true;
        return left >= 0 && left <= kSongTailMs;
    }
};

// A service's volume (0-1000) on its way down, and back once it is paused.
struct Fade {
    int base = -1; // what it was; -1: not touched
    int sent = 0;

    // What to set it to, given the volume it says it has.
    int step(int heard, float level) {
        // Its answer may be a step or two old. Further off: someone moved it.
        if (base < 0 || std::abs(heard - sent) > 120) base = heard;
        return sent = static_cast<int>(static_cast<float>(base) * level + 0.5f);
    }
    // What to put back, or -1.
    int restore() {
        const int volume = base;
        base = -1;
        return volume;
    }
};

} // namespace switchu::musictimer
