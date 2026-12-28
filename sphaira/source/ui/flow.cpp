#include "ui/flow.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace sphaira::ui::flow {
namespace {

constexpr float W = 1280.f, H = 720.f;
constexpr float CASE_W = 216.f, CASE_H = 324.f, CASE_D = 26.f;
constexpr float SQUARE = 256.f;     // a square case, wider as it is less tall.
constexpr float FLOOR = 462.f;      // where the cases stand.
constexpr float EYE = 1150.f;       // distance of the eye to the middle case.
constexpr float EYE_Y = 250.f;      // height of the horizon.
constexpr float MIRROR = 0.32f;     // how much of a case the floor shows.
constexpr int REACH = 7;            // cases drawn on each side.

auto Smooth(float t) -> float { t = std::clamp(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }
auto EaseOut(float t) -> float { t = 1.f - std::clamp(t, 0.f, 1.f); return 1.f - t * t * t; }
auto Wrap(int i, int n) -> int { i %= n; return i < 0 ? i + n : i; }

// the mean colour of a part of the picture, premultiplied by its alpha.
void Sample(const Picture& p, float x0, float y0, float x1, float y1, float out[4]) {
    const int ax = std::clamp(int(x0), 0, p.w - 1), bx = std::clamp(int(std::ceil(x1)), ax + 1, p.w);
    const int ay = std::clamp(int(y0), 0, p.h - 1), by = std::clamp(int(std::ceil(y1)), ay + 1, p.h);
    float r{}, g{}, b{}, a{};
    for (int y = ay; y < by; y++) {
        const auto* s = &p.data[(size_t(y) * p.w + ax) * 4];
        for (int x = ax; x < bx; x++, s += 4) {
            const float k = s[3] / 255.f;
            r += s[0] * k; g += s[1] * k; b += s[2] * k; a += s[3];
        }
    }
    const float n = float((bx - ax) * (by - ay));
    out[0] = r / n; out[1] = g / n; out[2] = b / n; out[3] = a / n;
}

// (enlarged pictures: between the four pixels around the point)
void Bilinear(const Picture& p, float x, float y, float out[4]) {
    x = std::clamp(x - 0.5f, 0.f, p.w - 1.f); y = std::clamp(y - 0.5f, 0.f, p.h - 1.f);
    const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float fx = x - x0, fy = y - y0;
    const std::uint8_t* q[4] = {&p.data[(size_t(y0) * p.w + x0) * 4], &p.data[(size_t(y0) * p.w + x1) * 4],
                                &p.data[(size_t(y1) * p.w + x0) * 4], &p.data[(size_t(y1) * p.w + x1) * 4]};
    const float k[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
    out[0] = out[1] = out[2] = out[3] = 0.f;
    for (int i = 0; i < 4; i++) {
        const float a = q[i][3] / 255.f * k[i];
        out[0] += q[i][0] * a; out[1] += q[i][1] * a; out[2] += q[i][2] * a; out[3] += q[i][3] * k[i];
    }
}

// the part sx,sy,sw,sh of the picture, w x h large, over black (opaque) or as it is.
auto Resize(const Picture& in, float sx, float sy, float sw, float sh, int w, int h, bool opaque) -> Picture {
    Picture out{std::vector<std::uint8_t>(size_t(w) * h * 4), w, h};
    const float kx = sw / w, ky = sh / h;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            float c[4];
            if (kx > 1.f || ky > 1.f) {
                Sample(in, sx + x * kx, sy + y * ky, sx + (x + 1) * kx, sy + (y + 1) * ky, c);
            } else {
                Bilinear(in, sx + (x + 0.5f) * kx, sy + (y + 0.5f) * ky, c);
            }
            auto* d = &out.data[(size_t(y) * w + x) * 4];
            const float a = opaque ? 1.f : std::max(c[3] / 255.f, 1.f / 255.f);
            for (int i = 0; i < 3; i++) d[i] = std::uint8_t(std::clamp(c[i] / a, 0.f, 255.f));
            d[3] = opaque ? 255 : std::uint8_t(c[3]);
        }
    }
    return out;
}

// the middle of the picture in the shape w:h.
void Crop(const Picture& in, float w, float h, float out[4]) {
    const float k = std::min(in.w / w, in.h / h);
    out[2] = w * k; out[3] = h * k; out[0] = (in.w - out[2]) / 2.f; out[1] = (in.h - out[3]) / 2.f;
}

void BoxBlur(Picture& p, int r) {
    std::vector<std::uint8_t> line(size_t(std::max(p.w, p.h)) * 4);
    const auto run = [&](std::uint8_t* s, int n, size_t step) {
        for (int i = 0; i < n; i++) std::copy_n(s + i * step, 4, &line[size_t(i) * 4]);
        for (int c = 0; c < 3; c++) {
            int sum = 0;
            for (int i = -r; i <= r; i++) sum += line[size_t(std::clamp(i, 0, n - 1)) * 4 + c];
            for (int i = 0; i < n; i++) {
                s[i * step + c] = std::uint8_t(sum / (2 * r + 1));
                sum += line[size_t(std::min(i + r + 1, n - 1)) * 4 + c] - line[size_t(std::max(i - r, 0)) * 4 + c];
            }
        }
    };
    for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < p.h; y++) run(&p.data[size_t(y) * p.w * 4], p.w, 4);
        for (int x = 0; x < p.w; x++) run(&p.data[size_t(x) * 4], p.h, size_t(p.w) * 4);
    }
}

// how much of a pixel lies in a rounded rectangle.
auto Inside(float x, float y, float l, float t, float r, float b, float radius) -> float {
    const float dx = std::max({l + radius - x, x - (r - radius), 0.f});
    const float dy = std::max({t + radius - y, y - (b - radius), 0.f});
    if (dx > 0.f && dy > 0.f) return std::clamp(radius - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.f, 1.f);
    return std::clamp(std::min({x - l, r - x, y - t, b - y}) + 0.5f, 0.f, 1.f);
}

