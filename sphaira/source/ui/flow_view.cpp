#include "ui/flow_view.hpp"
#include "ui/nvg_util.hpp"

#include "app.hpp"
#include "i18n.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sphaira::ui::flow {
namespace {

constexpr size_t MAX_HEROES = 3;
constexpr float HERO_WAIT = 0.18f;  // the selection rests this long before its title picture is loaded.
constexpr float HERO_FADE = 0.45f;
constexpr s64 JUMP = 5;
// the part of the screen between the lines of the frame.
constexpr u32 TOP = 90, BOTTOM = 640;

} // namespace

View::~View() {
    m_loader.Stop();
    // the view is turned off while the last frame may still be drawn with these.
    App::WaitForGraphicsIdle();
    auto vg = App::GetVg();
    for (auto& e : m_entries) {
        DeleteImage(e.cover);
    }
    ForgetHeroes();
    DeleteImage(m_placeholder);
    for (auto& e : m_trash) {
        nvgDeleteImage(vg, e.image);
    }
}

void View::DeleteImage(int& image) {
    if (image) {
        m_trash.push_back({image, 4});
        image = 0;
    }
}

void View::DeleteImage(Case& images) {
    DeleteImage(images.front);
    DeleteImage(images.reflection);
}

void View::SetItems(std::vector<Item> items, s64 index) {
    m_loader.Stop(); // what it loads now may be of a program that changed.
    auto before = std::move(m_entries);
    m_entries.clear();
    m_entries.reserve(items.size());
    std::vector<fs::FsPath> same;
    for (auto& item : items) {
        Entry e;
        for (auto& old : before) {
            if (old.item.path == item.path && old.item.size == item.size && old.item.icon_offset == item.icon_offset && old.item.icon_size == item.icon_size) {
                e.cover = std::exchange(old.cover, {});
                e.accent = old.accent;
                e.done = old.done;
                same.emplace_back(item.path);
                break;
            }
        }
        e.item = std::move(item);
        m_entries.emplace_back(std::move(e));
    }
    for (auto& old : before) {
        DeleteImage(old.cover);
    }
    std::erase_if(m_heroes, [&](auto& e) {
        if (std::ranges::any_of(same, [&](const auto& path) { return path == e.path; })) {
            return false;
        }
        DeleteImage(e.image);
        return true;
    });

    m_index = std::clamp<s64>(index, 0, std::max<s64>(0, Count() - 1));
    m_stage.SetCount(Count());
    m_stage.MoveTo(m_index, true);
    m_rest = 0.f;
    m_title_fade = 0.f;
}

void View::SetIndex(s64 index) {
    if (index < 0 || index >= Count()) {
        return;
    }
    if (index != m_index) {
        m_index = index;
        m_rest = 0.f;
        m_title_fade = 0.f;
    }
    m_stage.MoveTo(index);
}

void View::SetLook(int style, int background, bool motion, bool reflection, bool square) {
    m_stage.style = std::clamp<int>(style, 0, Style_MAX - 1);
    m_stage.motion = motion;
    m_stage.reflection = reflection;
    if (square != m_stage.square) {
        // the pictures have another shape.
        m_stage.square = square;
        m_loader.Stop();
        for (auto& e : m_entries) {
            DeleteImage(e.cover);
            e.done = false;
        }
        DeleteImage(m_placeholder);
    }
    background = std::clamp<int>(background, 0, ViewBackground_MAX - 1);
    if (background != m_background) {
        m_background = background;
        ForgetHeroes();
    }
}

void View::Launch(const std::function<bool()>& done) {
    if (IsLaunching() || !Current()) {
        return;
    }
    m_launch = done;
    m_launch_wait = 0.f;
    m_stage.MoveTo(m_index, true);
    m_stage.Launch();
}

void View::CancelLaunch() {
    m_stage.CancelLaunch();
    m_launch = {};
    m_launch_wait = 0.f;
}

void View::EndDrag(const std::function<void(s64)>& select) {
    if (m_stage.IsDragging()) {
        select(m_stage.EndDrag());
    }
}

