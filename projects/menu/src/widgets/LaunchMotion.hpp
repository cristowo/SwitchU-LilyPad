#pragma once
#include "core/AppLayoutMode.hpp"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <span>

// How a game leaves HOME as it starts, in a shell or flat. No drawing here
// (LaunchAnimation does it): what there is to choose from, and when each thing
// happens. Saved in the config as its number: a new one goes last.
enum class LaunchMotion : std::uint8_t {
    Random,
    Fall,   // to the middle, two turns, and down off the screen
    Click,  // one turn, then up, and a cartridge clicks in
    Middle, // the same without the turn; a box comes closer; a disc spins
    Open,   // the box opens, and what it has inside leaves as its own kind does
    Enter,  // it opens, and in we go
    Roll,   // the disc drops and rolls away
    Hole,   // through its hole
    Scene,  // it opens into its background, as large as the screen: a tile and a
            // cartridge from where they are, a box from inside, a disc through its hole
    Apart,  // the others go off the screen, and it comes at us
    Flip,   // it turns over like a card, and comes at us
    // When HOME shows its background already: all leave it,
    Logo,     // and the logo goes to the middle
    LogoDark, // the same, and the light goes out behind it
    Into,     // but the game, that jumps into it, and out comes the logo
};
enum class LaunchClose : std::uint8_t { Random, Circle, Fade };
enum class BoxInside : std::uint8_t { Disc = 1, Cartridge }; // (saved in the config too)

// Each kind of shell has its own list (and its place in the config); Flat, those
// with none.
enum class LaunchKind : std::uint8_t { Card, Box, Disc, Flat };
constexpr int kLaunchKinds = 4;
constexpr LaunchKind launchKindOf(RowShape shell) {
    return isGameBox(shell) ? LaunchKind::Box : shell == RowShape::Disc ? LaunchKind::Disc : LaunchKind::Card;
}
constexpr LaunchMotion kCardMotions[] = {LaunchMotion::Fall, LaunchMotion::Click, LaunchMotion::Middle, LaunchMotion::Scene,
                                         LaunchMotion::Apart};
constexpr LaunchMotion kBoxMotions[] = {LaunchMotion::Open, LaunchMotion::Fall, LaunchMotion::Enter, LaunchMotion::Middle,
                                        LaunchMotion::Scene, LaunchMotion::Apart};
constexpr LaunchMotion kDiscMotions[] = {LaunchMotion::Fall, LaunchMotion::Roll, LaunchMotion::Hole, LaunchMotion::Middle,
                                         LaunchMotion::Scene, LaunchMotion::Apart};
constexpr LaunchMotion kFlatMotions[] = {LaunchMotion::Middle, LaunchMotion::Scene, LaunchMotion::Apart, LaunchMotion::Flip};
constexpr LaunchMotion kLogoMotions[] = {LaunchMotion::Logo, LaunchMotion::LogoDark, LaunchMotion::Into}; // of them all
constexpr std::span<const LaunchMotion> launchMotionsOf(LaunchKind kind) {
    if (kind == LaunchKind::Flat) return kFlatMotions;
    if (kind == LaunchKind::Box) return kBoxMotions;
    if (kind == LaunchKind::Disc) return kDiscMotions;
    return kCardMotions;
}
// The ones that are ticked of a kind, a bit each: they take turns. Never none of its
// list; of those with the logo, maybe.
using LaunchSet = std::uint16_t;
constexpr LaunchSet launchBit(LaunchMotion motion) { return static_cast<LaunchSet>(1u << static_cast<int>(motion)); }
constexpr LaunchSet launchBits(std::span<const LaunchMotion> motions) {
    LaunchSet all = 0;
    for (const LaunchMotion motion : motions) all |= launchBit(motion);
    return all;
}
constexpr LaunchSet everyLaunch(LaunchKind kind) { return launchBits(launchMotionsOf(kind)); }
constexpr LaunchSet kLogoLaunches = launchBits(kLogoMotions);

constexpr LaunchKind launchKindOf(BoxInside inside) {
    return inside == BoxInside::Disc ? LaunchKind::Disc : LaunchKind::Card;
}
constexpr bool opensBox(LaunchMotion motion) { return motion == LaunchMotion::Open || motion == LaunchMotion::Enter; }
constexpr bool ontoScene(LaunchMotion motion) { return motion >= LaunchMotion::Logo; }