// triangles with a picture on them, in one call.
void Triangles(NVGcontext* vg, int image, std::vector<NVGvertex>& v, float light, float alpha) {
    if (v.empty() || alpha <= 0.f) return;
    float m[6]; nvgCurrentTransform(vg, m);
    for (auto& p : v) { const float x = p.x, y = p.y; nvgTransformPoint(&p.x, &p.y, m, x, y); }
    NVGpaint paint{};
    nvgTransformIdentity(paint.xform);
    paint.extent[0] = paint.extent[1] = 1.f;
    paint.image = image;
    paint.innerColor = paint.outerColor = nvgRGBAf(light, light, light, alpha);
    NVGscissor scissor{};
    scissor.extent[0] = scissor.extent[1] = -1.f;
    const NVGcompositeOperationState blend{NVG_ONE, NVG_ONE_MINUS_SRC_ALPHA, NVG_ONE, NVG_ONE_MINUS_SRC_ALPHA};
    auto* params = nvgInternalParams(vg);
    params->renderTriangles(params->userPtr, &paint, blend, &scissor, v.data(), int(v.size()), 1.f);
}

auto Mix(const NVGcolor& c, float alpha) -> NVGcolor { auto o = c; o.a = alpha; return o; }

} // namespace

auto MakeCover(const Picture& in, bool square) -> Picture {
    if (in.w <= 0 || in.h <= 0) return {};
    const float aspect = float(in.w) / in.h;
    const float R = square ? 26.f : 16.f;
    constexpr float B = 2.f; // clear edge: makes the turned case's edges smooth.
    Picture out;
    float c[4];
    if (square) {
        Crop(in, 1.f, 1.f, c);
        out = Resize(in, c[0], c[1], c[2], c[3], COVER_W, COVER_W, true);
    } else if (aspect > 0.55f && aspect < 0.85f) {
        Crop(in, COVER_W, COVER_H, c);
        out = Resize(in, c[0], c[1], c[2], c[3], COVER_W, COVER_H, true);
    } else {
        Crop(in, 2.f, 3.f, c);
        auto back = Resize(in, c[0], c[1], c[2], c[3], 80, 120, true);
        BoxBlur(back, 9);
        out = Resize(back, 0.f, 0.f, 80.f, 120.f, COVER_W, COVER_H, true);
        // darker towards the floor, so that the icon stands out.
        for (int y = 0; y < COVER_H; y++) {
            const float k = 0.86f - 0.42f * y / COVER_H;
            for (int x = 0; x < COVER_W; x++) {
                auto* d = &out.data[(size_t(y) * COVER_W + x) * 4];
                for (int i = 0; i < 3; i++) d[i] = std::uint8_t(d[i] * k);
            }
        }
        const float k = std::min(332.f / in.w, 332.f / in.h);
        const int iw = std::max(1, int(in.w * k)), ih = std::max(1, int(in.h * k));
        const auto icon = Resize(in, 0.f, 0.f, in.w, in.h, iw, ih, false);
        const int ox = (COVER_W - iw) / 2, oy = (COVER_H - ih) / 2 - 16;
        for (int y = 0; y < COVER_H; y++) {
            for (int x = 0; x < COVER_W; x++) {
                auto* d = &out.data[(size_t(y) * COVER_W + x) * 4];
                // its soft shadow, then the icon.
                const float px = x + 0.5f, py = y + 0.5f;
                const float dx = std::max({ox - px, px - (ox + iw), 0.f}), dy = std::max({oy + 10.f - py, py - (oy + ih + 10.f), 0.f});
                const float dist = std::sqrt(dx * dx + dy * dy);
                const float sh = 1.f - 0.5f * (1.f - Smooth(dist / 34.f));
                for (int i = 0; i < 3; i++) d[i] = std::uint8_t(d[i] * sh);
                if (x < ox || y < oy || x >= ox + iw || y >= oy + ih) continue;
                const auto* s = &icon.data[(size_t(y - oy) * iw + (x - ox)) * 4];
                const float a = s[3] / 255.f * Inside(px, py, ox, oy, ox + iw, oy + ih, 22.f);
                for (int i = 0; i < 3; i++) d[i] = std::uint8_t(d[i] + (s[i] - d[i]) * a);
            }
        }
    }
    // a thin light rim, and the round corners.
    for (int y = 0; y < out.h; y++) {
        for (int x = 0; x < COVER_W; x++) {
            auto* d = &out.data[(size_t(y) * COVER_W + x) * 4];
            const float px = x + 0.5f, py = y + 0.5f;
            const float a = Inside(px, py, B, B, COVER_W - B, out.h - B, R);
            const float rim = (a - Inside(px, py, B + 2.f, B + 2.f, COVER_W - B - 2.f, out.h - B - 2.f, R - 2.f)) * 0.30f;
            for (int i = 0; i < 3; i++) d[i] = std::uint8_t(d[i] + (255 - d[i]) * std::max(rim, 0.f));
            d[3] = std::uint8_t(255 * a);
        }
    }
    return out;
}

auto MakeReflection(const Picture& cover) -> Picture {
    if (cover.w <= 0 || cover.h <= 0) return {};
    auto out = Resize(cover, 0.f, cover.h * (1.f - MIRROR), cover.w, cover.h * MIRROR, 200, 96, false);
    for (int y = 0; y < out.h / 2; y++) {
        std::swap_ranges(&out.data[size_t(y) * out.w * 4], &out.data[size_t(y) * out.w * 4] + out.w * 4, &out.data[size_t(out.h - 1 - y) * out.w * 4]);
    }
    for (int y = 0; y < out.h; y++) {
        const float fade = 1.f - (y + 0.5f) / out.h;
        for (int x = 0; x < out.w; x++) {
            auto& a = out.data[(size_t(y) * out.w + x) * 4 + 3];
            a = std::uint8_t(a * 0.55f * fade * fade);
        }
    }
    return out;
}

