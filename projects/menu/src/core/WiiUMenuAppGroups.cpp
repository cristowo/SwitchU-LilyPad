// WiiUMenuApp: the groups of HOME. Each shows only what the player put in it, in
// the view in use; L and R, or a touch on a name, go from one to another.

#include "WiiUMenuApp.hpp"
#include "DebugLog.hpp"
#include "HomeOrder.hpp"
#include "widgets/GlossyIcon.hpp"
#include "widgets/MaterialIcon.hpp"
#include <nxui/core/I18n.hpp>
#include <algorithm>
#include <set>

using switchu::widgets::isWidgetTitleId;
using switchu::widgets::widgetIdFromTitleId;
using switchu::widgets::widgetTitleId;

namespace {
constexpr int kMaxGroupName = 24;

std::string tr(const char* key, const char* english) { return nxui::I18n::instance().tr(key, english); }

std::string trimmed(const std::string& text) {
    const auto from = text.find_first_not_of(" \t\r\n");
    return from == std::string::npos ? std::string() : text.substr(from, text.find_last_not_of(" \t\r\n") - from + 1);
}
} // namespace

const AppConfig::Group* WiiUMenuApp::shownGroup() const {
    return m_group >= 0 && m_group < static_cast<int>(m_config.groups.size())
        ? &m_config.groups[static_cast<std::size_t>(m_group)] : nullptr;
}

std::string WiiUMenuApp::groupName(int group) const {
    return group >= 0 && group < static_cast<int>(m_config.groups.size())
        ? m_config.groups[static_cast<std::size_t>(group)].name : tr("groups.all", "All");
}

// Whether the view on screen can show this, that is (still) on the console.
bool WiiUMenuApp::groupShows(std::uint64_t id) const {
    if (isWidgetTitleId(id)) {
        const auto* widget = m_widgetStore.find(widgetIdFromTitleId(id));
        return widget && !switchu::widgets::supportedSizes(widget->type, m_appLayoutMode).empty();
    }
    return isFolderTitleId(id) ? m_folderStore.find(folderIdFromTitleId(id)) != nullptr : installedApp(id) != nullptr;
}

std::vector<std::uint64_t> WiiUMenuApp::groupTitles(const AppConfig::Group& group, bool folders) const {
    std::vector<std::uint64_t> found;
    const auto add = [&](std::uint64_t id) {
        if (!isWidgetTitleId(id) && isFolderTitleId(id) == folders && groupShows(id)) found.push_back(id);
    };
    for (const std::uint64_t id : group.titles) {
        add(id);
        if (const auto* folder = isFolderTitleId(id) ? m_folderStore.find(folderIdFromTitleId(id)) : nullptr; folder && !folders)
            for (const std::uint64_t inside : folder->titleIds) add(inside);
    }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    return found;
}

std::vector<WiiUMenuApp::GroupScope> WiiUMenuApp::groupScopes(std::uint64_t id) const {
    std::vector<GroupScope> scopes;
    for (int i = 0; i < static_cast<int>(m_config.groups.size()); ++i) {
        auto titles = groupTitles(m_config.groups[static_cast<std::size_t>(i)], isFolderTitleId(id));
        if (titles.size() < 2 || !std::binary_search(titles.begin(), titles.end(), id)) continue; // only itself, or not in it
        if (i == m_group) return {{i, std::move(titles)}};
        // ponytail: as many as the dialog has room for; a list, if someone has it in more
        if (scopes.size() < 3) scopes.push_back({i, std::move(titles)});
    }
    return scopes;
}

std::vector<AppEntry> WiiUMenuApp::groupEntries(const AppConfig::Group& group) {
    std::vector<AppEntry> entries;
    for (const std::uint64_t id : group.titles) {
        if (!groupShows(id)) continue;
        entries.push_back(isWidgetTitleId(id) ? widgetEntry(*m_widgetStore.find(widgetIdFromTitleId(id)))
            : isFolderTitleId(id) ? folderEntry(*m_folderStore.find(folderIdFromTitleId(id)))
            : appEntry(*installedApp(id)));
    }
    return entries;
}

GridModel WiiUMenuApp::buildGroupModel(const AppConfig::Group& group) {
    auto entries = groupEntries(group);
    sortHomeRow(entries, m_config.sortMode, [this](const AppEntry& entry) { return lastOpenedAt(entry); });
    GridModel model;
    if (m_appLayoutMode == AppLayoutMode::DynamicLine) {
        for (auto& entry : entries) model.addEntry(std::move(entry));
        return model;
    }
    std::vector<switchu::widgets::WidgetSize> sizes;
    for (const auto& entry : entries) sizes.push_back({entry.widgetColumns, entry.widgetRows});
    for (const int cell : switchu::widgets::packTiles(sizes, activeGridColumns(), activeGridRows())) {
        AppEntry entry;
        if (cell >= 0) entry = std::move(entries[static_cast<std::size_t>(cell)]);
        else if (cell == switchu::widgets::kCoveredCell) entry.kind = GridEntryKind::WidgetContinuation;
        model.addEntry(std::move(entry));
    }
    return model;
}

