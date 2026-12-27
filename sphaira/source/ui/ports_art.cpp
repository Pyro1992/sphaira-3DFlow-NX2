#include "ui/ports_art.hpp"
#include "ui/boxart.hpp"
#include "ui/game_match.hpp"
#include "ui/steamgriddb_icon.hpp"

#include "defines.hpp"
#include "download.hpp"
#include "image.hpp"
#include "log.hpp"
#include "nro.hpp"

#include <yyjson.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <string_view>

namespace sphaira::ui::ports_art {
namespace {

constexpr const char* ART_FOLDER = "/config/sphaira/games";
constexpr const char* EXTENSIONS[] = {"png", "jpg", "jpeg"};
constexpr size_t MAX_FILE = 16 * 1024 * 1024;
constexpr int MAX_SIDE = 4096;

using boxart::Plain;

auto FindFile(const fs::FsPath& nro, const char* what) -> fs::FsPath {
    fs::FsNativeSd fs;
    const std::string path = nro.toString();
    const auto slash = path.rfind('/');
    const auto folder = path.substr(0, slash);
    const auto stem = path.substr(0, path.rfind('.'));

    for (const auto ext : EXTENSIONS) {
        if (const fs::FsPath file{stem + "." + what + "." + ext}; fs.FileExists(file)) {
            return file;
        }
        // not in a folder that is shared by several programs.
        if (folder != "/switch" && !folder.empty()) {
            if (const fs::FsPath file{folder + "/" + what + "." + ext}; fs.FileExists(file)) {
                return file;
            }
        }
    }
    if (const auto file = ArtPath(nro, what); fs.FileExists(file)) {
        return file;
    }
    return {};
}

auto Decode(std::span<const u8> data) -> flow::Picture {
    int w{}, h{};
    if (data.empty() || !ImageGetDimensions(data, w, h) || w <= 0 || h <= 0 || w > MAX_SIDE || h > MAX_SIDE) {
        return {};
    }
    auto image = ImageLoadFromMemory(data);
    if (image.data.empty()) {
        return {};
    }
    return {std::move(image.data), image.w, image.h};
}

auto LoadFile(const fs::FsPath& path) -> flow::Picture {
    if (path.empty()) {
        return {};
    }
    std::vector<u8> data;
    fs::FsNativeSd fs;
    if (R_FAILED(fs.read_entire_file(path, data)) || data.size() > MAX_FILE) {
        return {};
    }
    return Decode(data);
}

auto LoadIcon(const Source& s) -> flow::Picture {
    if (!s.icon_size || !s.icon_offset) {
        return {};
    }
    return Decode(nro_get_icon(s.path, s.icon_size, s.icon_offset));
}

auto Get(const std::string& url, const std::string& key, std::stop_token stop) -> curl::ApiResult {
    if (key.empty()) {
        return curl::Api().ToMemory(curl::Url{url}, curl::StopToken{stop});
    }
    return curl::Api().ToMemory(curl::Url{url}, curl::Bearer{key}, curl::StopToken{stop});
}

auto Good(const curl::ApiResult& r) -> bool {
    return r.success && r.code >= 200 && r.code < 300 && !r.data.empty();
}

struct Json {
    explicit Json(const std::vector<u8>& data) : doc{yyjson_read(reinterpret_cast<const char*>(data.data()), data.size(), YYJSON_READ_NOFLAG)} {}
    ~Json() { yyjson_doc_free(doc); }
    auto Array(const char* name) const -> yyjson_val* {
        const auto root = doc ? yyjson_doc_get_root(doc) : nullptr;
        const auto array = root ? yyjson_obj_get(root, name) : nullptr;
        return array && yyjson_is_arr(array) ? array : nullptr;
    }
    yyjson_doc* doc;
};

// the id of the entry with that very name.
auto FindId(const std::vector<u8>& data, const char* list, const std::string& name) -> s64 {
    const Json json{data};
    const auto array = json.Array(list);
    if (!array) {
        return 0;
    }

    const auto wanted = Plain(name);
    size_t i, count;
    yyjson_val* e;
    yyjson_arr_foreach(array, i, count, e) {
        const auto id = yyjson_obj_get(e, "id");
        const auto title = yyjson_obj_get(e, "name");
        if (!yyjson_is_int(id) || !yyjson_is_str(title)) {
            continue;
        }
        if (Plain(yyjson_get_str(title)) == wanted) {
            return yyjson_get_sint(id);
        }
    }
    return 0;
}

auto FirstUrl(const std::vector<u8>& data) -> std::string {
    const Json json{data};
    const auto array = json.Array("data");
    const auto first = array ? yyjson_arr_get_first(array) : nullptr;
    const auto url = first ? yyjson_obj_get(first, "url") : nullptr;
    return yyjson_is_str(url) ? yyjson_get_str(url) : "";
}

auto FetchTo(const Source& s, const char* what, const std::string& url, std::stop_token stop) -> bool {
    if (url.empty()) {
        return false;
    }
    const auto r = Get(url, {}, stop);
    int w{}, h{};
    return Good(r) && ImageGetDimensions(r.data, w, h) && SaveArt(s.path, what, r.data);
}

// the box of a console game, from the free collection of the Libretro project.
auto FetchBoxart(const Source& s, std::stop_token stop, bool& answered) -> bool {
    std::vector<u8> list;
    // a name of its own, as the ui may open and close "romfs" meanwhile.
    if (R_SUCCEEDED(romfsMountSelf("boxart"))) {
        fs::FsStdio().read_entire_file("boxart:/games/covers.txt", list);
        romfsUnmount("boxart");
    }
    if (list.empty()) {
        log_write("[GAMES] no list of covers\n");
        return false;
    }
    const auto match = boxart::Find({reinterpret_cast<const char*>(list.data()), list.size()}, s.name);
    if (match.file.empty()) {
        return false;
    }
    const auto url = "https://raw.githubusercontent.com/libretro-thumbnails/" + match.console + "/master/Named_Boxarts/" + curl::EscapeString(match.file + ".png");
    const auto found = FetchTo(s, "cover", url, stop);
    // the game is known, so without its picture it is tried again next time.
    answered = found;
    return found;
}

void Fetch(const Source& s, std::stop_token stop, Loaded& out) {
    bool cover = HasArt(s.path, "cover"), hero = HasArt(s.path, "hero");
    if ((cover && hero) || s.name.empty()) {
        out.answered = true;
        return;
    }

    if (const auto key = steamgriddb::GetApiKey(); !key.empty()) {
        const std::string api = "https://www.steamgriddb.com/api/v2/";
        std::vector<game_match::Game> games;
        int index = -1;
        for (const auto& query : game_match::Queries(s.name)) {
            const auto search = Get(api + "search/autocomplete/" + curl::EscapeString(query), key, stop);
            out.answered |= Good(search);
            if (Good(search)) {
                game_match::Append(reinterpret_cast<const char*>(search.data.data()), search.data.size(), games);
                index = game_match::Pick(games, s.name);
            }
            if (index >= 0) {
                break;
            }
        }
        // the first one may be spelled a bit differently, but not if the year matters.
        if (index < 0 && !games.empty() && !s.emulator && !boxart::SplitYear(s.name).second) {
            index = 0;
        }
        if (index >= 0) {
            const auto game = std::to_string(games[index].id);
            if (!cover) {
                const auto r = Get(api + "grids/game/" + game + "?dimensions=600x900&types=static&mimes=image/png,image/jpeg", key, stop);
                cover = Good(r) && FetchTo(s, "cover", FirstUrl(r.data), stop);
                out.found |= cover;
            }
            if (!hero) {
                const auto r = Get(api + "heroes/game/" + game + "?types=static&mimes=image/png,image/jpeg", key, stop);
                hero = Good(r) && FetchTo(s, "hero", FirstUrl(r.data), stop);
                out.found |= hero;
            }
        }
    }

    // before Steam, where a new game often has the name of an old one.
    bool boxart_answered = true;
    if (!cover && !s.emulator && !stop.stop_requested()) {
        cover = FetchBoxart(s, stop, boxart_answered);
        out.found |= cover;
    }

    // Steam needs no key. only a game of the very same name, as a picture of
    // some other game is worse than none.
    if ((!cover || !hero) && !s.emulator && !stop.stop_requested()) {
        const auto search = Get("https://store.steampowered.com/api/storesearch/?l=english&cc=US&term=" + curl::EscapeString(s.name), {}, stop);
        out.answered |= Good(search);
        if (Good(search)) {
            if (const auto id = FindId(search.data, "items", s.name)) {
                const auto base = "https://cdn.cloudflare.steamstatic.com/steam/apps/" + std::to_string(id) + "/";
                if (!cover) {
                    out.found |= FetchTo(s, "cover", base + "library_600x900_2x.jpg", stop) || FetchTo(s, "cover", base + "library_600x900.jpg", stop);
                }
                if (!hero) {
                    out.found |= FetchTo(s, "hero", base + "library_hero.jpg", stop);
                }
            }
        }
    }
    out.answered &= boxart_answered;
}

// kept on the SD card: the language that was asked for, language, title, year
// and heading of the article, then the text.
auto LoadInfo(const Source& s, game_info::Info& out) -> bool {
    std::vector<u8> data;
    fs::FsNativeSd fs;
    if (R_FAILED(fs.read_entire_file(ArtPath(s.path, "info"), data))) {
        return false;
    }
    std::string_view rest{reinterpret_cast<const char*>(data.data()), data.size()};
    const auto line = [&rest]() {
        const auto end = rest.find('\n');
        const std::string out{rest.substr(0, end)};
        rest.remove_prefix(end == rest.npos ? rest.size() : end + 1);
        return out;
    };
    if (line() != s.lang + "|" + s.name) {
        return false;
    }
    out.lang = line();
    out.title = line();
    out.year = std::atoi(line().c_str());
    out.heading = line();
    out.text = rest;
    return true;
}

void FetchInfo(const Source& s, std::stop_token stop, Loaded& out) {
    if (LoadInfo(s, out.info)) {
        out.answered = true;
        return;
    }
    if (!s.online || s.name.empty()) {
        return;
    }
    for (const auto& lang : {s.lang, std::string{"en"}}) {
        const auto r = Get("https://" + lang + ".wikipedia.org/w/api.php?" + game_info::QUERY + curl::EscapeString(game_info::SearchText(s.name, lang, s.emulator)), {}, stop);
        if (!Good(r)) {
            return; // tried again next time.
        }
        out.info = game_info::Pick(reinterpret_cast<const char*>(r.data.data()), r.data.size(), s.name, s.emulator);
        out.info.lang = lang;
        if (!out.info.title.empty() || lang == "en") {
            break;
        }
    }
    out.answered = true;
    const auto& i = out.info;
    const auto text = s.lang + "|" + s.name + "\n" + i.lang + "\n" + i.title + "\n" + std::to_string(i.year) + "\n" + i.heading + "\n" + i.text;
    SaveArt(s.path, "info", {reinterpret_cast<const u8*>(text.data()), text.size()});
}

} // namespace

auto ArtPath(const fs::FsPath& nro, const char* what) -> fs::FsPath {
    std::string name = nro.toString();
    if (name.starts_with('/')) {
        name.erase(0, 1);
    }
    if (const auto dot = name.rfind('.'); dot != std::string::npos) {
        name.resize(dot);
    }
    std::ranges::replace(name, '/', '_');
    // the end tells programs apart, their folders come first.
    if (name.size() > 180) {
        name.erase(0, name.size() - 180);
    }
    return fs::FsPath{std::string{ART_FOLDER} + "/" + name + "." + what};
}

auto SaveArt(const fs::FsPath& nro, const char* what, std::span<const u8> data) -> bool {
    fs::FsNativeSd fs;
    fs.CreateDirectoryRecursively(fs::FsPath{ART_FOLDER});
    const auto path = ArtPath(nro, what);
    // written beside it first, so that a picture is never half there.
    const fs::FsPath temp{path.toString() + ".tmp"};
    fs.DeleteFile(temp);
    if (R_FAILED(fs.CreateFile(temp, data.size(), 0)) || R_FAILED(fs.write_entire_file(temp, data))) {
        fs.DeleteFile(temp);
        return false;
    }
    fs.DeleteFile(path);
    return R_SUCCEEDED(fs.RenameFile(temp, path));
}

void DeleteArt(const fs::FsPath& nro) {
    fs::FsNativeSd fs;
    fs.DeleteFile(ArtPath(nro, "cover"));
    fs.DeleteFile(ArtPath(nro, "hero"));
    fs.DeleteFile(ArtPath(nro, "info"));
}

auto HasArt(const fs::FsPath& nro, const char* what) -> bool {
    return !FindFile(nro, what).empty();
}

auto SearchName(const std::string& name) -> std::string {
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

void Loader::Start(Job job, Source source, bool blur_only) {
    Stop();
    m_stop = {};
    m_done = false;
    m_result = {.job = job, .path = source.path};
    auto work = [this, job, source = std::move(source), blur_only, stop = m_stop.get_token()]() {
        if (job == Job::Fetch) {
            Fetch(source, stop, m_result);
        } else if (job == Job::Info) {
            FetchInfo(source, stop, m_result);
        } else if (job == Job::Cover) {
            auto picture = LoadFile(FindFile(source.path, "cover"));
            if (picture.data.empty()) {
                picture = LoadIcon(source);
            }
            if (!picture.data.empty()) {
                m_result.accent = flow::Accent(picture);
                m_result.picture = flow::MakeCover(picture);
                m_result.reflection = flow::MakeReflection(m_result.picture);
            }
        } else {
            if (!blur_only) {
                m_result.picture = flow::Shrink(LoadFile(FindFile(source.path, "hero")), 1920, 1080);
            }
            if (m_result.picture.data.empty()) {
                auto picture = LoadIcon(source);
                if (picture.data.empty()) {
                    picture = LoadFile(FindFile(source.path, "cover"));
                }
                m_result.picture = flow::MakeBlur(picture);
                m_result.blurred = true;
            }
        }
        m_done = true;
    };
    m_thread = std::make_unique<utils::Async>(work);
    if (!m_thread->IsRunning()) {
        work(); // no thread to be had: here, then.
    }
}

auto Loader::Take(Loaded& out) -> bool {
    if (!m_thread || !m_done) {
        return false;
    }
    m_thread.reset();
    out = std::move(m_result);
    return true;
}

void Loader::Stop() {
    if (m_thread) {
        m_stop.request_stop();
        m_thread.reset();
    }
}

} // namespace sphaira::ui::ports_art
