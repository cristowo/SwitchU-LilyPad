#pragma once

#include <nxui/core/ButtonText.hpp>
#include <cstdint>
#include <string>
#include <string_view>

namespace nxui { class Input; }

// Which controller's buttons are drawn and named. The press is always the
// Switch's: MissionControl maps by place, so the Xbox's B is our A.
namespace switchu::pads {

enum class Look : std::uint8_t { Switch, PlayStation, Xbox };

inline Look g_look = Look::Switch;

// By the maker the controller tells over Bluetooth, plus the PlayStation ones
// of others (the list MissionControl keeps).
inline Look lookOf(std::uint16_t vid, std::uint16_t pid) {
    if (vid == 0x045E) return Look::Xbox;
    if (vid == 0x054C || (vid == 0x0F0D && pid == 0x00F6) || (vid == 0x1532 && (pid == 0x1009 || pid == 0x100A))
        || (vid == 0x2E95 && pid == 0x7725)) return Look::PlayStation;
    return Look::Switch;
}

struct ButtonLook {
    std::string_view button;                 // as the texts name it
    std::uint32_t glyph, psGlyph, xboxGlyph; // switch_icons.ttf (E200 on: scripts/pad_glyphs.py)
    std::string_view ps, xbox;               // in a text
};

inline constexpr ButtonLook kButtons[] = {
    {"A",  0xE0E0, 0xE200, 0xE0E1, "\u25CB", "B"},
    {"B",  0xE0E1, 0xE201, 0xE0E0, "\u00D7", "A"},
    {"X",  0xE0E2, 0xE202, 0xE0E3, "\u25B3", "Y"},
    {"Y",  0xE0E3, 0xE203, 0xE0E2, "\u25A1", "X"},
    {"L",  0xE0E4, 0xE204, 0xE208, "L1", "LB"},
    {"R",  0xE0E5, 0xE205, 0xE209, "R1", "RB"},
    {"ZL", 0xE0E6, 0xE206, 0xE20A, "L2", "LT"},
    {"ZR", 0xE0E7, 0xE207, 0xE20B, "R2", "RT"},
    {"+",  0xE0F1, 0xE20C, 0xE20C, "Options", "Menu"},
    {"-",  0xE0F2, 0xE20D, 0xE20E, "Share", "View"},
    {"",   0xE0EA, 0xE110, 0xE110, {}, {}}, // the directional pad
};

// The glyph to draw where the Switch's is `code`.
inline std::uint32_t glyph(std::uint32_t code, Look look = g_look) {
    if (look != Look::Switch)
        for (const ButtonLook& b : kButtons)
            if (b.glyph == code) return look == Look::Xbox ? b.xboxGlyph : b.psGlyph;
    return code;
}

// What a text calls that button; empty: as it is written.
inline std::string name(std::string_view button, Look look) {
    if (look != Look::Switch && !button.empty())
        for (const ButtonLook& b : kButtons)
            if (b.button == button) return std::string(look == Look::Xbox ? b.xbox : b.ps);
    return {};
}

// Each frame: the choice of Settings (0 automatic, 1 Switch, 2 PlayStation,
// 3 Xbox), or the controller last used. True if it changed.
bool follow(const nxui::Input& input, int choice);

// Read aloud: the PlayStation's shapes as words.
std::string spoken(std::string text);

} // namespace switchu::pads