bool WiiUMenuApp::groupSwitchAvailable() {
    if (!m_grid || m_config.groups.empty() || m_openFolderId != 0 || m_folderCaptureRequested || m_editMode
        || m_pageMoveMode || m_sidebarMoving || m_navigator.route() != switchu::navigation::Route::Home
        || focusRoot() != &rootBox() || m_grid->isLayoutMorphing()
        || m_layoutTransition.kind != LayoutTransitionKind::Idle)
        return false;
    if (m_group >= 0) return true;
    for (int i = 0; i < static_cast<int>(m_config.groups.size()); ++i)
        if (!groupEmpty(i)) return true;
    return false;
}

bool WiiUMenuApp::groupEmpty(int group) const {
    const auto& titles = m_config.groups[static_cast<std::size_t>(group)].titles;
    return std::none_of(titles.begin(), titles.end(), [this](auto id) { return groupShows(id); });
}

void WiiUMenuApp::stepGroup(int by) { // All is between the last and the first
    const int count = static_cast<int>(m_config.groups.size());
    int next = m_group;
    do {
        next += by;
        if (next >= count) next = -1;
        if (next < -1) next = count - 1;
    } while (next >= 0 && groupEmpty(next));
    showGroup(next);
}

void WiiUMenuApp::showGroup(int group) {
    if (group == m_group || group >= static_cast<int>(m_config.groups.size())) return;
    setGroup(group);
    m_audio.playSfx(Sfx::PageChange);
    m_accessibility.announce(groupName(m_group), true, true);
}

// Shows it, on the same game if it is there too (or on the folder it is in).
void WiiUMenuApp::setGroup(int group) {
    if (!m_grid || m_openFolderId != 0) return;
    auto* current = focusManager().current();
    const int at = m_grid->focusedGlobalIndex();
    std::uint64_t focus = at >= 0 && at < m_model.count() ? m_model.at(at).titleId : 0;
    m_group = group;
    GridModel model = buildRootFolderModel();
    const auto has = [&model](std::uint64_t id) {
        return id != 0 && std::any_of(model.entries().begin(), model.entries().end(),
                                      [id](const AppEntry& entry) { return entry.titleId == id; });
    };
    if (!has(focus)) focus = folderTitleId(m_folderStore.folderForTitle(focus));
    if (!has(focus)) {
        const auto first = std::find_if(model.entries().begin(), model.entries().end(),
                                        [](const AppEntry& entry) { return entry.titleId != 0; });
        focus = first != model.entries().end() ? first->titleId : 0;
    }
    DebugLog::log("[groups] %d of %zu, %d cells", m_group, m_config.groups.size(), model.count());
    const bool onGrid = !current || current->tag() == "glossy_icon" || current == m_grid.get();
    applyDisplayModel(std::move(model), focus, false, {}, true);
    if (!onGrid && isCurrentFocusableWidget(current)) { // on the panel, or the bar: it stays
        m_suppressNextNavigateSfx = true;
        focusManager().setFocus(current);
        updateCursor();
    }
    syncPageIndicator();
    if (m_layoutDirty) saveMenuLayout();
}

std::vector<settings::shells::GroupTick> WiiUMenuApp::groupTicks(std::uint64_t id) const {
    std::vector<settings::shells::GroupTick> ticks;
    for (const auto& group : m_config.groups) ticks.push_back({group.name, group.has(id)});
    return ticks;
}

void WiiUMenuApp::setInGroup(std::uint64_t id, int group, bool in) {
    if (group < 0 || group >= static_cast<int>(m_config.groups.size())) return;
    auto& titles = m_config.groups[static_cast<std::size_t>(group)].titles;
    std::erase(titles, id);
    if (in) titles.push_back(id);
    m_groupsDirty |= group == m_group;
    syncPageIndicator(); // (one that was empty until now, or is from now on)
    queueConfigSave();
}

void WiiUMenuApp::joinShownGroup(std::uint64_t id) {
    if (shownGroup()) setInGroup(id, m_group, true);
}

void WiiUMenuApp::leaveGroups(std::uint64_t id) {
    for (int i = 0; i < static_cast<int>(m_config.groups.size()); ++i)
        if (m_config.groups[static_cast<std::size_t>(i)].has(id)) setInGroup(id, i, false);
}

