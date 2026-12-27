#pragma once

#include "fs.hpp"
#include "ui/flow.hpp"
#include "ui/game_info.hpp"
#include "utils/thread.hpp"
#include <atomic>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

// The pictures of the "Games & Emulators" menu: a tall cover and a wide title
// picture for each program. They are looked for next to the nro, then in
// sphaira's own folder, and can be fetched from SteamGridDB, the
// Libretro collection or Steam. The description is from Wikipedia.
namespace sphaira::ui::ports_art {

struct Source {
    fs::FsPath path{};     // the nro.
    std::string name{};    // what is searched for.
    u64 icon_size{};
    u64 icon_offset{};
    bool emulator{};
    std::string lang{};    // of the description.
    bool online{};         // it may be searched for.
};

enum class Job { Cover, Hero, Fetch, Info };

struct Loaded {
    Job job{};
    fs::FsPath path{};
    flow::Picture picture{};
    flow::Picture reflection{}; // of a cover.
    NVGcolor accent{};
    bool blurred{};        // the title picture is the cover or icon out of focus.
    // Job::Fetch: something new is in the folder / the search worked but had nothing.
    bool found{};
    bool answered{};
    game_info::Info info{};
};

// where a picture of its own goes: "cover" or "hero". the user's files next to
// the nro ("cover.png", "game.cover.jpg"...) come first when loading.
auto ArtPath(const fs::FsPath& nro, const char* what) -> fs::FsPath;
auto SaveArt(const fs::FsPath& nro, const char* what, std::span<const u8> data) -> bool;
void DeleteArt(const fs::FsPath& nro);
auto HasArt(const fs::FsPath& nro, const char* what) -> bool;
// "Dusklight NX v1.2" -> "The Legend of Zelda Twilight Princess".
auto SearchName(const std::string& name) -> std::string;

// one thread that works through jobs, the results are taken by the ui.
struct Loader {
    ~Loader() { Stop(); }
    void Start(Job job, Source source, bool blur_only = false);
    auto IsBusy() const -> bool { return m_thread != nullptr; }
    auto Take(Loaded& out) -> bool;
    void Stop();

private:
    std::unique_ptr<utils::Async> m_thread{};
    std::stop_source m_stop{};
    std::atomic_bool m_done{};
    Loaded m_result{};
};

} // namespace sphaira::ui::ports_art
