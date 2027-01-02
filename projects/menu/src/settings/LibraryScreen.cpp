#include "LibraryScreen.hpp"
#include "../core/Config.hpp"
#include "../widgets/MaterialIcon.hpp"

#include <nxui/core/I18n.hpp>
#include <nxui/core/Input.hpp>
#include <nxui/core/Renderer.hpp>

#include <algorithm>

namespace {
std::string tr(const char* key, const char* english) { return nxui::I18n::instance().tr(key, english); }

// What a group can wear (Material Icons).
constexpr std::uint32_t kIcons[] = {
    AppConfig::kGroupIcon, 0xE838, 0xE87D, 0xEA28, 0xE338, 0xE30F, 0xE7EF, 0xEB41, 0xEA23, 0xEA0B, 0xE80E, 0xEB9B,
    0xE87A, 0xEAB1, 0xEAE9, 0xE9E0, 0xEA2F, 0xEA2D, 0xE87B, 0xEB40, 0xE405, 0xE02C, 0xE889, 0xEF44,
};
constexpr int kColumns = 6, kIconColumns = 12;
constexpr float kTileLine = 132.f, kNoteLine = 18.f, kIconLine = 62.f;
constexpr int kOptionRows = 4; // of a group, under its first row
constexpr std::uint32_t kCheck = 0xE5CA, kHiddenGlyph = 0xE8F5, kMoveGlyph = 0xE8D5;
} // namespace

LibraryScreen::LibraryScreen()
    : TabbedOverlayScreen(ScreenMode::ThemeShop) { // it looks and moves like Customize
    m_keepsTab = true;
}

void LibraryScreen::prepare(Host host, std::vector<Entry> entries, std::vector<HomeView> views, HomeView view, int group,
                            std::uint32_t folder) {
    m_host = std::move(host);
    m_entries = std::move(entries);
    m_views = std::move(views);
    m_view = view;
    m_options = m_moving = false;
    buildTabs();
    m_tabIndex = folder != 0 ? slotOf(folder) : group == kHidden ? hiddenTabIndex() : std::clamp(group, 0, m_groups);
    m_tabScrollY = m_tabScrollTarget = 0.f;
}

void LibraryScreen::show() {
    TabbedOverlayScreen::show();
    const auto on = [this](nxui::Button button, std::function<void()> act) {
        addAction(static_cast<std::uint64_t>(button), [this, act = std::move(act)]() {
            if (!isFullyVisible()) return;
            if (moving()) return endMove(); // any of them leaves it where it is
            m_moving = false;
            act();
        });
    };
    on(nxui::Button::A, [this]() {
        if (m_focusArea == FocusArea::Tabs && enterTiles()) return;
        if (const bool group = m_tabIndex == m_groups; m_focusArea == FocusArea::Tabs
            && (group ? m_groups < static_cast<int>(AppConfig::kMaxGroups) : m_tabIndex == hiddenTabIndex() - 1)) {
            if (m_activateSfxCb) m_activateSfxCb();
            group ? m_host.create() : m_host.createFolder();
        } else onPressA();
    });
    on(nxui::Button::B, [this]() { onPressB(); });
    on(nxui::Button::X, [this]() {
        if (dropdownOpen()) return;
        if (onFolder()) {
            if (m_activateSfxCb) m_activateSfxCb();
            return m_host.folderOptions(m_folders[static_cast<std::size_t>(m_tabIndex - foldersAt())].id);
        }
        if (!onGroup()) return;
        openOptions(!m_options);
        if (m_activateSfxCb) m_activateSfxCb();
        announceCurrentFocus();
    });
    on(nxui::Button::Y, [this]() {
        if (!onGroup() || m_groups < 2 || dropdownOpen()) return;
        m_focusArea = FocusArea::Tabs;
        m_moving = true;
        m_movingTab = m_tabIndex;
        if (m_activateSfxCb) m_activateSfxCb();
        announceCurrentFocus();
    });
}

void LibraryScreen::endMove() {
    m_moving = false;
    if (m_activateSfxCb) m_activateSfxCb();
    announceCurrentFocus();
}

