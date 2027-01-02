// Where the games' backgrounds are seen: one number now, five switches until 2.4.0.
// And how games start, that each style keeps.
#include "core/Config.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

static const std::string kPath = "sdmc:/config/SwitchU/settings.json";

static AppConfig of(const char* json) {
    std::filesystem::remove(kPath + ".bak");
    std::ofstream(kPath) << json;
    AppConfig config;
    assert(config.load());
    return config;
}

int main() {
    const auto folder = std::filesystem::temp_directory_path() / "switchu_backgrounds_test";
    std::filesystem::create_directories(folder);
    std::filesystem::current_path(folder);
    std::filesystem::create_directories("sdmc:/config/SwitchU");
    constexpr int kGrid = 1, kRow = 2, kShelf = 4, kFolders = 8;
    assert(of("{}").backgrounds == kEveryBackground);

    // Each old switch, by itself.
    assert(of(R"({"steamGridDbShowInGrid":false})").backgrounds == (kRow | kFolders));
    assert(of(R"({"rowBackgrounds":false})").backgrounds == (kGrid | kShelf | kFolders));
    assert(of(R"({"steamGridDbShowInFolders":false})").backgrounds == (kGrid | kRow | kShelf));
    assert(of(R"({"rowBackgrounds":false})").steamGridDbShowLogoInDynamicLine);

    // The general one had the logos too; the quality, only the backgrounds. Both, of the styles as well.
    {
        const AppConfig c = of(R"({"steamGridDbEnabled":false,"steamGridDbHeroQualityScale":4,"looks":[{"name":"a"}]})");
        assert(c.backgrounds == 0 && !c.steamGridDbShowLogoInDynamicLine);
        assert(c.looks[0].look.backgrounds == 0 && !c.looks[0].look.steamGridDbShowLogoInDynamicLine);
    }
    {
        const AppConfig c = of(R"({"steamGridDbHeroQuality":0,"steamGridDbHeroQualityScale":4,"looks":[{"name":"a"}]})");
        assert(c.backgrounds == 0 && c.looks[0].look.backgrounds == 0 && c.steamGridDbHeroQuality == 2);
        assert(c.steamGridDbShowLogoInDynamicLine && c.looks[0].look.steamGridDbShowLogoInDynamicLine);
    }
    // (in the first scale, 0 was a quality)
    assert(of(R"({"steamGridDbHeroQuality":0})").backgrounds == kEveryBackground);

    // Once it is the new one, the old ones say nothing; and it is kept as it was.
    assert(of(R"({"backgrounds":5,"steamGridDbEnabled":false,"rowBackgrounds":true})").backgrounds == 5);
    assert(of(R"({"backgrounds":-1})").backgrounds == kEveryBackground);
    assert(of(R"({"backgrounds":"x"})").backgrounds == kEveryBackground);
    for (int places = 0; places <= kEveryBackground; ++places) {
        AppConfig config;
        config.backgrounds = places;
        config.looks.push_back({"a", HomeLook{}, HomeView::Grid});
        config.looks[0].look.backgrounds = kEveryBackground - places;
        assert(config.save());
        AppConfig again;
        assert(again.load());
        assert(again.backgrounds == places && again.looks[0].look.backgrounds == kEveryBackground - places);
    }

    // How much they are seen: as always for who never chose it, in range, and each style its own.
    assert(of("{}").backgroundOpacity == kUsualOpacity && of(R"({"looks":[{"name":"a"}]})").looks[0].look.backgroundOpacity == kUsualOpacity);
    assert((of(R"({"backgroundOpacity":[0,500,"x"]})").backgroundOpacity == BackgroundOpacity{kLeastOpacity, 100, 25, 25}));
    assert(of(R"({"backgroundOpacity":7})").backgroundOpacity == kUsualOpacity);
    {
        AppConfig c;
        c.backgroundOpacity = {40, 60, 80, 100};
        c.looks.push_back({"a", HomeLook{}, HomeView::Grid});
        c.looks[0].look.backgroundOpacity = {10, 20, 30, 50};
        assert(c.save());
        AppConfig again;
        assert(again.load());
        assert(again.backgroundOpacity == c.backgroundOpacity && again.looks[0].look == c.looks[0].look);
    }

    { // a style from before it kept them has those in use, and then its own
        AppConfig c = of(R"({"launchMotions":[[8,13],[4,5],[8],[9,11]],"launchClose":2,"looks":[{"name":"a"},
            {"name":"b","launchMotions":[[1],[1],[99],"x"],"launchClose":7}]})");
        assert(c.launchMotions[0] == (launchBit(LaunchMotion::Scene) | launchBit(LaunchMotion::Into)));
        assert(c.looks[0].look.launchMotions == c.launchMotions && c.looks[0].look.launchClose == LaunchClose::Fade);
        assert(c.looks[1].look.launchMotions[1] == launchBit(LaunchMotion::Fall)); // (broken ones stay as in use)
        assert(c.looks[1].look.launchMotions[2] == c.launchMotions[2] && c.looks[1].look.launchMotions[3] == c.launchMotions[3]);
        assert(c.looks[1].look.launchClose == LaunchClose::Fade);
        const auto before = c.launchMotions;
        c.launchMotions[3] = launchBit(LaunchMotion::Flip);
        c.launchClose = LaunchClose::Circle;
        assert(c.save());
        AppConfig again;
        assert(again.load());
        assert(again.launchMotions == c.launchMotions && again.launchClose == LaunchClose::Circle);
        assert(again.looks[0].look.launchMotions == before && again.looks[0].look.launchClose == LaunchClose::Fade);
        assert(again.looks[0].look == c.looks[0].look && again.looks[1].look == c.looks[1].look);
    }
    std::puts("backgrounds ok");
}
