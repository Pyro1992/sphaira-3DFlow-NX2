#include "ui/menus/ports_menu.hpp"
#include "ui/menus/homebrew.hpp"
#include "ui/menus/file_picker.hpp"
#include "ui/nvg_util.hpp"
#include "ui/option_box.hpp"
#include "ui/popup_multi_select.hpp"
#include "ui/sidebar.hpp"
#include "ui/steamgriddb_icon.hpp"

#include "app.hpp"
#include "defines.hpp"
#include "i18n.hpp"
#include "log.hpp"
#include "minIni.h"
#include "platform.hpp"
#include "swkbd.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <ctime>
#include <string_view>

namespace sphaira::ui::menu::ports {
namespace {

constexpr size_t MAX_HEROES = 4;
constexpr float HERO_WAIT = 0.18f;  // the selection rests this long before its title picture is loaded.
constexpr float HERO_FADE = 0.45f;

std::atomic_bool g_changed{};

struct Flying {
    int image{};
    u64 start{};
    std::function<void()> done{};
} g_flying{};

auto Now() -> u64 {
    return armTicksToNs(armGetSystemTick());
}

auto Contains(const std::string& text, std::string_view part) -> bool {
    return text.find(part) != std::string::npos;
}

// for a change that this menu knows of already: only the homebrew menu looks again.
void SignalHomebrew() {
    const bool before = g_changed;
    homebrew::SignalChange();
    g_changed = before;
}

// what an unmarked program most likely is, for the first choice of programs.
auto Guess(const NroEntry& e) -> NroKind {
    auto text = std::string{e.GetName()} + " " + e.path.toString();
    std::ranges::transform(text, text.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });

    for (const auto part : {"retroarch", "ppsspp", "melonds", "mgba", "citra", "azahar", "dolphin-emu", "duckstation", "flycast",
        "snes9x", "mupen64", "pcsx", "ps5sx2", "scummvm", "emulator", "drastic", "vita3k", "yabasanshiro", "fbneo", "nestopia", "desmume"}) {
        if (Contains(text, part)) {
            return NroKind::Emulator;
        }
    }
    for (const auto part : {"dusklight", "ghostship", "murasama", "donkeykong", "donkey kong", "yoshi", "zelda", "mario", "harkinian",
        "starship", "spaghetti", "sm64", "switchwaker", "need for speed", "nfsmw", "god of war", "gow-nx", "gow_nx", "gta", "revc", "re3.nro",
        "doom", "quake", "half-life", "xash3d", "sonic", "openlara", "tomb", "diablo", "devilution", "morrowind", "openmw", "max payne",
        "max_nx", "celeste", "stardew", "undertale", "minecraft", "balatro", "fallout", "openrct", "openttd", "jazz2", "wipeout", "perfect dark",
        "resident evil", "castlevania", "metroid", "megaman", "bully", "san andreas"}) {
        if (Contains(text, part)) {
            return NroKind::Game;
        }
    }
    return NroKind::Homebrew;
}

auto IsOnline() -> bool {
    return MenuBase::GetPolledData().ip != 0;
}

auto FormatSpan(s64 seconds) -> std::string {
    char buf[64];
    if (seconds < 60) {
        std::snprintf(buf, sizeof(buf), "%ld s"_i18n.c_str(), long(seconds));
    } else if (seconds < 3600) {
        std::snprintf(buf, sizeof(buf), "%ld min"_i18n.c_str(), long(seconds / 60));
    } else {
        std::snprintf(buf, sizeof(buf), "%ld h %02ld min"_i18n.c_str(), long(seconds / 3600), long(seconds / 60 % 60));
    }
    return buf;
}

auto FormatDate(s64 time, const char* format = "%d.%m.%Y") -> std::string {
    const time_t t = time;
    struct tm tm{};
    localtime_r(&t, &tm);
    char buf[32]{};
    std::strftime(buf, sizeof(buf), format, &tm);
    return buf;
}

void PlayFocus() {
    App::PlaySoundEffect(SoundEffect::Focus);
}

} // namespace

auto GetKindNames() -> std::vector<std::string> {
    return {"Homebrew"_i18n, "Game"_i18n, "Emulator"_i18n};
}

void SignalChange() {
    g_changed = true;
}

void FlyAway(int image, const std::function<void()>& done) {
    if (g_flying.done) {
        const auto before = std::move(g_flying.done);
        g_flying = {};
        before();
    }
    g_flying = {image, Now(), done};
    App::RequestActiveFrame();
}

void DrawFlying(NVGcontext* vg) {
    if (!g_flying.done) {
        return;
    }
    App::RequestActiveFrame();
    const auto t = std::min(1.f, (Now() - g_flying.start) / 1e9f / 0.65f);
    if (g_flying.image > 0) {
        // up in an arc, smaller and smaller.
        const auto k = t * t * (3.f - 2.f * t);
        const auto size = 220.f + (26.f - 220.f) * k;
        const auto x = 640.f + (294.f - 640.f) * k;
        const auto y = 360.f + (22.f - 360.f) * k - std::sin(t * 3.14159f) * 70.f;
        gfx::drawImage(vg, x - size / 2.f, y - size / 2.f, size, size, g_flying.image, size * 0.10f, 1.f - 0.5f * k);
    }
    if (t >= 1.f) {
        const auto done = std::move(g_flying.done);
        g_flying = {};
        done();
    }
}

Menu::Menu(u32 flags) : MenuBase{"Games & Emulators"_i18n, flags} {
    SetAction(Button::X, Action{"Options"_i18n, [this](){ DisplayOptions(); }});
    SetAction(Button::L2, Action{"", [this](){ SetFilter((m_filter.Get() + Filter_MAX - 1) % Filter_MAX); }});
    SetAction(Button::R2, Action{"Filter"_i18n, [this](){ SetFilter((m_filter.Get() + 1) % Filter_MAX); }});
    SetAction(Button::L3, Action{"", [this](){
        m_style.Set((m_style.Get() + 1) % flow::Style_MAX);
    }});
}

