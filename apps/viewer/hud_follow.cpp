// The race HUD of the two follow cameras: figures that stand in the picture on either side of the car, without panels.
// Small, so that the car stays the larger thing. Left: the lap, the tyres inside an arc of KERS charge, lap times and fuel. Right: the place and the driver, speed and gear inside
// an arc of revs, pedals and DRS. White, black and red; other colours only where they carry a meaning (a tyre out of
// its window, a flag).
#include "hud.hpp"

#include "rlgl.h"
#include "liveries.hpp"
#include "short_names.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

const Color kWhite = {246, 247, 249, 255};
const Color kSoft = {246, 247, 249, 210};   // labels
const Color kFaint = {246, 247, 249, 62};   // unlit parts
const Color kBlack = {10, 10, 12, 255};
const Color kSignal = {232, 32, 38, 255};   // the one accent

const char* ordinal(int n) {
    if (n % 100 >= 11 && n % 100 <= 13) return "th";
    return n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
}

// White in its window; a muted blue below it, a muted red above.
Color tyreTint(float t, float lo, float hi) {
    const Color cold = {128, 176, 226, 255}, hot = {236, 72, 60, 255};
    if (t < lo) return anim::mix(kWhite, cold, (lo - t) / 12.0f);
    return anim::mix(kWhite, hot, (t - hi) / 12.0f);
}

}  // namespace

void Hud::fig(const char* s, float x, float y, float size, Color c, int align, bool label) {
    const Font& f = label ? label_ : size < 30 ? small_ : figures_;
    const float w = MeasureTextEx(f, s, size, 0).x;
    const float left = std::round(align < 0 ? x : align > 0 ? x - w : x - w / 2);
    y = std::round(y);
    const float a = c.a / 255.0f, d = std::max(1.0f, size * 0.035f);
    for (const Vector2 o : {Vector2{-d, 0}, Vector2{d, 0}, Vector2{0, -d}, Vector2{d, d}, Vector2{-d, d}, Vector2{d, -d}, Vector2{-d, -d}, Vector2{d * 0.7f, d * 1.7f}})
        DrawTextEx(f, s, {left + o.x, y + o.y}, size, 0, Fade(BLACK, (size < 30 * GetScreenHeight() / 1080.0f ? 0.7f : 0.4f) * a));
    DrawTextEx(f, s, {left, y}, size, 0, c);
}

float Hud::figWidth(const char* s, float size, bool label) { return MeasureTextEx(label ? label_ : size < 30 ? small_ : figures_, s, size, 0).x; }

// A figure whose digits keep their places as they change; x is its left, middle or right.
void Hud::digits(const char* s, float x, float y, float size, Color c, int align) {
    const float cell = figWidth("0", size, false);
    auto wide = [&](char ch) { return ch >= '0' && ch <= '9' ? cell : figWidth(std::string(1, ch).c_str(), size, false); };
    float w = 0;
    for (const char* p = s; *p; ++p) w += wide(*p);
    float at = align < 0 ? x : align > 0 ? x - w : x - w / 2;
    for (const char* p = s; *p; ++p) {
        const char one[2] = {*p, 0};
        fig(one, at + wide(*p) / 2, y, size, c, 0, false);
        at += wide(*p);
    }
}