auto MakeBlur(const Picture& in) -> Picture {
    if (in.w <= 0 || in.h <= 0) return {};
    float c[4]; Crop(in, 16.f, 9.f, c);
    auto small = Resize(in, c[0], c[1], c[2], c[3], 96, 54, true);
    BoxBlur(small, 5);
    auto out = Resize(small, 0.f, 0.f, 96.f, 54.f, BLUR_W, BLUR_H, true);
    BoxBlur(out, 6);
    return out;
}

auto Shrink(Picture in, int max_w, int max_h) -> Picture {
    if (in.w <= 0 || in.h <= 0) return in;
    const float k = std::min({float(max_w) / in.w, float(max_h) / in.h, 1.f});
    if (k >= 1.f) return in;
    return Resize(in, 0.f, 0.f, in.w, in.h, std::max(1, int(in.w * k)), std::max(1, int(in.h * k)), true);
}

auto Accent(const Picture& in) -> NVGcolor {
    double r{}, g{}, b{}, n{};
    const size_t step = std::max<size_t>(1, in.data.size() / 4 / 4096);
    for (size_t i = 0; i + 3 < in.data.size(); i += step * 4) {
        const float R = in.data[i] / 255.f, G = in.data[i + 1] / 255.f, B = in.data[i + 2] / 255.f;
        const float hi = std::max({R, G, B}), lo = std::min({R, G, B});
        const float k = (hi - lo) * (hi - lo) * hi * in.data[i + 3] / 255.f + 1e-5f;
        r += R * k; g += G * k; b += B * k; n += k;
    }
    if (n <= 0.0) return nvgRGB(120, 160, 230);
    r /= n; g /= n; b /= n;
    const double hi = std::max({r, g, b, 0.05});
    const double k = 0.92 / hi;
    return nvgRGBf(float(r * k), float(g * k), float(b * k));
}

void DrawBackdrop(NVGcontext* vg, const Backdrop& b, float alpha, float time) {
    if (b.image <= 0 || b.w <= 0 || b.h <= 0 || alpha <= 0.f) return;
    // a title picture is wide and low: it lies at the top and its lower end fades out.
    const float area = b.blurred ? H : 600.f;
    const float zoom = 1.04f + 0.02f * std::sin(time * 0.13f);
    const float k = std::max(W / b.w, area / b.h) * zoom;
    const float w = b.w * k, h = b.h * k;
    const float x = (W - w) / 2.f + (w - W) * 0.18f * std::sin(time * 0.09f), y = (area - h) * 0.35f;
    nvgBeginPath(vg);
    nvgRect(vg, 0.f, 0.f, W, std::min(H, y + h));
    nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, b.image, alpha));
    nvgFill(vg);
}

void DrawBackdropShade(NVGcontext* vg, const NVGcolor& accent, bool has_picture) {
    const auto rect = [&](float y, float h, const NVGcolor& a, const NVGcolor& b) {
        nvgBeginPath(vg); nvgRect(vg, 0.f, y, W, h);
        nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, y, 0.f, y + h, a, b)); nvgFill(vg);
    };
    const auto dark = [](float a) { return nvgRGBAf(0.030f, 0.034f, 0.050f, a); };
    // the header, the floor and the text stay readable on any picture.
    rect(0.f, 150.f, dark(0.88f), dark(has_picture ? 0.30f : 0.42f));
    rect(150.f, 200.f, dark(has_picture ? 0.30f : 0.42f), dark(0.44f));
    rect(350.f, 170.f, dark(0.44f), dark(0.93f));
    rect(520.f, 60.f, dark(0.93f), dark(1.f));
    rect(580.f, 140.f, dark(1.f), dark(1.f));
    // the light of the chosen game on the floor.
    nvgSave(vg);
    nvgTranslate(vg, W / 2.f, FLOOR + 8.f); nvgScale(vg, 1.f, 0.24f);
    nvgBeginPath(vg); nvgRect(vg, -620.f, -620.f, 1240.f, 1240.f);
    nvgFillPaint(vg, nvgRadialGradient(vg, 0.f, 0.f, 10.f, 600.f, Mix(accent, 0.42f), Mix(accent, 0.f)));
    nvgFill(vg);
    nvgRestore(vg);
}

void Pills::Draw(NVGcontext* vg, float x, float y, float h, const std::vector<std::string>& labels, int active, const NVGcolor& text, const NVGcolor& lit, const NVGcolor& lit_text) {
    const float size = h * 0.60f, pad = h * 0.62f;
    rects.clear();
    nvgFontSize(vg, size);
    nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
    float at = x;
    for (const auto& l : labels) {
        float b[4]{};
        nvgTextBounds(vg, 0.f, 0.f, l.c_str(), nullptr, b);
        const float w = b[2] - b[0] + pad * 2.f;
        rects.push_back({at, y, w, h});
        at += w;
    }
    if (rects.empty()) return;
    nvgBeginPath(vg); nvgRoundedRect(vg, x, y, at - x, h, h / 2.f);
    nvgFillColor(vg, text.r + text.g + text.b > 1.5f ? nvgRGBAf(0.03f, 0.035f, 0.05f, 0.62f) : Mix(text, 0.10f)); nvgFill(vg);
    if (text.r + text.g + text.b > 1.5f) { nvgFillColor(vg, Mix(text, 0.10f)); nvgFill(vg); }
    if (active >= 0 && active < int(rects.size())) {
        const auto& r = rects[active];
        if (m_w <= 0.f) { m_x = r.x; m_w = r.w; }
        m_x += (r.x - m_x) * 0.28f; m_w += (r.w - m_w) * 0.28f;
        if (std::fabs(r.x - m_x) < 0.5f && std::fabs(r.w - m_w) < 0.5f) { m_x = r.x; m_w = r.w; }
        nvgBeginPath(vg); nvgRoundedRect(vg, m_x + 2.f, y + 2.f, m_w - 4.f, h - 4.f, h / 2.f - 2.f);
        nvgFillColor(vg, lit); nvgFill(vg);
    }
    for (size_t i = 0; i < rects.size(); i++) {
        nvgFillColor(vg, int(i) == active ? lit_text : Mix(text, 0.75f));
        nvgText(vg, rects[i].x + rects[i].w / 2.f, y + h / 2.f + 1.f, labels[i].c_str(), nullptr);
    }
}

