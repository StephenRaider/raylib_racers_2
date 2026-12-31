// The race HUD: figures that stand in the picture without panels, on either side of the car in the follow views and
// ahead of the driver in the T-cam; the views from outside have none, only labels over the cars if they are asked for. Small, so that the car stays the larger thing. Left: the lap, the tyres inside an arc
// of KERS charge, lap times and fuel. Right: the place and the driver, speed inside an arc of revs, the gear, pedals and
// DRS. White, black and red; other colours only where they carry a meaning (a tyre out of its window, a flag).
#include "hud.hpp"

#include "rlgl.h"
#include "liveries.hpp"
#include "short_names.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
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

// The driver's name without the car's number, which would read as another place.
std::string driver(const rr::Car& c) {
    const char* who = c.name.c_str();
    if (carNumber(c.name))
        while (*who && (std::isdigit((unsigned char)*who) || *who == ' ' || *who == '#')) ++who;
    return *who ? who : c.name;
}

// White in its window; a muted blue below it, a muted red above.
Color tyreTint(float t, float lo, float hi) {
    const Color cold = {128, 176, 226, 255}, hot = {236, 72, 60, 255};
    if (t < lo) return anim::mix(kWhite, cold, (lo - t) / 12.0f);
    return anim::mix(kWhite, hot, (t - hi) / 12.0f);
}

}  // namespace

// "BATTLE FOR P3" -> "Battle for P3": the captions come in capitals. Codes and names with digits keep theirs.
std::string sentence(const std::string& s) {
    std::string o;
    bool first = true;
    for (size_t i = 0; i < s.size();) {
        size_t j = i;
        bool digit = false;
        while (j < s.size() && s[j] != ' ') digit |= std::isdigit((unsigned char)s[j]) != 0, ++j;
        for (size_t k = i; k < j; ++k) o += digit || (first && k == i) ? s[k] : (char)std::tolower((unsigned char)s[k]);
        first = first && j == i;
        while (j < s.size() && s[j] == ' ') o += s[j++];
        i = j;
    }
    return o;
}

