#include "TabBuilders.hpp"
#include "core/Config.hpp"
#include <nxui/core/I18n.hpp>
#include <switch.h>
#include <algorithm>
#include <string>
#include <vector>

SettingsScreen::Tab settings::tabs::SleepTab::build(SettingsScreen& screen) {
    using Tab = SettingsScreen::Tab;
    using SettingItem = SettingsScreen::SettingItem;
    using ItemType = SettingsScreen::ItemType;
    auto& i18n = nxui::I18n::instance();
    Tab t;
    t.name = i18n.tr("settings.tabs.power", "Power");

    const std::vector<std::string> handLabels = {
        i18n.tr("settings.sleep.1min", "1 min"),
        i18n.tr("settings.sleep.3min", "3 min"),
        i18n.tr("settings.sleep.5min", "5 min"),
        i18n.tr("settings.sleep.10min", "10 min"),
        i18n.tr("settings.sleep.30min", "30 min"),
        i18n.tr("settings.sleep.never", "Never")
    };
    const std::vector<std::string> dockLabels = {
        i18n.tr("settings.sleep.1h", "1 hour"),
        i18n.tr("settings.sleep.2h", "2 hours"),
        i18n.tr("settings.sleep.3h", "3 hours"),
        i18n.tr("settings.sleep.6h", "6 hours"),
        i18n.tr("settings.sleep.12h", "12 hours"),
        i18n.tr("settings.sleep.never", "Never")
    };

    SetSysSleepSettings sleep{};
    setsysGetSleepSettings(&sleep);

    // Handheld and TV side by side.
    addSection(t, i18n.tr("settings.sleep.auto_sleep", "Auto-Sleep"));
    const std::string handheld = i18n.tr("settings.sleep.on_handheld", "Handheld"), tv = i18n.tr("settings.sections.tv", "TV");
    {
        SettingItem it;
        it.type = ItemType::Info;
        it.enabled = false;
        it.tableColumns = 2;
        it.options = {handheld, tv};
        it.checkGlyphs = {0xE338, 0xE333}; // videogame_asset, tv
        t.items.push_back(std::move(it));
    }
    const auto change = [](auto&& with) {
        SetSysSleepSettings s{};
        setsysGetSleepSettings(&s);
        with(s);
        setsysSetSleepSettings(&s);
    };
    {
        SettingItem it; it.label = i18n.tr("settings.sleep.untouched", "Without touching it");
        it.description = i18n.tr("settings.sleep.untouched_desc", "How long it waits before going to sleep by itself.");
        it.type = ItemType::Selector;
        it.tableColumns = 2;
        it.cells = {{handheld, handLabels, std::clamp((int)sleep.handheld_sleep_plan, 0, 5)},
                    {tv, dockLabels, std::clamp((int)sleep.console_sleep_plan, 0, 5)}};
        it.onChange = [change](SettingItem& self) {
            const int plan = std::clamp(self.intVal, 0, 5);
            self.cells[self.focusedCell()].value = plan;
            change([&](SetSysSleepSettings& s) { (self.focusedCell() == 0 ? s.handheld_sleep_plan : s.console_sleep_plan) = plan; });
        };
        t.items.push_back(std::move(it));
    }
    {
        // (the console has one setting for the two)
        SettingItem it; it.label = i18n.tr("settings.sleep.watching", "Watching videos");
        it.description = i18n.tr("settings.sleep.watching_desc", "While an app plays a video or music.");
        it.type = ItemType::Selector;
        it.tableColumns = 2;
        it.cells = {{handheld + " / " + tv, {i18n.tr("settings.sleep.watching_never", "Does not go to sleep"),
                                             i18n.tr("settings.sleep.watching_same", "The same as above")},
                     static_cast<int>(sleep.flags & 1u)}};
        it.onChange = [change](SettingItem& self) {
            self.cells[0].value = std::clamp(self.intVal, 0, 1);
            change([&](SetSysSleepSettings& s) { s.flags = (s.flags & ~1u) | static_cast<u32>(self.cells[0].value); });
        };
        t.items.push_back(std::move(it));
    }
    {
        SettingItem it; it.label = i18n.tr("settings.sleep.wake_power", "Wake at Power State Change"); it.type = ItemType::Toggle;
        it.description = i18n.tr("settings.sleep.wake_power_desc", "Wake the console on AC connect or disconnect.");
        bool val = (sleep.flags & (1u << 1)) != 0;
        it.boolVal = val;
        it.anim01 = val ? 1.f : 0.f;
        it.onChange = [change](SettingItem& self) {
            change([&](SetSysSleepSettings& s) { s.flags = (s.flags & ~2u) | (self.boolVal ? 2u : 0u); });
        };
        t.items.push_back(std::move(it));
    }

    addSection(t, i18n.tr("packedit.battery", "Battery"));
    const std::size_t batteryIndex = t.items.size();
    {
        SettingItem it;
        const bool ft = screen.m_frameTapLiteEngaged;
        it.label = ft
            ? i18n.tr("themeshop.options.frame_tap_engaged", "Frame Tap Engaged")
            : i18n.tr("themeshop.options.battery_saver", "Battery Saver");
        it.description = ft
            ? i18n.tr("themeshop.options.frame_tap_engaged_desc",
                      "Lite mode is held while Frame Tap is streaming. "
                      "Disconnect the viewer to change Battery Saver.")
            : i18n.tr("themeshop.options.battery_saver_desc",
                      "Covers stay. No glass, reflections or movement, and fewer frames while you do nothing. Also in Quick Settings.");
        it.type = ItemType::Toggle;
        it.enabled = !ft;
        it.boolVal = screen.m_batterySaver || ft;
        it.anim01 = it.boolVal ? 1.f : 0.f;
        it.onChange = [&screen](SettingItem& self) {
            if (screen.m_frameTapLiteEngaged)
                return;
            screen.m_batterySaver = self.boolVal;
            if (screen.m_batterySaverCb) screen.m_batterySaverCb(self.boolVal);
        };
        t.items.push_back(std::move(it));
    }
    {
        // Only while the saver is on: without it, music follows Settings > Music.
        SettingItem it;
        it.label = i18n.tr("settings.sleep.saver_pauses_music", "Pause Music When Locking");
        it.description = i18n.tr("settings.sleep.saver_pauses_music_desc",
            "With the battery saver on. Turned off, the sources chosen in Music With the Screen Off keep playing, and use more battery.");
        it.type = ItemType::Toggle;
        it.indentLevel = 1;
        it.hidden = !screen.m_batterySaver;
        it.boolVal = screen.m_saverPausesMusic;
        it.anim01 = it.boolVal ? 1.f : 0.f;
        it.onChange = [&screen](SettingItem& self) {
            screen.m_saverPausesMusic = self.boolVal;
            if (screen.m_saverPausesMusicCb) screen.m_saverPausesMusicCb(self.boolVal);
        };
        t.items.push_back(std::move(it));
    }

    t.onUpdate = [&screen, batteryIndex](Tab& tab, TabbedOverlayScreen&) {
        auto& it = tab.items[batteryIndex];
        auto& i18n = nxui::I18n::instance();
        const bool ft = screen.m_frameTapLiteEngaged;
        const bool wantOn = screen.m_batterySaver || ft;
        tab.items[batteryIndex + 1].hidden = !screen.m_batterySaver;
        it.enabled = !ft;
        it.boolVal = wantOn;
        it.anim01 = wantOn ? 1.f : 0.f;
        it.label = ft
            ? i18n.tr("themeshop.options.frame_tap_engaged", "Frame Tap Engaged")
            : i18n.tr("themeshop.options.battery_saver", "Battery Saver");
        it.description = ft
            ? i18n.tr("themeshop.options.frame_tap_engaged_desc",
                      "Lite mode is held while Frame Tap is streaming. "
                      "Disconnect the viewer to change Battery Saver.")
            : i18n.tr("themeshop.options.battery_saver_desc",
                      "Covers stay. No glass, reflections or movement, and fewer frames while you do nothing. Also in Quick Settings.");
    };

    t.items.push_back(screen.movedRow(i18n.tr("settings.sleep.lock_screen", "Lock Screen"),
                                      SettingsScreen::kLockTab));

    addSection(t, i18n.tr("settings.sections.console", "Console"));
    {
        SettingItem it; it.label = i18n.tr("settings.sleep.power_moved", "Sleep, restart and power off");
        it.type = ItemType::Info;
        it.description = i18n.tr("settings.sleep.power_moved_desc", "In Quick Settings, with the sound and the brightness.");
        t.items.push_back(std::move(it));
    }

    return t;
}
