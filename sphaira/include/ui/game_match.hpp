#pragma once

#include "ui/boxart.hpp"

#include <yyjson.h>
#include <algorithm>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

// chooses the right game from the answer of a search on SteamGridDB. several
// games can have the same name: Need for Speed: Most Wanted is from 2005 and 2012.
namespace sphaira::ui::game_match {

struct Game {
    std::int64_t id{};
    std::string name{};
    int year{}; // 0 if it is not known.
};

// "Need for Speed: Most Wanted (2005)", for a list to choose from.
inline auto Label(const Game& game) -> std::string {
    return !game.year || boxart::SplitYear(game.name).second ? game.name : game.name + " (" + std::to_string(game.year) + ")";
}

// what to type into the search, as it may not know names with a year.
inline auto Queries(const std::string& title) -> std::vector<std::string> {
    const auto [base, year] = boxart::SplitYear(title);
    if (!year) {
        return {title};
    }
    return {std::string{base}, std::string{base} + " " + std::to_string(year)};
}

// adds the games of an answer that are not in the list yet.
inline void Append(const char* data, size_t size, std::vector<Game>& out) {
    const auto doc = yyjson_read(data, size, YYJSON_READ_NOFLAG);
    const auto root = doc ? yyjson_doc_get_root(doc) : nullptr;
    const auto games = root ? yyjson_obj_get(root, "data") : nullptr;
    size_t i, count;
    yyjson_val* e;
    if (games && yyjson_is_arr(games)) {
        yyjson_arr_foreach(games, i, count, e) {
            const auto id = yyjson_obj_get(e, "id");
            const auto name = yyjson_obj_get(e, "name");
            if (!yyjson_is_int(id) || !yyjson_is_str(name) || yyjson_get_sint(id) <= 0) {
                continue;
            }
            Game game{yyjson_get_sint(id), {yyjson_get_str(name), yyjson_get_len(name)}};
            if (std::ranges::any_of(out, [&game](const auto& g) { return g.id == game.id; })) {
                continue;
            }
            game.year = boxart::SplitYear(game.name).second;
            const auto date = yyjson_obj_get(e, "release_date");
            if (!game.year && yyjson_is_int(date)) {
                const std::time_t seconds = yyjson_get_sint(date);
                std::tm tm{};
                if (gmtime_r(&seconds, &tm)) {
                    game.year = tm.tm_year + 1900;
                }
            }
            out.push_back(std::move(game));
        }
    }
    yyjson_doc_free(doc);
}

// the place of the game with that name, and that year if there is one in the
// title, or -1. without a year the oldest, as ports are mostly of old games.
inline auto Pick(const std::vector<Game>& games, const std::string& title) -> int {
    const auto [base, wanted_year] = boxart::SplitYear(title);
    const auto wanted = boxart::Plain(base);
    const auto age = [](const Game& g) { return g.year ? g.year : 9999; }; // not known: last.
    int best = -1;
    for (int i = 0; i < static_cast<int>(games.size()); i++) {
        const auto& g = games[i];
        if (boxart::Plain(boxart::SplitYear(g.name).first) == wanted && (!wanted_year || g.year == wanted_year) &&
            (best < 0 || age(g) < age(games[best]))) {
            best = i;
        }
    }
    return best;
}

} // namespace sphaira::ui::game_match
