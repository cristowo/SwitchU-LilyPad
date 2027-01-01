// Where the games' backgrounds are seen: one number now, five switches until 2.4.0.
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
    std::puts("backgrounds ok");
}
