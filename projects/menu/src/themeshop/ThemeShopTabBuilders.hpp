#pragma once

#include "ThemeShopScreen.hpp"

namespace themeshop::tabs {

class InstalledTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
};

class IconsTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
};

class ThemeChangeTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
};

class InterfaceTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
};

class CoversTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
    // The saved styles, in the tab of all of HOME: from which row, and as they are now.
    static std::size_t addLooks(ThemeShopScreen::Tab& tab, ThemeShopScreen& screen);
    static void syncLooks(ThemeShopScreen::Tab& tab, ThemeShopScreen& screen, std::size_t first);
};

class FoldersTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
};

// How a game leaves HOME as it starts, seen in small.
class LaunchTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
};

class EffectsTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
};

class ArtworkTab {
public:
    static ThemeShopScreen::Tab build(ThemeShopScreen& screen);
};


} // namespace themeshop::tabs