bool LibraryScreen::stepMove(int by) {
    if (!moving()) return false;
    if (m_host.move(m_tabIndex, by)) {
        showGroup(m_tabIndex + by, false);
        m_moving = true;
        m_movingTab = m_tabIndex;
        if (m_navSfxCb) m_navSfxCb();
    }
    return true;
}

void LibraryScreen::activateTopRailSlot(int slot) {
    m_moving = false;
    TabbedOverlayScreen::activateTopRailSlot(slot);
}

bool LibraryScreen::handleCustomNavRight() {
    return stepMove(1) || (m_focusArea == FocusArea::Tabs && !useTopTabRail() && enterTiles());
}

// Into a group, or a folder, from its tab: to what there is to tick, its options are a step above.
bool LibraryScreen::enterTiles() {
    if (!onGroup() && !onFolder()) return false;
    int focus = 0;
    for (const auto& item : m_tabs[static_cast<std::size_t>(m_tabIndex)].items) {
        if (item.checkOn && !item.options.empty()) {
            m_focusArea = FocusArea::Content;
            m_contentIdx = focus;
            scrollToFocused();
            if (m_navSfxCb) m_navSfxCb();
            announceCurrentFocus();
            return true;
        }
        focus += itemFocusable(item);
    }
    return false;
}

void LibraryScreen::openOptions(bool open) {
    m_options = open;
    for (int i = 0; i < m_groups; ++i) {
        auto& items = m_tabs[static_cast<std::size_t>(i)].items;
        for (int row = 1; row <= kOptionRows; ++row) items[static_cast<std::size_t>(row)].hidden = !open;
    }
    m_focusArea = FocusArea::Content;
    m_contentIdx = open ? 1 : 0;
    m_scrollTarget = 0.f;
}

int LibraryScreen::slotOf(std::uint32_t folder) const {
    for (std::size_t i = 0; i < m_folders.size(); ++i)
        if (m_folders[i].id == folder) return foldersAt() + static_cast<int>(i);
    return 0;
}

void LibraryScreen::showFolder(std::uint32_t folder) {
    buildTabs(); // it has a slot from here
    showSlot(slotOf(folder), true);
}

void LibraryScreen::showSlot(int slot, bool atApps) {
    if (static_cast<int>(m_host.groups().size()) < m_groups) m_options = false; // they were of the one that is gone
    buildTabs();
    m_tabIndex = std::clamp(slot, 0, static_cast<int>(m_tabs.size()) - 1);
    closeDropdown(false);
    m_focusArea = FocusArea::Tabs;
    m_contentIdx = 0;
    m_scrollY = m_scrollTarget = 0.f;
    rebuildTabBar();
    rebuildContentItems();
    if (atApps) enterTiles();
}

void LibraryScreen::recount() {
    m_counts.assign(static_cast<std::size_t>(hiddenTabIndex()) + 1, 0);
    for (int i = 0; i < m_groups; ++i) m_counts[static_cast<std::size_t>(i)] = m_host.count(i);
    for (const Entry& entry : m_entries) {
        if (entry.kind == Entry::Kind::App)
            if (const std::uint32_t folder = m_host.folderOf(entry.id)) {
                if (const int slot = slotOf(folder)) ++m_counts[static_cast<std::size_t>(slot)];
                continue;
            }
        m_counts.back() += canHide(entry) && m_host.hidden(entry.id, m_view);
    }
    m_counts[static_cast<std::size_t>(m_groups)] = m_counts[static_cast<std::size_t>(hiddenTabIndex()) - 1] = -1;
}

std::string LibraryScreen::railGroupTitle(int slot) const {
    if (useTopTabRail()) return {};
    return slot == 0 ? tr("groups.title", "Groups") : slot == foldersAt() ? tr("library.folders", "Folders")
         : slot == hiddenTabIndex() ? std::string(" ") : std::string(); // just apart
}

std::string LibraryScreen::railSlotNote(int slot) const {
    const std::size_t at = static_cast<std::size_t>(slot);
    return at >= m_counts.size() || m_counts[at] < 0 ? std::string() : std::to_string(m_counts[at]);
}

