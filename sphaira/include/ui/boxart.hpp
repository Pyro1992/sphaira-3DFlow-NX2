#pragma once

#include <cctype>
#include <string>
#include <string_view>
#include <utility>

// finds a game in romfs:/games/covers.txt (made by tools/cover_index.py): ">" and
// the repository of a console, then the names of its covers without ".png".
namespace sphaira::ui::boxart {

// letters and digits only, for comparing names.
inline auto Plain(std::string_view s) -> std::string {
    std::string out;
    for (const auto c : s) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return out;
}

// "Need for Speed: Most Wanted (2005)" -> the name without the year, and 2005 (or 0).
inline auto SplitYear(std::string_view name) -> std::pair<std::string_view, int> {
    const auto at = name.size() >= 7 ? name.size() - 7 : name.npos;
    if (at == name.npos || name.substr(at, 2) != " (" || name.back() != ')') {
        return {name, 0};
    }
    int year{};
    for (const auto c : name.substr(at + 2, 4)) {
        if (c < '0' || c > '9') {
            return {name, 0};
        }
        year = year * 10 + (c - '0');
    }
    return {name.substr(0, at), year};
}

// "Legend of Zelda, The - Ocarina of Time (USA)" -> "thelegendofzeldaocarinaoftime".
inline auto PlainTitle(std::string_view line) -> std::string {
    const auto title = line.substr(0, line.find(" ("));
    for (const std::string_view article : {", The", ", An", ", A"}) {
        const auto at = title.find(article);
        const auto end = at + article.size();
        if (at != title.npos && (end == title.size() || title[end] == ' ')) {
            return Plain(article) + Plain(title.substr(0, at)) + Plain(title.substr(end));
        }
    }
    return Plain(title);
}

struct Match {
    std::string console{}; // the repository.
    std::string file{};    // without ".png".
};

// only a game of the very same name. consoles that come first in the list win.
inline auto Find(std::string_view list, std::string_view name) -> Match {
    const auto wanted = Plain(SplitYear(name).first);
    std::string_view console;
    while (!wanted.empty() && !list.empty()) {
        const auto end = list.find('\n');
        const auto line = list.substr(0, end);
        list.remove_prefix(end == list.npos ? list.size() : end + 1);
        if (line.starts_with('>')) {
            console = line.substr(1);
        } else if (!line.empty() && PlainTitle(line) == wanted) {
            return {std::string{console}, std::string{line}};
        }
    }
    return {};
}

} // namespace sphaira::ui::boxart
