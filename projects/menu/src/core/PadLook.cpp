#include "core/PadLook.hpp"
#include "core/DebugLog.hpp"
#include <nxui/core/I18n.hpp>
#include <nxui/core/Input.hpp>
#include <switch.h>
#include <algorithm>
#include <cstring>
#include <memory>
#include <optional>

namespace switchu::pads {
namespace {

// Games and the system see a Pro Controller whatever it is, but the console
// keeps the maker and model of each one it paired. Nothing: not known (yet).
std::optional<Look> detect(HidNpadIdType id) {
    if (!(hidGetNpadStyleSet(id) & HidNpadStyleTag_NpadFullKey))
        return Look::Switch; // Joy-Con, or the console itself
    HidsysUniquePadId pad{};
    s32 count = 0;
    BtdrvAddress address{};
    if (R_FAILED(hidsysGetUniquePadsFromNpad(id, &pad, 1, &count)) || count < 1
        || R_FAILED(hidsysGetUniquePadBluetoothAddress(pad, &address)))
        return std::nullopt;
    constexpr s32 kMax = 10;
    const auto paired = std::make_unique<SetSysBluetoothDevicesSettings[]>(kMax);
    if (R_FAILED(setsysGetBluetoothDevicesSettings(&count, paired.get(), kMax)))
        return std::nullopt;
    for (s32 i = 0; i < std::min(count, kMax); ++i) {
        const auto& device = paired[i];
        if (std::memcmp(&device.addr, &address, sizeof(address)) != 0) continue;
        DebugLog::log("[pads] controller %u: vid=%04x pid=%04x", static_cast<unsigned>(id), device.vid, device.pid);
        return lookOf(device.vid, device.pid);
    }
    return std::nullopt;
}

} // namespace

bool follow(const nxui::Input& input, int choice) {
    static std::uint32_t seen = ~0u;
    static int tries = 0;
    static std::uint64_t next = 0;
    static Look detected = Look::Switch;

    nxui::I18n::setButtonNames([](std::string_view button) { return name(button, g_look); });
    if (seen != input.padSerial()) {
        seen = input.padSerial();
        tries = 5; // one just connected may not be told apart at once
        next = 0;
    }
    if (tries > 0 && armGetSystemTick() >= next) {
        const auto found = detect(static_cast<HidNpadIdType>(input.activePad()));
        next = armGetSystemTick() + armGetSystemTickFreq() / 2;
        // ponytail: by cable (sys-con) there is no address, so it is taken for
        // a Switch one: its look is chosen by hand in Settings.
        if (found || --tries == 0) {
            detected = found.value_or(Look::Switch);
            tries = 0;
        }
    }
    const Look want = choice >= 1 && choice <= 3 ? static_cast<Look>(choice - 1) : detected;
    if (want == g_look) return false;
    g_look = want;
    DebugLog::log("[pads] buttons shown: %d", static_cast<int>(want));
    nxui::I18n::instance().refreshTexts();
    return true;
}

std::string spoken(std::string text) {
    if (g_look != Look::PlayStation) return text;
    auto& i18n = nxui::I18n::instance();
    const std::pair<std::string_view, std::string> words[] = {
        {kButtons[0].ps, i18n.tr("buttons.circle", "Circle")}, {kButtons[1].ps, i18n.tr("buttons.cross", "Cross")},
        {kButtons[2].ps, i18n.tr("buttons.triangle", "Triangle")}, {kButtons[3].ps, i18n.tr("buttons.square", "Square")}};
    const auto digit = [&](std::size_t i) { return i < text.size() && text[i] >= '0' && text[i] <= '9'; };
    for (const auto& [symbol, word] : words)
        for (std::size_t at = text.find(symbol); at != std::string::npos; at = text.find(symbol, at + 1))
            if (!digit(at + symbol.size())) text.replace(at, symbol.size(), word); // ("1920×1080" stays)
    return text;
}

} // namespace switchu::pads