Menu::~Menu() {
    m_loader.Stop();
    m_reader.Stop();
    m_fetcher.Stop();
    auto vg = App::GetVg();
    for (auto& e : m_entries) {
        DeleteImage(e.cover);
    }
    for (auto& e : m_heroes) {
        if (e.image) nvgDeleteImage(vg, e.image);
    }
    DeleteImage(m_placeholder);
    for (auto& e : m_trash) {
        nvgDeleteImage(vg, e.image);
    }
}

void Menu::OnFocusGained() {
    MenuBase::OnFocusGained();
    m_stage.CancelLaunch();
    m_launch_wait = 0.f;
    if (m_picking) {
        ApplyPicks();
    }
    if (!m_loaded || g_changed) {
        const auto first = !m_loaded;
        Reload();
        if (first) {
            m_stage.Enter();
        }
    }
}

void Menu::ShowStats(bool show) {
    show = show && Current() && !m_stage.IsLaunching();
    if (show != m_stats) {
        m_stats = show;
        m_info = m_info && !show;
        PlayFocus();
        UpdateActions();
    }
}

void Menu::ShowInfo(bool show) {
    show = show && Current() && !m_stage.IsLaunching();
    if (show != m_info) {
        m_info = show;
        m_stats = m_stats && !show;
        if (show && !m_text_answered) {
            m_text_path = {}; // another try.
        }
        PlayFocus();
        UpdateActions();
    }
}

auto Menu::MakeInfo(const Entry& e) -> flow::InfoPage {
    flow::InfoPage page;
    page.name = e.nro.GetName();
    page.sub = Details(e);
    page.launch = "Launch"_i18n;
    const auto& stats = e.nro.hbini.stats;
    const auto loaded = m_text_path == e.nro.path;
    if (loaded && m_text.year) {
        page.facts.emplace_back(std::to_string(m_text.year));
    }
    if (stats.seconds) {
        page.facts.emplace_back("Play time"_i18n + ": " + FormatSpan(stats.seconds));
    }
    if (stats.launches) {
        page.facts.emplace_back("Times started"_i18n + ": " + std::to_string(stats.launches));
    }
    if (loaded && !m_text.text.empty()) {
        page.text = m_text.text;
        page.heading = m_text.heading;
        page.credit = "Wikipedia (" + m_text.lang + "), CC BY-SA 4.0";
    } else if (loaded && m_text_answered) {
        page.text = "There is no description for this program."_i18n;
    } else if (loaded) {
        page.text = IsOnline() && m_auto_art.Get() ? "The description could not be loaded."_i18n : "The description is loaded as soon as there is Internet and the online search is on."_i18n;
    } else {
        page.text = "Searching for a description"_i18n;
    }
    return page;
}

auto Menu::MakeStats(const Entry& e) const -> flow::StatsCard {
    const auto& s = e.nro.hbini.stats;
    flow::StatsCard card;
    card.name = e.nro.GetName();
    card.sub = Details(e);

    s64 all{};
    int rank = 1;
    for (const auto& other : m_entries) {
        all += other.nro.hbini.stats.seconds;
        rank += other.nro.hbini.stats.seconds > s.seconds;
    }
    const auto dash = std::string{"–"};
    card.tiles = {
        {FormatSpan(s.seconds), "Play time"_i18n},
        {std::to_string(s.launches), "Times started"_i18n},
        {s.seconds ? "#" + std::to_string(rank) : dash, "Most played"_i18n},
        {s.launches ? FormatSpan(s.last) : dash, "Last session"_i18n},
        {s.launches ? FormatSpan(s.longest) : dash, "Longest session"_i18n},
        {s.first ? FormatDate(s.first) : dash, "First started"_i18n},
    };
    card.chart_title = "The last 14 days"_i18n;
    card.footer = i18n::Reorder("All games together: ", FormatSpan(all));

    const auto offset = playstats::UtcOffset();
    const auto now = s64(std::time(nullptr));
    const auto today = playstats::DayNumber(now, offset);
    for (int i = playstats::MAX_DAYS - 1; i >= 0; i--) {
        flow::StatsCard::Bar bar;
        for (const auto& d : s.days) {
            if (d.number == today - i) {
                bar.value = d.seconds;
            }
        }
        char buf[24];
        if (bar.value >= 3600.f) {
            std::snprintf(buf, sizeof(buf), "%.1f h", bar.value / 3600.f);
        } else {
            std::snprintf(buf, sizeof(buf), "%d min", std::max(1, int(bar.value / 60.f)));
        }
        bar.text = buf;
        bar.label = i ? FormatDate(now - i * 86400, "%d.%m.") : "Today"_i18n;
        card.bars.emplace_back(std::move(bar));
    }
    return card;
}

void Menu::OnFocusLost() {
    MenuBase::OnFocusLost();
    if (m_stage.IsDragging()) {
        SetIndex(m_stage.EndDrag());
    }
}

void Menu::DeleteImage(int& image) {
    if (image) {
        m_trash.push_back({image, 4});
        image = 0;
    }
}

void Menu::DeleteImage(flow::Case& images) {
    DeleteImage(images.front);
    DeleteImage(images.reflection);
}

// the name that the user typed in, or the one the program has.
auto Menu::SearchNameOf(const Entry& e) const -> std::string {
    char typed[256]{};
    ini_gets(e.nro.path, "search", "", typed, sizeof(typed), App::PLAYLOG_PATH);
    return ports_art::SearchName(typed[0] ? std::string{typed} : std::string{e.nro.GetName()});
}

void Menu::SearchAgain() {
    if (const auto e = Current()) {
        const auto path = e->nro.path;
        ports_art::DeleteArt(path);
        ini_putl(path, "art", 0, App::PLAYLOG_PATH);
        e->art_checked = false;
        ForgetPictures(path);
        App::Notify(IsOnline() ? "Searching for pictures"_i18n : "No Internet"_i18n);
        App::PopToMenu();
    }
}

