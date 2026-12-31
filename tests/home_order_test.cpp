#include "core/HomeOrder.hpp"

#include <cassert>

struct Entry {
    std::uint64_t titleId = 0;
    std::string title;
    int opened = 0;
    bool widget = false;
    bool isWidget() const { return widget; }
};

static std::string sorted(int mode) {
    // My order: two never opened, a folder, a widget in the middle.
    std::vector<Entry> row{{1, "zelda", 3}, {2, "Mario", 0}, {3, "clock", 0, true},
                           {4, "Aventuras", 5}, {5, "mario 2", 0}, {6, "Abzu", 0}};
    sortHomeRow(row, mode, [](const Entry& e) { return e.opened; });
    std::string out;
    for (const auto& e : row) out += e.title + ",";
    return out;
}

int main() {
    assert(sorted(0) == "zelda,Mario,clock,Aventuras,mario 2,Abzu,");
    assert(sorted(1) == "Abzu,Aventuras,Mario,mario 2,zelda,clock,");
    // The never opened ones keep my order, behind the opened ones.
    assert(sorted(2) == "Aventuras,zelda,Mario,mario 2,Abzu,clock,");
    assert(!titleLess("Abzu", "abzu") && !titleLess("abzu", "Abzu"));
    assert(foldText("Pokémon ÉPICO Ñandú") == "pokemon epico nandu");
    assert(foldText("ßÿ×") == "syx" && foldText("ゼルダ") == "ゼルダ" && foldText("a\xC3") == "a\xC3");

    // The row's own order: starts as the grid's, then goes its own way.
    using Ids = std::vector<std::uint64_t>;
    Ids order;
    assert(learnRowOrder(order, {0, 7, 8, 0, 9}) && order == Ids({7, 8, 9}));
    assert(!learnRowOrder(order, {9, 8, 7, 0})); // the grid moved: the row does not
    assert(learnRowOrder(order, {5, 9, 8, 7}) && order == Ids({7, 8, 9, 5})); // new: last
    // 8 is hidden while 5 goes first: it keeps its place.
    assert(storeRowOrder(order, {5, 7, 9}) && order == Ids({5, 8, 7, 9}));
    assert(!storeRowOrder(order, {5, 4}) && order == Ids({5, 8, 7, 9}));
    std::vector<Entry> row{{9, "c"}, {4, "new"}, {7, "b"}, {5, "a"}};
    applyRowOrder(row, order);
    assert(row[0].title == "a" && row[1].title == "b" && row[2].title == "c" && row[3].title == "new");

    // The order of a saved style: 4 is newer than it, 8 went and does not come back.
    Ids list{4, 9, 5, 7};
    takeOrder(list, {7, 8, 9, 5});
    assert(list == Ids({7, 9, 5, 4}));
    takeOrder(list, {});
    assert(list == Ids({7, 9, 5, 4}));

    SavedOrder saved;
    saved.row = {7, 8, 9};
    saved.grid = SavedOrder::Grid{{7, 0, 8, 9}, {{9, {2, 2}}}};
    saved.groups = {{"RPG", {7, 9}}, {"Deleted", {8}}};
    assert(sameOrder(saved, saved));
    SavedOrder now = saved;
    now.row = {7, 9, 4}; // 8 uninstalled, 4 installed: in its cell, and last
    now.grid = SavedOrder::Grid{{7, 0, 4, 9, 0, 0}, {{9, {2, 2}}}};
    now.groups = {{"RPG", {7, 9, 4}}, {"New", {9, 7}}};
    assert(sameOrder(saved, now));
    const auto changed = [&](auto change) { auto other = now; change(other); return !sameOrder(saved, other); };
    assert(changed([](auto& o) { o.row = {9, 7, 4}; }));
    assert(changed([](auto& o) { o.row = {4, 7, 9}; })); // the new one was put first
    assert(changed([](auto& o) { o.grid->slots = {0, 7, 4, 9}; }));
    assert(changed([](auto& o) { o.grid->slots = {7}; o.grid->slots.push_back(9); }));
    assert(changed([](auto& o) { o.grid->sizes.clear(); }));
    assert(changed([](auto& o) { o.grid.reset(); }));
    assert(changed([](auto& o) { o.groups["RPG"] = {9, 7}; }));
    assert(!changed([](auto& o) { o.shelves = SavedOrder::Grid{{9, 7}, {}}; })); // not seen when it was saved
    assert(!changed([](auto& o) { o.sortMode = 2; }));
}