auto Pills::Hit(float x, float y, float margin) const -> int {
    for (size_t i = 0; i < rects.size(); i++) {
        const auto& r = rects[i];
        if (x >= r.x && x < r.x + r.w && y >= r.y - margin && y <= r.y + r.h + margin) return int(i);
    }
    return -1;
}

void DrawTitle(NVGcontext* vg, const std::string& name, const std::string& details, bool star, const NVGcolor& accent, float alpha) {
    if (alpha <= 0.f) return;
    const float x = W / 2.f, y = 556.f - (1.f - alpha) * -10.f;
    nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
    float size = 40.f, b[4]{};
    for (int i = 0; i < 2; i++) { // a long name gets smaller letters.
        nvgFontSize(vg, size); nvgTextBounds(vg, x, y, name.c_str(), nullptr, b);
        if (b[2] - b[0] <= 1000.f) break;
        size = std::max(22.f, size * 1000.f / (b[2] - b[0]));
    }
    nvgSave(vg);
    nvgIntersectScissor(vg, 100.f, 500.f, W - 200.f, 146.f);
    nvgFontSize(vg, size); nvgTextBounds(vg, x, y, name.c_str(), nullptr, b);
    nvgFontBlur(vg, 6.f); nvgFillColor(vg, nvgRGBAf(0, 0, 0, 0.8f * alpha)); nvgText(vg, x, y + 2.f, name.c_str(), nullptr);
    nvgFontBlur(vg, 0.f); nvgFillColor(vg, nvgRGBAf(1, 1, 1, alpha)); nvgText(vg, x, y, name.c_str(), nullptr);
    if (star) {
        const float cx = b[0] - 28.f, r = 12.f;
        nvgBeginPath(vg);
        for (int i = 0; i < 10; i++) {
            const float a = -NVG_PI / 2.f + i * NVG_PI / 5.f, q = i & 1 ? r * 0.45f : r;
            if (i) nvgLineTo(vg, cx + q * std::cos(a), y + q * std::sin(a)); else nvgMoveTo(vg, cx + q * std::cos(a), y + q * std::sin(a));
        }
        nvgClosePath(vg); nvgFillColor(vg, nvgRGBAf(1.f, 0.80f, 0.25f, alpha)); nvgFill(vg);
    }
    nvgFontSize(vg, 19.f); nvgFillColor(vg, nvgRGBAf(0.76f, 0.79f, 0.86f, alpha));
    nvgText(vg, x, 598.f, details.c_str(), nullptr);
    nvgRestore(vg);
    (void)accent;
}