auto Menu::SourceOf(const Entry& e) const -> ports_art::Source {
    return {e.nro.path, SearchNameOf(e), e.nro.icon_size, e.nro.icon_offset, e.nro.hbini.kind == NroKind::Emulator};
}

void Menu::Reload() {
    g_changed = false;
    m_loaded = true;
    const auto selected = Current() ? Current()->nro.path : fs::FsPath{};

    auto before = std::move(m_entries);
    m_entries.clear();
    fs::FsNativeSd fs;
    for (auto& nro : homebrew::GetCatalog()) {
        if (nro.hbini.kind == NroKind::Homebrew) {
            continue;
        }
        Entry e;
        e.star = fs.FileExists(homebrew::GenerateStarPath(nro.path));
        // keep the pictures of a program that is the same as before.
        for (auto& old : before) {
            if (old.nro.path == nro.path && old.nro.size == nro.size && old.nro.icon_offset == nro.icon_offset) {
                e.cover = std::exchange(old.cover, {});
                e.accent = old.accent;
                e.cover_done = old.cover_done;
                e.art_checked = old.art_checked;
                break;
            }
        }
        e.nro = std::move(nro);
        m_entries.emplace_back(std::move(e));
    }
    for (auto& old : before) {
        DeleteImage(old.cover);
    }
    Arrange(selected);
}

void Menu::Arrange(const fs::FsPath& selected) {
    m_shown.clear();
    const auto filter = m_filter.Get();
    for (u32 i = 0; i < m_entries.size(); i++) {
        const auto kind = m_entries[i].nro.hbini.kind;
        if (filter == Filter_All || (filter == Filter_Games) == (kind == NroKind::Game)) {
            m_shown.emplace_back(i);
        }
    }
    const auto sort = m_sort.Get();
    const auto star_first = m_star_first.Get();
    std::ranges::stable_sort(m_shown, [&](u32 l, u32 r) {
        const auto& a = m_entries[l];
        const auto& b = m_entries[r];
        if (star_first && a.star != b.star) {
            return a.star;
        }
        if (sort == Sort_LastPlayed && a.nro.hbini.timestamp != b.nro.hbini.timestamp) {
            return a.nro.hbini.timestamp > b.nro.hbini.timestamp;
        }
        if (sort == Sort_PlayTime && a.nro.hbini.stats.seconds != b.nro.hbini.stats.seconds) {
            return a.nro.hbini.stats.seconds > b.nro.hbini.stats.seconds;
        }
        if (sort == Sort_Size && a.nro.size != b.nro.size) {
            return a.nro.size > b.nro.size;
        }
        return strcasecmp(a.nro.GetName(), b.nro.GetName()) < 0;
    });

    s64 index{};
    for (s64 i = 0; i < Count(); i++) {
        if (At(i).nro.path == selected) {
            index = i;
        }
    }
    m_index = index;
    m_stage.SetCount(Count());
    m_stage.MoveTo(index, true);
    m_rest = 0.f;
    m_title_fade = 0.f;
    UpdateActions();
}

void Menu::UpdateActions() {
    if (const auto e = Current()) {
        SetAction(Button::A, Action{"Launch"_i18n, [this](){ Start(); }});
        SetAction(Button::R3, Action{e->star ? "Unstar"_i18n : "Star"_i18n, [this](){ ToggleStar(); }});
        SetAction(Button::UP, Action{m_stats ? "Close"_i18n : "Statistics"_i18n, [this](){ ShowStats(!m_stats); }});
        SetAction(Button::DOWN, Action{m_info ? "Close"_i18n : "Info"_i18n, [this](){ ShowInfo(!m_info); }});
        if (m_stats || m_info) {
            SetAction(Button::B, Action{"", [this](){ m_stats ? ShowStats(false) : ShowInfo(false); }});
        } else {
            RemoveAction(Button::B);
        }
        SetTitleSubHeading(e->nro.path);
        SetSubHeading(std::to_string(m_index + 1) + " / " + std::to_string(Count()));
    } else {
        SetAction(Button::A, Action{"Choose programs"_i18n, [this](){ PickPrograms(); }});
        m_stats = m_info = false;
        RemoveAction(Button::R3);
        RemoveAction(Button::DOWN);
        RemoveAction(Button::UP);
        RemoveAction(Button::B);
        SetTitleSubHeading("");
        SetSubHeading("0 / 0");
    }
}

void Menu::SetIndex(s64 index) {
    if (index < 0 || index >= Count()) {
        return;
    }
    if (index != m_index) {
        m_index = index;
        m_rest = 0.f;
        m_title_fade = 0.f;
        UpdateActions();
    }
    m_stage.MoveTo(index);
}

void Menu::Move(int step) {
    if (Count() < 2) {
        return;
    }
    // past the end it goes on at the other one.
    const auto index = (m_index + step + Count()) % Count();
    App::PlaySoundEffect(SoundEffect::Scroll);
    SetIndex(index);
}

void Menu::SetFilter(int filter) {
    if (m_stage.IsLaunching()) {
        return;
    }
    const auto selected = Current() ? Current()->nro.path : fs::FsPath{};
    m_filter.Set(filter);
    Arrange(selected);
    m_stage.Enter();
}

void Menu::Start() {
    const auto e = Current();
    if (!e || m_stage.IsLaunching()) {
        return;
    }
    if (e->nro.is_32bit || e->nro.xenosphere_layout == XenosphereLayout::Low39 || !m_motion.Get()) {
        homebrew::LaunchEntry(e->nro);
        return;
    }
    ShowStats(false);
    ShowInfo(false);
    m_stage.MoveTo(m_index, true);
    m_stage.Launch();
    m_launch_wait = 0.f;
}

void Menu::ToggleStar() {
    const auto e = Current();
    if (!e) {
        return;
    }
    fs::FsNativeSd fs;
    const auto path = homebrew::GenerateStarPath(e->nro.path);
    if (e->star) {
        fs.DeleteFile(path);
        App::Notify(i18n::Reorder("Unstarred ", e->nro.GetName()));
    } else {
        fs.CreateFile(path);
        App::Notify(i18n::Reorder("Starred ", e->nro.GetName()));
    }
    SignalHomebrew();
    e->star = !e->star;
    UpdateActions();
}

