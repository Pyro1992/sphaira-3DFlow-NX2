#pragma once

#include "ui/menus/menu_base.hpp"
#include "ui/flow.hpp"
#include "ui/ports_art.hpp"
#include "nro.hpp"
#include "option.hpp"
#include <functional>
#include <set>
#include <string>
#include <vector>

// "Games & Emulators": the programs that the user marked as such, apart from the
// other homebrew, as cases on a stage.
namespace sphaira::ui::menu::ports {

enum Sort {
    Sort_LastPlayed,
    Sort_Name,
    Sort_Size,
    Sort_PlayTime,
    Sort_MAX,
};

enum Background {
    Background_Hero, // the title picture, or the cover out of focus if there is none.
    Background_Blur,
    Background_Off,
    Background_MAX,
};

enum Filter {
    Filter_All,
    Filter_Games,
    Filter_Emulators,
    Filter_MAX,
};

// the names of NroKind, in its order.
auto GetKindNames() -> std::vector<std::string>;
// a program changed or was marked: the menu looks again when it is shown.
void SignalChange();
// an icon flies to the menu's tab, then done is called.
void FlyAway(int image, const std::function<void()>& done);
void DrawFlying(NVGcontext* vg);

struct Menu final : MenuBase {
    explicit Menu(u32 flags);
    ~Menu();

    auto GetShortTitle() const -> const char* override { return "Games"; }
    auto IsDark() const -> bool override { return true; }
    void Update(Controller* controller, TouchInfo* touch) override;
    void Draw(NVGcontext* vg, Theme* theme) override;
    void OnFocusGained() override;
    void OnFocusLost() override;

private:
    struct Entry {
        NroEntry nro{};
        bool star{};
        flow::Case cover{};
        NVGcolor accent{};
        bool cover_done{};  // loaded, or there is none.
        bool art_checked{}; // searched for in this session.
    };

    struct Hero {
        fs::FsPath path{};
        int image{}, w{}, h{};
        bool blurred{};
        u64 used{};
    };

    void Reload();
    void Arrange(const fs::FsPath& selected);
    void SetIndex(s64 index);
    void Move(int step);
    void Start();
    void ShowStats(bool show);
    void ShowInfo(bool show);
    auto MakeInfo(const Entry& e) -> flow::InfoPage;
    auto MakeStats(const Entry& e) const -> flow::StatsCard;
    void SetFilter(int filter);
    void UpdateActions();
    void DisplayOptions();
    void DisplayPictureOptions();
    void DisplayViewOptions();
    void PickPrograms();
    void ApplyPicks();
    void SetKind(NroKind kind);
    void ToggleStar();
    void Delete();
    void SetPicture(const char* what, std::span<const u8> data);
    void ForgetPictures(const fs::FsPath& path);
    void ForgetHeroes();

    void StepPictures();
    void DeleteImage(int& image);
    void DeleteImage(flow::Case& images);
    auto SearchNameOf(const Entry& e) const -> std::string;
    void SearchAgain();
    auto SourceOf(const Entry& e) const -> ports_art::Source;
    auto FindHero(const fs::FsPath& path) -> Hero*;
    auto Count() const -> s64 { return m_shown.size(); }
    auto At(s64 i) -> Entry& { return m_entries[m_shown[i]]; }
    auto Current() -> Entry* { return m_index < Count() ? &At(m_index) : nullptr; }
    auto Details(const Entry& e) const -> std::string;

private:
    static constexpr inline const char* INI_SECTION = "games";

    std::vector<Entry> m_entries{};
    std::vector<u32> m_shown{};
    s64 m_index{};
    bool m_loaded{};

    flow::Stage m_stage{};
    flow::Pills m_filter_pills{};
    flow::Pills m_info_pill{};
    flow::Case m_placeholder{};
    NVGcolor m_accent{nvgRGB(110, 150, 220)};

    std::vector<Hero> m_heroes{};
    fs::FsPath m_hero_now{};
    fs::FsPath m_hero_before{};
    float m_hero_fade{1.f};
    u64 m_use_counter{};
    float m_rest{};       // since the selection moved.
    float m_title_fade{1.f};
    float m_launch_wait{};
    bool m_stats{};
    float m_stats_fade{};
    bool m_info{};
    float m_info_fade{};
    fs::FsPath m_text_path{}; // whose description that is.
    bool m_text_answered{};
    game_info::Info m_text{};
    u64 m_last_tick{};

    // images that the gpu may still be using for a few frames.
    struct Trash { int image; int frames; };
    std::vector<Trash> m_trash{};

    // the choice of programs that is open.
    std::vector<fs::FsPath> m_pick_paths{};
    std::vector<NroKind> m_pick_kinds{}; // what a ticked one becomes.
    std::vector<u8> m_pick_before{};
    std::vector<u8> m_picks{};
    bool m_picking{};

    option::OptionLong m_style{INI_SECTION, "style", flow::Style_Coverflow};
    option::OptionLong m_sort{INI_SECTION, "sort", Sort_LastPlayed};
    option::OptionLong m_filter{INI_SECTION, "filter", Filter_All};
    option::OptionLong m_background{INI_SECTION, "background", Background_Hero};
    option::OptionBool m_star_first{INI_SECTION, "star_first", true};
    option::OptionBool m_motion{INI_SECTION, "motion", true};
    option::OptionBool m_reflection{INI_SECTION, "reflection", true};
    option::OptionBool m_auto_art{INI_SECTION, "auto_art", true};

    // last, so that their threads have finished before the rest goes.
    ports_art::Loader m_loader{};
    ports_art::Loader m_fetcher{};
    ports_art::Loader m_reader{};
};

} // namespace sphaira::ui::menu::ports
