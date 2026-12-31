#pragma once

#include <string>
#include <string_view>

namespace nxui {

// Texts name the controller's buttons between brackets: "[[A]] to open". What
// is shown depends on the controller in use: `name` gives it, or nothing for
// the text's own. "[[+|Plus]]" reads "Plus" by default.
using ButtonNameFn = std::string (*)(std::string_view button);

inline std::string expandButtons(std::string text, ButtonNameFn name) {
    for (std::size_t at = text.find("[["); at != std::string::npos; at = text.find("[[", at)) {
        const std::size_t end = text.find("]]", at);
        if (end == std::string::npos) break;
        const std::string inside = text.substr(at + 2, end - at - 2);
        const std::size_t bar = inside.find('|');
        std::string shown = name ? name(std::string_view(inside).substr(0, bar)) : std::string();
        if (shown.empty()) shown = bar == std::string::npos ? inside : inside.substr(bar + 1);
        text.replace(at, end + 2 - at, shown);
        at += shown.size();
    }
    return text;
}

} // namespace nxui
