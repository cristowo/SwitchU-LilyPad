#include "widgets/LaunchMotion.hpp"
#include <cassert>
#include <cstdio>
#include <set>

static void inOrder(const LaunchTimes& t) {
    assert(t.click < t.close[2] && t.close[0] <= t.close[1] && t.close[1] < t.close[2] && t.close[2] < t.close[3]);
    assert(t.close[3] < t.total); // black by the time the game opens
}

int main() {
    for (int k = 0; k < kLaunchKinds; ++k) {
        const auto kind = static_cast<LaunchKind>(k);
        const auto all = launchMotionsOf(kind);
        assert(std::find(all.begin(), all.end(), LaunchMotion::Random) == all.end());
        // Every set there can be, and broken ones.
        for (int set = 0; set < 1 << 14; ++set) {
            const LaunchSet ticked = static_cast<LaunchSet>(set) & everyLaunch(kind);
            for (const auto on : {LaunchScene::None, LaunchScene::Hidden, LaunchScene::Shown}) {
                const bool scene = on != LaunchScene::None;
                if (on == LaunchScene::Shown && (set & kLogoLaunches)) { // as often one of each list, whatever was the last
                    const LaunchSet logos = static_cast<LaunchSet>(set) & kLogoLaunches;
                    for (const auto last : {LaunchMotion::Random, LaunchMotion::Logo, LaunchMotion::Into, all[0]}) {
                        std::set<LaunchMotion> seen;
                        for (std::uint64_t dice = 0; dice < 12; ++dice) {
                            const auto m = pickLaunchMotion(kind, static_cast<LaunchSet>(set), last, on, dice);
                            const bool usual = dice % 2 == 0 && ticked;
                            assert(m == pickLaunchMotion(kind, usual ? ticked : logos, last, on, dice));
                            assert(usual || (ontoScene(m) && (logos & launchBit(m))));
                            if (!usual) seen.insert(m);
                        }
                        assert(last != LaunchMotion::Random || static_cast<int>(seen.size()) == std::popcount(logos));
                    }
                    continue;
                }
                std::set<LaunchMotion> seen;
                for (std::uint64_t dice = 0; dice < 12; ++dice) {
                    const auto seenAs = [&](LaunchMotion m) { // into its background, and it is there: its logo
                        assert(on != LaunchScene::Shown || m != LaunchMotion::Scene);
                        return on == LaunchScene::Shown && m == LaunchMotion::Logo ? LaunchMotion::Scene : m;
                    };
                    const auto did = pickLaunchMotion(kind, static_cast<LaunchSet>(set), LaunchMotion::Random, on, dice);
                    const auto m = seenAs(did);
                    assert(m != LaunchMotion::Random && !ontoScene(m) && (scene || m != LaunchMotion::Scene));
                    assert(ticked & launchBit(m) || !ticked || (!scene && m == LaunchMotion::Middle));
                    seen.insert(m);
                    // Not twice in a row, if there is another one.
                    const auto next = seenAs(pickLaunchMotion(kind, static_cast<LaunchSet>(set), did, on, dice));
                    const LaunchSet left = scene ? ticked : ticked & ~launchBit(LaunchMotion::Scene);
                    assert(next != m || std::popcount(left) <= 1);
                }
                const LaunchSet left = scene ? ticked : ticked & ~launchBit(LaunchMotion::Scene);
                assert(static_cast<int>(seen.size()) == std::max(1, std::popcount(left))); // all come up
            }
        }
        for (const auto m : all) {
            inOrder(launchTimes(m, LaunchMotion::Fall, kind));
            if (kind == LaunchKind::Card || kind == LaunchKind::Disc) inOrder(launchTimes(LaunchMotion::Open, m)); // out of a box
        }
    }
    // A cartridge clicks, or not.
    assert(launchTimes(LaunchMotion::Open, LaunchMotion::Fall).click < 0.f && launchTimes(LaunchMotion::Scene).click < 0.f);
    assert(launchTimes(LaunchMotion::Click).click > 0.f && launchTimes(LaunchMotion::Middle).click > 0.f);
    assert(launchTimes(LaunchMotion::Open, LaunchMotion::Hole).ownEnd);
    assert(pickLaunchClose(LaunchClose::Random, LaunchClose::Circle) == LaunchClose::Fade);
    assert(pickLaunchClose(LaunchClose::Random, LaunchClose::Fade) == LaunchClose::Circle);
    assert(pickLaunchClose(static_cast<LaunchClose>(9), LaunchClose::Random) == LaunchClose::Circle);
    assert(launchKindOf(RowShape::CaseBand) == LaunchKind::Box && launchKindOf(RowShape::Gba) == LaunchKind::Card);
    static_assert(static_cast<int>(LaunchMotion::Hole) == 7 && static_cast<int>(LaunchMotion::Flip) == 10
                  && static_cast<int>(LaunchMotion::Into) == 13); // as saved
    std::puts("launch motion ok");
}
