#pragma once

#include "nanovg.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The stage of the "Games & Emulators" menu: cases in three dimensions over a
// large picture. Needs nothing but nanovg, so it can be drawn on a computer too.
namespace sphaira::ui::flow {

inline constexpr int COVER_W = 400;
inline constexpr int COVER_H = 600;
inline constexpr int BLUR_W = 320;
inline constexpr int BLUR_H = 180;

enum Style { Style_Coverflow, Style_Ring, Style_Shelf, Style_Cards, Style_MAX };

struct Picture {
    std::vector<std::uint8_t> data{}; // rgba
    int w{}, h{};
};

// a case's front of COVER_W x COVER_H with round corners. a tall picture fills it,
// any other one (an icon) stands in front of its own blur.
// square: the front is COVER_W x COVER_W and the picture fills it.
auto MakeCover(const Picture& in, bool square = false) -> Picture;
// what the floor shows of a cover made by MakeCover: upside down and fading out.
auto MakeReflection(const Picture& cover) -> Picture;
// the picture out of focus, BLUR_W x BLUR_H.
auto MakeBlur(const Picture& in) -> Picture;
// a wide picture made no larger than max_w x max_h.
auto Shrink(Picture in, int max_w, int max_h) -> Picture;
// the picture's most colourful tone, bright enough for a light.
auto Accent(const Picture& in) -> NVGcolor;

// one of the pictures behind the stage.
struct Backdrop {
    int image{};
    int w{}, h{};
    bool blurred{};
};

void DrawBackdrop(NVGcontext* vg, const Backdrop& b, float alpha, float time);
void DrawBackdropShade(NVGcontext* vg, const NVGcolor& accent, bool has_picture);

// a row of round buttons, one of them lit. where they are is kept for touch.
struct Pills {
    struct Rect { float x{}, y{}, w{}, h{}; };
    void Draw(NVGcontext* vg, float x, float y, float h, const std::vector<std::string>& labels, int active, const NVGcolor& text, const NVGcolor& lit, const NVGcolor& lit_text);
    // -1 if none is at that point.
    auto Hit(float x, float y, float margin) const -> int;
    std::vector<Rect> rects{};
private:
    float m_x{}, m_w{}; // of the lit part, which slides.
};

// name and details of the chosen game below the stage.
void DrawTitle(NVGcontext* vg, const std::string& name, const std::string& details, bool star, const NVGcolor& accent, float alpha);
// the card with the numbers of the chosen game.
struct StatsCard {
    struct Tile { std::string value{}, label{}; };
    struct Bar { float value{}; std::string label{}, text{}; }; // text: above the bar, if it is not zero.
    std::string name{}, sub{}, chart_title{}, footer{};
    std::vector<Tile> tiles{}; // six.
    std::vector<Bar> bars{};
};
// t: from 0 to 1 as it opens. cover: made by MakeCover.
void DrawStats(NVGcontext* vg, const StatsCard& card, int cover, const NVGcolor& accent, float t);
inline constexpr float STATS_X = 120.f, STATS_Y = 104.f, STATS_W = 1040.f, STATS_H = 526.f;

// the page about a game, over the whole stage.
struct InfoPage {
    std::string name{}, sub{}, heading{}, text{}, credit{}, launch{};
    std::vector<std::string> facts{};
};
// picture: the image behind it, may be empty.
void DrawInfo(NVGcontext* vg, const InfoPage& page, const Backdrop& picture, int cover, const NVGcolor& accent, float t, float time);
inline constexpr float INFO_LAUNCH_X = 80.f, INFO_LAUNCH_Y = 492.f, INFO_LAUNCH_W = 240.f, INFO_LAUNCH_H = 56.f;
// where in the row the chosen one is.
void DrawPosition(NVGcontext* vg, float pos, int count, const NVGcolor& accent);

// the images of a case.
struct Case {
    int front{};
    int reflection{};
};

struct Stage {
    int style{Style_Coverflow};
    bool reflection{true};
    bool motion{true};
    bool square{};                // the cases are for square covers.

    void SetCount(int count);
    void MoveTo(int index, bool instant = false);
    void Enter();                 // the cases rise into place.
    void Launch();                // the middle one comes towards the eye.
    void CancelLaunch() { m_launch = -1.f; }
    void Drag(float pixels);      // a finger moves the row, relative to where it was put down.
    auto EndDrag() -> int;        // the case nearest the middle.
    void Step(float seconds);

    auto IsMoving() const -> bool;
    auto LaunchProgress() const -> float { return m_launch < 0.f ? 0.f : m_launch; }
    auto IsLaunching() const -> bool { return m_launch >= 0.f; }
    auto Time() const -> float { return m_time; }
    auto Position() const -> float { return m_pos; }
    auto IsDragging() const -> bool { return m_dragging; }
    // the case at a point of the screen, -1 if none.
    auto Hit(float x, float y) const -> int;
    // cases further away than this are not drawn.
    auto IsNear(int index) const -> bool;

    void Draw(NVGcontext* vg, const std::function<Case(int index)>& images, const NVGcolor& accent);

private:
    struct Pose { float x{}, y{}, z{}, yaw{}, scale{1.f}, shade{}, alpha{1.f}; };
    struct Drawn { int index; float x0, y0, x1, y1, depth; };

    auto Offset(int index) const -> float;
    auto PoseOf(float d) const -> Pose;
    auto CaseW() const -> float;
    auto CaseH() const -> float;
    void DrawCase(NVGcontext* vg, const Case& image, const Pose& p, int index, float distance);

    int m_count{};
    int m_target{};
    float m_pos{}, m_vel{};
    float m_drag_from{};
    bool m_dragging{};
    float m_enter{1.f};
    float m_launch{-1.f};
    float m_time{};
    std::vector<Drawn> m_drawn{};
};

} // namespace sphaira::ui::flow