// A folder or a widget that is no more: its number may be given to a new one, that
// nobody put there. (An uninstalled app stays: it may come back.)
void WiiUMenuApp::pruneGroups() {
    for (auto& group : m_config.groups)
        std::erase_if(group.titles, [this](std::uint64_t id) {
            return isWidgetTitleId(id) ? m_widgetStore.find(widgetIdFromTitleId(id)) == nullptr
                : isFolderTitleId(id) && m_folderStore.find(folderIdFromTitleId(id)) == nullptr;
        });
}

// The one on screen has changed, and nothing covers it any more.
void WiiUMenuApp::settleGroups() {
    if (m_groupsDirty) setGroup(m_group); // (in a folder, it is made again on the way out)
}

int WiiUMenuApp::tileAnchorAt(int cell) const {
    if (!m_grid || cell < 0 || cell >= m_model.count()) return -1;
    if (m_model.at(cell).titleId != 0) return cell;
    if (m_model.at(cell).kind != GridEntryKind::WidgetContinuation) return -1;
    const int columns = std::max(1, m_grid->columns()), perPage = columns * std::max(1, m_grid->rowsPerPage());
    const int start = cell / perPage * perPage, x = cell % perPage % columns, y = cell % perPage / columns;
    for (int at = start; at < cell; ++at) {
        const auto& entry = m_model.at(at);
        const int left = at % perPage % columns, top = at % perPage / columns;
        if (entry.titleId != 0 && x >= left && x < left + std::max(1, entry.widgetColumns)
            && y >= top && y < top + std::max(1, entry.widgetRows))
            return at;
    }
    return -1;
}

// A group has no empty cells to keep: the one in hand takes the place, in the
// order, of the one it is dropped on, and the rest close up.
bool WiiUMenuApp::placeInGroup(int target) {
    auto& group = m_config.groups[static_cast<std::size_t>(m_group)];
    std::vector<std::uint64_t> order;
    for (const std::uint64_t id : group.titles)
        if (groupShows(id)) order.push_back(id);
    const auto held = std::find(order.begin(), order.end(), m_editHeldTitleId);
    if (held == order.end()) return false;

    const int anchor = tileAnchorAt(target);
    std::size_t place = 0;
    if (anchor >= 0) {
        const auto other = std::find(order.begin(), order.end(), m_model.at(anchor).titleId);
        if (other == order.end()) return false;
        if (other == held) return true;
        place = static_cast<std::size_t>(other - order.begin());
    } else {
        for (int i = 0; i < target; ++i)
            place += m_model.at(i).titleId != 0 && m_model.at(i).titleId != m_editHeldTitleId;
    }
    order.erase(held);
    order.insert(order.begin() + static_cast<std::ptrdiff_t>(std::min(place, order.size())), m_editHeldTitleId);
    if (!storeRowOrder(group.titles, order)) return false;
    queueConfigSave();

    detachEditSourceIcon();
    unbindEditActions();
    GridModel model = buildRootFolderModel();
    for (int i = 0; i < model.count(); ++i)
        if (model.at(i).titleId == m_editHeldTitleId) m_editSourceIndex = m_editTargetIndex = i;
    applyDisplayModel(std::move(model), m_editHeldTitleId, false);
    reattachEditSourceIcon();
    if (auto* focused = m_grid->focusManager().current()) {
        focusManager().setFocus(focused);
        if (focused->tag() == "glossy_icon") bindEditActions(static_cast<GlossyIcon*>(focused));
    }
    return true;
}

void WiiUMenuApp::showMenuBesideGrid(std::string title, std::vector<ContextMenu::Item> items, int selected,
                                     std::function<void()> onCancel) {
    const nxui::Rect content = m_grid->contentRect();
    if (!m_contextMenu->isActive()) {
        m_contextMenuReturnFocus = focusManager().current();
        m_audio.playSfx(Sfx::ModalShow);
    }
    m_contextMenu->show({content.x, content.y + content.height * 0.5f, 1.f, 1.f}, std::move(title), std::move(items),
                        selected, std::move(onCancel));
    focusManager().setFocus(m_contextMenu.get());
}

std::uint32_t WiiUMenuApp::pendingFolderOf(std::uint64_t id) const {
    const auto chosen = m_pendingFolders.find(id);
    return chosen != m_pendingFolders.end() ? chosen->second : m_folderStore.folderForTitle(id);
}

bool WiiUMenuApp::setPendingFolder(std::uint64_t id, std::uint32_t folder, bool in) {
    const std::uint32_t from = m_folderStore.folderForTitle(id);
    if (!in) { // back to the one it came from, if that is another
        m_pendingFolders[id] = from == folder ? 0 : from;
        return true;
    }
    const auto* to = m_folderStore.find(folder);
    if (!to) return false;
    std::size_t inside = to->titleCount();
    for (const auto& [title, chosen] : m_pendingFolders) {
        const bool was = m_folderStore.folderForTitle(title) == folder;
        if (was && chosen != folder) --inside;
        else if (!was && chosen == folder) ++inside;
    }
    if (from != folder && inside >= m_folderStore.capacity(*to)) return false;
    m_pendingFolders[id] = folder;
    return true;
}

