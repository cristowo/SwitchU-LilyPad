#pragma once
// A page of YouTube Music, as it arrives and as it is read. The module has 8 MB for
// everything: a string that grows doubles itself, and past 1 MB it needed 3 MB in one
// piece while it did. In small pieces it never does, and each goes as it is read.

#include <cstddef>
#include <deque>
#include <iterator>
#include <string>
#include <nlohmann/json.hpp>

namespace switube::page {

using Text = std::deque<char>;
inline constexpr std::size_t kMost = 3 * 1024 * 1024;

inline bool append(Text& text, const char* data, std::size_t size) {
  if (size > kMost - text.size()) return false;
  text.insert(text.end(), data, data + size);
  return true;
}

// Takes each letter off the front.
struct Eater {
  using iterator_category = std::input_iterator_tag;
  using value_type = char;
  using difference_type = std::ptrdiff_t;
  using pointer = const char*;
  using reference = char;
  Text* text = nullptr; // null: the end
  char operator*() const { return text->front(); }
  Eater& operator++() { text->pop_front(); return *this; }
  Eater operator++(int) { Eater before = *this; ++*this; return before; }
  bool operator==(const Eater& other) const { return ended() == other.ended(); }
  bool operator!=(const Eater& other) const { return !(*this == other); }
  bool ended() const { return !text || text->empty(); }
};

inline nlohmann::json parse(Text& text, nlohmann::json::parser_callback_t skip = nullptr) {
  return nlohmann::json::parse(Eater{&text}, Eater{}, std::move(skip));
}

// Without what no reader here looks at (each row's menu, the accessibility labels,
// tracking): the whole of a playlist's page does not fit.
inline nlohmann::json parseLean(Text& text) {
  using json = nlohmann::json;
  return parse(text, [](int, json::parse_event_t event, json& parsed) {
    if (event != json::parse_event_t::key) return true;
    const auto& key = parsed.get_ref<const std::string&>();
    return key != "menu" && key != "trackingParams" && key != "clickTrackingParams" &&
           key != "accessibility" && key != "accessibilityData" && key != "frameworkUpdates" &&
           key != "responseContext" && key != "loggingDirectives";
  });
}

} // namespace switube::page
