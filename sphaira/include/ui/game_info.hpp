#pragma once

#include "ui/boxart.hpp"

#include <yyjson.h>
#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <string_view>

// the description of a game, from the first section of its Wikipedia article.
namespace sphaira::ui::game_info {

struct Info {
    std::string lang{};    // of the Wikipedia it is from.
    std::string title{};   // of the article, empty if there is none.
    std::string heading{}; // "Computerspiel aus dem Jahr 1999".
    std::string text{};
    int year{};
};

// what to put behind "https://de.wikipedia.org/w/api.php?" - the search is to be escaped.
inline auto SearchText(const std::string& name, const std::string& lang, bool emulator) -> std::string {
    const auto [base, year] = boxart::SplitYear(name);
    return std::string{base} + (year ? " " + std::to_string(year) : "") + (emulator ? " emulator" : lang == "de" ? " Computerspiel" : " video game");
}
inline constexpr const char* QUERY = "action=query&format=json&formatversion=2&generator=search&gsrlimit=6&prop=extracts%7Cdescription&exintro=1&explaintext=1&exlimit=6&redirects=1&gsrsearch=";

// the first year in it, or 0.
inline auto FindYear(std::string_view s) -> int {
    const auto digit = [&s](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
    for (size_t i = 0; i + 4 <= s.size(); i++) {
        if ((i && digit(i - 1)) || !digit(i) || !digit(i + 1) || !digit(i + 2) || !digit(i + 3) || digit(i + 4)) {
            continue;
        }
        const auto year = (s[i] - '0') * 1000 + (s[i + 1] - '0') * 100 + (s[i + 2] - '0') * 10 + (s[i + 3] - '0');
        if (year >= 1970 && year < 2100) {
            return year;
        }
    }
    return 0;
}

// without the brackets that tell the Japanese name, one paragraph per line, and
// not longer than fits: cut after a sentence.
inline auto Clean(std::string_view in, size_t limit = 1150) -> std::string {
    std::string out;
    for (size_t i = 0; i < in.size();) {
        if (in[i] == '(') {
            size_t end = i;
            int depth{};
            bool japanese{};
            for (; end < in.size(); end++) {
                const auto c = static_cast<unsigned char>(in[end]);
                depth += c == '(';
                depth -= c == ')';
                japanese |= c >= 0xE3 && c <= 0xE9;
                if (!depth) {
                    break;
                }
            }
            if (japanese && end < in.size()) {
                while (!out.empty() && out.back() == ' ') {
                    out.pop_back();
                }
                i = end + 1;
                continue;
            }
        }
        if (in[i] == '\n' && (out.empty() || out.back() == '\n')) {
            i++;
            continue;
        }
        out += in[i++];
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) {
        out.pop_back();
    }
    if (out.size() > limit) {
        size_t end{};
        for (size_t i = 1; i < limit; i++) {
            // "z. B." and "2. Teil" do not end a sentence.
            const auto before = static_cast<unsigned char>(out[i - 1]);
            if (out[i] == '\n' || (out[i] == '.' && (out[i + 1] == ' ' || out[i + 1] == '\n') && i > 2 && out[i - 2] != ' ' && out[i - 2] != '.' && !(before >= '0' && before <= '9'))) {
                end = out[i] == '\n' ? i : i + 1;
            }
        }
        if (end < limit / 3) {
            end = out.rfind(' ', limit);
            out.resize(end == out.npos ? 0 : end);
            out += " …";
        } else {
            out.resize(end);
        }
    }
    return out;
}

// the article about the game itself: not the series, a film or a newer game of
// the same name. an empty title if there is none.
inline auto Pick(const char* data, size_t size, const std::string& name, bool emulator) -> Info {
    const auto [base, wanted_year] = boxart::SplitYear(name);
    const auto wanted = boxart::Plain(base);
    const auto has = [](std::string_view s, std::initializer_list<std::string_view> words) {
        return std::ranges::any_of(words, [s](auto w) { return s.find(w) != s.npos; });
    };
    const auto get = [](yyjson_val* e, const char* key) -> std::string {
        const auto v = yyjson_obj_get(e, key);
        return yyjson_is_str(v) ? std::string{yyjson_get_str(v), yyjson_get_len(v)} : std::string{};
    };

    Info best;
    int best_score{};
    const auto doc = yyjson_read(data, size, YYJSON_READ_NOFLAG);
    const auto query = doc ? yyjson_obj_get(yyjson_doc_get_root(doc), "query") : nullptr;
    const auto pages = query ? yyjson_obj_get(query, "pages") : nullptr;
    size_t i, count;
    yyjson_val* e;
    if (pages && yyjson_is_arr(pages) && !wanted.empty()) {
        yyjson_arr_foreach(pages, i, count, e) {
            const auto title = get(e, "title"), heading = get(e, "description"), text = get(e, "extract");
            // the article may have another title, but then it begins with this name.
            const auto start = std::string_view{text}.substr(0, std::min({text.find(" ("), text.find(" ist "), text.find(" is "), text.find(", ")}));
            const auto same_title = boxart::Plain(std::string_view{title}.substr(0, title.find(" ("))) == wanted;
            if (text.empty() || (!same_title && boxart::Plain(start) != wanted)) {
                continue;
            }
            const auto intro = heading + " " + text.substr(0, 400);
            if (!has(intro, {"spiel", "Spiel", "game", "Game", "mulator"}) || has(heading, {"serie", "Serie", "series", "reihe", "franchise", "Franchise", "Film", "film", "Liste", "list", "Begriffskl", "isambig"})) {
                continue;
            }
            if (emulator != has(intro, {"mulator"}) && emulator) {
                continue;
            }
            auto year = FindYear(title.find(" (") == title.npos ? std::string_view{} : std::string_view{title}.substr(title.find(" (")));
            if (!year) year = FindYear(heading);
            if (!year) year = FindYear(text);
            if (wanted_year && year && std::abs(year - wanted_year) > 1) {
                continue;
            }
            // the title counts most, then the older one.
            const auto score = (same_title ? 10000 : 5000) + (year ? 2200 - year : 1);
            if (score > best_score) {
                best_score = score;
                best = {{}, title, heading, Clean(text), year};
            }
        }
    }
    yyjson_doc_free(doc);
    return best;
}

} // namespace sphaira::ui::game_info