// Before the hidden ones: one that leaves its folder can be hidden, in one it can't.
void WiiUMenuApp::settleFolders() {
    auto chosen = std::exchange(m_pendingFolders, {});
    std::erase_if(chosen, [this](const auto& app) { return m_folderStore.folderForTitle(app.first) == app.second; });
    if (chosen.empty()) return;
    std::set<std::uint32_t> changed;
    for (const auto& [id, folder] : chosen) // all out first: it is room for the others
        if (const std::uint32_t from = m_folderStore.folderForTitle(id)) {
            m_folderStore.removeTitle(from, id);
            changed.insert(from);
        }
    for (const auto& [id, folder] : chosen) {
        if (folder == 0 || !m_folderStore.addTitle(folder, id)) continue;
        changed.insert(folder);
        m_pendingHiddenViews.erase(id);
    }
    DebugLog::log("[folders] %zu apps moved, %zu folders changed", chosen.size(), changed.size());
    if (!saveFoldersOrReport("organize")) { // all as it was
        m_dialogReturnFocus = m_grid->focusManager().current();
        return;
    }
    for (auto* slots : {&m_layoutSlots, &m_portraitLayoutSlots}) // those in a folder leave their place on HOME
        for (auto& slot : *slots)
            if (chosen.count(slot) && m_folderStore.folderForTitle(slot) != 0) slot = 0;
    for (const std::uint32_t folder : changed) refreshFolderPeekComposite(folder);
    m_layoutDirty = true;
    if (m_openFolderId == 0) m_groupsDirty = true; // HOME is made again with them, in settleGroups()
    else if (changed.count(m_openFolderId)) {
        const int at = m_grid->focusedGlobalIndex();
        const std::uint64_t focus = at >= 0 && at < m_model.count() ? m_model.at(at).titleId : 0;
        applyDisplayModel(buildOpenFolderModel(m_openFolderId),
                          m_folderStore.folderForTitle(focus) == m_openFolderId ? focus : 0, false);
    }
    if (m_openFolderId != 0) saveMenuLayout();
}

void WiiUMenuApp::createLibraryFolder() {
    requestTextEntry(tr("library.new_folder", "New folder"), tr("folder.name_guide", "Enter a folder name"), {}, 48, false,
        [this](const std::string& typed) {
            const std::string name = trimmed(typed);
            if (name.empty()) return;
            const std::uint32_t id = m_folderStore.create(name);
            if (id == 0 || !saveFoldersOrReport("create")) return;
            joinShownGroup(folderTitleId(id));
            m_groupsDirty = true; // it has its place as HOME is made again
            m_library->setEntries(libraryEntries());
            m_library->showFolder(id); // what goes in it, next
        });
}

std::vector<LibraryScreen::Entry> WiiUMenuApp::libraryEntries() const {
    using Entry = LibraryScreen::Entry;
    std::vector<Entry> entries;
    for (const auto& app : m_allApps) entries.push_back({app.titleId, app.title, Entry::Kind::App, kEveryHomeView});
    for (const auto& folder : m_folderStore.all())
        entries.push_back({folderTitleId(folder.id), folder.name, Entry::Kind::Folder, 0u});
    for (const auto& widget : m_widgetStore.all())
        entries.push_back({widgetTitleId(widget.id), widgetTitle(widget), Entry::Kind::Widget,
                           switchu::widgets::supportedSizes(widget.type, AppLayoutMode::DynamicLine).empty()
                               ? kEveryHomeView & ~homeViewBit(HomeView::Row) : kEveryHomeView});
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        return foldText(a.name) < foldText(b.name);
    });
    return entries;
}

