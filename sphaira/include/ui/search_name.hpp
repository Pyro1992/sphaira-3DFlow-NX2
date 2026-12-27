#pragma once

#include "ui/boxart.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace sphaira::ui::ports_art {

using boxart::Plain;

// the name of the game that a program is: "Dusklight NX v1.2" -> "The Legend of
// Zelda: Twilight Princess", "NFS Underground" -> "Need for Speed Underground".
inline auto SearchName(const std::string& name) -> std::string {
    // ports that are named differently from their game.
    static constexpr std::pair<const char*, const char*> known[]{
        {"dusklight", "The Legend of Zelda: Twilight Princess"},
        {"ghostship", "Super Mario 64"},
        {"sm64", "Super Mario 64"},
        {"murasama", "METAL GEAR RISING: REVENGEANCE"},
        {"shipofharkinian", "The Legend of Zelda: Ocarina of Time"},
        {"soh", "The Legend of Zelda: Ocarina of Time"},
        {"2ship2harkinian", "The Legend of Zelda: Majora's Mask"},
        {"2ship", "The Legend of Zelda: Majora's Mask"},
        {"starship", "Star Fox 64"},
        {"battleship", "Super Smash Bros."},
        {"goldeneye", "GoldenEye 007"},
        {"dk64", "Donkey Kong 64"},
        {"donkeykongcountry1", "Donkey Kong Country"},
        {"spaghettikart", "Mario Kart 64"},
        {"switchwaker", "The Legend of Zelda: The Wind Waker"},
        {"yoshisisland", "Super Mario World 2: Yoshi's Island"},
        {"donkeykongcountry2", "Donkey Kong Country 2: Diddy's Kong Quest"},
        // with the year, where a newer game has the same name.
        {"nfsmw", "Need for Speed: Most Wanted (2005)"},
        {"nfsmostwanted", "Need for Speed: Most Wanted (2005)"},
        {"needforspeedmostwanted", "Need for Speed: Most Wanted (2005)"},
        {"needforspeedmostwanted2005", "Need for Speed: Most Wanted (2005)"},
        {"godofwar", "God of War (2005)"},
        {"re3", "Grand Theft Auto III"},
        {"grandtheftauto3", "Grand Theft Auto III"},
        {"revc", "Grand Theft Auto: Vice City"},
    };
    std::vector<std::string> words;
    for (size_t i = 0; i < name.size();) {
        const auto end = std::min(name.find_first_of(" \t_", i), name.size());
        if (end > i) {
            words.emplace_back(name.substr(i, end - i));
        }
        i = end + 1;
    }
    // the console and the version at the end are not part of the name.
    const auto extra = [&words]() {
        const auto w = Plain(words.back());
        const auto version = w.size() > 1 && w[0] == 'v' && std::isdigit(static_cast<unsigned char>(w[1]));
        if (w == "nx" || w == "nx2" || w == "switch" || w == "switch2" || w == "port" || w == "native" || w.empty() || version) {
            return true;
        }
        return w == "2" && words.size() > 2 && Plain(words[words.size() - 2]) == "switch";
    };
    while (words.size() > 1 && extra()) {
        words.pop_back();
    }
    // short forms, which no database knows.
    static constexpr std::pair<const char*, const char*> shorts[]{
        {"nfs", "Need for Speed"},
        {"nfsu", "Need for Speed Underground"},
        {"nfsu2", "Need for Speed Underground 2"},
        {"nfsug", "Need for Speed Underground"},
        {"nfsug2", "Need for Speed Underground 2"},
        {"nfsc", "Need for Speed Carbon"},
        {"nfshp2", "Need for Speed Hot Pursuit 2"},
        {"gta", "Grand Theft Auto"},
        {"gta3", "Grand Theft Auto III"},
        {"gtavc", "Grand Theft Auto Vice City"},
        {"gtasa", "Grand Theft Auto San Andreas"},
        {"mgs", "Metal Gear Solid"},
        {"mgr", "Metal Gear Rising"},
        {"dkc", "Donkey Kong Country"},
        {"dkc2", "Donkey Kong Country 2: Diddy's Kong Quest"},
        {"dkc3", "Donkey Kong Country 3: Dixie Kong's Double Trouble!"},
        {"ssb", "Super Smash Bros."},
        {"ssb64", "Super Smash Bros."},
        {"ssbm", "Super Smash Bros. Melee"},
        {"smw", "Super Mario World"},
        {"mk64", "Mario Kart 64"},
        {"oot", "The Legend of Zelda: Ocarina of Time"},
        {"tloz", "The Legend of Zelda"},
        {"gow", "God of War"},
        {"cod", "Call of Duty"},
        {"thps", "Tony Hawk's Pro Skater"},
        {"ff7", "Final Fantasy VII"},
    };
    if (!words.empty()) {
        const auto first = Plain(words.front());
        for (const auto& [from, to] : shorts) {
            if (first == from) {
                words.front() = to;
                break;
            }
        }
    }
    std::string out;
    for (const auto& w : words) {
        out += (out.empty() ? "" : " ") + w;
    }
    const auto plain = Plain(out);
    for (const auto& [from, to] : known) {
        if (plain == from) {
            return to;
        }
    }
    return out;
}

} // namespace sphaira::ui::ports_art
