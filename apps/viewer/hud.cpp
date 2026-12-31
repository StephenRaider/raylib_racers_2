#include "hud.hpp"
#include "hud_style.hpp"

#include "rlgl.h"
#include "liveries.hpp"
#include "short_names.hpp"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <filesystem>

using namespace style;

namespace {


}  // namespace

std::string lapTime(double t) {
    if (t <= 0) return "-:--.---";
    int m = (int)(t / 60);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%06.3f", m, t - m * 60);
    return buf;
}

namespace {

Font loadFont(const std::string& path, int size) {
    if (!std::filesystem::exists(path)) return GetFontDefault();
    Font f = LoadFontEx(path.c_str(), size, nullptr, 0);
    if (f.texture.id == 0) return GetFontDefault();
    GenTextureMipmaps(&f.texture);
    SetTextureFilter(f.texture, TEXTURE_FILTER_TRILINEAR);
    return f;
}

}  // namespace

void Hud::init(const rr::Track& track, const std::string& assetsDir) {
    std::string dir = assetsDir + "/fonts/";
    figures_ = loadFont(dir + "BarlowSemiCondensed-SemiBold.ttf", 96);
    small_ = loadFont(dir + "BarlowSemiCondensed-SemiBold.ttf", 28);
    label_ = loadFont(dir + "BarlowSemiCondensed-MediumItalic.ttf", 28);
    ownFonts_ = true;

    outline_.clear();
    minX_ = minY_ = 1e9f;
    maxX_ = maxY_ = -1e9f;
    for (int i = 0; i < track.size(); i += 4) {
        rr::Vec2 p = track.at(i).p;
        outline_.push_back(p);
        minX_ = std::min(minX_, p.x); maxX_ = std::max(maxX_, p.x);
        minY_ = std::min(minY_, p.y); maxY_ = std::max(maxY_, p.y);
    }
    trackWidth_ = track.at(0).halfWidth * 2;
    loadShortNames(assetsDir);
}

void Hud::shutdown() {
    if (followMap_.id) UnloadRenderTexture(followMap_);
    if (shade_.id) UnloadTexture(shade_);
    shade_ = {};
    followMap_ = {};
    followMapScale_ = 0;
    if (!ownFonts_) return;
    for (Font* f : {&figures_, &small_, &label_})
        if (f->texture.id != GetFontDefault().texture.id) UnloadFont(*f);
}

// The menus' and tables' text: upright for what counts, the slanted face for notes; mono keeps every digit in a cell of
// one width. Barlow is narrow and small for its size, so it is drawn larger than asked, centred on the same line.
static float faceSize(float size) { return std::max(13.0f, size * 1.24f); }

void Hud::text(const char* s, float x, float y, float size, Color c, bool bold, bool mono) {
    const float fs = faceSize(size);
    const Font& f = !bold && !mono ? label_ : fs < 31 ? small_ : figures_;
    y = std::round(y + size * 0.484f - fs * 0.542f);
    if (!mono) {
        DrawTextEx(f, s, {std::round(x), y}, fs, 0, c);
        return;
    }
    const float cell = MeasureTextEx(f, "0", fs, 0).x;
    for (; *s; ++s) {
        const char one[2] = {*s, 0};
        const float w = MeasureTextEx(f, one, fs, 0).x;
        const bool digit = *s >= '0' && *s <= '9';
        DrawTextEx(f, one, {std::round(digit ? x + (cell - w) / 2 : x), y}, fs, 0, c);
        x += digit ? cell : w;
    }
}

float Hud::width(const char* s, float size, bool bold, bool mono) {
    const float fs = faceSize(size);
    const Font& f = !bold && !mono ? label_ : fs < 31 ? small_ : figures_;
    if (!mono) return MeasureTextEx(f, s, fs, 0).x;
    const float cell = MeasureTextEx(f, "0", fs, 0).x;
    float w = 0;
    for (; *s; ++s) {
        const char one[2] = {*s, 0};
        w += *s >= '0' && *s <= '9' ? cell : MeasureTextEx(f, one, fs, 0).x;
    }
    return w;
}

void Hud::textRight(const char* s, float right, float y, float size, Color c, bool bold, bool mono) {
    text(s, right - width(s, size, bold, mono), y, size, c, bold, mono);
}

void Hud::panel(Rectangle r, float alpha) {
    DrawRectangleRec(r, Fade(Color{10, 10, 12, 255}, alpha));
}