// + > Groups, or > Hidden: the library, on that group or on the hidden ones. A folder's
// options open it on what the folder has.
void WiiUMenuApp::openLibrary(int group, std::uint32_t folder) {
    m_contextMenu->hide();
    if (!m_library) {
        m_library = std::make_shared<LibraryScreen>();
        m_overlayLayer->addChild(m_library);
        raiseOverlays(); // "delete it?"
        m_library->setFont(&m_fontNormal);
        m_library->setSmallFont(&m_fontSmall);
        m_library->setIconFont(&m_fontMaterial);
        m_library->onNavigateSfx([this]() { m_audio.playSfx(Sfx::Navigate); });
        m_library->onActivateSfx([this]() { m_audio.playSfx(Sfx::Activate); });
        m_library->onCloseSfx([this]() { m_audio.playSfx(Sfx::ModalHide); });
        m_library->onToggleSfx([this](bool on) { m_audio.playSfx(on ? Sfx::ThemeToggle : Sfx::ToggleOff); });
        m_library->onAccessibilityAnnouncement([this](const std::string& text) { m_accessibility.announce(text); });
        m_library->onAccessibilityStructuredAnnouncement(
            [this](const std::string& context, const std::string& position, const std::string& summary,
                   bool forceRepeat, bool forceContext) {
                m_accessibility.announceStructuredFocus(context, position, summary, forceRepeat, forceContext);
            });
        m_library->onClosed([this]() {
            m_navigator.routeDidClose(switchu::navigation::Route::Library);
            settleFolders();
            settleHiddenViews();
            if (m_navigator.route() != switchu::navigation::Route::Home) return; // another screen took over
            if (m_dialog->isActive()) return; // it could not be saved
            paceShelfAfterOverlayClose();
            if (auto* focused = m_grid->focusManager().current()) focusManager().setFocus(focused);
        });
    }
    m_library->setTheme(&m_theme);
    m_library->setCanvasSize(m_homeLayout.logicalW(), m_homeLayout.logicalH());
    m_library->setInstantCursorMotion(m_config.cursorMotionMode == 1);
    m_library->setAccessibilityVoiceEnabled(m_config.accessibilityEnabled);
    m_library->setAccessibilitySpeechPreferences(m_config.accessibilitySpeakHints, m_config.accessibilitySpeakPosition);

    const unsigned off = hiddenHomeViews(m_config.hiddenViews) & ~homeViewBit(homeView());
    std::vector<HomeView> views;
    for (const HomeView view : {HomeView::Grid, HomeView::Row, HomeView::Cartridges})
        if (!(off & homeViewBit(view))) views.push_back(view);

    LibraryScreen::Host host;
    host.groups = [this]() {
        std::vector<LibraryScreen::Group> groups;
        for (const auto& group : m_config.groups) groups.push_back({group.name, group.icon});
        return groups;
    };
    host.folders = [this]() {
        std::vector<LibraryScreen::Folder> folders;
        for (const auto& each : m_folderStore.all()) folders.push_back({each.id, each.name});
        return folders;
    };
    host.folderOf = [this](std::uint64_t id) { return pendingFolderOf(id); };
    host.setInFolder = [this](std::uint64_t id, std::uint32_t to, bool in) { return setPendingFolder(id, to, in); };
    host.createFolder = [this]() { createLibraryFolder(); };
    host.folderOptions = [this](std::uint32_t id) {
        settleFolders(); // what they say and show of it
        m_library->hide();
        if (!m_dialog->isActive()) showFolderContextMenu(id); // (it could not be saved)
    };
    host.count = [this](int at) {
        const auto& titles = m_config.groups[static_cast<std::size_t>(at)].titles;
        return static_cast<int>(std::count_if(titles.begin(), titles.end(),
            [this](auto id) { return groupShows(id) || (isWidgetTitleId(id) && m_widgetStore.find(widgetIdFromTitleId(id))); }));
    };
    host.inGroup = [this](std::uint64_t id, int at) {
        return at < static_cast<int>(m_config.groups.size()) && m_config.groups[static_cast<std::size_t>(at)].has(id);
    };
    host.setInGroup = [this](std::uint64_t id, int at, bool in) { setInGroup(id, at, in); };
    // Applied as it closes, all at once.
    const auto hiddenFrom = [this](std::uint64_t id) {
        if (const auto chosen = m_pendingHiddenViews.find(id); chosen != m_pendingHiddenViews.end()) return chosen->second;
        const auto now = m_config.hiddenApps.find(id);
        return now == m_config.hiddenApps.end() ? 0u : now->second;
    };
    host.hidden = [hiddenFrom](std::uint64_t id, HomeView view) { return (hiddenFrom(id) & homeViewBit(view)) != 0; };
    host.setHidden = [this, hiddenFrom](std::uint64_t id, HomeView view, bool hide) {
        const unsigned now = hiddenFrom(id);
        m_pendingHiddenViews[id] = hide ? now | homeViewBit(view) : now & ~homeViewBit(view);
    };
    host.create = [this]() { createGroup(); };
    host.rename = [this](int at) { renameGroup(at); };
    host.remove = [this](int at) { askDeleteGroup(at); };
    host.move = [this](int at, int by) { return moveGroup(at, by); };
    host.setIcon = [this](int at, std::uint32_t icon) {
        m_config.groups[static_cast<std::size_t>(at)].icon = icon;
        queueConfigSave();
    };
    host.draw = [this](nxui::Renderer& ren, const nxui::Rect& area, const LibraryScreen::Entry& entry, float opacity) {
        drawLibraryEntry(ren, area, entry.id, opacity);
    };
    m_library->prepare(std::move(host), libraryEntries(), std::move(views), homeView(), group, folder);
    m_audio.playSfx(Sfx::ModalShow);
    m_navigator.navigate(switchu::navigation::Route::Library);
    m_library->show();
    focusManager().setFocus(m_library.get());
}

