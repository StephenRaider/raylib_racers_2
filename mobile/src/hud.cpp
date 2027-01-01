// The driving display in the style of RR2's follow views (apps/viewer/hud_follow.cpp): figures without panels on either side of
// the car. Left: the lap, the four tyres inside an arc of the g-force on the car, the lap times and the tyre. Right: the car,
// the speed inside an arc of revs, the gear, the pedals and the aids at work. In the T-cam and on the nose they stand over the road ahead.
// Larger than on the desktop, because a phone is held at arm's length and is small.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "drive.hpp"
#include "shapes.hpp"

std::string fmtTime(float t);

namespace {
const Color kWhite = {246, 247, 249, 255}, kSoft = {246, 247, 249, 228}, kFaint = {246, 247, 249, 62};
const Color kSignal = {232, 32, 38, 255};  // the one accent
constexpr float kLean = 20;                // the arcs lean away from the car, degrees

Color mix(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto m = [&](int x, int y) { return (unsigned char)std::lround(x + (y - x) * t); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}
// White in its window; a muted blue below it, a muted red above.
Color tyreTint(float t, float lo, float hi) {
    if (t < lo) return mix(kWhite, {128, 176, 226, 255}, (lo - t) / 12.0f);
    return mix(kWhite, {236, 72, 60, 255}, (t - hi) / 12.0f);
}
float approach(float v, float to, float dt, float tau) { return to + (v - to) * std::exp(-dt / tau); }
}  // namespace

void Drive::drawFigures(UI& ui, float left, float right) {
    const Settings& s = *settings_;
    const float W = ui.W(), H = ui.H(), S = std::clamp((right - left) / 1100.0f, 1.0f, 1.45f), dt = std::min(GetFrameTime(), 0.05f);
    char buf[64];

    // where they stand: beside the car, going part of the way with it as the camera swings
    const bool beside = s.camera <= 1;
    const float R = 74 * S, thick = 6.5f * S;
    Figures& f = figures_;
    float wantX = W / 2, wantY = 0.60f * H - R, wantHalf = 0.12f * W;
    if (beside) {
        const Rectangle px = view_->r.carBox(0);
        const float k = ui.scale();
        const Rectangle b = {px.x / k, px.y / k, px.width / k, px.height / k};
        if (b.width > 0) {
            wantX += std::clamp((b.x + b.width / 2 - W / 2) * 0.9f, -0.14f * W, 0.14f * W);
            wantY = std::clamp(b.y + b.height * 0.91f, 0.60f * H, H - 122 * S) - R;
            wantHalf = std::clamp(b.width / 2 + 50 * S, 0.09f * W, 0.25f * W);
        }
    }
    const float rpm = std::clamp(cs_.rpm / params_.maxRpm, 0.0f, 1.0f);
    const float g = std::hypot(cs_.ax, cs_.ay) / 9.81f;
    if (f.camera != s.camera) f = {wantX, wantY, wantHalf, rpm, 0, s.camera};
    f.x = approach(f.x, wantX, dt, 0.25f), f.y = approach(f.y, wantY, dt, 0.4f), f.half = approach(f.half, wantHalf, dt, 0.8f);
    f.rpm = approach(f.rpm, rpm, dt, 0.07f), f.g = approach(f.g, g, dt, 0.12f);
    // (clear of the wheel, the arrows and the pedals)
    const float xl = std::round(std::max(f.x - f.half, left + 185 * S)), xr = std::round(std::min(f.x + f.half, right - 185 * S)), cy = std::round(f.y);
    const float topY = cy - R - 66 * S;
    auto row = [&](int i) { return cy + R + (24 + 26 * i) * S; };

    auto digits = [&](const char* t, float x, float y, float size, Color c, int align) {  // each digit keeps its place
        const float cell = ui.figWidth("0", size, false);
        auto wide = [&](char ch) { return ch >= '0' && ch <= '9' ? cell : ui.figWidth(std::string(1, ch), size, false); };
        float w = 0;
        for (const char* p = t; *p; ++p) w += wide(*p);
        float at = align == 0 ? x : align == 2 ? x - w : x - w / 2;
        for (const char* p = t; *p; ++p) ui.fig(std::string(1, *p), at + wide(*p) / 2, y, size, c, 1, false), at += wide(*p);
    };
    auto bracket = [&](Vector2 c, bool onRight, float from, float to, Color col, float r0, float r1) {
        const float a0 = onRight ? 90 + kLean - 180 * from : 90 - kLean + 180 * from, a1 = onRight ? 90 + kLean - 180 * to : 90 - kLean + 180 * to;
        const float lo = std::min(a0, a1), hi = std::max(a0, a1);
        if (hi - lo < 0.2f) return;
        const int n = std::max(2, (int)(std::fabs(to - from) * 60));
        soft::ring(c, r0 - 1, r1 + 1, lo, hi, n, Fade(col, 0.4f * col.a / 255.0f));
        soft::ring(c, r0 + 0.3f, r1 - 0.3f, lo, hi, n, col);
    };
    auto rail = [&](Vector2 c, bool onRight) {
        bracket(c, onRight, 0, 1, Fade(BLACK, 0.3f), R - thick - S, R + S);
        bracket(c, onRight, 0, 1, kFaint, R - thick, R);
    };
    const Vector2 gr = {xr, cy}, gl = {xl, cy};
    const float outside = R + 28 * S, kLabel = 20 * S, kValue = 22 * S;

    // ---- right: revs, speed, gear
    rail(gr, true);
    constexpr float kRed = 0.90f;
    bracket(gr, true, kRed, 1, Fade(kSignal, 0.55f), R - thick, R);
    bracket(gr, true, 0, std::min(f.rpm, kRed), kWhite, R - thick, R);
    if (f.rpm > kRed) bracket(gr, true, kRed, f.rpm, kSignal, R - thick, R);
    for (int i = 2; i <= (int)(params_.maxRpm / 1000); i += 2) {  // a notch every 2000 rpm
        const float a = (90 + kLean - 180 * (i * 1000 / params_.maxRpm)) * DEG2RAD;
        const Vector2 d = {std::cos(a), std::sin(a)};
        ui.line({xr + d.x * (R - thick), cy + d.y * (R - thick)}, {xr + d.x * R, cy + d.y * R}, 1.5f * S, Fade(BLACK, 0.7f));
    }
    const std::string gear = reverse_ ? "R" : cs_.vx < 0.3f && phase_ != RUN ? "N" : std::to_string(cs_.gear);
    ui.fig(gear, xr + outside, cy - 27 * S, 50 * S, rpm > 0.955f ? kSignal : kWhite, 1, false);
    std::snprintf(buf, sizeof buf, "%.0f", speedKmh());
    digits(buf, xr + 13 * S, cy - 42 * S, 60 * S, kWhite, 1);
    ui.fig("km/h", xr + 13 * S, cy + 16 * S, kLabel, kSoft, 1, true);
    {   // the car
        std::snprintf(buf, sizeof buf, "%d", view_->cars()[s.car].number);
        const float w = ui.figWidth(buf, 56 * S, false);
        ui.fig(buf, xr, topY, 56 * S, kWhite, 0, false);
        soft::rect({xr + w + 9 * S, topY + 19 * S, 3 * S, 25 * S}, kSignal);
        std::string team = view_->cars()[s.car].team;
        for (const char* end : {" Racing", " Grand Prix", " Motorsport"}) {
            const std::string e = end;
            if (team.size() > e.size() && team.compare(team.size() - e.size(), e.size(), e) == 0) { team.resize(team.size() - e.size()); break; }
        }
        ui.fig(team, xr + w + 19 * S, topY + 16 * S, 31 * S, kWhite, 0, false);
    }
    {   // the pedals, white to go and red to stop, then the aids: outlined when on, filled when at work
        const float x0 = xr + 74 * S, x1 = x0 + 78 * S;
        const int r = (int)std::lround(cs_.rpm / 10) * 10;
        if (r >= 1000) std::snprintf(buf, sizeof buf, "%d,%03d", r / 1000, r % 1000);
        else std::snprintf(buf, sizeof buf, "%d", r);
        ui.fig("rpm", xr, row(0) - 10 * S, kLabel, kSoft, 0, true);
        digits(buf, x1, row(0) - 11 * S, kValue, kWhite, 2);
        auto pedal = [&](const char* name, float y, float v, Color col) {
            ui.fig(name, xr, y - 10 * S, kLabel, kSoft, 0, true);
            const Rectangle b = {x0, y - 2 * S, x1 - x0, 5 * S};
            soft::rect({b.x - 1, b.y - 1, b.width + 2, b.height + 2}, Fade(BLACK, 0.25f));
            soft::rect(b, kFaint);
            soft::rect({b.x, b.y, b.width * std::clamp(v, 0.0f, 1.0f), b.height}, col);
        };
        pedal("throttle", row(1), throttleCmd_, kWhite);
        pedal("brake", row(2), brakeCmd_, kSignal);
        const struct { const char* n; bool on; int have; } aid[4] = {{"ABS", report_.abs, s.assists.abs}, {"TC", report_.tc, s.assists.tc}, {"ESC", report_.stability, s.assists.stability}, {"DRS", cs_.drsFlap > 0.3f, sim_.drsZone}};
        if (params_.kersStore > 0) pedal("boost", row(3), cs_.kersCharge / params_.kersStore, cs_.kersPowerNow > 1000 ? kWhite : kSoft);
        float x = xr;
        for (const auto& k : aid) {
            if (!k.have) continue;
            const float w = std::round(ui.figWidth(k.n, 19 * S, false) + 14 * S);
            const Rectangle b = {std::round(x), std::round(row(4) - 11 * S), w, std::round(24 * S)};
            soft::rect(b, k.on ? kWhite : Fade(BLACK, 0.22f));
            if (!k.on) soft::frame(b, std::max(1.0f, S), kFaint);
            if (k.on) ui.text(k.n, b.x + w / 2, b.y + b.height / 2, 19 * S, {10, 10, 12, 255}, 1, 0);
            else ui.fig(k.n, b.x + 7 * S, b.y + 2.5f * S, 19 * S, Fade(kWhite, 0.55f), 0, false);
            x += w + 6 * S;
        }
    }

    // ---- left: the lap, the g-force round the tyres
    std::snprintf(buf, sizeof buf, "%d", std::max(1, laps_));
    ui.fig(buf, xl, topY, 56 * S, kWhite, 2, false);
    ui.fig("lap", xl - ui.figWidth(buf, 56 * S, false) - 8 * S, topY + 22 * S, 27 * S, kWhite, 2, true);
    rail(gl, false);
    bracket(gl, false, 0, std::clamp(f.g / 5.0f, 0.0f, 1.0f), kWhite, R - thick, R);
    std::snprintf(buf, sizeof buf, "%.1f", f.g);
    digits(buf, xl - outside, cy - 20 * S, 30 * S, kWhite, 1);
    ui.fig("g", xl - outside, cy + 8 * S, kLabel, kSoft, 1, true);
    const Tyres& tyres = sim_.tyres;
    const float tw = std::round(14 * S), th = std::round(23 * S), mid = xl - 8 * S;
    for (int i = 0; i < 4; ++i) {
        const int axle = i / 2;
        const float life = 1 - std::clamp(tyres.wear[i], 0.0f, 1.0f), temp = tyres.temp[i];
        const Color tint = tyreTint(temp, tyres.data().lo, tyres.data().hi);
        const Rectangle r = {std::round(mid + (i % 2 == 0 ? -19 : 19) * S - tw / 2), std::round(axle == 0 ? cy - 5 * S - th : cy + 5 * S), tw, th};
        soft::rounded({r.x - 1.5f * S, r.y - 1.5f * S, r.width + 3 * S, r.height + 3 * S}, 0.35f, 5, Fade(BLACK, 0.55f));
        soft::rounded(r, 0.3f, 5, Fade(tint, 0.24f));
        if (life > 0.02f) soft::rounded({r.x, r.y + r.height * (1 - life), r.width, r.height * life}, 0.3f, 5, life < 0.3f ? mix(kSignal, tint, life / 0.3f) : tint);
        std::snprintf(buf, sizeof buf, "%.0f", temp);
        digits(buf, r.x + r.width / 2, axle == 0 ? r.y - 21 * S : r.y + r.height + 2 * S, 19 * S, tint, 1);
    }
    auto line = [&](const char* name, const std::string& v, int i) {
        digits(v.c_str(), xl, row(i) - 11 * S, kValue, kWhite, 2);
        ui.fig(name, xl - 86 * S, row(i) - 10 * S, kLabel, kSoft, 2, true);
    };
    static const char* tyre[6] = {"", "soft", "medium", "hard", "inter", "wet"};
    line("time", timing_ ? fmtTime(std::max(lapTimer_, 0.001f)) : "-:--.---", 0);
    line("last", fmtTime(lastLap_), 1);
    line("best", fmtTime(bestLap_), 2);
    std::snprintf(buf, sizeof buf, "%.0f%%", 100 * std::max(0.0f, 1 - tyres.worn()));
    line(tyre[std::clamp(s.tyre, 1, 5)], buf, 3);
}
