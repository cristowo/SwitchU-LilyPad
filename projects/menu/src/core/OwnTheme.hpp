#pragma once

#include "ThemePreset.hpp"

#include <functional>
#include <string>

// The player's own themes: a folder like any other's (theme.json and its pictures), so
// it is applied, removed and shared the same way.
namespace switchu::own_theme {

inline constexpr const char* kPicturesDir = "sdmc:/config/SwitchU/wallpapers"; // to choose from, besides the themes'

// Part of a folder's name: letters without accents, digits and dashes.
std::string slug(const std::string& name);

// `name`, or with a number behind it when that is taken.
std::string freeName(const std::string& name, const std::function<bool(const std::string&)>& taken);

// Into its folder, a new one in `root` when it has none. The pictures and the fonts, absolute
// paths, are copied beside and end up relative, so it needs no other theme. What it had stays as
// it was if anything fails. Slow: from a worker.
bool save(ThemePreset& theme, const std::string& root);

} // namespace switchu::own_theme