void WiiUMenuApp::drawLibraryEntry(nxui::Renderer& ren, const nxui::Rect& area, std::uint64_t id, float opacity) {
    if (isFolderTitleId(id)) {
        const std::uint32_t folderId = folderIdFromTitleId(id);
        if (const auto* folder = m_folderStore.find(folderId))
            drawFolderFace(ren, area, folderId, folderStyle(folderId), folder->colorIndex, false, 0.f, opacity);
        return;
    }
    std::uint32_t glyph = 0xE5C3; // apps: its icon isn't read yet
    if (const auto* widget = isWidgetTitleId(id) ? m_widgetStore.find(widgetIdFromTitleId(id)) : nullptr) {
        glyph = WidgetEditScreen::typeGlyph(widget->type);
    } else if (nxui::Texture* icon = folderPeekTexture(id, false)) {
        m_libraryIcons.insert(id);
        ren.drawTextureRounded(icon, area, 12.f, nxui::Color::white().withAlpha(opacity));
        return;
    }
    ren.drawRoundedRect(area, m_theme.textPrimary.withAlpha(0.08f * opacity), 12.f);
    switchu::material::drawCentered(ren, &m_fontMaterial, glyph, area.center(),
                                    m_theme.textSecondary.withAlpha(opacity), area.height * 0.45f);
}

bool WiiUMenuApp::moveGroup(int group, int by) {
    const int to = group + by, count = static_cast<int>(m_config.groups.size());
    if (group < 0 || group >= count || to < 0 || to >= count) return false;
    std::swap(m_config.groups[static_cast<std::size_t>(group)], m_config.groups[static_cast<std::size_t>(to)]);
    if (m_group == group) m_group = to;
    else if (m_group == to) m_group = group;
    syncPageIndicator();
    queueConfigSave();
    return true;
}

void WiiUMenuApp::renameGroup(int group) {
    requestTextEntry(tr("groups.rename", "Rename"), tr("groups.name", "Name of the group"), groupName(group), kMaxGroupName, false,
        [this, group](const std::string& typed) {
            const std::string text = trimmed(typed);
            if (text.empty() || group >= static_cast<int>(m_config.groups.size())) return;
            m_config.groups[static_cast<std::size_t>(group)].name = freeGroupName(text, group);
            queueConfigSave();
            syncPageIndicator();
            m_library->refreshTranslations();
        });
}

// + > Find a game: by a part of its name, to go to it on HOME.
void WiiUMenuApp::searchGame() {
    m_contextMenu->hide();
    const auto go = [this](std::uint64_t id) {
        if (findTitleIndex(id) < 0 && shownGroup()) setGroup(-1); // not in this group
        focusTitle(id);
    };
    requestTextEntry(tr("page_tools.search", "Find a game"), tr("page_tools.search_name", "Its name, or a part of it"), {}, 40, false,
        [this, go](const std::string& typed) {
            const std::string wanted = foldText(trimmed(typed));
            if (wanted.empty()) return;
            std::vector<ContextMenu::Item> found;
            std::uint64_t only = 0;
            for (const auto& app : m_allApps) {
                if (foldText(app.title).find(wanted) == std::string::npos) continue;
                if (m_folderStore.folderForTitle(app.titleId) == 0 && isHiddenApp(app.titleId)) continue;
                only = app.titleId;
                found.push_back({app.title, [this, go, id = app.titleId]() {
                    m_contextMenu->hide();
                    go(id);
                }});
            }
            if (found.size() == 1) return go(only);
            if (found.empty()) {
                m_dialog->show(tr("page_tools.search", "Find a game"),
                               tr("page_tools.search_none", "This view has no game with that name."),
                               {{tr("button.ok", "OK"), {}, true}});
                m_dialogReturnFocus = focusManager().current();
                focusManager().setFocus(m_dialog.get());
                m_audio.playSfx(Sfx::ModalShow);
                return;
            }
            std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return titleLess(a.label, b.label); });
            showMenuBesideGrid(trimmed(typed), std::move(found), 0, {});
        });
}

// Two with the same name could not be told apart: the second is "Name 2".
std::string WiiUMenuApp::freeGroupName(const std::string& text, int own) const {
    const auto taken = [&](const std::string& name) {
        if (name == groupName(-1)) return true;
        for (int i = 0; i < static_cast<int>(m_config.groups.size()); ++i)
            if (i != own && groupName(i) == name) return true;
        return false;
    };
    std::string name = text;
    for (int n = 2; taken(name); ++n) name = text + " " + std::to_string(n);
    return name;
}