void Hud::animate(const rr::Race& race) {
    // the 3D renderer leaves depth testing on: 2D shapes would hide each other at random
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    dt_ = settle ? 10.0f : std::min(GetFrameTime(), 0.1f);
    clock_ += dt_;
    // a new race (or a restart) starts with everything settled
    if (animRace_ != &race || race.time() < animTime_ - 0.5) {
        towerRows_.clear();
        qualiRows_.clear();
        labelAnims_.clear();
        followAnim_ = FollowAnim{};
        fastestCar_ = -1;
        fastestAge_ = 99;
    }
    animRace_ = &race;
    animTime_ = race.time();
}

void Hud::draw(const rr::Race& race, const HudState& st) {
    animate(race);
    // the race-end windows take the screen; G hides them to show the tower again
    const bool results = race.isOver() && st.showResults && !st.qualifying;
    if (st.showHud && !results) drawFollow(race, st);
    if (results) drawResults(race, st);
    else resultTabs_.clear(), resultRows_.clear(), resultsBox_ = {};
    drawSignals(race, st);
    if (st.showHelp) drawHelp();
}

Color compoundColor(int compound) {
    return compound == RR_TIRE_SOFT ? Color{230, 50, 50, 255}
         : compound == RR_TIRE_INTER ? Color{60, 180, 75, 255}
         : compound == RR_TIRE_WET ? Color{50, 120, 230, 255}
         : compound == RR_TIRE_HARD ? Color{235, 235, 240, 255}
                                    : Color{245, 200, 30, 255};
}

const char* compoundName(int compound) {
    return rr::compoundName(compound);
}

// Timing tower layout, shared by drawing and clicking: a header, then one row per position.
static const float kTowerX = 16, kTowerW = 196, kTowerRowH = 27, kTowerTop = 82;

int Hud::towerCarAt(const rr::Race& race, const HudState& st, Vector2 p) const {
    if (!st.showHud || st.qualifying || !st.tower()) return -1;
    if (race.isOver() && st.showResults) return -1;  // hidden under the race-end window
    if (p.x < kTowerX || p.x > kTowerX + kTowerW || p.y < kTowerTop) return -1;
    const int row = (int)((p.y - kTowerTop) / kTowerRowH);
    return row < (int)race.order().size() ? race.order()[row] : -1;
}


void Hud::drawQualiResults(const HudState& st) {
    const float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    DrawRectangle(0, 0, (int)sw, (int)sh, Fade(Color{8, 10, 16, 255}, 0.45f));
    const int n = (int)st.quali.size();
    const int perCol = n > 10 ? (n + 1) / 2 : n, cols = n > 10 ? 2 : 1;
    const float colW = 460, rowH = 32;
    const float w = cols * colW + 40, h = 120 + perCol * rowH + 70;
    const float x = (sw - w) / 2, y = std::max(10.0f, (sh - h) / 2);
    panel({x, y, w, h}, 0.86f);
    const bool practice = st.sessionTitle == "PRACTICE";
    DrawRectangleRec({x, y, w, 3}, kAccent);
    text(practice ? "Practice" : "Qualifying", x + 28, y + 22, 18, kDim);
    text(practice ? "Best laps" : "Starting grid", x + 28, y + 44, 32, kText, true);
    char buf[96];
    const float pole = n ? st.quali[0].time : 0;
    for (int p = 0; p < n; ++p) {
        const QualiLine& q = st.quali[p];
        const float cx = x + 20 + (p / perCol) * colW, cy = y + 104 + (p % perCol) * rowH;
        std::snprintf(buf, sizeof buf, "%d", p + 1);
        textRight(buf, cx + 30, cy, 19, kText, true);
        DrawRectangle((int)cx + 40, (int)cy + 1, 5, 19, q.color);
        text(q.name.c_str(), cx + 54, cy, 18, kText, true);
        if (q.time <= 0) std::snprintf(buf, sizeof buf, "no time");
        else if (p == 0) std::snprintf(buf, sizeof buf, "%s", lapTime(q.time).c_str());
        else std::snprintf(buf, sizeof buf, "+%.3f", q.time - pole);
        textRight(buf, cx + colW - 40, cy + 1, 17, p == 0 ? kText : kDim, false, true);
    }
    const char* go = practice ? "Enter: qualifying    Esc: back to setup" : "Enter: start the race    Esc: back to setup";
    text(go, x + (w - width(go, 18, true)) / 2, y + h - 46, 18, kText, true);
}