auto View::Update(Controller* controller, TouchInfo* touch, const std::function<void(s64)>& select, const std::function<void()>& open) -> bool {
    if (IsLaunching()) {
        return true; // nothing else until it has started.
    }
    if (!Count()) {
        return false;
    }

    const auto on_stage = [](u32 y) { return y > TOP && y < BOTTOM; };
    if (touch->is_clicked) {
        if (on_stage(touch->cur.y)) {
            // the chosen one is started, any other one comes to the middle.
            if (const auto hit = m_stage.Hit(touch->cur.x, touch->cur.y); hit >= 0) {
                if (hit == m_index) {
                    open();
                } else {
                    App::PlaySoundEffect(SoundEffect::Scroll);
                    select(hit);
                }
                return true;
            }
        }
    } else if (touch->is_scroll) {
        if (on_stage(touch->initial.y)) {
            m_stage.Drag(float(touch->cur.x) - float(touch->initial.x));
            return true;
        }
    } else if (m_stage.IsDragging()) {
        EndDrag(select);
        return true;
    }

    auto index = m_index;
    if (controller->GotDown(Button::LEFT)) {
        index = (m_index + Count() - 1) % Count(); // past the end it goes on at the other one.
    } else if (controller->GotDown(Button::RIGHT)) {
        index = (m_index + 1) % Count();
    } else if (controller->GotDown(Button::L2)) {
        index = std::max<s64>(0, m_index - JUMP);
    } else if (controller->GotDown(Button::R2)) {
        index = std::min<s64>(Count() - 1, m_index + JUMP);
    } else {
        return false;
    }
    if (index != m_index) {
        App::PlaySoundEffect(SoundEffect::Scroll);
        select(index);
    }
    return true;
}

void View::ForgetHeroes() {
    m_loader.Stop();
    for (auto& e : m_heroes) {
        DeleteImage(e.image);
    }
    m_heroes.clear();
}

auto View::FindHero(const fs::FsPath& path) -> Hero* {
    for (auto& e : m_heroes) {
        if (e.path == path) {
            return &e;
        }
    }
    return nullptr;
}

void View::StepPictures() {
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
        const auto create = [vg](const Picture& p) {
            return p.data.empty() ? 0 : nvgCreateImageRGBA(vg, p.w, p.h, 0, p.data.data());
        };
        if (got.job == ports_art::Job::Cover) {
            const auto e = std::ranges::find_if(m_entries, [&](const auto& e) { return e.item.path == got.path; });
            if (e != m_entries.end()) {
                DeleteImage(e->cover);
                e->cover = {create(got.picture), create(got.reflection)};
                e->accent = got.accent;
                e->done = true;
            }
        } else {
            // the one that was not looked at for the longest time makes room.
            while (m_heroes.size() >= MAX_HEROES) {
                const auto oldest = std::ranges::min_element(m_heroes, {}, &Hero::used);
                DeleteImage(oldest->image);
                m_heroes.erase(oldest);
            }
            m_heroes.push_back({got.path, create(got.picture), got.picture.w, got.picture.h, got.blurred, ++m_use_counter});
        }
    }

    // covers near the middle, from there outwards. those far away are let go.
    Entry* wanted{};
    s64 distance = Count();
    for (s64 i = 0; i < Count(); i++) {
        auto& e = m_entries[i];
        const auto near = m_stage.IsNear(i);
        if (!near && e.cover.front) {
            DeleteImage(e.cover);
            e.done = false;
        }
        const auto direct = std::abs(i - m_index);
        const auto d = std::min(direct, Count() - direct);
        if (near && !e.done && d < distance) {
            wanted = &e;
            distance = d;
        }
    }

    if (!m_loader.IsBusy()) {
        const auto source = [this](const Entry& e) {
            return ports_art::Source{.path = e.item.path, .icon_size = e.item.icon_size, .icon_offset = e.item.icon_offset, .square = m_stage.square};
        };
        const auto now = Current();
        const auto hero = now && m_background != ViewBackground_Off && m_rest >= HERO_WAIT && !FindHero(now->item.path);
        if (wanted && (distance == 0 || !hero)) {
            m_loader.Start(ports_art::Job::Cover, source(*wanted));
        } else if (hero) {
            m_loader.Start(ports_art::Job::Hero, source(*now), m_background == ViewBackground_Blur);
        }
    }
}