void Hud::drawFollow(const rr::Race& race, const HudState& st) {
    const rr::Car& c = race.cars()[st.focus];
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), S = std::clamp(H / 1080.0f, 0.75f, 3.0f);
    char buf[128];

    // Where the figures stand: beside the car, going part of the way with it as the camera swings.
    FollowAnim& fa = followAnim_;
    const float wantX = W / 2 + std::clamp((st.carBox.x + st.carBox.width / 2 - W / 2) * 0.9f, -0.14f * W, 0.14f * W);
    const float R = 74 * S, thick = 6.5f * S;  // small: the car is the larger thing in the picture
    // the arcs stand on the line the car stands on (its box has a margin below the wheels), with room below them for four rows of text
    const float wantY = std::clamp(st.carBox.y + st.carBox.height * 0.91f, 0.62f * H, H - 158 * S) - R;
    const float wantHalf = std::clamp(st.carBox.width / 2 + 50 * S, 0.09f * W, 0.25f * W);
    const float rpm = std::clamp(c.state.rpm / c.phys.maxRpm, 0.0f, 1.0f);
    const float store = std::clamp(c.state.kersCharge / std::max(1.0f, c.phys.kersStore), 0.0f, 1.0f);
    const float fuel = std::clamp(c.state.fuel / std::max(1.0f, c.phys.fuelCapacity), 0.0f, 1.0f);
    const bool hasKers = c.phys.kersPower > 0, hasDrs = c.phys.drsDragScale < 1.0f;
    if (!fa.started || fa.car != st.focus) fa.rpm = rpm, fa.store = store, fa.pos = {}, fa.car = st.focus;
    if (!fa.started) fa.x = wantX, fa.y = wantY, fa.half = wantHalf, fa.started = true;
    fa.x = anim::approach(fa.x, wantX, dt_, 0.25f);
    fa.y = anim::approach(fa.y, wantY, dt_, 0.4f);
    fa.half = anim::approach(fa.half, wantHalf, dt_, 0.8f);
    fa.rpm = anim::approach(fa.rpm, rpm, dt_, 0.07f);
    fa.store = anim::approach(fa.store, store, dt_, 0.2f);
    fa.shift = anim::ramp(fa.shift, rpm > 0.955f ? 1.0f : 0.0f, dt_, 0.08f);

    const float xl = fa.x - fa.half, xr = fa.x + fa.half, cy = fa.y;
    const float topY = cy - R - 66 * S;
    auto row = [&](int i) { return cy + R + (24 + 26 * i) * S; };  // the middle of a row of text under the arcs
    // half circles, open towards the car and leaning away from it; raylib's angles run clockwise from the right
    constexpr float kLean = 20;
    auto bracket = [&](Vector2 g, bool right, float from, float to, Color col, float r0, float r1) {
        const float a0 = right ? 90 + kLean - 180 * from : 90 - kLean + 180 * from, a1 = right ? 90 + kLean - 180 * to : 90 - kLean + 180 * to;
        // (a faint edge a pixel wide round it: the HUD is drawn without antialiasing)
        const float lo = std::min(a0, a1), hi = std::max(a0, a1);
        const int n = std::max(2, (int)(std::fabs(to - from) * 72));
        DrawRing(g, r0 - 0.8f, r1 + 0.8f, lo, hi, n, Fade(col, 0.4f * col.a / 255.0f));
        DrawRing(g, r0 + 0.3f, r1 - 0.3f, lo, hi, n, col);
    };
    auto rail = [&](Vector2 g, bool right) {
        bracket(g, right, 0, 1, Fade(BLACK, 0.3f), R - thick - S, R + S);
        bracket(g, right, 0, 1, kFaint, R - thick, R);
    };

    // ---- right: revs and speed, the gear outside the arc
    const Vector2 gr = {xr, cy}, gl = {xl, cy};
    rail(gr, true);
    constexpr float kRed = 0.90f;
    bracket(gr, true, kRed, 1, Fade(kSignal, 0.55f), R - thick, R);
    bracket(gr, true, 0, std::min(fa.rpm, kRed), kWhite, R - thick, R);
    if (fa.rpm > kRed) bracket(gr, true, kRed, fa.rpm, kSignal, R - thick, R);
    const int thousands = (int)(c.phys.maxRpm / 1000);
    for (int i = 2; i <= thousands; i += 2) {  // a notch every 2000 rpm
        const float a = (90 + kLean - 180 * (i * 1000 / c.phys.maxRpm)) * DEG2RAD;
        const Vector2 d = {std::cos(a), std::sin(a)};
        DrawLineEx(Vector2Add(gr, Vector2Scale(d, R - thick)), Vector2Add(gr, Vector2Scale(d, R)), 1.5f * S, Fade(kBlack, 0.7f));
    }
    const float inX = xr + 13 * S;  // the middle of what the arc encloses
    const std::string gear = c.state.gear < 0 ? "R" : c.state.gear == 0 ? "N" : std::to_string(c.state.gear);
    const float outside = R + 28 * S;  // of the gear, and of the bolt that mirrors it
    fig(gear.c_str(), xr + outside, cy - 27 * S, 50 * S, anim::mix(kWhite, kSignal, fa.shift), 0, false);
    std::snprintf(buf, sizeof buf, "%.0f", rr::length(c.state.velWorld()) * 3.6f);
    digits(buf, inX, cy - 42 * S, 60 * S, kWhite, 0);
    fig("km/h", inX, cy + 16 * S, 20 * S, kSoft, 0, true);

    // the place, and who holds it
    {
        fa.pos.set(c.position);
        fa.pos.update(dt_, 0.45f);
        const float t = anim::easeOutCubic(fa.pos.t);
        std::snprintf(buf, sizeof buf, "%d", fa.pos.current);
        const float w = figWidth(buf, 56 * S, false), wo = figWidth(ordinal(fa.pos.current), 24 * S, true);
        fig(buf, xr, topY + (1 - t) * 10 * S, 56 * S, Fade(kWhite, t), -1, false);
        fig(ordinal(fa.pos.current), xr + w + 3 * S, topY + 6 * S, 24 * S, kWhite, -1, true);
        const char* who = c.name.c_str();  // (without the car's number, which would read as another place)
        if (carNumber(c.name))
            while (*who && (std::isdigit((unsigned char)*who) || *who == ' ' || *who == '#')) ++who;
        const float nx = xr + w + wo + 15 * S;
        DrawRectangleRec({nx, topY + 19 * S, 3 * S, 25 * S}, kSignal);
        fig(*who ? who : c.name.c_str(), nx + 10 * S, topY + 16 * S, 31 * S, kWhite, -1, false);
    }

    // under the arc: revs, and the pedals, white to go and red to stop
    constexpr float kLabel = 20, kValue = 22;
    {
        const float x0 = xr + 74 * S, x1 = x0 + 78 * S;
        const int r = (int)std::lround(c.state.rpm / 10) * 10;
        if (r >= 1000) std::snprintf(buf, sizeof buf, "%d,%03d", r / 1000, r % 1000);
        else std::snprintf(buf, sizeof buf, "%d", r);
        fig("rpm", xr, row(0) - 10 * S, kLabel * S, kSoft, -1, true);
        digits(buf, x1, row(0) - 11 * S, kValue * S, kWhite, 1);
        auto pedal = [&](const char* name, float y, float v, Color col) {
            fig(name, xr, y - 10 * S, kLabel * S, kSoft, -1, true);
            const Rectangle b = {x0, y - 2 * S, x1 - x0, 5 * S};
            DrawRectangleRec({b.x - 1, b.y - 1, b.width + 2, b.height + 2}, Fade(BLACK, 0.25f));
            DrawRectangleRec(b, kFaint);
            DrawRectangleRec({b.x, b.y, b.width * std::clamp(v, 0.0f, 1.0f), b.height}, col);
        };
        pedal("throttle", row(1), c.control.accel, kWhite);
        pedal("brake", row(2), c.control.brake, kSignal);
        // DRS and KERS: outlined when they can be used, filled when at work
        auto lamp = [&](const char* name, float x, bool ready, bool on) {
            const float w = std::round(figWidth(name, 19 * S, false) + 16 * S);
            const Rectangle b = {std::round(x), std::round(row(3) - 11 * S), w, std::round(24 * S)};
            if (on) DrawRectangleRec(b, kWhite);
            else DrawRectangleRec(b, Fade(BLACK, 0.22f)), DrawRectangleLinesEx(b, std::max(1.0f, S), ready ? kWhite : kFaint);
            const float tx = b.x + 8 * S, ty = b.y + 2.5f * S;
            if (on) DrawTextEx(small_, name, {std::round(tx), std::round(ty)}, 19 * S, 0, kBlack);
            else fig(name, tx, ty, 19 * S, ready ? kWhite : Fade(kWhite, 0.45f), -1, false);
            return w;
        };
        float x = xr;
        if (hasDrs) x += lamp("DRS", x, c.drsState == RR_DRS_AVAILABLE || c.drsState == RR_DRS_ARMED, c.state.drsOpen) + 7 * S;
        if (hasKers) lamp("KERS", x, store > 0.02f, c.state.kersPowerNow > 1000);
    }

    // ---- left: the lap
    {
        const int lap = c.currentLap(race.laps());
        std::snprintf(buf, sizeof buf, "/%d", race.laps());
        const float wOf = figWidth(buf, 27 * S, true);
        fig(buf, xl, topY + 22 * S, 27 * S, kSoft, 1, true);
        std::snprintf(buf, sizeof buf, "%d", lap);
        const float wNow = figWidth(buf, 56 * S, false);
        fig(buf, xl - wOf - 3 * S, topY, 56 * S, kWhite, 1, false);
        fig(c.finished ? "finished" : "lap", xl - wOf - wNow - 10 * S, topY + 22 * S, 27 * S, kWhite, 1, true);
    }

    // tyres inside the arc of KERS charge (of fuel in a car without): filled to the life left, tinted out of their
    // window. They stand well clear of the arc: its inner edge is 67 px from the centre, their furthest corner 61.
    rail(gl, false);
    bracket(gl, false, 0, hasKers ? fa.store : fuel, kWhite, R - thick, R);
    if (hasKers) {
        // the bolt: white and filling as the brakes charge the store, red and draining as it is spent, else unlit
        const float want = c.state.kersPowerNow > 1000 ? 1.0f : c.state.kersPowerNow < -1000 ? -1.0f : 0.0f;
        fa.flow = settle ? want : anim::approach(fa.flow, want, dt_, 0.08f);
        fa.flowAge = std::fabs(fa.flow) < 0.1f ? 0 : fa.flowAge + dt_;
        const Vector2 at = {std::round(xl - outside), std::round(cy)};
        const float h = 22 * S;  // half its height
        auto bolt = [&](float dx, float dy, Color col) {
            auto p = [&](float x, float y) { return Vector2{at.x + dx + x * h, at.y + dy + y * h}; };
            const Vector2 a = p(0.18f, -1), b = p(-0.58f, 0.14f), l = p(-0.06f, 0.14f), d = p(-0.18f, 1), e = p(0.58f, -0.14f), r = p(0.06f, -0.14f);
            DrawTriangle(a, b, l, col), DrawTriangle(a, l, r, col), DrawTriangle(l, d, e, col), DrawTriangle(l, e, r, col);
        };
        for (const Vector2 o : {Vector2{-1.5f, 0}, Vector2{1.5f, 0}, Vector2{0, -1.5f}, Vector2{1, 2}}) bolt(o.x * S, o.y * S, Fade(BLACK, 0.3f));
        bolt(0, 0, Color{132, 134, 138, 255});
        const float lit = std::min(1.0f, std::fabs(fa.flow));
        if (lit > 0.05f) {
            const float turn = settle ? 0.72f : std::fmod(fa.flowAge / 0.9f, 1.0f);
            const float level = fa.flow > 0 ? 1 - turn * 0.8f : 0.2f + turn * 0.8f;
            const Color col = Fade(fa.flow > 0 ? kSignal : kWhite, lit);
            bolt(0, 0, anim::mix({132, 134, 138, 255}, fa.flow > 0 ? Color{138, 34, 38, 255} : Color{150, 152, 156, 255}, lit));
            BeginScissorMode((int)(at.x - h), (int)std::lround(at.y + h - 2 * h * level), (int)(2 * h), (int)std::ceil(2 * h * level) + 1);
            bolt(0, 0, col);
            EndScissorMode();
        }
    }
    {
        const rr::Compound& comp = rr::compoundInfo(c.state.compound);
        const float tw = std::round(14 * S), th = std::round(23 * S), mid = xl - 8 * S;
        for (int i = 0; i < 4; ++i) {
            const int axle = i / 2;
            const float life = 1 - std::clamp(c.state.tireWear[axle], 0.0f, 1.0f), temp = c.state.wheelTemp[i];
            const Color tint = tyreTint(temp, comp.tempLo, comp.tempHi);
            const Rectangle r = {std::round(mid + (i % 2 == 0 ? -19 : 19) * S - tw / 2), std::round(axle == 0 ? cy - 5 * S - th : cy + 5 * S), tw, th};
            DrawRectangleRounded({r.x - 1.5f * S, r.y - 1.5f * S, r.width + 3 * S, r.height + 3 * S}, 0.35f, 5, Fade(BLACK, 0.55f));
            DrawRectangleRounded(r, 0.3f, 5, Fade(tint, 0.24f));
            BeginScissorMode((int)r.x, (int)std::lround(r.y + r.height * (1 - life)), (int)r.width + 1, (int)std::ceil(r.height * life) + 1);
            DrawRectangleRounded(r, 0.3f, 5, life < 0.3f ? anim::mix(kSignal, tint, life / 0.3f) : tint);
            EndScissorMode();
            std::snprintf(buf, sizeof buf, "%.0f", temp);
            digits(buf, r.x + r.width / 2, axle == 0 ? r.y - 21 * S : r.y + r.height + 2 * S, 19 * S, tint, 0);
        }
    }
    // the clock, fuel and rubber, level with the rows opposite
    {
        auto line = [&](const char* name, const std::string& v, int i, Color col) {
            digits(v.c_str(), xl, row(i) - 11 * S, kValue * S, col, 1);
            fig(name, xl - 86 * S, row(i) - 10 * S, kLabel * S, kSoft, 1, true);
        };
        const bool done = c.finished && st.lapClock < 0;
        line(done ? "race" : "time", lapTime(done ? c.finishTime : st.lapClock >= 0 ? st.lapClock : race.time() - c.lapStart), 0, kWhite);
        line("best", lapTime(st.bestLap >= 0 ? st.bestLap : c.bestLap), 1, kWhite);
        std::snprintf(buf, sizeof buf, "%.1f L", c.state.fuel);
        line("fuel", buf, 2, fuel < 0.08f ? kSignal : kWhite);
        // the compound and the laps on it
        const char* l = c.state.compound == RR_TIRE_SOFT ? "soft" : c.state.compound == RR_TIRE_HARD ? "hard" : "medium";
        std::snprintf(buf, sizeof buf, "%d %s", c.lapsOnTires, c.lapsOnTires == 1 ? "lap" : "laps");
        line(l, buf, 3, kWhite);
    }

    // ---- bottom: what the driver is up to
    {
        std::string plan;
        if (c.pitState == RR_PIT_SERVICE) std::snprintf(buf, sizeof buf, "in the box, %.1f s", c.serviceLeft), plan = buf;
        else if (c.pitState != RR_PIT_NONE) plan = "in the pit lane";
        else if (c.control.pit_window[0] > 0 && !c.finished) {
            if (c.control.pit_window[1] > c.control.pit_window[0])
                std::snprintf(buf, sizeof buf, "next stop on lap %d to %d", c.control.pit_window[0], c.control.pit_window[1]);
            else std::snprintf(buf, sizeof buf, "next stop on lap %d", c.control.pit_window[0]);
            plan = buf;
        }
        if (c.control.status[0]) plan += (plan.empty() ? "" : "   ") + std::string(c.control.status);
        if (race.twoCompoundRule() && !c.finished && !c.dnf && (c.compoundsUsed & (c.compoundsUsed - 1)) == 0)
            plan += (plan.empty() ? "" : "   ") + std::string("second compound due");
        if (c.state.damage > 0.5f) std::snprintf(buf, sizeof buf, "%sdamage %.0f", plan.empty() ? "" : "   ", c.state.damage), plan += buf;
        if (!plan.empty()) fig(plan.c_str(), W / 2, H - 36 * S, 21 * S, kSoft, 0, true);
    }

    // ---- top middle: flags and penalties; the camera's name for a moment after a change
    float y = 20 * S;
    auto notice = [&](const std::string& s, Color mark) {
        const float w = figWidth(s.c_str(), 24 * S, false) + 46 * S;
        const Rectangle b = {(W - w) / 2, y, w, 36 * S};
        DrawRectangleRec(b, Fade(kBlack, 0.82f));
        DrawRectangleRec({b.x, b.y, 8 * S, b.height}, mark);
        DrawTextEx(figures_, s.c_str(), {b.x + 27 * S, b.y + 5 * S}, 24 * S, 0, kWhite);
        y += 42 * S;
    };
    const Color yellow = {250, 215, 30, 255}, blue = {60, 125, 255, 255};
    if (race.config().session == RR_SESSION_RACE && race.config().neutral && race.vscState() == RR_VSC_ACTIVE) notice("Virtual safety car, no overtaking", yellow);
    else if (race.config().session == RR_SESSION_RACE && race.config().neutral && race.vscState() == RR_VSC_ENDING) notice("Virtual safety car ending", Color{90, 200, 120, 255});
    if (c.held) notice("Held by the marshals", yellow);
    else if (c.flagState == RR_FLAG_DOUBLE_YELLOW) notice("Double yellow, be ready to stop", yellow);
    else if (c.flagState != RR_FLAG_GREEN) notice("Yellow flag, no overtaking", yellow);
    if (c.blueCar >= 0) notice("Blue flag, let " + shortName(race.cars()[c.blueCar].name, race.cars()[c.blueCar].robotName) + " by", blue);
    if (c.penalties > 0) {
        if (c.penaltyOwed > 0) std::snprintf(buf, sizeof buf, "Penalty +%.0f s, %.0f s to serve", c.penaltyTime, c.penaltyOwed);
        else std::snprintf(buf, sizeof buf, "Penalty +%.0f s", c.penaltyTime);
        notice(buf, kSignal);
    }
    static const char* gfx[] = {"low", "medium", "high"};
    std::snprintf(buf, sizeof buf, "%s%s   graphics %s   F1 for help", st.camera == CAM_DYNAMIC ? "Dynamic follow" : "Follow",
                  st.muted ? "   sound off" : "", gfx[std::clamp(st.view.quality, 0, 2)]);
    if (fa.said != buf) fa.said = buf, fa.saidAge = 0;
    fa.saidAge += dt_;
    if (!settle && fa.saidAge < 3) fig(buf, W / 2, y + 4 * S, 22 * S, Fade(kWhite, anim::clamp01((3 - fa.saidAge) / 0.6f)), 0, true);

    if (!st.qualifying) drawFollowTower(race, st);
    drawFollowMap(race, st);
}