TabbedOverlayScreen::TabGlyph LibraryScreen::topRailSlotGlyph(int slot) const {
    return moving() && slot == m_tabIndex ? static_cast<TabGlyph>(kMoveGlyph) : TabbedOverlayScreen::topRailSlotGlyph(slot);
}

void LibraryScreen::buildTabs() {
    m_tabs.clear();
    if (!m_host.groups) return; // not shown yet
    const auto groups = m_host.groups();
    m_groups = static_cast<int>(groups.size());
    m_folders = m_host.folders();
    recount();
    for (int i = 0; i < m_groups; ++i) m_tabs.push_back(groupTab(i, groups[static_cast<std::size_t>(i)]));
    const bool room = m_groups < static_cast<int>(AppConfig::kMaxGroups);
    m_tabs.push_back(newTab(tr("groups.new", "New group"),
                            room ? tr("library.new_desc", "Give it a name and tick what goes in it. L and R go from one group to another on HOME.")
                                 : tr("groups.full", "8 at most"), room, m_host.create));
    for (const Folder& folder : m_folders) m_tabs.push_back(folderTab(folder));
    m_tabs.push_back(newTab(tr("library.new_folder", "New folder"),
                            tr("library.new_folder_desc", "Give it a name and tick the games that go in it. On HOME they are only there."),
                            true, m_host.createFolder));
    m_tabs.push_back(hiddenTab());
}

TabbedOverlayScreen::Tab LibraryScreen::newTab(std::string name, std::string description, bool enabled, std::function<void()> create) {
    Tab tab;
    tab.name = std::move(name);
    tab.glyph = static_cast<TabGlyph>(0xE145); // add
    SettingItem row;
    row.type = ItemType::Action;
    row.label = tab.name;
    row.enabled = enabled;
    row.description = std::move(description);
    row.buttonLabel = tr("library.create", "Create");
    row.onChange = [create = std::move(create)](SettingItem&) { create(); };
    tab.items.push_back(std::move(row));
    return tab;
}

// A game is in one folder at most: ticked here, it leaves the one it was in.
TabbedOverlayScreen::Tab LibraryScreen::folderTab(const Folder& folder) {
    Tab tab;
    tab.name = folder.name;
    tab.glyph = TabGlyph::Folders;

    SettingItem head;
    head.type = ItemType::Action;
    head.label = folder.name;
    head.description = tr("library.folder_desc", "Tick the games that go in it.");
    head.buttonLabel = tr("hint.options", "Options");
    head.onChange = [this, id = folder.id](SettingItem&) { m_host.folderOptions(id); };
    tab.items.push_back(std::move(head));

    addTiles(tab, Entry::Kind::App, tr("library.apps", "Games and apps"),
             [this, id = folder.id](std::uint64_t app) { return m_host.folderOf(app) == id; },
             [this, id = folder.id](std::uint64_t app, bool in) {
                 if (!m_host.setInFolder(app, id, in)) return requestToast(tr("library.folder_full", "This folder is full."));
                 m_tabs[static_cast<std::size_t>(hiddenTabIndex())] = hiddenTab(); // those in a folder are not there
             },
             kCheck, false, folder.id);
    return tab;
}