void DrawStats(NVGcontext* vg, const StatsCard& card, int cover, const NVGcolor& accent, float t) {
    if (t <= 0.f) return;
    const float k = EaseOut(t);
    constexpr float X = STATS_X, Y = STATS_Y, CW = STATS_W, CH = STATS_H;
    const auto white = [](float a) { return nvgRGBAf(1.f, 1.f, 1.f, a); };
    const auto text = [&](float x, float y, float size, int align, const NVGcolor& c, const std::string& str, float max_w) {
        float b[4]{};
        nvgTextAlign(vg, align); nvgFontSize(vg, size);
        nvgTextBounds(vg, 0.f, 0.f, str.c_str(), nullptr, b);
        if (max_w > 0.f && b[2] - b[0] > max_w) nvgFontSize(vg, size * max_w / (b[2] - b[0]));
        nvgFillColor(vg, c); nvgText(vg, x, y, str.c_str(), nullptr);
    };
    nvgSave(vg);
    nvgGlobalAlpha(vg, k);
    nvgBeginPath(vg); nvgRect(vg, 0.f, 88.f, W, 558.f); nvgFillColor(vg, nvgRGBAf(0.01f, 0.012f, 0.02f, 0.72f)); nvgFill(vg);
    nvgTranslate(vg, 0.f, (1.f - k) * 36.f);
    nvgBeginPath(vg); nvgRoundedRect(vg, X, Y, CW, CH, 18.f);
    nvgFillPaint(vg, nvgLinearGradient(vg, X, Y, X + CW * 0.6f, Y + CH, nvgRGBAf(0.03f + accent.r * 0.16f, 0.035f + accent.g * 0.16f, 0.05f + accent.b * 0.16f, 0.97f), nvgRGBAf(0.045f, 0.05f, 0.07f, 0.97f)));
    nvgFill(vg);
    nvgStrokeWidth(vg, 1.5f); nvgStrokeColor(vg, Mix(accent, 0.45f)); nvgStroke(vg);

    constexpr float PW = 200.f, PH = 300.f, PX = X + 30.f, PY = Y + 30.f;
    if (cover > 0) {
        nvgBeginPath(vg); nvgRect(vg, PX, PY, PW, PH); nvgFillPaint(vg, nvgImagePattern(vg, PX, PY, PW, PH, 0.f, cover, 1.f)); nvgFill(vg);
    }
    constexpr float RX = PX + PW + 32.f, RW = X + CW - 30.f - RX;
    text(RX, Y + 52.f, 32.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, white(1.f), card.name, RW);
    text(RX, Y + 86.f, 18.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, white(0.62f), card.sub, RW);

    constexpr float GAP = 14.f, TW = (RW - 2.f * GAP) / 3.f, TH = 100.f;
    for (size_t i = 0; i < card.tiles.size() && i < 6; i++) {
        const float x = RX + (i % 3) * (TW + GAP), y = Y + 116.f + (i / 3) * (TH + GAP);
        nvgBeginPath(vg); nvgRoundedRect(vg, x, y, TW, TH, 12.f); nvgFillColor(vg, white(0.065f)); nvgFill(vg);
        text(x + 18.f, y + 42.f, i < 2 ? 32.f : 27.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, i < 2 ? accent : white(1.f), card.tiles[i].value, TW - 36.f);
        text(x + 18.f, y + 76.f, 16.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, white(0.62f), card.tiles[i].label, TW - 36.f);
    }

    // the last days.
    constexpr float BY = Y + 482.f, BH = 74.f, BX = PX, BW = CW - 60.f;
    text(BX, Y + 362.f, 17.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, white(0.85f), card.chart_title, 500.f);
    text(BX + BW, Y + 362.f, 17.f, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE, white(0.62f), card.footer, 460.f);
    float top = 1.f;
    for (const auto& b : card.bars) top = std::max(top, b.value);
    const float step = card.bars.empty() ? BW : BW / card.bars.size();
    for (size_t i = 0; i < card.bars.size(); i++) {
        const auto& b = card.bars[i];
        const float cx = BX + step * (i + 0.5f), w = std::min(44.f, step * 0.62f);
        const float h = b.value > 0.f ? std::max(5.f, BH * b.value / top * EaseOut(t * 1.4f - 0.03f * i)) : 3.f;
        nvgBeginPath(vg); nvgRoundedRect(vg, cx - w / 2.f, BY - h, w, h, std::min(5.f, h / 2.f));
        nvgFillColor(vg, b.value > 0.f ? accent : white(0.14f)); nvgFill(vg);
        if (b.value > 0.f) text(cx, BY - h - 11.f, 14.f, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE, white(0.9f), b.text, step - 4.f);
        text(cx, BY + 18.f, 14.f, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE, white(0.55f), b.label, step - 4.f);
    }
    nvgRestore(vg);
}

void DrawInfo(NVGcontext* vg, const InfoPage& page, const Backdrop& picture, int cover, const NVGcolor& accent, float t, float time) {
    if (t <= 0.f) return;
    const float k = EaseOut(t);
    const auto white = [](float a) { return nvgRGBAf(1.f, 1.f, 1.f, a); };
    const auto text = [&](float x, float y, float size, int align, const NVGcolor& c, const std::string& str, float max_w) {
        float b[4]{};
        nvgTextAlign(vg, align); nvgFontSize(vg, size);
        nvgTextBounds(vg, 0.f, 0.f, str.c_str(), nullptr, b);
        if (max_w > 0.f && b[2] - b[0] > max_w) nvgFontSize(vg, size * max_w / (b[2] - b[0]));
        nvgFillColor(vg, c); nvgText(vg, x, y, str.c_str(), nullptr);
        nvgTextBounds(vg, x, y, str.c_str(), nullptr, b);
        return b[2];
    };
    constexpr float TOP = 88.f, HEIGHT = 558.f;
    nvgSave(vg);
    nvgScissor(vg, 0.f, TOP, W, HEIGHT);
    nvgBeginPath(vg); nvgRect(vg, 0.f, TOP, W, HEIGHT); nvgFillColor(vg, nvgRGBAf(0.030f, 0.034f, 0.050f, k)); nvgFill(vg);
    if (picture.image > 0) DrawBackdrop(vg, picture, k, time);
    nvgBeginPath(vg); nvgRect(vg, 0.f, TOP, W, HEIGHT);
    nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, TOP, 0.f, TOP + HEIGHT, nvgRGBAf(0.02f, 0.024f, 0.036f, 0.52f * k), nvgRGBAf(0.02f, 0.024f, 0.036f, 0.80f * k)));
    nvgFill(vg);
    // the picture ends softly above the floor.
    nvgBeginPath(vg); nvgRect(vg, 0.f, 440.f, W, TOP + HEIGHT - 440.f);
    nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, 440.f, 0.f, 600.f, nvgRGBAf(0.030f, 0.034f, 0.050f, 0.f), nvgRGBAf(0.030f, 0.034f, 0.050f, k)));
    nvgFill(vg);

    nvgGlobalAlpha(vg, k);
    nvgTranslate(vg, 0.f, (1.f - k) * 30.f);
    constexpr float PX = 80.f, PY = 112.f, PW = 240.f, PH = 360.f;
    nvgBeginPath(vg); nvgRect(vg, PX - 30.f, PY - 20.f, PW + 60.f, PH + 60.f);
    nvgFillPaint(vg, nvgBoxGradient(vg, PX, PY + 8.f, PW, PH, 12.f, 28.f, nvgRGBAf(0.f, 0.f, 0.f, 0.6f), nvgRGBAf(0.f, 0.f, 0.f, 0.f))); nvgFill(vg);
    if (cover > 0) {
        nvgBeginPath(vg); nvgRect(vg, PX, PY, PW, PH); nvgFillPaint(vg, nvgImagePattern(vg, PX, PY, PW, PH, 0.f, cover, 1.f)); nvgFill(vg);
    }

    // the button to start it.
    constexpr float BX = INFO_LAUNCH_X, BY = INFO_LAUNCH_Y, BW = INFO_LAUNCH_W, BH = INFO_LAUNCH_H;
    nvgBeginPath(vg); nvgRoundedRect(vg, BX, BY, BW, BH, 12.f); nvgFillColor(vg, accent); nvgFill(vg);
    const auto ink = 0.3f * accent.r + 0.59f * accent.g + 0.11f * accent.b > 0.5f ? nvgRGB(14, 16, 22) : nvgRGB(255, 255, 255);
    float b[4]{};
    nvgFontSize(vg, 24.f); nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
    nvgTextBounds(vg, 0.f, 0.f, page.launch.c_str(), nullptr, b);
    const float lw = std::min(b[2] - b[0], BW - 70.f), lx = BX + (BW - lw - 30.f) / 2.f, ly = BY + BH / 2.f;
    nvgBeginPath(vg); nvgMoveTo(vg, lx, ly - 10.f); nvgLineTo(vg, lx + 17.f, ly); nvgLineTo(vg, lx, ly + 10.f); nvgClosePath(vg); nvgFillColor(vg, ink); nvgFill(vg);
    text(lx + 30.f, ly, 24.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, ink, page.launch, lw + 1.f);

    constexpr float RX = PX + PW + 36.f, RW = W - 80.f - RX;
    text(RX, 134.f, 38.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, white(1.f), page.name, RW);
    text(RX, 172.f, 18.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, white(0.68f), page.sub, RW);

    constexpr float BOX = 200.f, BOX_H = 432.f, IX = RX + 28.f, IW = RW - 56.f;
    nvgBeginPath(vg); nvgRoundedRect(vg, RX, BOX, RW, BOX_H, 14.f);
    nvgFillColor(vg, nvgRGBAf(0.05f + accent.r * 0.20f, 0.055f + accent.g * 0.20f, 0.075f + accent.b * 0.20f, 0.88f)); nvgFill(vg);
    float x = IX;
    for (const auto& fact : page.facts) {
        if (x < IX + IW - 60.f) x = text(x, BOX + 34.f, 22.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, white(0.95f), fact, IX + IW - x) + 36.f;
    }
    // the text is a bit smaller if it is long.
    constexpr float TY = BOX + 64.f, TH = BOX_H - 64.f - 48.f;
    nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
    nvgTextLineHeight(vg, 1.32f);
    for (float size = 22.f; size >= 15.f; size -= 1.f) {
        nvgFontSize(vg, size);
        nvgTextBoxBounds(vg, IX, TY, IW, page.text.c_str(), nullptr, b);
        if (b[3] - b[1] <= TH) break;
    }
    nvgFillColor(vg, white(0.92f)); nvgTextBox(vg, IX, TY, IW, page.text.c_str(), nullptr);
    nvgTextLineHeight(vg, 1.f);
    text(IX, BOX + BOX_H - 24.f, 17.f, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, white(0.62f), page.heading, IW * 0.62f);
    text(IX + IW, BOX + BOX_H - 24.f, 14.f, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE, white(0.45f), page.credit, IW * 0.36f);
    nvgRestore(vg);
}

