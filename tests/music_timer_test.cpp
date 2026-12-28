#undef NDEBUG
#include "switchu/music_timer.hpp"
#include <cassert>
#include <cstdio>

using namespace switchu::musictimer;

int main() {
    assert(level(60'000) == 1.f && level(kFadeMs) == 1.f && level(0) == 0.f && level(-5) == 0.f);
    assert(level(5'000) == 0.5f);

    // Down in half seconds, the service answering two steps late, and back.
    Fade fade;
    int heard[3] = {550, 550, 550}, last = 551;
    for (std::int64_t left = kFadeMs; left >= 0; left -= 500) {
        const int now = fade.step(heard[2], level(left));
        assert(now <= last);
        last = now;
        heard[2] = heard[1]; heard[1] = heard[0]; heard[0] = now;
    }
    assert(last == 0 && fade.restore() == 550);
    assert(fade.restore() == -1); // once

    // The volume moved by hand meanwhile: that is what comes back.
    fade.step(1000, 0.5f);
    assert(fade.sent == 500);
    fade.step(200, 0.4f);
    assert(fade.sent == 80 && fade.restore() == 200);

    // A song's end: at its tail, also when it goes to the next one early, or
    // stops; not at a skip in its middle, a seek, a pause or without a length.
    SongEnd song;
    assert(!song.step(true, 0, 200'000) && !song.step(true, 150'000, 200'000));
    assert(!song.step(true, 0, 90'000) && !song.step(false, 0, 90'000) && !song.step(true, 30'000, 90'000));
    assert(!song.step(true, 1'000, 0) && !song.step(true, 87'500, 90'000));
    assert(song.step(true, 89'100, 90'000));
    song = {};
    assert(!song.step(true, 87'900, 90'000) && song.step(true, 300, 180'000));
    song = {};
    assert(!song.step(true, 87'900, 90'000) && song.step(false, 0, 0));

    // Silent already: stays so.
    assert(fade.step(0, 0.7f) == 0 && fade.restore() == 0);
    std::puts("PASS music_timer");
}