// The one it does this time: one of `set`, but not `last` again if there are more.
// Scene needs its background: with none, another one, or the zoom. With it on HOME
// already, those with the logo come up as often as all the rest together, however
// many there are of each; and Scene is one of them.
enum class LaunchScene : std::uint8_t { None, Hidden, Shown };
constexpr LaunchMotion pickLaunchMotion(LaunchKind kind, LaunchSet set, LaunchMotion last, LaunchScene scene, std::uint64_t dice) {
    const bool logos = scene == LaunchScene::Shown && (set & kLogoLaunches) && (dice % 2 || !(set & everyLaunch(kind)));
    set &= logos ? kLogoLaunches : everyLaunch(kind);
    if (!set) return launchMotionsOf(kind).front();
    if (scene == LaunchScene::None) set &= static_cast<LaunchSet>(~launchBit(LaunchMotion::Scene));
    if (!logos && last == LaunchMotion::Logo) last = LaunchMotion::Scene; // (that is what it was)
    if (set & ~launchBit(last)) set &= static_cast<LaunchSet>(~launchBit(last));
    std::uint64_t left = dice / 2 % std::max(1, std::popcount(set));
    for (const LaunchMotion motion : logos ? std::span<const LaunchMotion>(kLogoMotions) : launchMotionsOf(kind))
        if ((set & launchBit(motion)) && left-- == 0)
            return motion == LaunchMotion::Scene && scene == LaunchScene::Shown ? LaunchMotion::Logo : motion;
    return LaunchMotion::Middle;
}
constexpr LaunchClose pickLaunchClose(LaunchClose chosen, LaunchClose last) { // (Random: both of them, in turns)
    if (chosen == LaunchClose::Random) return last == LaunchClose::Circle ? LaunchClose::Fade : LaunchClose::Circle;
    return chosen == LaunchClose::Fade ? chosen : LaunchClose::Circle;
}

// In seconds. The screen closes around the game (from, to), holds, and shuts
// (from, to): all black before the end. `ownEnd`: the motion covers it itself.
struct LaunchTimes {
    float total;
    float click; // a cartridge is in; below 0, never
    float close[4];
    bool ownEnd = false;
};
constexpr float kBoxOpened = 0.62f; // from here on, what comes out has its own times
// When the background starts to open: a shell comes to the middle first.
constexpr float sceneFrom(LaunchKind kind) {
    return kind == LaunchKind::Box ? 0.60f : kind == LaunchKind::Disc ? 0.36f : kind == LaunchKind::Card ? 0.28f : 0.04f;
}
constexpr LaunchTimes launchTimes(LaunchMotion motion, LaunchMotion out = LaunchMotion::Fall, LaunchKind kind = LaunchKind::Flat) {
    switch (motion) {
    case LaunchMotion::Fall:   return {1.65f, -1.f, {0.45f, 1.00f, 1.38f, 1.60f}};
    case LaunchMotion::Click:  return {1.75f, 1.06f, {1.00f, 1.32f, 1.46f, 1.68f}};
    case LaunchMotion::Open: {
        LaunchTimes t = launchTimes(out);
        t.total += kBoxOpened;
        if (t.click >= 0.f) t.click += kBoxOpened;
        for (float& at : t.close) at += kBoxOpened;
        return t;
    }
    case LaunchMotion::Enter:  return {1.40f, -1.f, {0.f, 0.f, 1.20f, 1.34f}, true};
    case LaunchMotion::Roll:   return {1.60f, -1.f, {0.60f, 1.10f, 1.36f, 1.56f}};
    case LaunchMotion::Hole:   return {1.35f, -1.f, {0.f, 0.f, 1.16f, 1.28f}, true};
    case LaunchMotion::Scene: {
        const float from = sceneFrom(kind);
        return {from + 1.71f, -1.f, {0.f, 0.f, from + 1.32f, from + 1.64f}, true};
    }
    case LaunchMotion::Logo:     return {1.80f, -1.f, {0.f, 0.f, 1.40f, 1.72f}, true};
    case LaunchMotion::LogoDark: return {2.05f, -1.f, {0.f, 0.f, 1.62f, 1.97f}, true};
    case LaunchMotion::Into:     return {1.95f, -1.f, {0.f, 0.f, 1.54f, 1.87f}, true};
    case LaunchMotion::Apart:  return {1.55f, -1.f, {0.f, 0.f, 1.10f, 1.46f}, true};
    case LaunchMotion::Flip:   return {1.50f, -1.f, {0.f, 0.f, 1.04f, 1.40f}, true};
    default:                   return {1.45f, 0.76f, {0.70f, 1.02f, 1.16f, 1.38f}};
    }
}