void Hud::fig(const char* s, float x, float y, float size, Color c, int align, bool label) {
    const Font& f = label ? label_ : size < 30 ? small_ : figures_;
    const float w = MeasureTextEx(f, s, size, 0).x;
    const float left = std::round(align < 0 ? x : align > 0 ? x - w : x - w / 2);
    y = std::round(y);
    // a hairline of shade round it, so that white reads on a painted line
    const float k = std::max(1.0f, GetScreenHeight() / 1080.0f) * 0.75f;
    for (const Vector2 o : {Vector2{-1, 0}, Vector2{1, 0}, Vector2{0, -1}, Vector2{0, 1}})
        DrawTextEx(f, s, {left + o.x * k, y + o.y * k}, size, 0, Fade(BLACK, 0.4f * c.a / 255.0f));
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

// All that lies over the picture in a race.
void Hud::drawFollow(const rr::Race& race, const HudState& st) {
    if (st.focus < 0 || st.focus >= (int)race.cars().size()) return;
    if (st.showLabels) drawLabels(race, st);
    drawNotices(race, st);
    if (st.figures()) drawFigures(race, st), drawFollowMap(race, st);
    if (!st.tower()) return;
    if (st.qualifying) drawFollowQuali(race, st);
    else drawFollowTower(race, st);
}

void Hud::drawFigures(const rr::Race& race, const HudState& st) {
    const rr::Car& c = race.cars()[st.focus];
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), S = std::clamp(H / 1080.0f, 0.75f, 3.0f);
    char buf[128];

    // Where the figures stand: in the follow views beside the car, going part of the way with it as the camera swings;
    // in the T-cam either side of the road ahead, the rows of text on the front tyres.
    const bool beside = st.carBox.width > 0 && st.camera != CAM_TCAM;
    FollowAnim& fa = followAnim_;
    const float wantX = W / 2 + (beside ? std::clamp((st.carBox.x + st.carBox.width / 2 - W / 2) * 0.9f, -0.14f * W, 0.14f * W) : 0);
    const float R = 74 * S, thick = 6.5f * S;  // small: the car is the larger thing in the picture
    // the arcs stand on the line the car stands on (its box has a margin below the wheels), with room below them for four rows of text
    const float wantY = (beside ? std::clamp(st.carBox.y + st.carBox.height * 0.91f, 0.62f * H - st.footer, H - st.footer - 158 * S) : 0.625f * H) - R;
    const float wantHalf = beside ? std::clamp(st.carBox.width / 2 + 50 * S, 0.09f * W, 0.25f * W) : 0.12f * W;
    const float rpm = std::clamp(c.state.rpm / c.phys.maxRpm, 0.0f, 1.0f);
    const float store = std::clamp(c.state.kersCharge / std::max(1.0f, c.phys.kersStore), 0.0f, 1.0f);
    const float fuel = std::clamp(c.state.fuel / std::max(1.0f, c.phys.fuelCapacity), 0.0f, 1.0f);
    const bool hasKers = c.phys.kersPower > 0, hasDrs = c.phys.drsDragScale < 1.0f;
    if (!fa.started || fa.car != st.focus) fa.rpm = rpm, fa.store = store, fa.pos = {}, fa.car = st.focus;
    if (fa.camera != st.camera) fa.started = false, fa.camera = st.camera;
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
        const float nx = xr + w + wo + 15 * S;
        DrawRectangleRec({nx, topY + 19 * S, 3 * S, 25 * S}, kSignal);
        fig(driver(c).c_str(), nx + 10 * S, topY + 16 * S, 31 * S, kWhite, -1, false);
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
        // the bolt: white as the brakes charge the store, red as it is spent, else unlit
        const Vector2 at = {std::round(xl - outside), std::round(cy)};
        const float h = 22 * S;  // half its height
        auto bolt = [&](float dx, float dy, Color col) {
            auto p = [&](float x, float y) { return Vector2{at.x + dx + x * h, at.y + dy + y * h}; };
            const Vector2 a = p(0.18f, -1), b = p(-0.58f, 0.14f), l = p(-0.06f, 0.14f), d = p(-0.18f, 1), e = p(0.58f, -0.14f), r = p(0.06f, -0.14f);
            DrawTriangle(a, b, l, col), DrawTriangle(a, l, r, col), DrawTriangle(l, d, e, col), DrawTriangle(l, e, r, col);
        };
        bolt(0, 0.8f * S, Fade(BLACK, 0.3f));
        bolt(0, 0, c.state.kersPowerNow > 1000 ? kSignal : c.state.kersPowerNow < -1000 ? kWhite : Color{132, 134, 138, 255});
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
        const char* l = c.state.compound == RR_TIRE_INTER ? "inter" : rr::compoundName(c.state.compound);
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
        if (!plan.empty()) fig(plan.c_str(), W / 2, H - st.footer - 36 * S, 21 * S, kSoft, 0, true);
    }

}