void WiiUMenuApp::createGroup() {
    requestTextEntry(tr("groups.new", "New group"), tr("groups.name", "Name of the group"), {}, kMaxGroupName, false,
        [this](const std::string& typed) {
            const std::string text = trimmed(typed);
            if (text.empty() || m_config.groups.size() >= AppConfig::kMaxGroups) return;
            m_config.groups.push_back({freeGroupName(text, -1), {}});
            queueConfigSave();
            syncPageIndicator();
            m_library->showGroup(static_cast<int>(m_config.groups.size()) - 1, true); // what goes in it, next
        });
}

void WiiUMenuApp::askDeleteGroup(int group) {
    m_dialogReturnFocus = m_library.get();
    m_dialog->show(tr("groups.delete", "Delete group"),
        groupName(group) + "\n" + tr("groups.delete_desc", "Its apps stay on HOME."),
        {{tr("button.cancel", "Cancel"), {}, true},
         {tr("button.delete", "Delete"), [this, group]() {
              if (group >= static_cast<int>(m_config.groups.size())) return;
              m_config.groups.erase(m_config.groups.begin() + group);
              queueConfigSave();
              if (m_group == group) {
                  m_group = -1; // on to All, as the window closes
                  m_groupsDirty = true;
              } else if (m_group > group) --m_group;
              syncPageIndicator();
              m_library->showGroup(std::min(group, static_cast<int>(m_config.groups.size()) - 1), false);
              m_audio.playSfx(Sfx::ConfirmPositive);
          }, true}}, 0, {});
    focusManager().setFocus(m_dialog.get());
    m_audio.playSfx(Sfx::ModalShow);
}

// The looks of HOME the player keeps: Customize > HOME menu.
int WiiUMenuApp::lookInUse() const {
    const HomeLook& now = m_config;
    const HomeView view = lookView();
    const auto at = std::find_if(m_config.looks.begin(), m_config.looks.end(),
                                 [&](const SavedLook& saved) {
        return saved.view == view && saved.look == now
            && (!saved.order || (saved.order->sortMode == m_config.sortMode && sameOrder(*saved.order, homeOrder())));
    });
    return at == m_config.looks.end() ? -1 : static_cast<int>(at - m_config.looks.begin());
}

void WiiUMenuApp::saveLook() {
    const auto named = [this](const std::string& name) {
        return std::find_if(m_config.looks.begin(), m_config.looks.end(),
                            [&](const SavedLook& saved) { return saved.name == name; });
    };
    std::string name = m_lookName; // to go on with it
    if (const int now = lookInUse(); now >= 0) name = m_config.looks[static_cast<std::size_t>(now)].name;
    else if (named(name) == m_config.looks.end())
        for (int n = 1; n == 1 || named(name) != m_config.looks.end(); ++n)
            name = tr("looks.default", "Style") + " " + std::to_string(n);
    requestTextEntry(tr("looks.save", "Save the current one"), tr("looks.name", "Name of the style"), name, kMaxGroupName, false,
        [this, named](const std::string& typed) {
            const std::string text = trimmed(typed);
            if (text.empty()) return;
            const auto keep = [this, named, text]() {
                if (const auto old = named(text); old != m_config.looks.end()) *old = {text, m_config, lookView(), homeOrder()};
                else m_config.looks.push_back({text, m_config, lookView(), homeOrder()});
                m_lookName = text;
                queueConfigSave();
                m_audio.playSfx(Sfx::ConfirmPositive);
            };
            const auto old = named(text);
            if (old == m_config.looks.end()) {
                if (m_config.looks.size() < AppConfig::kMaxLooks) keep();
                else if (m_themeShop) m_themeShop->requestToast(tr("looks.full", "8 at most: delete one, or save with the name of one to replace it."), 4.f);
                return;
            }
            if (old->view == lookView() && old->look == static_cast<const HomeLook&>(m_config) && old->order == homeOrder())
                return; // it is that one
            m_dialogReturnFocus = focusManager().current();
            m_dialog->show(tr("looks.replace", "Replace this style?"), text,
                {{tr("button.cancel", "Cancel"), {}, true}, {tr("button.replace", "Replace"), keep, true}});
            focusManager().setFocus(m_dialog.get());
        });
}