// The order: a column of places, the followed car in white. Rows lie where the other views' tower has them, so a
// click finds its car (towerCarAt).
void Hud::drawFollowTower(const rr::Race& race, const HudState& st) {
    const auto& cars = race.cars();
    const auto& order = race.order();
    const float x = 16, top = 82, rowH = 27, w = 196;
    const int hover = towerCarAt(race, st, GetMousePosition());
    char buf[64];
    std::snprintf(buf, sizeof buf, "Lap %d/%d", cars[order[0]].currentLap(race.laps()), race.laps());
    DrawRectangleGradientH((int)x, 22, (int)w, 57, Fade(kBlack, 0.85f), Fade(kBlack, 0.72f));
    fig(buf, x + 10, 35, 30, kWhite, -1, false);
    if (st.timeScale != 1) std::snprintf(buf, sizeof buf, "%gx", st.timeScale);
    else std::snprintf(buf, sizeof buf, "%d:%02d", (int)race.time() / 60, (int)race.time() % 60);
    fig(buf, x + w - 10, 41, 22, kSoft, 1, true);
    DrawRectangleRec({x, 79, w, 3}, kSignal);
    DrawRectangleGradientH((int)x, (int)top, (int)w, (int)(order.size() * rowH), Fade(kBlack, 0.72f), Fade(kBlack, 0.55f));
    for (size_t p = 0; p < order.size(); ++p) {
        const int i = order[p];
        const rr::Car& c = cars[i];
        RowAnim& a = towerRows_[i];
        a.lastRow = (int)p;
        a.y.set((float)p, 0.55f);
        a.y.update(dt_);
        a.focus.update(i == st.focus, dt_, 0.15f, 0.25f);
        a.hover.update(i == hover, dt_, 0.08f, 0.2f);
        const float y = top + a.y.value() * rowH, f = a.focus.value();
        if (f > 0.01f) DrawRectangleRec({x, y, w, rowH}, Fade(kWhite, 0.96f * f));
        if (a.hover.value() > 0) DrawRectangleRec({x, y, w, rowH}, Fade(WHITE, 0.10f * a.hover.value()));
        const Color ink = anim::mix(c.dnf ? Fade(kWhite, 0.4f) : kWhite, kBlack, f), dim = anim::mix(kSoft, Fade(kBlack, 0.65f), f);
        auto put = [&](const char* s, float px, float size, Color col, int align, bool label) {
            const Font& fo = label ? label_ : small_;
            const float tw = MeasureTextEx(fo, s, size, 0).x;
            DrawTextEx(fo, s, {std::round(align < 0 ? px : align > 0 ? px - tw : px - tw / 2), std::round(y + (rowH - size) / 2)}, size, 0, col);
        };
        std::snprintf(buf, sizeof buf, "%zu", p + 1);
        put(buf, x + 18, 20, dim, 0, false);
        put(shortName(c.name, c.robotName).c_str(), x + 36, 22, ink, -1, false);
        if (const int num = carNumber(c.name)) std::snprintf(buf, sizeof buf, "%d", num), put(buf, x + 80, 16, dim, -1, true);
        if (c.penalties > 0 && !c.dnf) DrawRectangleRec({x + w, y + 4, 4, rowH - 8}, kSignal);
        bool word = false;
        if (c.dnf) std::snprintf(buf, sizeof buf, "out"), word = true;
        else if (c.pitState != RR_PIT_NONE && !c.finished) std::snprintf(buf, sizeof buf, "in pit"), word = true;
        else if (p == 0) std::snprintf(buf, sizeof buf, "%s", c.finished ? "winner" : "leader"), word = true;
        else if (c.lapsBehind > 0 && !c.finished) std::snprintf(buf, sizeof buf, "+%d lap%s", c.lapsBehind, c.lapsBehind > 1 ? "s" : ""), word = true;
        else if (c.gap < 0) std::snprintf(buf, sizeof buf, "-");
        else std::snprintf(buf, sizeof buf, "+%.2f", c.gap);
        put(buf, x + w - 28, word ? 17 : 19, word ? dim : ink, 1, word);
        put(c.state.compound == RR_TIRE_SOFT ? "S" : c.state.compound == RR_TIRE_HARD ? "H" : "M", x + w - 13, 18, dim, 0, false);
    }
}