// Top middle: the camera's name for a moment after a change; with the figures, flags and penalties too.
void Hud::drawNotices(const rr::Race& race, const HudState& st) {
    const rr::Car& c = race.cars()[st.focus];
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), S = std::clamp(H / 1080.0f, 0.75f, 3.0f);
    FollowAnim& fa = followAnim_;
    char buf[128];
    float y = 20 * S;
    auto notice = [&](const std::string& s, Color mark, float a = 1) {
        const float w = figWidth(s.c_str(), 24 * S, false) + 46 * S;
        const Rectangle b = {(W - w) / 2, y, w, 36 * S};
        DrawRectangleRec(b, Fade(kBlack, 0.78f * a));
        DrawRectangleRec({b.x, b.y, 5 * S, b.height}, Fade(mark, a));
        DrawTextEx(small_, s.c_str(), {std::round(b.x + 24 * S), std::round(b.y + 6 * S)}, 24 * S, 0, Fade(kWhite, a));
        y += 42 * S;
    };
    if (st.figures()) {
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
    }
    // the camera's name, and what the director shows, for a moment after a change
    static const char* cams[] = {"Follow", "Cinematic", "TV", "Helicopter", "Top down", "Orbit", "Dynamic follow", "T-cam", "Nose", "Director"};
    static const char* gfx[] = {"low", "medium", "high"};
    std::string said = st.camera >= 0 && st.camera < CAM_COUNT ? cams[st.camera] : "";
    if (st.camera == CAM_DIRECTOR && !st.directorCaption.empty()) said += "   " + sentence(st.directorCaption);
    if (st.followLeader) said += "   following the leader";
    if (st.muted) said += "   sound off";
    said += std::string("   graphics ") + gfx[std::clamp(st.view.quality, 0, 2)] + "   F1 for help";
    if (fa.said != said) fa.said = said, fa.saidAge = 0;
    fa.saidAge += dt_;
    if (!settle && fa.saidAge < 3) notice(said, kWhite, anim::clamp01((3 - fa.saidAge) / 0.5f));
    if (st.qualifying) {
        std::snprintf(buf, sizeof buf, "%s, run %d of %d", sentence(st.sessionTitle).c_str(), st.qualiRun, st.qualiRuns);
        notice(std::string(buf) + "     Enter: skip it     Shift+Enter: skip the rest", kSignal);
    }
}

