#include "TabbedOverlayScreen.hpp"

#include "core/SettingSearch.hpp"
#include <nxui/core/I18n.hpp>

#include <algorithm>
#include <utility>

// The Search tab of Settings and Customize: the rows of the other tabs, by their words.

namespace {

constexpr std::size_t kMaxFound = 30;

std::string tr(const char* key, const char* text) { return nxui::I18n::instance().tr(key, text); }

} // namespace

void TabbedOverlayScreen::search(const std::string& query) {
    m_query = query;
    m_searchShown = true; // (on the next update: this may run inside a row that is about to be made again)
}

void TabbedOverlayScreen::askSearch() {
    requestTextEntry(tr("settings.search.ask", "What are you looking for?"), tr("settings.search.guide", "Brightness, music, icons..."),
                     m_query, 40, [this](const std::string& typed) { search(typed); });
}

TabbedOverlayScreen::Tab TabbedOverlayScreen::searchTab() {
    Tab tab;
    tab.name = tr("hint.search", "Search");
    tab.glyph = TabGlyph::Search;

    SettingItem field;
    field.type = ItemType::Action;
    field.label = m_query.empty() ? tr("settings.search.ask", "What are you looking for?") : "“" + m_query + "”";
    field.description = m_query.empty() ? tr("settings.search.desc", "Type a word and go straight to the option.") : std::string();
    field.buttonLabel = tr("hint.search", "Search");
    field.onChange = [this](SettingItem&) { askSearch(); };
    if (!m_query.empty()) {
        field.pencilAndBin([this](SettingItem&) { search({}); });
        field.buttonLabel = tr("hint.search", "Search");
    }
    tab.items.push_back(std::move(field));

    const switchu::search::Query query(m_query, tr("settings.search.words", ""), tr("settings.search.skip", ""));
    if (query.empty()) return tab;

    struct Found { SettingItem row; switchu::search::Match match; };
    std::vector<Found> found;
    int most = 1;
    const auto consider = [&](SearchPlace place, const std::string& where, const std::string& more, TabGlyph glyph) {
        const auto match = query.match({place.label, where, more});
        if (match.words < most) return;
        most = match.words; // those with more of the words leave the others out
        SettingItem row;
        row.type = ItemType::Action;
        row.label = place.label;
        row.description = where;
        row.buttonLabel = tr("settings.search.go", "Go");
        row.picture = [this, glyph](nxui::Renderer& ren, const nxui::Rect& at, float opacity) {
            drawTabGlyph(ren, glyph, at.center(), m_theme->textSecondary.withAlpha(opacity), 1.f, m_iconFont);
        };
        row.onChange = [this, place = std::move(place)](SettingItem&) { m_searchGo = place; };
        found.push_back({std::move(row), match});
    };
    for (int slot = 0; slot < topRailSlotCount(); ++slot) {
        const int index = railSlotTab(slot);
        if (index == m_searchTab || index < 0 || index >= static_cast<int>(m_tabs.size())) continue;
        const std::string name = topRailSlotTitle(slot);
        const TabGlyph glyph = topRailSlotGlyph(slot);
        consider({slot, -1, name}, m_tabs[static_cast<std::size_t>(index)].alsoHas, {}, glyph);
        std::string section;
        const auto& items = m_tabs[static_cast<std::size_t>(index)].items;
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const SettingItem& item = items[static_cast<std::size_t>(i)];
            if (item.type == ItemType::Section) section = item.label;
            if (item.hidden || item.type == ItemType::Section || item.type == ItemType::Loading) continue;
            if (m_tabs[static_cast<std::size_t>(index)].hasGroups()) {
                if (i == 0) continue; // the bar of its groups
                section = item.group >= 0 ? items.front().options[static_cast<std::size_t>(item.group)] : std::string();
            }
            const std::string where = section.empty() || section == name ? name : name + " › " + section;
            if (item.type == ItemType::InfoDeck) {
                for (const auto& entry : item.deckEntries)
                    if (!entry.label.empty()) consider({slot, i, entry.label}, where, {}, glyph);
            } else if (!item.label.empty()) {
                std::string more = item.description;
                for (const auto& option : item.options) more += " " + option;
                consider({slot, i, item.label}, where, more, glyph);
            }
        }
    }
    std::erase_if(found, [&](const Found& f) { return f.match.words < most; });
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.match.points > b.match.points; });
    if (found.size() > kMaxFound) found.resize(kMaxFound);

    SettingItem title;
    title.type = ItemType::Section;
    title.label = found.empty() ? tr("settings.search.none", "Nothing here with that name. Try another word.")
                                : tr("settings.search.found", "Results");
    tab.items.push_back(std::move(title));
    for (Found& f : found) tab.items.push_back(std::move(f.row));
    addSearchLinks(tab);
    if (m_searchElsewhereCb) {
        SettingItem other;
        other.type = ItemType::Action;
        other.label = m_mode == ScreenMode::Settings ? tr("settings.search.in_customize", "Search in Customize")
                                                     : tr("settings.search.in_settings", "Search in Settings");
        other.buttonLabel = tr("hint.search", "Search");
        other.onChange = [this](SettingItem&) { m_searchElsewhereCb(m_query); };
        tab.items.push_back(std::move(other));
    }
    return tab;
}