TabbedOverlayScreen::Tab LibraryScreen::groupTab(int group, const Group& info) {
    Tab tab;
    tab.name = info.name;
    tab.glyph = static_cast<TabGlyph>(info.icon);

    SettingItem head;
    head.type = ItemType::Action;
    head.label = info.name;
    head.description = tr("library.group_desc", "Tick what you want to see in this group.");
    head.buttonLabel = tr("library.options", "Name and icon");
    head.onChange = [this](SettingItem&) { openOptions(!m_options); };
    tab.items.push_back(std::move(head));

    const auto option = [&](SettingItem item) {
        item.indentLevel = 1;
        item.hidden = !m_options;
        tab.items.push_back(std::move(item));
    };
    SettingItem name;
    name.type = ItemType::Action;
    name.label = tr("groups.name", "Name of the group");
    name.buttonLabel = tr("groups.rename", "Rename");
    name.onChange = [this, group](SettingItem&) { m_host.rename(group); };
    option(std::move(name));

    SettingItem icon;
    icon.type = ItemType::Toggle;
    icon.suppressToggleSfx = true;
    icon.label = tr("library.icon", "Icon");
    icon.checkGlyphs.assign(std::begin(kIcons), std::end(kIcons));
    icon.checkColumns = kIconColumns;
    icon.extraHeight = kIconLine * static_cast<float>(icon.linesOfChecks());
    icon.checkOn = [this, group](int index) {
        return group < static_cast<int>(m_tabs.size())
            && static_cast<std::uint32_t>(m_tabs[static_cast<std::size_t>(group)].glyph) == kIcons[index];
    };
    icon.drawCard = [this](nxui::Renderer& ren, const nxui::Rect& area, int index, bool on, const nxui::Theme& theme, float opacity) {
        switchu::material::drawCentered(ren, m_iconFont, kIcons[index], area.center(),
                                        (on ? theme.textPrimary : theme.textSecondary).withAlpha(opacity), 28.f);
    };
    icon.onChange = [this, group](SettingItem& self) {
        const std::uint32_t chosen = kIcons[std::clamp(self.actionButtonFocus, 0, static_cast<int>(std::size(kIcons)) - 1)];
        m_tabs[static_cast<std::size_t>(group)].glyph = static_cast<TabGlyph>(chosen);
        m_host.setIcon(group, chosen);
        if (m_activateSfxCb) m_activateSfxCb();
    };
    option(std::move(icon));

    SettingItem place;
    place.type = ItemType::Action;
    place.label = tr("library.move", "Move group");
    place.enabled = m_groups > 1;
    place.buttonLabel = tr("groups.up", "Move up");
    place.buttonGlyph = 0xE5D8; // arrow_upward
    place.secondaryButtonLabel = tr("groups.down", "Move down");
    place.secondaryGlyph = 0xE5DB; // arrow_downward
    const auto step = [this, group](int by) {
        if (!m_host.move(group, by)) return;
        m_tabIndex = group + by;
        refreshSoon(); // not now: this row is one of those made again
    };
    place.onChange = [step](SettingItem&) { step(-1); };
    place.onSecondary = [step](SettingItem&) { step(1); };
    option(std::move(place));

    SettingItem remove;
    remove.type = ItemType::Action;
    remove.label = tr("groups.delete", "Delete group");
    remove.description = tr("groups.delete_desc", "Its apps stay on HOME.");
    remove.buttonLabel = tr("button.delete", "Delete");
    remove.destructive = true;
    remove.onChange = [this, group](SettingItem&) { m_host.remove(group); };
    option(std::move(remove));

    const auto in = [this, group](std::uint64_t id) { return m_host.inGroup(id, group); };
    const auto set = [this, group](std::uint64_t id, bool on) { m_host.setInGroup(id, group, on); };
    addTiles(tab, Entry::Kind::App, tr("library.apps", "Games and apps"), in, set, kCheck, false);
    addTiles(tab, Entry::Kind::Folder, tr("library.folders", "Folders"), in, set, kCheck, false);
    addTiles(tab, Entry::Kind::Widget, tr("library.widgets", "Widgets"), in, set, kCheck, false);
    return tab;
}

