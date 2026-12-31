#pragma once

#include "HomeOrder.hpp" // foldText

#include <algorithm>
#include <string>
#include <vector>

// Finds a setting by what the player calls it: any case, with or without accents, in the
// singular or the plural, in any order, and by another word for the same (setting.search.words).
namespace switchu::search {

struct Text { std::string label, where, more; }; // where: its tab and section; more: its description, its options

struct Match {
    int words = 0;  // of the query, found
    int points = 0; // how close
};

// `text` cut at any of `marks`, without the empty pieces.
inline std::vector<std::string> split(const std::string& text, const char* marks) {
    std::vector<std::string> out;
    for (std::size_t at = 0; (at = text.find_first_not_of(marks, at)) != std::string::npos;) {
        const std::size_t end = std::min(text.find_first_of(marks, at), text.size());
        out.push_back(text.substr(at, end - at));
        at = end;
    }
    return out;
}

// Where a word of `text` begins with `word` (both folded). Chinese, Japanese and Korean are
// not cut into words: anywhere.
inline bool hasWord(const std::string& text, const std::string& word) {
    if (word.empty()) return false;
    const auto byte = [](const std::string& s, std::size_t i) { return static_cast<unsigned char>(s[i]); };
    const auto cyrillic = [&](const std::string& s, std::size_t i) { return byte(s, i) == 0xD0 || byte(s, i) == 0xD1; };
    const auto ascii = [&](const std::string& s, std::size_t i) { return byte(s, i) < 0x80 && std::isalnum(byte(s, i)); };
    for (std::size_t at = 0; (at = text.find(word, at)) != std::string::npos; ++at) {
        if (at == 0) return true;
        if (ascii(word, 0) ? !ascii(text, at - 1) : !(cyrillic(word, 0) && at >= 2 && cyrillic(text, at - 2))) return true;
    }
    return false;
}

class Query {
public:
    // `same`: words that mean the same, "wifi internet; brightness light"; `skip`: those that say nothing.
    Query(const std::string& typed, const std::string& same, const std::string& skip) {
        static constexpr char kMarks[] = " \t\n.,;:/\"'()?!-";
        std::vector<std::vector<std::string>> groups;
        for (const std::string& group : split(foldText(same), ";")) groups.push_back(split(group, " "));
        const std::vector<std::string> little = split(foldText(skip), " ");
        std::vector<std::string> typedWords = split(foldText(typed), kMarks), words;
        std::copy_if(typedWords.begin(), typedWords.end(), std::back_inserter(words), [&](const std::string& w) {
            return std::find(little.begin(), little.end(), w) == little.end();
        });
        for (const std::string& w : words.empty() ? typedWords : words) {
            Word word{{w}, {}};
            // Its singular: "colores" finds "color", "cartuchos" finds "cartucho".
            if (w.size() > 3 && w.back() == 's') word.own.push_back(w.substr(0, w.size() - 1));
            if (w.size() > 4 && w.ends_with("es")) word.own.push_back(w.substr(0, w.size() - 2));
            if (w.size() > 2)
                for (const auto& group : groups)
                    if (std::any_of(group.begin(), group.end(), [&](const std::string& term) {
                            return std::any_of(word.own.begin(), word.own.end(), [&](const auto& o) { return term.starts_with(o); }); }))
                        word.same.insert(word.same.end(), group.begin(), group.end());
            m_words.push_back(std::move(word));
        }
    }

    bool empty() const { return m_words.empty(); }
    int words() const { return static_cast<int>(m_words.size()); }

    Match match(const Text& text) const {
        const std::string label = foldText(text.label), where = foldText(text.where), more = foldText(text.more);
        const auto any = [](const std::vector<std::string>& words, const std::string& in) {
            return std::any_of(words.begin(), words.end(), [&](const std::string& w) { return hasWord(in, w); });
        };
        Match out;
        for (const Word& word : m_words) {
            const int points = any(word.own, label) ? 8 : any(word.same, label) ? 4
                             : any(word.own, where) ? 2 : any(word.own, more) ? 1 : 0;
            out.words += points > 0;
            out.points += points;
        }
        return out;
    }

private:
    struct Word { std::vector<std::string> own, same; };
    std::vector<Word> m_words;
};

} // namespace switchu::search