void WiiUMenuApp::askUseLook(int index) {
    if (index < 0 || index >= static_cast<int>(m_config.looks.size()) || index == lookInUse()) return;
    const HomeLook& now = m_config; // whichever its view, or A-Z: one button changes it
    // The order is lost only to a style with one.
    const bool orderToo = m_config.looks[static_cast<std::size_t>(index)].order.has_value();
    const auto order = homeOrder();
    if (std::any_of(m_config.looks.begin(), m_config.looks.end(), [&](const SavedLook& saved) {
            return saved.look == now && (!orderToo || (saved.order && sameOrder(*saved.order, order)));
        })) {
        useLook(index);
        return;
    }
    m_dialogReturnFocus = focusManager().current();
    m_dialog->show(m_config.looks[static_cast<std::size_t>(index)].name,
        tr("looks.unsaved", "How you have HOME now is not saved, and will be lost."),
        {{tr("button.cancel", "Cancel"), {}, true},
         {tr("looks.use", "Use"), [this, index]() { useLook(index); }, true}});
    focusManager().setFocus(m_dialog.get());
}

void WiiUMenuApp::useLook(int index) {
    if (index < 0 || index >= static_cast<int>(m_config.looks.size())) return;
    const SavedLook saved = m_config.looks[static_cast<std::size_t>(index)];
    const HomeLook before = m_config;
    const HomeLook& look = saved.look;
    // The grids first, each with its own order: it is laid out from the size it had.
    const bool shelves = m_homeCartridges;
    const bool resized = shelves ? resizeLayout(look.cartridgeColumns, look.cartridgeRows)
                                 : resizeLayout(look.gridColumns, look.gridRows);
    const bool otherResized = shelves ? resizeOtherLayout(look.gridColumns, look.gridRows)
                                      : resizeOtherLayout(look.cartridgeColumns, look.cartridgeRows);
    std::uint64_t moved = 0; // one that takes other cells on the shelves
    for (const auto& app : m_allApps) {
        const ShellCells now = shellCells(gameShell(app.titleId).shell), then = shellCells(look.shellOf(app.titleId).shell);
        if (now.columns != then.columns || now.rows != then.rows) moved = app.titleId;
    }
    static_cast<HomeLook&>(m_config) = look;
    m_config.rowShape = before.rowShape; // changeRowShape sees that it is another
    m_config.hiddenViews &= ~homeViewBit(saved.view);
    m_lookView = saved.view;
    m_lookName = saved.name;
    syncThemeTones();
    if (m_grid) m_grid->setShellColors(m_config.shellColors);
    if (saved.order) useOrder(*saved.order);
    dressIcons();
    if (moved != 0 && !(saved.order && saved.order->shelves)) repackShelves(); // (those kept have their room)
    else if (resized || otherResized || saved.order) saveMenuLayout();
    nxui::Widget* screen = focusManager().current(); // Customize, or the question over it
    if ((resized || saved.order) && m_openFolderId == 0) {
        reflowHomeGrid();
    } else if (moved != 0) {
        if (const int focused = m_grid ? m_grid->focusedGlobalIndex() : -1; focused >= 0) // it stays there
            if (const auto& icon = m_grid->allIcons()[static_cast<std::size_t>(focused)]; icon && icon->titleId() != 0)
                moved = icon->titleId();
        m_shellCellsTitleId = moved;
        settleShellCells();
    }
    dressFolders();
    if (before.folderShowCover != look.folderShowCover) applyFolderCoversToIcons();
    if (m_openFolderId != 0 && !m_folderClosing && m_grid) relayoutOpenFolder();
    changeRowShape(look.rowShape);
    configureDynamicLineNavigation(); // the side buttons, and the one of the views
    syncLayoutFlipState();
    refreshRow();
    syncColourIconContrast();
    if (before.backgrounds != look.backgrounds) refreshBackdropPlaces();
    if (isCurrentFocusableWidget(screen)) focusManager().setFocus(screen);
    queueConfigSave();
    if (m_themeShop) {
        refreshThemeShopState(false, false);
        m_themeShop->refreshSoon(); // (this may come from one of its rows)
    }
    DebugLog::log("[look] saved one in use: view=%d shape=%d grid=%dx%d shelf=%dx%d, %zu of their own, order=%d",
                  static_cast<int>(saved.view), static_cast<int>(m_config.rowShape), m_config.gridColumns, m_config.gridRows,
                  m_config.cartridgeColumns, m_config.cartridgeRows, m_config.gameShells.size(), saved.order ? 1 : 0);
    m_audio.playSfx(Sfx::ConfirmPositive);
}

void WiiUMenuApp::askDeleteLook(int index) {
    if (index < 0 || index >= static_cast<int>(m_config.looks.size())) return;
    m_dialogReturnFocus = focusManager().current();
    m_dialog->show(tr("looks.delete", "Delete this style?"), m_config.looks[static_cast<std::size_t>(index)].name,
        {{tr("button.cancel", "Cancel"), {}, true},
         {tr("button.delete", "Delete"), [this, index]() {
              if (index >= static_cast<int>(m_config.looks.size())) return;
              m_config.looks.erase(m_config.looks.begin() + index);
              queueConfigSave();
          }, true}});
    focusManager().setFocus(m_dialog.get());
}