// The circuit as one white line, the field as white dots, the followed car red.
void Hud::drawFollowMap(const rr::Race& race, const HudState& st) {
    if (outline_.size() < 3) return;
    const float S = std::clamp(GetScreenHeight() / 1080.0f, 0.55f, 3.0f), box = 196 * S, pad = 26 * S;
    const float sx = maxX_ - minX_, sy = maxY_ - minY_, scale = box / std::max(sx, sy);
    const float x0 = GetScreenWidth() - pad - sx * scale, y0 = pad;
    auto P = [&](rr::Vec2 p) { return Vector2{x0 + (p.x - minX_) * scale, y0 + (maxY_ - p.y) * scale}; };
    // the line never changes: drawn once, large, into a texture, as the other views' map is
    const float m = 12 * S, tw = sx * scale + 2 * m, th = sy * scale + 2 * m;
    if (followMapScale_ != scale) {
        followMapScale_ = scale;
        if (followMap_.id) UnloadRenderTexture(followMap_);
        const float k = 4;
        followMap_ = LoadRenderTexture((int)std::ceil(tw * k), (int)std::ceil(th * k));
        if (followMap_.id) {
            auto Q = [&](rr::Vec2 p) { return Vector2{(m + (p.x - minX_) * scale) * k, (m + (maxY_ - p.y) * scale) * k}; };
            BeginTextureMode(followMap_);
            ClearBackground(BLANK);
            rlDisableDepthTest();
            for (int pass = 0; pass < 2; ++pass) {
                const float t = (pass ? 3.2f : 6.6f) * S * k;
                const Color col = pass ? kWhite : Color{24, 24, 27, 255};
                Vector2 a = Q(outline_.back());
                for (const rr::Vec2& p : outline_) {
                    const Vector2 b = Q(p);
                    if (&p != &outline_.back() && std::hypot(b.x - a.x, b.y - a.y) < 2.0f * k) continue;
                    DrawLineEx(a, b, t, col);
                    DrawCircleV(b, t / 2, col);
                    a = b;
                }
            }
            const rr::Vec2 s0 = race.track().at(0).p, n0 = race.track().at(0).n;
            const float half = 7 * S / scale;
            DrawLineEx(Q(s0 + n0 * half), Q(s0 - n0 * half), 3 * S * k, kSignal);
            EndTextureMode();
            GenTextureMipmaps(&followMap_.texture);
            SetTextureFilter(followMap_.texture, TEXTURE_FILTER_TRILINEAR);
        }
    }
    if (followMap_.id)
        DrawTexturePro(followMap_.texture, {0, 0, (float)followMap_.texture.width, -(float)followMap_.texture.height},
                       {x0 - m, y0 - m, tw, th}, {0, 0}, 0, WHITE);
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < (int)race.cars().size(); ++i) {
            if ((i == st.focus) != (pass == 1)) continue;
            const Vector2 q = P(race.cars()[i].state.pos);
            DrawCircleV(q, (pass ? 9.5f : 6.5f) * S, pass ? kWhite : kBlack);
            DrawCircleV(q, (pass ? 7 : 4.6f) * S, pass ? kSignal : kWhite);
        }
}