// Over every car in the picture, to one side: place, driver and speed underlined, with an
// angled line down to the car and a soft dark blur behind the text. The
// nearest cars' labels lie lowest; one that would cover another moves up. They fade when a car goes behind something.
void Hud::drawLabels(const rr::Race& race, const HudState& st) {
    const float S = std::clamp(GetScreenHeight() / 1080.0f, 0.75f, 3.0f);
    std::map<int, HudState::Label> now;
    for (const HudState::Label& l : st.labels)
        if (l.car >= 0 && l.car < (int)race.cars().size() && !race.cars()[l.car].dnf && !(l.car == st.focus && (st.figures() || st.camera == CAM_NOSE)))
            now[l.car] = l;
    std::vector<HudState::Label> order;
    for (const auto& [car, l] : now) order.push_back(l);
    std::sort(order.begin(), order.end(), [](const HudState::Label& a, const HudState::Label& b) { return a.size > b.size; });
    for (int i = 0; i < (int)race.cars().size(); ++i)
        if (!now.count(i)) labelAnims_[i] = {};
    if (!shade_.id) {
        Image im = GenImageColor(96, 96, BLANK);
        auto fall = [](int i) { const float t = std::min(i, 95 - i) / 47.0f; return t * t * (3 - 2 * t); };
        for (int y = 0; y < 96; ++y)
            for (int x = 0; x < 96; ++x) ImageDrawPixel(&im, x, y, Fade(WHITE, fall(x) * fall(y)));
        shade_ = LoadTextureFromImage(im);
        UnloadImage(im);
        SetTextureFilter(shade_, TEXTURE_FILTER_BILINEAR);
    }
    std::vector<Rectangle> placed;
    if (st.figures() && followAnim_.started) {  // clear of the figures
        const FollowAnim& fa = followAnim_;
        placed.push_back({fa.x + fa.half - 45 * S, fa.y - 140 * S, 320 * S, 300 * S});
        placed.push_back({fa.x - fa.half - 170 * S, fa.y - 140 * S, 200 * S, 300 * S});
    }
    struct Box { Rectangle r; Vector2 at; int car; float alpha, text; bool left; };
    std::vector<Box> boxes;
    char buf[32];
    for (const HudState::Label& l : order) {
        LabelAnim& a = labelAnims_[l.car];
        const bool isNew = a.alpha <= 0;
        const float text = std::round((l.size < 60 ? 22 : l.size < 160 ? 25 : 29) * S), h = std::round(text * 1.2f);
        const float w = std::round(figWidth("00", text, false) + figWidth(driver(race.cars()[l.car]).c_str(), text, false) + figWidth("000 km/h", text * 0.86f, true) + 14 * S);
        // up and to the right, or to the left where that is taken
        const float side = (l.above ? 0.28f : 0.05f) * std::min(l.size, 420 * S) + 14 * S, up = l.above ? 4 * S : std::clamp(0.045f * l.size, 7 * S, 18 * S);
        const float base = l.at.y - up - h;
        auto spot = [&](bool left) { return Rectangle{left ? l.at.x - side - w : l.at.x + side, base, w, h}; };
        auto bad = [&](bool left) {
            const Rectangle q = spot(left);
            if (q.x < 8 * S || q.x + w > GetScreenWidth() - 8 * S) return true;
            return std::any_of(placed.begin(), placed.end(), [&](const Rectangle& p) { return CheckCollisionRecs({q.x - 3, q.y - 2, w + 6, h + 4}, p); });
        };
        if (isNew) a.left = false;
        if (bad(a.left) && !bad(!a.left)) a.left = !a.left;  // (else it stays on its side)
        Rectangle r = spot(a.left);
        for (size_t tries = 0; tries <= placed.size(); ++tries)
            for (const Rectangle& p : placed)
                if (CheckCollisionRecs({r.x - 3, r.y - 2, r.width + 6, r.height + 4}, p)) r.y = p.y - h - 3 * S;
        // (a queue of cars far off: no more than four labels high)
        const bool high = !l.above && base - r.y > 3.5f * (h + 3 * S);
        const float want = l.seen && !high ? anim::clamp01((l.size - 18) / 10) : 0;
        a.alpha = settle ? want : anim::approach(a.alpha, want, dt_, want > a.alpha ? 0.12f : 0.2f);
        if (a.alpha < 0.03f) continue;
        a.lift = isNew || settle ? base - r.y : anim::approach(a.lift, base - r.y, dt_, 0.15f);
        r.y = base - a.lift;
        a.side = isNew || settle ? r.x - l.at.x : anim::approach(a.side, r.x - l.at.x, dt_, 0.12f);
        r.x = l.at.x + a.side;
        if (r.y < 4 * S) continue;
        placed.push_back(r);
        boxes.push_back({r, l.at, l.car, a.alpha, text, r.x + 0.5f * w < l.at.x});
    }
    for (size_t k = boxes.size(); k-- > 0;) {  // the far ones first
        const Box& b = boxes[k];
        const rr::Car& c = race.cars()[b.car];
        const bool mine = b.car == st.focus;
        const Rectangle r = {std::round(b.r.x), std::round(b.r.y), b.r.width, b.r.height};
        const float ly = r.y + r.height, x0 = b.left ? r.x + r.width : r.x, x1 = b.left ? r.x : r.x + r.width;
        const Color ink = mine ? kSignal : kWhite;
        auto stroke = [&](Vector2 p, Vector2 q, float a) {  // (a soft pass and a fine one: the HUD has no antialiasing)
            DrawLineEx(p, q, 2.4f * S, Fade(ink, 0.22f * a * b.alpha));
            DrawLineEx(p, q, std::max(1.0f, 1.1f * S), Fade(ink, a * b.alpha));
        };
        // a soft dark blur under the text, without an edge
        const float mx = 0.9f * r.height, my = 0.5f * r.height;
        DrawTextureNPatch(shade_, {{0, 0, 96, 96}, 47, 47, 47, 47, NPATCH_NINE_PATCH}, {r.x - mx, r.y - my, r.width + 2 * mx, r.height + 2 * my}, {0, 0}, 0,
                          Fade(BLACK, 0.62f * b.alpha));
        stroke(b.at, {x0, ly}, 0.9f);
        stroke({x0, ly}, {x1, ly}, 0.9f);
        const float ty = r.y + (r.height - b.text) / 2 - S, low = b.text * 0.14f, small = b.text * 0.84f;
        std::snprintf(buf, sizeof buf, "%d", c.position);
        fig(buf, r.x + S, ty, b.text, Fade(kWhite, b.alpha), -1, false);
        fig(driver(c).c_str(), r.x + figWidth(buf, b.text, false) + 9 * S, ty, b.text, Fade(kWhite, b.alpha), -1, false);
        std::snprintf(buf, sizeof buf, "%.0f km/h", rr::length(c.state.velWorld()) * 3.6f);
        fig(buf, r.x + r.width - S, ty + low, small, Fade(kWhite, 0.9f * b.alpha), 1, true);
    }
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
    // the race's fastest lap: its holder's row shows the time for a while
    int fastest = -1;
    for (size_t i = 0; i < cars.size(); ++i)
        if (cars[i].bestLap > 0 && (fastest < 0 || cars[i].bestLap < cars[fastest].bestLap)) fastest = (int)i;
    if (fastest >= 0 && (fastest != fastestCar_ || cars[fastest].bestLap != fastestTime_))
        fastestAge_ = fastestCar_ < 0 && settle ? 99.0f : 0.0f, fastestCar_ = fastest, fastestTime_ = cars[fastest].bestLap;
    fastestAge_ += dt_;
    for (size_t p = 0; p < order.size(); ++p) {
        const int i = order[p];
        const rr::Car& c = cars[i];
        RowAnim& a = towerRows_[i];
        a.lastRow = (int)p;
        a.y.set((float)p, 0.55f);
        a.y.update(dt_);
        a.focus.update(i == st.focus, dt_, 0.15f, 0.25f);
        a.hover.update(i == hover, dt_, 0.08f, 0.2f);
        // the stop in the box: timed while the crew works, then shown a few seconds more
        if (c.pitState == RR_PIT_SERVICE) {
            if (a.pitStart < 0) a.pitStart = (float)race.time();
            a.pitTime = (float)race.time() - a.pitStart, a.pitShown = 0;
        } else a.pitStart = -1, a.pitShown += dt_;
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
        bool word = false, best = false;
        if (c.dnf) std::snprintf(buf, sizeof buf, "out"), word = true;
        else if (a.pitTime > 0 && a.pitShown < 4) std::snprintf(buf, sizeof buf, "%.1f s", a.pitTime);
        else if (i == fastestCar_ && fastestAge_ < 5) std::snprintf(buf, sizeof buf, "%s", lapTime(fastestTime_).c_str()), best = true;
        else if (c.pitState != RR_PIT_NONE && !c.finished) std::snprintf(buf, sizeof buf, "in pit"), word = true;
        else if (p == 0) std::snprintf(buf, sizeof buf, "%s", c.finished ? "winner" : "leader"), word = true;
        else if (c.lapsBehind > 0 && !c.finished) std::snprintf(buf, sizeof buf, "+%d lap%s", c.lapsBehind, c.lapsBehind > 1 ? "s" : ""), word = true;
        else if (c.gap < 0) std::snprintf(buf, sizeof buf, "-");
        else std::snprintf(buf, sizeof buf, "+%.2f", c.gap);
        put(buf, x + w - 28, word ? 17 : 19, best ? kSignal : word ? dim : ink, 1, word);
        std::snprintf(buf, sizeof buf, "%c", rr::compoundLetter(c.state.compound));
        put(buf, x + w - 13, 18, dim, 0, false);
    }
    // the weather, when the race has any: what falls and what lies on the road
    if (race.weather().on()) {
        const float y = top + order.size() * rowH, rain = race.weather().rain(), water = race.weather().water();
        DrawRectangleGradientH((int)x, (int)y, (int)w, (int)rowH, Fade(kBlack, 0.85f), Fade(kBlack, 0.72f));
        const char* sky = rain > 0.65f ? "heavy rain" : rain > 0.3f ? "rain" : rain > 0 ? "drizzle" : water > 0 ? "drying" : "dry";
        fig(sky, x + 10, y + 5, 17, kWhite, -1, true);
        if (water > 0.005f) std::snprintf(buf, sizeof buf, "%.1f mm", water), fig(buf, x + w - 10, y + 4, 19, kSoft, 1, false);
    }
}