void DrawPosition(NVGcontext* vg, float pos, int count, const NVGcolor& accent) {
    if (count < 2) return;
    const float gap = std::min(18.f, 420.f / count), w = gap * (count - 1), x = (W - w) / 2.f, y = 626.f;
    if (gap >= 8.f) {
        for (int i = 0; i < count; i++) {
            nvgBeginPath(vg); nvgCircle(vg, x + i * gap, y, 2.6f); nvgFillColor(vg, nvgRGBAf(1, 1, 1, 0.26f)); nvgFill(vg);
        }
    } else {
        nvgBeginPath(vg); nvgRoundedRect(vg, x, y - 1.f, w, 2.f, 1.f); nvgFillColor(vg, nvgRGBAf(1, 1, 1, 0.22f)); nvgFill(vg);
    }
    float p = std::fmod(pos, float(count)); if (p < 0.f) p += count;
    nvgBeginPath(vg); nvgRoundedRect(vg, x + std::min(p, count - 1.f) * gap - 9.f, y - 3.f, 18.f, 6.f, 3.f); nvgFillColor(vg, accent); nvgFill(vg);
}

void Stage::SetCount(int count) {
    m_count = count;
    m_drawn.clear();
    if (!count) { m_target = 0; m_pos = m_vel = 0.f; return; }
    m_target = std::min(m_target, count - 1);
}

void Stage::MoveTo(int index, bool instant) {
    if (!m_count) return;
    m_target = std::clamp(index, 0, m_count - 1);
    m_dragging = false;
    if (instant) { m_pos = float(m_target); m_vel = 0.f; }
}

void Stage::Enter() { m_enter = motion ? 0.f : 1.f; }
void Stage::Launch() { m_launch = 0.f; }

void Stage::Drag(float pixels) {
    if (!m_dragging) { m_dragging = true; m_drag_from = m_pos; }
    m_pos = m_drag_from - pixels / 130.f;
    if (m_count < REACH * 2 + 1) m_pos = std::clamp(m_pos, -0.4f, m_count - 0.6f);
    m_vel = 0.f;
}

auto Stage::EndDrag() -> int {
    m_dragging = false;
    if (!m_count) return 0;
    const int at = int(std::lround(m_pos));
    m_pos -= float(at - Wrap(at, m_count));
    return Wrap(at, m_count);
}

// how far a case is from the middle. a long row is a ring: it has no ends.
auto Stage::Offset(int index) const -> float {
    float d = index - m_pos;
    if (m_count >= REACH * 2 + 1) d -= m_count * std::round(d / m_count);
    return d;
}

