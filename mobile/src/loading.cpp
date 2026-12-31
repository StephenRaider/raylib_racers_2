#include "loading.hpp"
#include "shapes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
const Color kRed = {226, 36, 40, 255};
const char* const kTips[] = {
    "The arrows on the road turn yellow, then red, where you have to brake.",
    "Too much help, or too little? Change the driving aids at any time from the pause menu.",
    "Intermediates suit a damp or wet road. In heavy rain, take the full wets.",
    "The camera button at the top right changes the view while you drive.",
    "Off the road? The round arrow at the top right puts the car back on it.",
    "The tyres turn blue on the display when they are cold, and red when they are too hot.",
    "Is the picture slow? Choose a lower graphics level under Options.",
};
// The stages of making the track: what is said, and the share of the time that has gone when each begins (measured).
struct Stage { const char* tag; const char* say; float at; };
const Stage kStages[] = {
    {"graphics", "Preparing the graphics", 0.000f}, {"sky", "Painting the sky", 0.140f},      {"surfaces", "Loading the surfaces", 0.160f},
    {"landscape", "Shaping the hills", 0.220f},     {"road", "Laying the road", 0.650f},       {"trees", "Planting the forest", 0.670f},
    {"barriers", "Putting up the barriers", 0.820f}, {"buildings", "Building the pits", 0.835f}, {"stands", "Filling the grandstands", 0.845f},
    {"shade", "Working out the shade", 0.890f},     {"upload", "Finishing the circuit", 0.950f}};
}  // namespace

void Loading::open(UI* ui, const std::string& picture, const std::string& title, const std::string& sub, std::vector<std::pair<std::string, std::string>> rows) {
    close();
    ui_ = ui, title_ = title, sub_ = sub, rows_ = std::move(rows), what_.clear(), stage_.clear();
    tip_ = kTips[GetRandomValue(0, (int)(sizeof kTips / sizeof kTips[0]) - 1)];
    pic_ = LoadTexture(picture.c_str());
    if (pic_.id) SetTextureFilter(pic_, TEXTURE_FILTER_BILINEAR);
    f_ = bar_ = 0, from_ = 0, to_ = 1;
    opened_ = GetTime(), last_ = 0;
    frame(true);
}

void Loading::close() {
    if (pic_.id) UnloadTexture(pic_);
    pic_ = {};
}

float Loading::shown() const { return (float)(GetTime() - opened_); }

void Loading::set(float f, const std::string& what) {
    const bool news = what != what_;
    f_ = std::max(f_, f), what_ = what;
    frame(news);
}

void Loading::step(const char* tag) {
    constexpr int n = (int)(sizeof kStages / sizeof kStages[0]);
    int i = 0;
    while (i < n && std::strcmp(kStages[i].tag, tag)) ++i;
    if (i == n) return;
    const double now = GetTime();
    if (stage_ != tag) {
        TraceLog(LOG_INFO, "RRGO: loading: %s at %.2f s", tag, now - opened_);
        stage_ = tag, stageAt_ = now;
    }
    // within a stage it creeps towards the next one
    const float a = kStages[i].at, b = i + 1 < n ? kStages[i + 1].at : 1.0f;
    const float u = 1 - std::exp(-(float)(now - stageAt_) / 1.2f);
    set(from_ + (to_ - from_) * (a + (b - a) * 0.8f * u), kStages[i].say);
}

void Loading::frame(bool now) {
    if (!ui_) return;
    const double t = GetTime();
    if (!now && t - last_ < 0.033) return;
    ui_->beginFrame();  // (this also reads the phone's events: a game that does not is "not responding")
    BeginDrawing();
    draw();
    EndDrawing();
    last_ = t;
}

void Loading::draw() {
    UI& ui = *ui_;
    ClearBackground(BLACK);
    ui.begin2D();
    const float W = ui.W(), H = ui.H(), x = 110, right = W - 110, in = std::clamp((float)(GetTime() - opened_) / 0.35f, 0.0f, 1.0f);
    if (pic_.id) {  // filling the screen, drifting in slowly
        const float zoom = 1.06f - 0.05f * (1 - std::exp(-(float)(GetTime() - opened_) / 5.0f));
        const float k = std::max(W / pic_.width, H / pic_.height) * zoom, w = pic_.width * k, h = pic_.height * k;
        DrawTexturePro(pic_, {0, 0, (float)pic_.width, (float)pic_.height}, {(W - w) / 2, (H - h) / 2, w, h}, {0, 0}, 0, Fade(WHITE, in));
    }
    DrawRectangleGradientH(0, 0, (int)(W * 0.62f), (int)H + 2, Fade(BLACK, 0.80f), Fade(BLACK, 0));
    DrawRectangleGradientV(0, (int)(H * 0.55f), (int)W + 2, (int)(H * 0.45f) + 2, Fade(BLACK, 0), Fade(BLACK, 0.92f));
    const Color w = Fade(WHITE, 0.96f), g = Fade(WHITE, 0.66f);

    soft::rect({x, 122, 7, 104}, kRed);
    ui.text(title_, x + 34, 150, 76, w, 0, 7);
    ui.text(sub_, x + 36, 212, 31, g, 0, 2);
    if (map) map(ui, {x + 4, 300, 480, 250});
    float y = 620;
    for (const auto& r : rows_) {
        ui.text(r.first, x + 4, y, 25, g, 0, 3);
        ui.text(r.second, x + 230, y, 31, w, 0, 1);
        y += 48;
    }

    // how far it is; the bar glides to where the work has got to
    bar_ += (f_ - bar_) * 0.35f;
    if (f_ >= 1) bar_ = 1;
    char b[16];
    std::snprintf(b, sizeof b, "%.0f%%", 100 * bar_);
    ui.text(what_, x, H - 132, 31, w, 0, 1);
    ui.text(b, right, H - 132, 38, w, 2, 1);
    soft::rect({x, H - 96, right - x, 5}, Fade(WHITE, 0.22f));
    soft::rect({x, H - 96, (right - x) * bar_, 5}, kRed);
    ui.text(tip_, x, H - 52, 27, g, 0, 1);
    ui.end2D();
}