// Practice and qualifying: the times so far, the car on track in white.
void Hud::drawFollowQuali(const rr::Race& race, const HudState& st) {
    const float x = 16, top = 82, rowH = 27, w = 230;
    char buf[64];
    const rr::Car& car = race.cars()[0];
    std::snprintf(buf, sizeof buf, "Lap %d/%d", car.currentLap(race.laps()), race.laps());
    DrawRectangleGradientH((int)x, 22, (int)w, 57, Fade(kBlack, 0.85f), Fade(kBlack, 0.72f));
    fig(sentence(st.sessionTitle).c_str(), x + 10, 35, 30, kWhite, -1, false);
    fig(buf, x + w - 10, 41, 22, kSoft, 1, true);
    DrawRectangleRec({x, 79, w, 3}, kSignal);
    DrawRectangleGradientH((int)x, (int)top, (int)w, (int)(st.quali.size() * rowH), Fade(kBlack, 0.72f), Fade(kBlack, 0.55f));
    const float pole = st.quali.empty() ? 0 : st.quali[0].time;
    for (size_t p = 0; p < st.quali.size(); ++p) {
        const QualiLine& q = st.quali[p];
        RowAnim& a = qualiRows_[q.name];
        a.lastRow = (int)p;
        a.y.set((float)p, 0.55f);
        a.y.update(dt_);
        a.focus.update(q.running, dt_, 0.15f, 0.25f);
        const float y = top + a.y.value() * rowH, f = a.focus.value();
        if (f > 0.01f) DrawRectangleRec({x, y, w, rowH}, Fade(kWhite, 0.96f * f));
        const Color ink = anim::mix(q.time > 0 ? kWhite : kSoft, kBlack, f), dim = anim::mix(kSoft, Fade(kBlack, 0.65f), f);
        auto put = [&](const char* s, float px, float size, Color col, int align, bool label) {
            const Font& fo = label ? label_ : small_;
            const float tw = MeasureTextEx(fo, s, size, 0).x;
            DrawTextEx(fo, s, {std::round(align < 0 ? px : align > 0 ? px - tw : px - tw / 2), std::round(y + (rowH - size) / 2)}, size, 0, col);
        };
        std::snprintf(buf, sizeof buf, "%zu", p + 1);
        put(buf, x + 18, 20, dim, 0, false);
        put(shortName(q.name).c_str(), x + 36, 22, ink, -1, false);
        if (const int num = carNumber(q.name)) std::snprintf(buf, sizeof buf, "%d", num), put(buf, x + 80, 16, dim, -1, true);
        if (q.running) put("on track", x + w - 10, 17, dim, 1, true);
        else if (q.time <= 0) put("-", x + w - 10, 19, dim, 1, false);
        else {
            if (p) std::snprintf(buf, sizeof buf, "+%.3f", q.time - pole);
            put(p ? buf : lapTime(q.time).c_str(), x + w - 10, 19, ink, 1, false);
        }
    }
}

