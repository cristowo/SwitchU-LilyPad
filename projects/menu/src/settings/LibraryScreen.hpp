#pragma once

#include "TabbedOverlayScreen.hpp"
#include "core/AppLayoutMode.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// + > Groups: what HOME shows, put in order. On the left its groups, its folders and the
// hidden software; on the right everything there is, to tick what goes in each.
class LibraryScreen final : public TabbedOverlayScreen {
public:
    struct Entry {
        enum class Kind { App, Folder, Widget };
        std::uint64_t id = 0;
        std::string name;
        Kind kind = Kind::App;
        unsigned views = 0; // it can be hidden from (homeViewBit); not while in a folder
    };
    struct Group {
        std::string name;
        std::uint32_t icon = 0;
    };
    struct Folder {
        std::uint32_t id = 0;
        std::string name;
    };
    struct Host {
        std::function<std::vector<Group>()> groups;
        std::function<std::vector<Folder>()> folders;
        std::function<std::uint32_t(std::uint64_t id)> folderOf; // 0: in none
        std::function<bool(std::uint64_t id, std::uint32_t folder, bool in)> setInFolder; // false: it is full
        std::function<void()> createFolder;                      // it asks first, and then calls showFolder
        std::function<void(std::uint32_t folder)> folderOptions; // another screen, over HOME
        std::function<int(int group)> count; // of what it shows
        std::function<bool(std::uint64_t id, int group)> inGroup;
        std::function<void(std::uint64_t id, int group, bool in)> setInGroup;
        std::function<bool(std::uint64_t id, HomeView)> hidden;
        std::function<void(std::uint64_t id, HomeView, bool)> setHidden;
        std::function<void()> create; // these three ask first, and then call showGroup or refreshTranslations
        std::function<void(int group)> rename;
        std::function<void(int group)> remove;
        std::function<bool(int group, int by)> move; // false: it is at that end
        std::function<void(int group, std::uint32_t icon)> setIcon;
        std::function<void(nxui::Renderer&, const nxui::Rect&, const Entry&, float opacity)> draw;
    };
    static constexpr int kHidden = -1; // instead of a group: the hidden software

    LibraryScreen();

    // `entries` in the order they are shown; the group (or kHidden), or else the folder, and
    // the view it opens on.
    void prepare(Host host, std::vector<Entry> entries, std::vector<HomeView> views, HomeView view,
                 int group, std::uint32_t folder = 0);
    void setEntries(std::vector<Entry> entries) { m_entries = std::move(entries); } // then, one of these two
    // Made again, on that group; atApps, on the first of them.
    void showGroup(int group, bool atApps) { showSlot(group, atApps); }
    void showFolder(std::uint32_t folder); // new: on its apps
    void show() override;

    bool onGroup() const { return m_tabIndex < m_groups; }
    bool onFolder() const { return m_tabIndex >= foldersAt() && m_tabIndex < foldersAt() + static_cast<int>(m_folders.size()); }
    bool moving() const { return m_moving && m_focusArea == FocusArea::Tabs && m_tabIndex == m_movingTab; }

protected:
    void buildTabs() override;
    bool railUsesPeerSlots() const override { return true; }
    std::string railGroupTitle(int slot) const override;
    std::string railSlotNote(int slot) const override;
    TabGlyph topRailSlotGlyph(int slot) const override;
    float overlayTabWidth() const override { return 280.f; }
    void activateTopRailSlot(int slot) override;
    bool handleCustomNavUp() override { return stepMove(-1); }
    bool handleCustomNavDown() override { return stepMove(1); }
    bool handleCustomNavLeft() override { return stepMove(-1); }
    bool handleCustomNavRight() override;

private:
    Tab groupTab(int group, const Group& info);
    Tab folderTab(const Folder& folder);
    Tab newTab(std::string name, std::string description, bool enabled, std::function<void()> create);
    Tab hiddenTab();
    void showSlot(int slot, bool atApps);
    int slotOf(std::uint32_t folder) const; // the first, if it is no more
    bool canHide(const Entry& entry) const {
        return (entry.views & homeViewBit(m_view)) && (entry.kind != Entry::Kind::App || m_host.folderOf(entry.id) == 0);
    }
    void addTiles(Tab& tab, Entry::Kind kind, std::string label, std::function<bool(std::uint64_t)> on,
                  std::function<void(std::uint64_t, bool)> set, std::uint32_t badge, bool onIsDim,
                  std::uint32_t folder = 0);
    // The slots: the groups, a new one, the folders, a new one and the hidden.
    int foldersAt() const { return m_groups + 1; }
    int hiddenTabIndex() const { return foldersAt() + static_cast<int>(m_folders.size()) + 1; }
    void recount();
    bool enterTiles();
    void openOptions(bool open);
    bool stepMove(int by); // false: it isn't moving one
    void endMove();

    Host m_host;
    std::vector<Entry> m_entries;
    std::vector<HomeView> m_views;
    HomeView m_view = HomeView::Grid;
    int m_groups = 0;
    std::vector<Folder> m_folders;
    std::vector<int> m_counts; // of each slot; -1, none
    bool m_options = false;    // a group's name, icon, place... are unfolded
    bool m_moving = false;
    int m_movingTab = 0;
};