void TabbedOverlayScreen::updateSearch() {
    if (m_searchTab < 0 || m_searchTab >= static_cast<int>(m_tabs.size()) || m_dropdownOpen || m_dropdownClosing) return;
    Tab& tab = m_tabs[static_cast<std::size_t>(m_searchTab)];
    if (m_searchShown) {
        m_searchShown = m_searchStale = false;
        for (int slot = 0; slot < topRailSlotCount(); ++slot)
            if (railSlotTab(slot) == m_searchTab) activateTopRailSlot(slot);
        m_tabs[static_cast<std::size_t>(m_searchTab)] = searchTab(); // (not `tab`: they may have been made again)
        m_focusArea = FocusArea::Content;
        m_contentIdx = 0;
        // On the first one found; with none, on what was written.
        if (const auto& items = m_tabs[static_cast<std::size_t>(m_searchTab)].items; items.size() > 2 && items[2].picture)
            m_contentIdx = focusableBefore(2);
        m_scrollY = m_scrollTarget = 0.f;
        announceCurrentFocus();
    } else if (m_searchStale) { // a tab arrived, or changed: what is focused stays so
        m_searchStale = false;
        const bool here = m_tabIndex == m_searchTab && m_focusArea == FocusArea::Content;
        const int raw = here ? rawIndexFromFocusable(m_contentIdx) : 0;
        const auto key = [](const SettingItem& item) { return item.label + "\n" + item.description; };
        const std::string was = here && raw < static_cast<int>(tab.items.size()) ? key(tab.items[static_cast<std::size_t>(raw)]) : std::string();
        tab = searchTab();
        if (here) {
            for (int i = 0; i < static_cast<int>(tab.items.size()); ++i)
                if (key(tab.items[static_cast<std::size_t>(i)]) == was) { m_contentIdx = focusableBefore(i); break; }
            clampContentIdx();
            scrollToFocused();
        }
    }
    if (m_searchGo) goToFound(*std::exchange(m_searchGo, std::nullopt));
}

int TabbedOverlayScreen::focusableBefore(int raw) const {
    const auto& items = m_tabs[static_cast<std::size_t>(m_tabIndex)].items;
    return static_cast<int>(std::count_if(items.begin(), items.begin() + std::clamp(raw, 0, static_cast<int>(items.size())),
                                          [this](const SettingItem& item) { return itemFocusable(item); }));
}

void TabbedOverlayScreen::goToFound(const SearchPlace& place) {
    activateTopRailSlot(place.slot);
    m_contentIdx = 0;
    m_scrollY = m_scrollTarget = 0.f;
    if (place.item < 0) return announceCurrentFocus(); // the tab itself
    const auto& items = m_tabs[static_cast<std::size_t>(m_tabIndex)].items;
    const auto isIt = [&](const SettingItem& item) {
        return item.label == place.label || std::any_of(item.deckEntries.begin(), item.deckEntries.end(),
                                                        [&](const InfoDeckEntry& e) { return e.label == place.label; });
    };
    // The tab may have been made again since: where it was, or wherever it is now.
    int raw = place.item;
    if (raw >= static_cast<int>(items.size()) || !isIt(items[static_cast<std::size_t>(raw)]))
        raw = static_cast<int>(std::find_if(items.begin(), items.end(), isIt) - items.begin());
    if (raw >= static_cast<int>(items.size()) || focusableCount() == 0) return announceCurrentFocus();
    if (const int group = items[static_cast<std::size_t>(raw)].group; group >= 0)
        m_tabs[static_cast<std::size_t>(m_tabIndex)].group = group;
    m_focusArea = FocusArea::Content;
    m_contentIdx = focusableBefore(raw);
    clampContentIdx();
    scrollToFocused();
    if (!itemFocusable(items[static_cast<std::size_t>(raw)])) { // only to be read: it has to be in sight
        const nxui::Rect view = contentRect();
        float top = 0.f;
        for (int i = 0; i < raw; ++i) top += itemHeight(items[static_cast<std::size_t>(i)], view.width);
        const float most = std::max(0.f, contentTotalHeight() + 36.f - view.height);
        m_scrollTarget = std::clamp(m_scrollTarget, std::max(0.f, top + itemHeight(items[static_cast<std::size_t>(raw)], view.width) + 16.f - view.height), top);
        m_scrollTarget = std::clamp(m_scrollTarget, 0.f, most);
    }
    announceCurrentFocus();
}
