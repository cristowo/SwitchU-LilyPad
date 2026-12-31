#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// The automatic orders of HOME (Config::sortMode): 1 A-Z, 2 most recent.

// ponytail: bytes, so an accented first letter goes after Z.
inline bool titleLess(const std::string& left, const std::string& right) {
    return std::lexicographical_compare(left.begin(), left.end(), right.begin(), right.end(),
        [](unsigned char a, unsigned char b) { return std::tolower(a) < std::tolower(b); });
}

// For looking a name up: lower case (Latin and Cyrillic) and without the accents of the Latin languages.
inline std::string foldText(const std::string& text) {
    // U+00C0 to U+00DF and, but for the last, U+00E0 to U+00FF (0xC3, and 0x80 on).
    constexpr char kBase[] = "aaaaaaaceeeeiiiidnoooooxouuuuyps";
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        const auto next = i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : 0;
        if (c == 0xC3 && next >= 0x80 && next <= 0xBF) {
            out += next == 0xBF ? 'y' : kBase[(next - 0x80) % 32];
            ++i;
        } else if (c == 0xC5 && ((next & 0xFE) == 0x90 || (next & 0xFE) == 0xB0)) {
            out += next < 0xA0 ? 'o' : 'u'; // the Hungarian ones
            ++i;
        } else if ((c == 0xCC && next >= 0x80) || (c == 0xCD && next >= 0x80 && next < 0xB0)) {
            ++i; // an accent on its own, over the letter before it
        } else if ((c == 0xD0 && (next == 0x81 || (next >= 0x90 && next < 0xB0))) || (c == 0xD1 && next == 0x91)) {
            // U+0410 to U+042F are 32 below their lower case; the two of "yo", as "ye"
            const int letter = next == 0x81 || c == 0xD1 ? 0x435 : 0x400 + (next & 0x3F) + 32;
            out += static_cast<char>(0xC0 | (letter >> 6));
            out += static_cast<char>(0x80 | (letter & 0x3F));
            ++i;
        } else {
            out += c < 0x80 ? static_cast<char>(std::tolower(c)) : text[i];
        }
    }
    return out;
}

// The one-row view has no cells to stay in: the folders take their place among
// the games too, and the widgets go last. openedAt(entry): higher is later, 0 never.
template <typename Entry, typename OpenedAt>
void sortHomeRow(std::vector<Entry>& row, int mode, OpenedAt openedAt) {
    if (mode == 0) return;
    std::stable_sort(row.begin(), row.end(), [&](const Entry& left, const Entry& right) {
        if (left.isWidget() || right.isWidget()) return !left.isWidget() && right.isWidget();
        return mode == 2 ? openedAt(left) > openedAt(right) : titleLess(left.title, right.title);
    });
}

// The one-row view keeps its own "My order", apart from the grid's: ids in
// their order. What it does not know yet goes last, in the order of `layout`;
// true if there was any.
// ponytail: an id is never dropped (a hidden or uninstalled game comes back to
// its place), so the list grows by 8 bytes per game ever seen.
inline bool learnRowOrder(std::vector<std::uint64_t>& order,
                          const std::vector<std::uint64_t>& layout) {
    const std::size_t known = order.size();
    for (const auto id : layout)
        if (id != 0 && std::find(order.begin(), order.end(), id) == order.end())
            order.push_back(id);
    return order.size() != known;
}

template <typename Entry>
void applyRowOrder(std::vector<Entry>& row, const std::vector<std::uint64_t>& order) {
    const auto place = [&](const Entry& entry) {
        return std::find(order.begin(), order.end(), entry.titleId);
    };
    std::stable_sort(row.begin(), row.end(), [&](const Entry& left, const Entry& right) {
        return place(left) < place(right);
    });
}

// The row as it was left on screen, back into its order; the ids not on
// screen keep their places. False: something shown is not in the order.
inline bool storeRowOrder(std::vector<std::uint64_t>& order,
                          const std::vector<std::uint64_t>& shown) {
    std::vector<std::size_t> places;
    for (std::size_t i = 0; i < order.size(); ++i)
        if (std::find(shown.begin(), shown.end(), order[i]) != shown.end())
            places.push_back(i);
    if (places.size() != shown.size()) return false;
    for (std::size_t i = 0; i < places.size(); ++i) order[places[i]] = shown[i];
    return true;
}

// `ids` in the order another list has them; those it does not know go last, as they are.
inline void takeOrder(std::vector<std::uint64_t>& ids, const std::vector<std::uint64_t>& order) {
    std::unordered_map<std::uint64_t, std::size_t> places;
    for (const auto id : order) places.emplace(id, places.size());
    const auto place = [&](std::uint64_t id) {
        const auto at = places.find(id);
        return at == places.end() ? places.size() : at->second;
    };
    std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) { return place(left) < place(right); });
}

// "My order" as a saved style keeps it (SavedLook), of every view and group.
struct SavedOrder {
    struct Grid {
        std::vector<std::uint64_t> slots;
        std::map<std::uint64_t, std::pair<int, int>> sizes; // those that are not 1x1
        bool operator==(const Grid&) const = default;
    };
    int sortMode = 0;
    std::vector<std::uint64_t> row;
    std::optional<Grid> grid, shelves; // none: not seen yet, there was no order to keep
    std::map<std::string, std::vector<std::uint64_t>> groups; // by name
    bool operator==(const SavedOrder&) const = default;
};

// Whether using it would leave everything where it is. What has come or gone
// since does not count: that goes last, or leaves its cell.
// ponytail: nor does a cell the player chose for a game newer than the style.
inline bool sameOrder(const SavedOrder& saved, const SavedOrder& now) {
    const auto sameList = [](const std::vector<std::uint64_t>& kept, const std::vector<std::uint64_t>& list) {
        auto taken = list;
        takeOrder(taken, kept);
        return taken == list;
    };
    const auto sameGrid = [](const std::optional<SavedOrder::Grid>& kept, const std::optional<SavedOrder::Grid>& grid) {
        if (!kept) return true;
        if (!grid) return false;
        const auto size = [](const SavedOrder::Grid& of, std::uint64_t id) {
            const auto at = of.sizes.find(id);
            return at == of.sizes.end() ? std::pair{1, 1} : at->second;
        };
        for (std::size_t i = 0; i < kept->slots.size(); ++i) {
            const auto id = kept->slots[i];
            if (id == 0) continue;
            if (i < grid->slots.size() && grid->slots[i] == id) {
                if (size(*kept, id) != size(*grid, id)) return false;
            } else if (std::find(grid->slots.begin(), grid->slots.end(), id) != grid->slots.end()) {
                return false;
            }
        }
        return true;
    };
    for (const auto& [name, titles] : saved.groups)
        if (const auto at = now.groups.find(name); at != now.groups.end() && !sameList(titles, at->second)) return false;
    return sameList(saved.row, now.row) && sameGrid(saved.grid, now.grid) && sameGrid(saved.shelves, now.shelves);
}