void Menu::SetKind(NroKind kind) {
    const auto e = Current();
    if (!e || kind == e->nro.hbini.kind) {
        return;
    }
    ini_putl(e->nro.path, "kind", static_cast<long>(kind), App::PLAYLOG_PATH);
    if (kind == NroKind::Homebrew) {
        App::Notify(i18n::Reorder("Moved to Homebrew: ", e->nro.GetName()));
    }
    // both menus look again.
    homebrew::SignalChange();
    App::PopToMenu();
}

void Menu::Delete() {
    const auto e = Current();
    if (!e) {
        return;
    }
    const auto path = e->nro.path;
    App::Push<OptionBox>(
        i18n::Reorder("Are you sure you want to delete ", path.toString()) + "?",
        "Back"_i18n, "Delete"_i18n, 0, [path](auto op_index){
            if (!op_index || !*op_index) {
                return;
            }
            fs::FsNativeSd fs;
            const auto rc = fs.DeleteFile(path);
            if (R_FAILED(rc)) {
                App::PushErrorBox(rc, "Failed to delete homebrew"_i18n);
                return;
            }
            fs.DeleteFile(homebrew::GenerateStarPath(path));
            ports_art::DeleteArt(path);
            homebrew::SignalChange();
            App::PopToMenu();
        }
    );
}

void Menu::PickPrograms() {
    auto catalog = homebrew::GetCatalog();
    std::ranges::sort(catalog, [](const auto& a, const auto& b) {
        return strcasecmp(a.GetName(), b.GetName()) < 0;
    });
    const auto first = std::ranges::none_of(catalog, [](const auto& e) { return e.hbini.kind != NroKind::Homebrew; });

    m_pick_paths.clear();
    m_pick_kinds.clear();
    m_pick_before.clear();
    m_picks.clear();
    PopupMultiSelect::Items items;
    for (const auto& e : catalog) {
        const auto marked = e.hbini.kind != NroKind::Homebrew;
        const auto kind = marked ? e.hbini.kind : Guess(e);
        // the first time the likely ones are ticked already.
        const auto ticked = marked || (first && kind != NroKind::Homebrew);
        items.push_back({e.GetName(), kind == NroKind::Homebrew ? "" : GetKindNames()[static_cast<u8>(kind)]});
        m_pick_paths.emplace_back(e.path);
        m_pick_kinds.emplace_back(kind == NroKind::Homebrew ? NroKind::Game : kind);
        m_pick_before.emplace_back(marked);
        m_picks.emplace_back(ticked);
    }
    m_picking = true;
    App::Push<PopupMultiSelect>("Games & Emulators"_i18n, items, m_picks);
}

void Menu::ApplyPicks() {
    m_picking = false;
    bool changed{};
    for (size_t i = 0; i < m_picks.size(); i++) {
        if (m_picks[i] != m_pick_before[i]) {
            ini_putl(m_pick_paths[i], "kind", static_cast<long>(m_picks[i] ? m_pick_kinds[i] : NroKind::Homebrew), App::PLAYLOG_PATH);
            changed = true;
        }
    }
    if (changed) {
        homebrew::SignalChange();
        m_stage.Enter();
    }
}

void Menu::DisplayOptions() {
    if (m_stage.IsLaunching()) {
        return;
    }
    auto options = std::make_unique<Sidebar>("Games & Emulators"_i18n, Current() ? Current()->nro.GetName() : "", Sidebar::Side::RIGHT);
    ON_SCOPE_EXIT(App::Push(std::move(options)));

    options->Add<SidebarEntryCallback>("Choose programs"_i18n, [this](){
        // chosen from the menu itself, which then takes them over.
        App::PopToMenu();
        PickPrograms();
    }, "Tick the programs that belong here. The others stay in the homebrew list."_i18n);

    if (const auto e = Current()) {
        options->Add<SidebarEntryCallback>("Pictures"_i18n, [this](){
            DisplayPictureOptions();
        }, "Choose the cover and the title picture of this program."_i18n);

        options->Add<SidebarEntryArray>("Category"_i18n, GetKindNames(), [this](s64& index_out){
            SetKind(static_cast<NroKind>(index_out));
        }, static_cast<s64>(e->nro.hbini.kind), "Choose Homebrew to move it back to the homebrew list."_i18n);
    }

    options->Add<SidebarEntryCallback>("View"_i18n, [this](){
        DisplayViewOptions();
    }, "The look of this menu, the order and the background."_i18n);

    const auto e = Current();
    if (!e) {
        return;
    }

    auto customize = options->Add<SidebarEntryCallback>("Customize Homebrew"_i18n, [this](){
        if (Current()) {
            homebrew::CustomizeEntry(Current()->nro);
        }
    }, true, "Change the name and icon embedded in the selected NRO."_i18n);
    customize->Depends([this](){ return Current() && Current()->nro.is_nacp_valid; }, "This NRO does not contain editable application information."_i18n);

    if (App::CanSetCpuCores()) {
        SidebarEntryArray::Items items{"3 (Default)"_i18n, "4 (Advanced)"_i18n};
        options->Add<SidebarEntryArray>("CPU Cores"_i18n, items, [this](s64& index_out){
            const auto e = Current();
            if (!e) {
                return;
            }
            const auto set = [this](CpuCoreMode mode) {
                if (const auto e = Current()) {
                    e->nro.hbini.core_mode = mode;
                    ini_putl(e->nro.path, "cpu_cores", mode == CpuCoreMode::Four ? 4 : 3, App::PLAYLOG_PATH);
                    SignalHomebrew();
                }
            };
            if (index_out == 1) {
                index_out = e->nro.hbini.core_mode == CpuCoreMode::Four ? 1 : 0;
                App::Push<OptionBox>(
                    "4 CPU Cores\n\nCore 3 is shared with system services. Only enable this for homebrew that manages thread affinity correctly; unrestricted use can cause system lag or instability."_i18n,
                    "Back"_i18n, "Enable"_i18n, 0, [set](auto index) {
                        if (index && *index == 1) {
                            set(CpuCoreMode::Four);
                            App::PopToMenu();
                        }
                    }
                );
            } else {
                set(CpuCoreMode::Three);
            }
        }, e->nro.hbini.core_mode == CpuCoreMode::Four ? 1 : 0,
            "Three cores reserves core 3 for system services. Four cores should only be used by homebrew that manages thread affinity correctly."_i18n);
    }

    if (platform::SupportsForwarders) {
        auto forwarder = options->Add<SidebarEntryCallback>("Install Forwarder"_i18n, [this](){
            if (Current()) {
                homebrew::Menu::ShowForwarderForm(Current()->nro.path);
            }
        }, true);
        forwarder->Depends(App::GetInstallEnable, i18n::get("enable_install_info", App::INSTALL_DEPENDS_STR), App::ShowEnableInstallPrompt);
    }

    // with Atmosphere there can be forwarders and 32-bit programs that belong
    // to it: the homebrew menu knows how to delete these.
    if constexpr (!platform::HasAtmosphere) {
        options->Add<SidebarEntryCallback>("Delete"_i18n, [this](){
            Delete();
        }, i18n::get("hb_remove_info",
            "Perminately delete the selected homebrew.\n\n"
            "Files and folders created by the homebrew will still remain. "
            "Use the FileBrowser to delete them."));
    }
}