// Start lights, the pause, and what to press once a race of a championship is over.
void Hud::drawSignals(const rr::Race& race, const HudState& st) {
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), S = std::clamp(H / 1080.0f, 0.75f, 3.0f);
    if (st.lights > -1.5f) {
        // one red light a second, then all out and go
        const int on = st.lights > 0 ? std::min(5, (int)(6.0f - st.lights)) : 0;
        const float r = 21 * S, step = 60 * S, w = 5 * step + 24 * S, h = 72 * S, x = (W - w) / 2, y = H * 0.25f;
        if (st.lights > 0) {
            DrawRectangleRec({x, y, w, h}, Fade(kBlack, 0.82f));
            for (int i = 0; i < 5; ++i) {
                const Vector2 c = {x + 12 * S + (i + 0.5f) * step, y + h / 2};
                DrawCircleSector(c, r, 0, 360, 48, i < on ? kSignal : Color{44, 44, 48, 255});
            }
        } else {
            DrawRectangleRec({x, y, w, h}, kWhite);
            const Vector2 t = MeasureTextEx(figures_, "Go", 64 * S, 0);
            DrawTextEx(figures_, "Go", {std::round((W - t.x) / 2), std::round(y + (h - t.y) / 2)}, 64 * S, 0, kBlack);
        }
    }
    if (st.paused && !race.isOver()) {
        const float w = 300 * S, h = 104 * S, x = std::round((W - w) / 2), y = std::round(H * 0.25f);
        DrawRectangleRec({x, y, w, h}, Fade(kBlack, 0.82f));
        DrawRectangleRec({x, y, w, 4 * S}, kSignal);
        fig("Paused", W / 2, y + 12 * S, 52 * S, kWhite, 0, false);
        fig("Space to go on", W / 2, y + 66 * S, 22 * S, kSoft, 0, true);
    }
    if (race.isOver() && !st.notice.empty()) {
        const float w = figWidth(st.notice.c_str(), 24 * S, false) + 52 * S;
        const Rectangle b = {std::round((W - w) / 2), H - 98 * S, w, 42 * S};
        DrawRectangleRec(b, kWhite);
        DrawRectangleRec({b.x, b.y, 6 * S, b.height}, kSignal);
        DrawTextEx(small_, st.notice.c_str(), {std::round(b.x + 29 * S), std::round(b.y + 9 * S)}, 24 * S, 0, kBlack);
    }
}