auto View::Draw(NVGcontext* vg, const Theme& theme, const Title& title) -> Theme {
    const auto tick = armTicksToNs(armGetSystemTick());
    const auto dt = m_last_tick ? std::min(0.05f, (tick - m_last_tick) / 1e9f) : 0.f;
    m_last_tick = tick;

    m_stage.Step(dt);
    m_rest += dt;
    m_title_fade = std::min(1.f, m_title_fade + dt / 0.22f);
    StepPictures();

    if (m_stage.LaunchProgress() >= 1.f) {
        if (m_launch) {
            const auto launch = std::exchange(m_launch, {});
            if (!launch()) {
                CancelLaunch();
            }
        }
        m_launch_wait += dt;
        if (m_launch_wait > 1.5f) { // it did not start.
            CancelLaunch();
        }
    }

    if (!m_placeholder.front) {
        Picture grey{std::vector<u8>(64 * 96 * 4), 64, 96};
        for (int i = 0; i < 64 * 96; i++) {
            const u8 v = 58 - (i / 64) * 26 / 96;
            grey.data[i * 4 + 0] = v;
            grey.data[i * 4 + 1] = v + 3;
            grey.data[i * 4 + 2] = v + 10;
            grey.data[i * 4 + 3] = 255;
        }
        const auto cover = MakeCover(grey, m_stage.square);
        const auto reflection = MakeReflection(cover);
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
    if (m_background == ViewBackground_Off || !now) {
        m_hero_now = m_hero_before = {};
    } else if (!(m_hero_now == now->item.path) && FindHero(now->item.path)) {
        m_hero_before = m_hero_now;
        m_hero_now = now->item.path;
        m_hero_fade = 0.f;
    }
    m_hero_fade = std::min(1.f, m_hero_fade + dt / HERO_FADE);

    if (m_stage.IsMoving() || m_loader.IsBusy() || !m_trash.empty() || m_hero_fade < 1.f || m_title_fade < 1.f || m_rest < 1.f) {
        App::RequestActiveFrame();
    }

    gfx::drawRect(vg, 0.f, 0.f, SCREEN_WIDTH, SCREEN_HEIGHT, nvgRGB(8, 9, 13));
    const auto backdrop = [&](const fs::FsPath& path, float alpha) {
        if (const auto hero = path.empty() ? nullptr : FindHero(path); hero && hero->image) {
            hero->used = ++m_use_counter;
            DrawBackdrop(vg, {hero->image, hero->w, hero->h, hero->blurred}, alpha, m_stage.Time());
            return !hero->blurred;
        }
        return false;
    };
    if (m_hero_fade < 1.f) {
        backdrop(m_hero_before, 1.f - m_hero_fade * m_hero_fade);
    }
    const auto has_picture = backdrop(m_hero_now, m_hero_fade);
    DrawBackdropShade(vg, m_accent, has_picture);

    m_stage.Draw(vg, [this](int i) {
        return i < Count() && m_entries[i].cover.front ? m_entries[i].cover : m_placeholder;
    }, m_accent);

    // light letters, whatever the theme, as it is dark here.
    auto dark = theme;
    dark.elements[ThemeEntryID_TEXT].colour = nvgRGB(245, 246, 250);
    dark.elements[ThemeEntryID_TEXT_INFO].colour = nvgRGB(176, 183, 200);
    dark.elements[ThemeEntryID_LINE].colour = nvgRGBA(255, 255, 255, 46);
    dark.elements[ThemeEntryID_PROGRESSBAR_BACKGROUND].colour = nvgRGB(30, 33, 42);

    if (now) {
        DrawTitle(vg, title.name, title.details, title.star, m_accent, m_title_fade * (1.f - m_stage.LaunchProgress()));
        DrawPosition(vg, m_stage.Position(), Count(), m_accent);
    } else {
        gfx::drawText(vg, SCREEN_WIDTH / 2.f, SCREEN_HEIGHT / 2.f, 30.f, dark.GetColour(ThemeEntryID_TEXT_INFO), "Empty..."_i18n.c_str(), NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
    }
    return dark;
}

void View::DrawLaunch(NVGcontext* vg) {
    // into the dark, then the program appears.
    if (const auto launch = m_stage.LaunchProgress(); launch > 0.f) {
        gfx::drawRect(vg, 0.f, 0.f, SCREEN_WIDTH, SCREEN_HEIGHT, nvgRGBAf(0.f, 0.f, 0.f, launch * launch));
    }
}

} // namespace sphaira::ui::flow