void Menu::DisplayPictureOptions() {
    auto options = std::make_unique<Sidebar>("Pictures"_i18n, Sidebar::Side::RIGHT);
    ON_SCOPE_EXIT(App::Push(std::move(options)));

    const auto online = [this](const char* what, steamgriddb::Kind kind) {
        return [this, what, kind](){
            if (const auto e = Current()) {
                steamgriddb::ShowIconPicker(SearchNameOf(*e), [this, what](std::vector<u8> data) {
                    SetPicture(what, data);
                }, kind);
            }
        };
    };
    const auto file = [this](const char* what) {
        return [this, what](){
            App::Push<filebrowser::picker::Menu>([this, what](const fs::FsPath& path) {
                std::vector<u8> data;
                fs::FsNativeSd fs;
                if (R_SUCCEEDED(fs.read_entire_file(path, data))) {
                    SetPicture(what, data);
                }
                return true;
            }, std::vector<std::string>{"png", "jpg", "jpeg"});
        };
    };

    options->Add<SidebarEntryCallback>("Cover from SteamGridDB"_i18n, online("cover", steamgriddb::Kind::Cover),
        "Choose from the covers on steamgriddb.com. Needs a free API key, which is asked for once."_i18n);
    options->Add<SidebarEntryCallback>("Title picture from SteamGridDB"_i18n, online("hero", steamgriddb::Kind::Hero),
        "Choose the large picture in the background. Needs a free API key, which is asked for once."_i18n);
    options->Add<SidebarEntryCallback>("Cover from the SD card"_i18n, file("cover"),
        "Best is 600x900. A picture named cover.png or cover.jpg in the folder of the program is used as well."_i18n);
    options->Add<SidebarEntryCallback>("Title picture from the SD card"_i18n, file("hero"),
        "Best is 1920x620 or 1920x1080. A picture named hero.png or hero.jpg in the folder of the program is used as well."_i18n);
    options->Add<SidebarEntryCallback>("Name for the search"_i18n, [this](){
        if (const auto e = Current()) {
            std::string name;
            const auto now = SearchNameOf(*e);
            if (R_SUCCEEDED(swkbd::ShowText(name, "Name for the search"_i18n.c_str(), "Name of the game, with the year if there are several"_i18n.c_str(), now.c_str(), 0, 200))) {
                // empty: the program's own name again.
                ini_puts(e->nro.path, "search", name.empty() ? nullptr : name.c_str(), App::PLAYLOG_PATH);
                SearchAgain();
            }
        }
    }, "If the wrong game or none is found: type its full name, like Need for Speed: Most Wanted (2005). Searches for new pictures and a new description."_i18n);
    options->Add<SidebarEntryCallback>("Search again"_i18n, [this](){
        SearchAgain();
    }, "Removes the pictures of this program and searches for new ones."_i18n);
    options->Add<SidebarEntryCallback>("Remove pictures"_i18n, [this](){
        if (const auto e = Current()) {
            const auto path = e->nro.path;
            ports_art::DeleteArt(path);
            // not to be fetched again on its own.
            ini_putl(path, "art", 3, App::PLAYLOG_PATH);
            e->art_checked = true;
            ForgetPictures(path);
            App::PopToMenu();
        }
    }, "Shows the icon of the program instead."_i18n);
}

