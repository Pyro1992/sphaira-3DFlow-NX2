#pragma once

#include "fs.hpp"
#include "ui/flow.hpp"
#include "ui/ports_art.hpp"
#include "ui/widget.hpp"
#include <functional>
#include <string>
#include <vector>

// A list of programs as cases on the stage, for a menu that has a list of its own
// and shows it in three dimensions if the user wants. Only pictures on the SD
// card are used, nothing is searched for online.
namespace sphaira::ui::flow {

enum ViewBackground {
    ViewBackground_Hero, // the title picture, or the icon out of focus if there is none.
    ViewBackground_Blur,
    ViewBackground_Off,
    ViewBackground_MAX,
};

struct View {
    struct Item {
        fs::FsPath path{};
        s64 size{};
        u64 icon_size{};
        u64 icon_offset{};
    };

    struct Title {
        std::string name{};
        std::string details{};
        bool star{};
    };

    ~View();

    // the pictures of programs that are the same as before are kept.
    void SetItems(std::vector<Item> items, s64 index);
    void SetIndex(s64 index);
    void SetLook(int style, int background, bool motion, bool reflection, bool square);
    void Enter() { m_stage.Enter(); }

    // the chosen one comes towards the eye, then done is called while drawing.
    // done returns false if nothing is started.
    void Launch(const std::function<bool()>& done);
    void CancelLaunch();
    auto IsLaunching() const -> bool { return m_stage.IsLaunching(); }

    // true if the input was for the stage. select: another one is chosen,
    // open: the chosen one was touched.
    auto Update(Controller* controller, TouchInfo* touch, const std::function<void(s64)>& select, const std::function<void()>& open) -> bool;
    void EndDrag(const std::function<void(s64)>& select);

    // everything but the frame of the menu, for which a theme with light letters is returned.
    auto Draw(NVGcontext* vg, const Theme& theme, const Title& title) -> Theme;
    // over the frame.
    void DrawLaunch(NVGcontext* vg);

private:
    struct Entry {
        Item item{};
        Case cover{};
        NVGcolor accent{};
        bool done{}; // loaded, or there is none.
    };

    struct Hero {
        fs::FsPath path{};
        int image{}, w{}, h{};
        bool blurred{};
        u64 used{};
    };

    void StepPictures();
    void ForgetHeroes();
    void DeleteImage(int& image);
    void DeleteImage(Case& images);
    auto FindHero(const fs::FsPath& path) -> Hero*;
    auto Count() const -> s64 { return m_entries.size(); }
    auto Current() -> Entry* { return m_index < Count() ? &m_entries[m_index] : nullptr; }

private:
    std::vector<Entry> m_entries{};
    s64 m_index{};
    int m_background{ViewBackground_Hero};

    Stage m_stage{};
    Case m_placeholder{};
    NVGcolor m_accent{nvgRGB(110, 150, 220)};

    std::vector<Hero> m_heroes{};
    fs::FsPath m_hero_now{};
    fs::FsPath m_hero_before{};
    float m_hero_fade{1.f};
    u64 m_use_counter{};
    float m_rest{}; // since the selection moved.
    float m_title_fade{1.f};
    u64 m_last_tick{};

    std::function<bool()> m_launch{};
    float m_launch_wait{};

    // images that the gpu may still be using for a few frames.
    struct Trash { int image; int frames; };
    std::vector<Trash> m_trash{};

    // last, so that its thread has finished before the rest goes.
    ports_art::Loader m_loader{};
};

} // namespace sphaira::ui::flow