TabbedOverlayScreen::Tab LibraryScreen::hiddenTab() {
    Tab tab;
    tab.name = tr("library.hidden", "Hidden");
    tab.glyph = static_cast<TabGlyph>(kHiddenGlyph);

    if (m_views.size() > 1) {
        SettingItem view;
        view.type = ItemType::Selector;
        view.label = tr("page_tools.view", "View");
        view.description = tr("library.view_desc", "Each view of HOME hides its own.");
        for (const HomeView each : m_views)
            view.options.push_back(each == HomeView::Grid ? tr("page_tools.view_grid", "Grid")
                                   : each == HomeView::Row ? tr("page_tools.view_row", "One row")
                                                           : tr("game.view_cartridges", "Shelf"));
        view.intVal = static_cast<int>(std::find(m_views.begin(), m_views.end(), m_view) - m_views.begin());
        view.onChange = [this](SettingItem& self) {
            m_view = m_views[static_cast<std::size_t>(std::clamp(self.intVal, 0, static_cast<int>(m_views.size()) - 1))];
            refreshSoon();
        };
        tab.items.push_back(std::move(view));
    }
    SettingItem all;
    all.type = ItemType::Action;
    all.label = tr("page_tools.show_all_hidden", "Show them all");
    all.description = tr("library.hide_desc", "What you tick is not on HOME in this view. In its groups it always is.");
    all.buttonLabel = tr("library.show", "Show");
    all.onChange = [this](SettingItem&) {
        for (const Entry& entry : m_entries)
            if (canHide(entry) && m_host.hidden(entry.id, m_view)) m_host.setHidden(entry.id, m_view, false);
        recount();
    };
    tab.items.push_back(std::move(all));

    const auto on = [this](std::uint64_t id) { return m_host.hidden(id, m_view); };
    const auto set = [this](std::uint64_t id, bool hide) { m_host.setHidden(id, m_view, hide); };
    addTiles(tab, Entry::Kind::App, tr("library.apps", "Games and apps"), on, set, kHiddenGlyph, true);
    addTiles(tab, Entry::Kind::Widget, tr("library.widgets", "Widgets"), on, set, kHiddenGlyph, true);
    return tab;
}

void LibraryScreen::addTiles(Tab& tab, Entry::Kind kind, std::string label, std::function<bool(std::uint64_t)> on,
                             std::function<void(std::uint64_t, bool)> set, std::uint32_t badge, bool onIsDim,
                             std::uint32_t folder) {
    std::vector<int> shown; // of m_entries
    for (int i = 0; i < static_cast<int>(m_entries.size()); ++i) {
        const Entry& entry = m_entries[static_cast<std::size_t>(i)];
        if (entry.kind == kind && (!onIsDim || canHide(entry))) shown.push_back(i);
    }
    // Hidden ones, or those of the folder, first: they are what is looked for there. (As it
    // opens, not at each tick.)
    if (onIsDim || folder != 0)
        std::stable_partition(shown.begin(), shown.end(),
                              [&](int i) { return on(m_entries[static_cast<std::size_t>(i)].id); });
    if (shown.empty()) return;

    SettingItem tiles;
    tiles.type = ItemType::Toggle;
    tiles.label = std::move(label);
    for (const int i : shown) tiles.options.push_back(m_entries[static_cast<std::size_t>(i)].name);
    tiles.checkGlyphs.assign(shown.size(), badge);
    tiles.checkColumns = isPortraitCanvas() ? 4 : kColumns;
    tiles.extraHeight = (kTileLine + (folder != 0 ? kNoteLine : 0.f)) * static_cast<float>(tiles.linesOfChecks());
    const auto at = [this, shown](int index) -> const Entry& {
        return m_entries[static_cast<std::size_t>(shown[static_cast<std::size_t>(index)])];
    };
    tiles.checkOn = [at, on](int index) { return on(at(index).id); };
    if (folder != 0)
        tiles.checkNote = [this, at, folder](int index) -> std::string { // the one it would leave
            const std::uint32_t other = m_host.folderOf(at(index).id);
            const int slot = other == 0 || other == folder ? 0 : slotOf(other);
            if (slot == 0) return {};
            std::string note = tr("library.in_folder", "in {0}");
            if (const auto hole = note.find("{0}"); hole != std::string::npos)
                note.replace(hole, 3, m_folders[static_cast<std::size_t>(slot - foldersAt())].name);
            return note;
        };
    tiles.drawCard = [this, at, onIsDim](nxui::Renderer& ren, const nxui::Rect& area, int index, bool ticked, const nxui::Theme&,
                                         float opacity) {
        m_host.draw(ren, area, at(index), ticked == onIsDim ? opacity * 0.4f : opacity);
    };
    tiles.onChange = [this, at, on, set](SettingItem& self) {
        const std::uint64_t id = at(std::clamp(self.actionButtonFocus, 0, self.checkCount() - 1)).id;
        set(id, !on(id));
        recount();
    };
    tab.items.push_back(std::move(tiles));
}