void Stage::Step(float dt) {
    dt = std::min(dt, 0.05f);
    if (motion) m_time += dt;
    if (m_enter < 1.f) m_enter = std::min(1.f, m_enter + dt / 0.75f);
    if (m_launch >= 0.f) m_launch = std::min(1.f, m_launch + dt / 0.55f);
    if (!m_dragging && m_count) {
        float d = Offset(m_target);
        // a spring that does not swing back, in small steps to stay stable.
        for (int i = 0; i < 4; i++) {
            const float h = dt / 4.f;
            m_vel += (d * 190.f - m_vel * 25.f) * h;
            m_pos += m_vel * h;
            d -= m_vel * h;
        }
        if (std::fabs(d) < 0.0008f && std::fabs(m_vel) < 0.01f) { m_pos = float(m_target); m_vel = 0.f; }
    }
}

auto Stage::IsMoving() const -> bool {
    return motion || m_dragging || m_enter < 1.f || m_launch >= 0.f || m_vel != 0.f || m_pos != float(m_target);
}

auto Stage::IsNear(int index) const -> bool { return m_count && std::fabs(Offset(index)) <= REACH + 1.f; }

auto Stage::CaseW() const -> float { return square ? SQUARE : CASE_W; }
auto Stage::CaseH() const -> float { return square ? SQUARE : CASE_H; }

auto Stage::PoseOf(float d) const -> Pose {
    const float s = d < 0.f ? -1.f : 1.f, a = std::fabs(d), t = Smooth(std::min(a, 1.f)), b = std::max(0.f, a - 1.f);
    Pose p;
    switch (style) {
        case Style_Ring: {
            const float w = std::clamp(d * 0.36f, -1.45f, 1.45f);
            p.x = 640.f * std::sin(w); p.z = 560.f * (1.f - std::cos(w)); p.yaw = w * 0.85f;
            p.shade = std::min(0.72f, 0.17f * a);
            break;
        }
        case Style_Shelf:
            p.x = s * (t * 236.f + b * 176.f); p.z = t * 90.f + b * 20.f; p.yaw = -s * t * 0.42f;
            p.shade = std::min(0.55f, 0.16f * t + 0.09f * b);
            break;
        case Style_Cards:
            p.x = s * (t * 150.f + b * 62.f); p.z = t * 120.f + b * 85.f; p.y = 0.f;
            p.shade = std::min(0.78f, 0.24f * t + 0.12f * b);
            break;
        default: // the ones at the side turn away and close ranks.
            p.x = s * (t * 232.f + b * 142.f); p.z = t * 130.f + b * 34.f; p.yaw = -s * t * 0.90f;
            p.shade = std::min(0.66f, 0.18f * t + 0.09f * b);
            break;
    }
    p.x *= CaseW() / CASE_W;
    p.alpha = std::clamp(REACH + 0.5f - a, 0.f, 1.f);
    return p;
}

void Stage::DrawCase(NVGcontext* vg, const Case& image, const Pose& p, int index, float distance) {
    const float c = std::cos(p.yaw), sn = std::sin(p.yaw);
    struct P { float x, y, k; };
    // x,y,z of the case (its middle at the bottom is 0,0,0) to the screen.
    const auto project = [&](float x, float y, float z) -> P {
        x *= p.scale; y *= p.scale; z *= p.scale;
        const float rx = p.x + x * c + z * sn, rz = p.z - x * sn + z * c;
        const float k = EYE / std::max(120.f, EYE + rz);
        return {W / 2.f + rx * k, EYE_Y + (FLOOR + p.y - y - EYE_Y) * k, k};
    };
    const float cw = CaseW(), ch = CaseH(), hw = cw / 2.f;
    constexpr float hd = CASE_D / 2.f;
    const float light = 1.f - p.shade;

    // its shadow on the floor.
    {
        const auto l = project(-hw, 0.f, 0.f), r = project(hw, 0.f, 0.f);
        const float x = std::min(l.x, r.x) - 14.f, w = std::fabs(r.x - l.x) + 28.f, y = std::max(l.y, r.y);
        nvgBeginPath(vg); nvgRect(vg, x - 20.f, y - 26.f, w + 40.f, 52.f);
        nvgFillPaint(vg, nvgBoxGradient(vg, x, y - 7.f, w, 14.f, 7.f, 22.f, nvgRGBAf(0, 0, 0, 0.55f * p.alpha), nvgRGBAf(0, 0, 0, 0)));
        nvgFill(vg);
    }

    // the front (z = -hd) as a net, so that the picture is in true perspective.
    const int cols = std::fabs(p.yaw) > 0.02f ? 14 : 1;
    std::vector<NVGvertex> v;
    const auto net = [&](float bottom, float top) { // heights in the case, the picture's top is at the second one.
        v.clear();
        const int rows = cols > 1 ? 3 : 1;
        for (int j = 0; j < rows; j++) {
            const float t0 = float(j) / rows, t1 = float(j + 1) / rows;
            for (int i = 0; i < cols; i++) {
                const float s0 = float(i) / cols, s1 = float(i + 1) / cols;
                const auto at = [&](float s, float t) -> NVGvertex {
                    const auto q = project((s - 0.5f) * cw, top + (bottom - top) * t, -hd);
                    return {q.x, q.y, s, t};
                };
                const auto a = at(s0, t0), b = at(s1, t0), d = at(s0, t1), e = at(s1, t1);
                v.insert(v.end(), {a, e, b, a, d, e});
            }
        }
    };

    if (reflection && image.reflection > 0 && !IsLaunching()) {
        net(-ch * MIRROR, 0.f);
        Triangles(vg, image.reflection, v, light, p.alpha);
    }

    // the side that can be seen: the plastic of the case.
    const float edge = p.yaw > 0.f ? hw : -hw;
    const auto f0 = project(edge * 0.995f, 6.f, -hd), f1 = project(edge * 0.995f, ch - 6.f, -hd);
    const auto b0 = project(edge * 0.995f, 6.f, hd), b1 = project(edge * 0.995f, ch - 6.f, hd);
    const bool side = p.yaw > 0.f ? b0.x > f0.x + 0.5f : b0.x < f0.x - 0.5f;
    if (side) {
        const auto front = nvgRGBAf(0.80f * light, 0.82f * light, 0.88f * light, p.alpha), back = nvgRGBAf(0.30f * light, 0.31f * light, 0.36f * light, p.alpha);
        nvgBeginPath(vg);
        nvgMoveTo(vg, f0.x, f0.y); nvgLineTo(vg, f1.x, f1.y); nvgLineTo(vg, b1.x, b1.y); nvgLineTo(vg, b0.x, b0.y); nvgClosePath(vg);
        nvgFillPaint(vg, nvgLinearGradient(vg, f0.x, 0.f, b0.x, 0.f, front, back));
        nvgFill(vg);
    }

    net(0.f, ch);
    Triangles(vg, image.front, v, light, p.alpha);

    const auto tl = project(-hw, ch, -hd), br = project(hw, 0.f, -hd), tr = project(hw, ch, -hd), bl = project(-hw, 0.f, -hd);
    m_drawn.push_back({index, std::min(tl.x, bl.x), std::min(tl.y, tr.y), std::max(tr.x, br.x), std::max(bl.y, br.y), distance});

    // a band of light that crosses the chosen one now and then.
    if (distance < 0.5f && motion && !IsLaunching()) {
        const float cycle = std::fmod(m_time + 3.4f, 6.f) / 1.1f;
        if (cycle < 1.f) {
            const float w = tr.x - tl.x, x = tl.x - w * 0.6f + cycle * w * 2.2f;
            nvgBeginPath(vg);
            nvgMoveTo(vg, tl.x + 2.f, tl.y + 3.f); nvgLineTo(vg, tr.x - 2.f, tr.y + 3.f); nvgLineTo(vg, br.x - 2.f, br.y - 3.f); nvgLineTo(vg, bl.x + 2.f, bl.y - 3.f); nvgClosePath(vg);
            const auto on = nvgRGBAf(1, 1, 1, 0.20f), off = nvgRGBAf(1, 1, 1, 0.f);
            nvgFillPaint(vg, nvgLinearGradient(vg, x - 60.f, tl.y - 20.f, x, tl.y, off, on)); 
            nvgSave(vg); nvgIntersectScissor(vg, x - 60.f, 0.f, 60.f, H); nvgFill(vg); nvgRestore(vg);
            nvgFillPaint(vg, nvgLinearGradient(vg, x, tl.y - 20.f, x + 60.f, tl.y, on, off));
            nvgSave(vg); nvgIntersectScissor(vg, x, 0.f, 60.f, H); nvgFill(vg); nvgRestore(vg);
        }
    }
}