void Hud::drawHelp() {
    struct Line { const char *key, *does; };
    static const Line lines[] = {
        {"Tab, Right", "next car"}, {"Left", "previous car"}, {"1 to 9", "the car in that place"}, {"L", "follow the leader"},
        {"C, Shift+C", "next, previous camera"}, {"F2 to F8", "follow, cinematic, TV, helicopter, top down, orbit, dynamic follow"},
        {"T, B", "T-cam, nose camera"}, {"F9", "TV director"}, {"Mouse drag", "turn the orbit camera"},
        {"Wheel", "zoom (orbit, helicopter, top down)"}, {"H", "hide all this"}, {"V", "names and speeds over the cars"}, {"O", "positions tower"}, {"X", "TV broadcast look"}, {"F1", "close this"},
        {"Space", "pause"}, {"+, -", "speed of time"}, {"N", "one step (paused)"}, {"R", "restart the race"}, {"Esc", "race setup"},
        {"M", "sound on or off"}, {"Q, F10", "graphics quality"}, {"K", "next sky and weather"}, {";  '", "turn the sun"},
        {",  .", "exposure"}, {"P, S", "robot paths, range finders"}, {"G", "results window on or off"}, {"F12", "screenshot"}};
    constexpr int n = sizeof lines / sizeof lines[0], half = n / 2;
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), S = std::clamp(H / 1080.0f, 0.75f, 3.0f);
    const float w = 1180 * S, h = (96 + half * 34) * S, x = std::round((W - w) / 2), y = std::round((H - h) / 2);
    DrawRectangleRec({x, y, w, h}, Fade(kBlack, 0.88f));
    DrawRectangleRec({x, y, w, 4 * S}, kSignal);
    fig("Keys", x + 32 * S, y + 22 * S, 40 * S, kWhite, -1, false);
    for (int i = 0; i < n; ++i) {
        const float cx = x + (i < half ? 32 : 760) * S, cy = y + (80 + (i % half) * 34) * S;
        fig(lines[i].key, cx, cy, 22 * S, kWhite, -1, false);
        fig(lines[i].does, cx + 120 * S, cy, 22 * S, kSoft, -1, true);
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