void Menu::DisplayViewOptions() {
    auto options = std::make_unique<Sidebar>("View"_i18n, Sidebar::Side::RIGHT);
    ON_SCOPE_EXIT(App::Push(std::move(options)));

    const auto arrange = [this](){
        const auto selected = Current() ? Current()->nro.path : fs::FsPath{};
        Arrange(selected);
    };

    options->Add<SidebarEntryArray>("Style"_i18n, SidebarEntryArray::Items{"Cover Flow"_i18n, "Ring"_i18n, "Shelf"_i18n, "Stack"_i18n}, [this](s64& index_out){
        m_style.Set(index_out);
    }, std::clamp<s64>(m_style.Get(), 0, flow::Style_MAX - 1), "How the cases stand. Pressing the left stick changes it too."_i18n);

    options->Add<SidebarEntryArray>("Sort"_i18n, SidebarEntryArray::Items{"Last played"_i18n, "Alphabetical"_i18n, "Size"_i18n, "Most played"_i18n}, [this, arrange](s64& index_out){
        m_sort.Set(index_out);
        arrange();
    }, std::clamp<s64>(m_sort.Get(), 0, Sort_MAX - 1));

    options->Add<SidebarEntryBool>("Starred first"_i18n, m_star_first.Get(), [this, arrange](bool& enable){
        m_star_first.Set(enable);
        arrange();
    });

    options->Add<SidebarEntryArray>("Background"_i18n, SidebarEntryArray::Items{"Title picture"_i18n, "Blurred cover"_i18n, "Dark"_i18n}, [this](s64& index_out){
        m_background.Set(index_out);
        ForgetHeroes();
    }, std::clamp<s64>(m_background.Get(), 0, Background_MAX - 1));

    options->Add<SidebarEntryBool>("Animations"_i18n, m_motion.Get(), [this](bool& enable){
        m_motion.Set(enable);
    }, "The gentle movement of the cases and the background. Off saves battery."_i18n);

    options->Add<SidebarEntryBool>("Reflections"_i18n, m_reflection.Get(), [this](bool& enable){
        m_reflection.Set(enable);
    });

    options->Add<SidebarEntryBool>("Find pictures online"_i18n, m_auto_art.Get(), [this](bool& enable){
        m_auto_art.Set(enable);
    }, "Searches the Libretro cover collection and Steam, and SteamGridDB if an API key was entered, for the names of these programs. Descriptions come from Wikipedia."_i18n);
}

void Menu::SetPicture(const char* what, std::span<const u8> data) {
    const auto e = Current();
    if (!e || data.empty()) {
        return;
    }
    const auto path = e->nro.path;
    if (ports_art::SaveArt(path, what, data)) {
        ForgetPictures(path);
        App::Notify("Picture saved"_i18n);
        App::PopToMenu();
    } else {
        App::Notify("Failed to save the picture"_i18n);
    }
}

void Menu::ForgetPictures(const fs::FsPath& path) {
    m_text_path = {}; // read again.
    m_loader.Stop();
    for (auto& e : m_entries) {
        if (e.nro.path == path) {
            e.cover_done = false; // the old one is shown until the new one is there.
        }
    }
    for (auto& e : m_heroes) {
        if (e.path == path) {
            DeleteImage(e.image);
        }
    }
    std::erase_if(m_heroes, [&](const auto& e) { return e.path == path; });
}

void Menu::ForgetHeroes() {
    m_loader.Stop();
    for (auto& e : m_heroes) {
        DeleteImage(e.image);
    }
    m_heroes.clear();
}

auto Menu::FindHero(const fs::FsPath& path) -> Hero* {
    for (auto& e : m_heroes) {
        if (e.path == path) {
            return &e;
        }
    }
    return nullptr;
}

void Menu::StepPictures() {
    auto vg = App::GetVg();
    std::erase_if(m_trash, [vg](auto& e) {
        if (--e.frames > 0) {
            return false;
        }
        nvgDeleteImage(vg, e.image);
        return true;
    });

    ports_art::Loaded got;
    if (m_loader.Take(got)) {
        const auto& p = got.picture;
        const auto image = p.data.empty() ? 0 : nvgCreateImageRGBA(vg, p.w, p.h, 0, p.data.data());
        if (got.job == ports_art::Job::Cover) {
            bool used{};
            for (auto& e : m_entries) {
                if (e.nro.path == got.path) {
                    DeleteImage(e.cover);
                    e.cover.front = image;
                    const auto& r = got.reflection;
                    e.cover.reflection = r.data.empty() ? 0 : nvgCreateImageRGBA(vg, r.w, r.h, 0, r.data.data());
                    e.accent = got.accent;
                    e.cover_done = used = true;
                    break;
                }
            }
            if (!used && image) {
                nvgDeleteImage(vg, image);
            }
        } else {
            // the one that was not looked at for the longest time makes room.
            while (m_heroes.size() >= MAX_HEROES) {
                auto oldest = std::ranges::min_element(m_heroes, {}, &Hero::used);
                DeleteImage(oldest->image);
                m_heroes.erase(oldest);
            }
            m_heroes.push_back({got.path, image, p.w, p.h, got.blurred, ++m_use_counter});
        }
    }

    if (m_fetcher.Take(got)) {
        if (got.found) {
            ForgetPictures(got.path);
        } else if (got.answered) {
            // remembered, until there is a key to search better with. (1, 2, 4 and 5
            // are from searches that found less, 3 is the user's choice)
            ini_putl(got.path, "art", steamgriddb::GetApiKey().empty() ? 6 : 7, App::PLAYLOG_PATH);
        }
    }

    if (m_reader.Take(got)) {
        m_text_path = got.path;
        m_text_answered = got.answered;
        m_text = std::move(got.info);
    }
    // only for the page that is open, once the selection rests.
    if (const auto e = Current(); e && m_info && m_rest >= 0.25f && !m_reader.IsBusy() && !(m_text_path == e->nro.path)) {
        auto source = SourceOf(*e);
        source.lang = i18n::GetLanguageCode().substr(0, 2);
        source.online = m_auto_art.Get() && IsOnline();
        m_reader.Start(ports_art::Job::Info, std::move(source));
    }

    // covers near the middle, from there outwards. those far away are let go.
    Entry* wanted{};
    s64 distance = Count();
    for (s64 i = 0; i < Count(); i++) {
        auto& e = At(i);
        const auto near = m_stage.IsNear(i);
        if (!near && e.cover.front) {
            DeleteImage(e.cover);
            e.cover_done = false;
        }
        const auto direct = std::abs(i - m_index);
        const auto d = std::min(direct, Count() - direct);
        if (near && !e.cover_done && d < distance) {
            wanted = &e;
            distance = d;
        }
    }

    const auto now = Current();
    const auto background = m_background.Get();
    if (!m_loader.IsBusy()) {
        const auto hero = now && background != Background_Off && m_rest >= HERO_WAIT && !FindHero(now->nro.path);
        if (wanted && (distance == 0 || !hero)) {
            m_loader.Start(ports_art::Job::Cover, SourceOf(*wanted));
        } else if (hero) {
            m_loader.Start(ports_art::Job::Hero, SourceOf(*now), background == Background_Blur);
        }
    }

    // pictures that are missing, one program after the other and the chosen one first.
    if (m_auto_art.Get() && !m_fetcher.IsBusy() && !wanted && now && IsOnline()) {
        auto next = now->art_checked ? nullptr : now;
        for (size_t i = 0; !next && i < m_entries.size(); i++) {
            if (!m_entries[i].art_checked) {
                next = &m_entries[i];
            }
        }
        if (next) {
            next->art_checked = true;
            const auto before = ini_getl(next->nro.path, "art", 0, App::PLAYLOG_PATH);
            const auto has_key = !steamgriddb::GetApiKey().empty(); // (read here, not by the thread first)
            if (before < 3 || before == 4 || before == 5 || (before == 6 && has_key)) {
                m_fetcher.Start(ports_art::Job::Fetch, SourceOf(*next));
            }
        }
    }
}

