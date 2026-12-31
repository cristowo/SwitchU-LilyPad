// A page of YouTube Music larger than 1 MB is read without large pieces of memory.
#include "page_text.hpp"
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <new>

static std::size_t live = 0, most = 0, largest = 0;
void* operator new(std::size_t size) {
    auto* p = static_cast<std::size_t*>(std::malloc(size + 16));
    if (!p) throw std::bad_alloc();
    *p = size;
    live += size;
    most = std::max(most, live);
    largest = std::max(largest, size);
    return reinterpret_cast<char*>(p) + 16;
}
void operator delete(void* p) noexcept {
    if (!p) return;
    auto* start = reinterpret_cast<std::size_t*>(static_cast<char*>(p) - 16);
    live -= *start;
    std::free(start);
}
void operator delete(void* p, std::size_t) noexcept { operator delete(p); }

int main() {
    using namespace switube;
    std::string row = R"({"title":"Canción \"rara\" 🎤","menu":{"items":[")" + std::string(30000, 'x') + R"("]}})";
    std::string whole = "{\"rows\":[";
    for (int i = 0; i < 80; ++i) whole += (i ? "," : "") + row;
    whole += "],\"trackingParams\":\"zzz\"}";
    assert(whole.size() > 2 * 1024 * 1024);

    const std::size_t before = live;
    most = live, largest = 0;
    page::Text text;
    for (std::size_t at = 0; at < whole.size(); at += 16384)
        assert(page::append(text, whole.data() + at, std::min<std::size_t>(16384, whole.size() - at)));
    assert(text.size() == whole.size());
    const auto lean = page::parseLean(text);
    assert(text.empty());
    assert(largest < 160 * 1024);                             // the list of its pieces (it was 2 MB)
    assert(most - before < whole.size() + whole.size() / 10); // and no second copy of it
    assert(lean["rows"].size() == 80 && !lean.contains("trackingParams"));
    assert(lean["rows"][79]["title"] == "Canción \"rara\" 🎤" && !lean["rows"][79].contains("menu"));

    page::append(text, "{\"a\":[1,{\"menu\":2}]}", 20);
    assert(page::parse(text) == nlohmann::json::parse(R"({"a":[1,{"menu":2}]})"));

    for (const std::string bad : {"", "{\"a\":", "{} x"}) { // cut short: an error, not a hang
        page::Text cut(bad.begin(), bad.end());
        bool failed = false;
        try { page::parse(cut); } catch (const nlohmann::json::exception&) { failed = true; }
        assert(failed);
    }

    page::Text full(page::kMost - 1, ' ');
    assert(!page::append(full, "ab", 2) && page::append(full, "a", 1) && !page::append(full, "a", 1));
}