void Stage::Draw(NVGcontext* vg, const std::function<Case(int)>& images, const NVGcolor& accent) {
    m_drawn.clear();
    if (!m_count) return;
    struct One { int index; float d; };
    std::vector<One> all;
    for (int i = 0; i < m_count; i++) {
        const float d = Offset(i);
        if (std::fabs(d) <= REACH + 0.5f) all.push_back({i, d});
    }
    // from the back to the front.
    std::ranges::sort(all, [](const One& a, const One& b) { return std::fabs(a.d) > std::fabs(b.d); });

    const float launch = LaunchProgress();
    for (const auto& [index, d] : all) {
        auto p = PoseOf(d);
        const float a = std::fabs(d), near = Smooth(1.f - a);
        // they rise one after the other when the page opens.
        const float rise = EaseOut(m_enter * 1.7f - 0.09f * a);
        p.y += (1.f - rise) * 90.f; p.alpha *= std::clamp(rise * 1.4f, 0.f, 1.f);
        if (motion) {
            p.yaw += near * 0.10f * std::sin(m_time * 0.9f);
            p.y -= near * (5.f + 3.f * std::sin(m_time * 1.6f));
        }
        p.scale *= 1.f + 0.07f * near;
        if (launch > 0.f) {
            const float k = EaseOut(launch);
            if (index == m_target) { p.z -= k * 420.f; p.yaw *= 1.f - k; p.y += k * 70.f; p.alpha = 1.f - Smooth(launch * 2.2f - 1.2f); }
            else { p.x += (d < 0.f ? -1.f : 1.f) * k * 260.f; p.alpha *= 1.f - k; }
        }
        if (p.alpha <= 0.01f) continue;
        // the light behind the chosen one.
        if (near > 0.01f) {
            const float g = near * p.alpha * (0.55f + (motion ? 0.10f * std::sin(m_time * 1.6f) : 0.f));
            const float w = CaseW() * 1.07f, h = CaseH() * 1.07f, x = W / 2.f + p.x - w / 2.f, y = FLOOR + p.y - h;
            nvgBeginPath(vg); nvgRect(vg, x - 70.f, y - 70.f, w + 140.f, h + 140.f);
            nvgFillPaint(vg, nvgBoxGradient(vg, x - 6.f, y - 6.f, w + 12.f, h + 12.f, 22.f, 62.f, Mix(accent, g), Mix(accent, 0.f)));
            nvgFill(vg);
        }
        if (const auto c = images(index); c.front > 0) DrawCase(vg, c, p, index, a);
    }
}

auto Stage::Hit(float x, float y) const -> int {
    for (auto it = m_drawn.rbegin(); it != m_drawn.rend(); ++it) { // the last one drawn is in front.
        if (x >= it->x0 && x <= it->x1 && y >= it->y0 && y <= it->y1) return it->index;
    }
    return -1;
}

} // namespace sphaira::ui::flow