auto Menu::Details(const Entry& e) const -> std::string {
    std::string out;
    const auto add = [&out](const std::string& text) {
        if (!text.empty()) {
            out += (out.empty() ? "" : "   ·   ") + text;
        }
    };
    add(GetKindNames()[static_cast<u8>(e.nro.hbini.kind)]);
    add(e.nro.GetAuthor());
    add(homebrew::FormatVersion(e.nro));

    char buf[64];
    if (e.nro.size >= 1024 * 1024) {
        std::snprintf(buf, sizeof(buf), "%.0f MB", e.nro.size / 1024.0 / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%.0f KB", e.nro.size / 1024.0);
    }
    add(buf);

    if (const auto t = e.nro.hbini.timestamp) {
        if (const auto seconds = e.nro.hbini.stats.seconds; seconds && !m_stats) {
            add(i18n::Reorder("Played ", FormatSpan(seconds)));
        }
        add(i18n::Reorder("Last played ", FormatDate(t)));
    } else {
        add("Not played yet"_i18n);
    }
    return out;
}

void Menu::Update(Controller* controller, TouchInfo* touch) {
    if (g_changed) {
        Reload();
    }
    if (m_stage.IsLaunching()) {
        return; // nothing else until it has started.
    }

    if (touch->is_clicked) {
        if (const auto pill = m_stats || m_info ? -1 : m_filter_pills.Hit(touch->cur.x, touch->cur.y, 8.f); pill >= 0) {
            PlayFocus();
            SetFilter(pill);
            return;
        }
        if (m_info && touch->in_range(flow::INFO_LAUNCH_X, flow::INFO_LAUNCH_Y, flow::INFO_LAUNCH_W, flow::INFO_LAUNCH_H)) {
            Start();
            return;
        }
        if (m_info && touch->cur.y > 90 && touch->cur.y < 640) {
            ShowInfo(false);
            return;
        }
        if (!m_stats && Count() && m_info_pill.Hit(touch->cur.x, touch->cur.y, 8.f) >= 0) {
            ShowInfo(true);
            return;
        }
        if (m_stats && touch->cur.y > 90 && touch->cur.y < 640) {
            ShowStats(false);
            return;
        }
        if (Count() && touch->in_range(240, 520, 800, 120)) {
            ShowStats(true);
            return;
        }
        if (touch->cur.y > 90 && touch->cur.y < 640) {
            if (!Count()) {
                PickPrograms();
                return;
            }
            // the chosen one is started, any other one comes to the middle.
            if (const auto hit = m_stage.Hit(touch->cur.x, touch->cur.y); hit >= 0) {
                if (hit == m_index) {
                    Start();
                } else {
                    App::PlaySoundEffect(SoundEffect::Scroll);
                    SetIndex(hit);
                }
                return;
            }
        }
    } else if (touch->is_scroll && Count()) {
        if (touch->initial.y > 90 && touch->initial.y < 640) {
            m_stage.Drag(float(touch->cur.x) - float(touch->initial.x));
            return;
        }
    } else if (m_stage.IsDragging()) {
        SetIndex(m_stage.EndDrag());
        return;
    }

    if (controller->GotDown(Button::LEFT)) {
        Move(-1);
        return;
    }
    if (controller->GotDown(Button::RIGHT)) {
        Move(1);
        return;
    }
    MenuBase::Update(controller, touch);
}

void Menu::Draw(NVGcontext* vg, Theme* theme) {
    const auto tick = Now();
    const auto dt = m_last_tick ? std::min(0.05f, (tick - m_last_tick) / 1e9f) : 0.f;
    m_last_tick = tick;

    m_stage.style = std::clamp<long>(m_style.Get(), 0, flow::Style_MAX - 1);
    m_stage.motion = m_motion.Get();
    m_stage.reflection = m_reflection.Get();
    m_stage.Step(dt);
    m_rest += dt;
    m_title_fade = std::min(1.f, m_title_fade + dt / 0.22f);
    StepPictures();

    if (m_stage.LaunchProgress() >= 1.f) {
        if (m_launch_wait == 0.f) {
            const auto e = Current();
            if (!e || !homebrew::LaunchEntry(e->nro)) {
                m_stage.CancelLaunch();
            }
        }
        m_launch_wait += dt + 0.001f;
        if (m_launch_wait > 1.5f) { // it did not start.
            m_stage.CancelLaunch();
            m_launch_wait = 0.f;
        }
    }

    if (!m_placeholder.front) {
        flow::Picture grey{std::vector<u8>(64 * 96 * 4), 64, 96};
        for (int i = 0; i < 64 * 96; i++) {
            const u8 v = 58 - (i / 64) * 26 / 96;
            grey.data[i * 4 + 0] = v;
            grey.data[i * 4 + 1] = v + 3;
            grey.data[i * 4 + 2] = v + 10;
            grey.data[i * 4 + 3] = 255;
        }
        const auto cover = flow::MakeCover(grey);
        const auto reflection = flow::MakeReflection(cover);
        m_placeholder.front = nvgCreateImageRGBA(vg, cover.w, cover.h, 0, cover.data.data());
        m_placeholder.reflection = nvgCreateImageRGBA(vg, reflection.w, reflection.h, 0, reflection.data.data());
    }

    // the light turns to the colour of the chosen one.
    const auto now = Current();
    const auto wanted = now && now->cover.front ? now->accent : nvgRGB(110, 150, 220);
    const auto k = std::min(1.f, dt * 7.f);
    m_accent.r += (wanted.r - m_accent.r) * k;
    m_accent.g += (wanted.g - m_accent.g) * k;
    m_accent.b += (wanted.b - m_accent.b) * k;
    m_accent.a = 1.f;

    // the background changes softly as soon as the new one is there.
    if (m_background.Get() == Background_Off || !now) {
        m_hero_now = m_hero_before = {};
    } else if (!(m_hero_now == now->nro.path) && FindHero(now->nro.path)) {
        m_hero_before = m_hero_now;
        m_hero_now = now->nro.path;
        m_hero_fade = 0.f;
    }
    m_hero_fade = std::min(1.f, m_hero_fade + dt / HERO_FADE);

    if (m_stage.IsMoving() || m_loader.IsBusy() || m_fetcher.IsBusy() || !m_trash.empty() || m_hero_fade < 1.f || m_title_fade < 1.f || m_rest < 1.f) {
        App::RequestActiveFrame();
    }

    gfx::drawRect(vg, 0.f, 0.f, SCREEN_WIDTH, SCREEN_HEIGHT, nvgRGB(8, 9, 13));
    const auto backdrop = [&](const fs::FsPath& path, float alpha) {
        if (const auto hero = path.empty() ? nullptr : FindHero(path); hero && hero->image) {
            hero->used = ++m_use_counter;
            flow::DrawBackdrop(vg, {hero->image, hero->w, hero->h, hero->blurred}, alpha, m_stage.Time());
            return !hero->blurred;
        }
        return false;
    };
    if (m_hero_fade < 1.f) {
        backdrop(m_hero_before, 1.f - m_hero_fade * m_hero_fade);
    }
    const auto has_picture = backdrop(m_hero_now, m_hero_fade);
    flow::DrawBackdropShade(vg, m_accent, has_picture);

    m_stage.Draw(vg, [this](int i) {
        return i < Count() && At(i).cover.front ? At(i).cover : m_placeholder;
    }, m_accent);

    // the frame in light letters, whatever the theme, as it is dark here.
    auto dark = *theme;
    dark.elements[ThemeEntryID_TEXT].colour = nvgRGB(245, 246, 250);
    dark.elements[ThemeEntryID_TEXT_INFO].colour = nvgRGB(176, 183, 200);
    dark.elements[ThemeEntryID_LINE].colour = nvgRGBA(255, 255, 255, 46);
    dark.elements[ThemeEntryID_PROGRESSBAR_BACKGROUND].colour = nvgRGB(30, 33, 42);
    DrawFrame(vg, &dark);

    const auto white = nvgRGB(255, 255, 255);
    m_filter_pills.Draw(vg, 40.f, 98.f, 30.f, {"All"_i18n, "Games"_i18n, "Emulators"_i18n}, m_filter.Get(), white, m_accent, nvgRGB(14, 16, 22));
    if (m_fetcher.IsBusy()) {
        gfx::drawText(vg, 1130.f, 113.f, 16.f, dark.GetColour(ThemeEntryID_TEXT_INFO), "Searching for pictures"_i18n.c_str(), NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
    }

    if (now) {
        m_info_pill.Draw(vg, 1150.f, 98.f, 30.f, {"Info"_i18n}, 0, white, m_accent, nvgRGB(14, 16, 22));
        const auto alpha = m_title_fade * (1.f - m_stage.LaunchProgress()) * (1.f - std::max(m_stats_fade, m_info_fade));
        flow::DrawTitle(vg, now->nro.GetName(), Details(*now), now->star, m_accent, alpha);
        flow::DrawPosition(vg, m_stage.Position(), Count(), m_accent);
    } else {
        const auto filtered = !m_entries.empty();
        gfx::drawText(vg, 640.f, 300.f, 34.f, white, (filtered ? "Nothing of this kind yet"_i18n : "Your games deserve a stage"_i18n).c_str(), NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_TOP);
        gfx::drawTextBox(vg, 290.f, 345.f, 21.f, 700.f, dark.GetColour(ThemeEntryID_TEXT_INFO),
            "Press A or touch here to choose which programs are games or emulators. They move here and leave the homebrew list."_i18n.c_str(), NVG_ALIGN_CENTER | NVG_ALIGN_TOP);
    }

    m_stats_fade = std::clamp(m_stats_fade + (m_stats ? dt : -dt) / 0.28f, 0.f, 1.f);
    if (now && m_stats_fade > 0.f) {
        if (m_stats_fade < 1.f) {
            App::RequestActiveFrame();
        }
        flow::DrawStats(vg, MakeStats(*now), now->cover.front ? now->cover.front : m_placeholder.front, m_accent, m_stats_fade);
    }

    m_info_fade = std::clamp(m_info_fade + (m_info ? dt : -dt) / 0.28f, 0.f, 1.f);
    if (now && m_info_fade > 0.f) {
        if (m_info_fade < 1.f || m_reader.IsBusy()) {
            App::RequestActiveFrame();
        }
        const auto hero = FindHero(now->nro.path);
        flow::DrawInfo(vg, MakeInfo(*now), hero && hero->image ? flow::Backdrop{hero->image, hero->w, hero->h, hero->blurred} : flow::Backdrop{},
            now->cover.front ? now->cover.front : m_placeholder.front, m_accent, m_info_fade, m_stage.Time());
    }

    // into the dark, then the program appears.
    if (const auto launch = m_stage.LaunchProgress(); launch > 0.f) {
        gfx::drawRect(vg, 0.f, 0.f, SCREEN_WIDTH, SCREEN_HEIGHT, nvgRGBAf(0.f, 0.f, 0.f, launch * launch));
    }
}

} // namespace sphaira::ui::menu::ports
