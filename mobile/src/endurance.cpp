#include "endurance.hpp"

#include <algorithm>
#include <cstdio>

#include "pacer.hpp"
#include "platform.hpp"

namespace {
struct Scene { const char* name; int weather, tod, tyre; };
const Scene kScenes[3] = {{"CLEAR", W_CLEAR, T_DAY, TY_MEDIUM}, {"RAIN", W_RAIN, T_DAY, TY_WET}, {"NIGHT", W_CLEAR, T_NIGHT, TY_MEDIUM}};
constexpr float kLine = 30, kLongest = 180;  // s: between two lines; for a scene, should a lap never end

struct Figures { float fps = 0, p95 = 0, p99 = 0; int slow = 0; };
Figures figures(std::vector<float> ms) {
    Figures f;
    if (ms.empty()) return f;
    std::sort(ms.begin(), ms.end());
    double sum = 0;
    for (float m : ms) sum += m, f.slow += m > 33.4f;  // (33.3 with room for the clock's jitter)
    const float last = (float)(ms.size() - 1);
    f.fps = (float)(1000 * ms.size() / sum), f.p95 = ms[(size_t)(0.95f * last)], f.p99 = ms[(size_t)(0.99f * last)];
    return f;
}
}  // namespace

void Endurance::say(const char* text) {
    TraceLog(LOG_INFO, "RRGO endurance: %s", text);
    // (opened anew each time: a phone that gives up on the way leaves the lines so far)
    if (FILE* f = std::fopen((std::string(rrDataDir()) + "/endurance.txt").c_str(), lines_.empty() && scene_ < 0 ? "w" : "a")) std::fprintf(f, "%s\n", text), std::fclose(f);
}

void Endurance::start(View* view, Drive* drive, const Settings& s, float minutes) {
    view_ = view, drive_ = drive, s_ = s, seconds_ = minutes * 60;
    applyPreset(s_, 1);
    s_.camera = 0, s_.power = 2, s_.tyreWear = false, s_.showFps = false;
    tempAtStart_ = hottest_ = batteryTemp();
    char b[200];
    std::snprintf(b, sizeof b, "%.0f minutes, graphics %d, size %d, pace %d, hints %d, battery %.1f C", minutes, s_.quality, s_.size, s_.pace, (int)s_.perfHint, tempAtStart_);
    say(b);
    view_->fullPicture();
    nextScene();
}

void Endurance::nextScene() {
    ++scene_;
    const Scene& c = kScenes[scene_ % 3];
    s_.weather = c.weather, s_.tod = c.tod, s_.tyre = c.tyre;
    drive_->start(&s_, false);
    drive_->skipIntro();
    drive_->setAutopilot(true);
    drive_->placeAt(600, 55);
    inScene_ = 0, skip_ = 3;  // (the frames that hold the change of weather are not the game's speed)
}

void Endurance::line() {
    const Figures f = figures(now_.ms);
    const float temp = batteryTemp();
    const int status = thermalStatus();
    hottest_ = std::max(hottest_, temp), worstStatus_ = std::max(worstStatus_, status);
    char b[260];
    std::snprintf(b, sizeof b, "%5.1f min %-5s %5.1f fps, p95 %.1f ms, p99 %.1f ms, %d of %d over 33.3 ms, picture %.0f to %.0f%%, level %d, aim %d, screen %.0f Hz, headroom %.2f, status %d, battery %.1f C",
                  t_ / 60, kScenes[scene_ % 3].name, f.fps, f.p95, f.p99, f.slow, (int)now_.ms.size(), 100 * now_.smallest, 100 * now_.largest, view_->governor().level(), view_->rate(),
                  pace::screenHz(), view_->headroom(), status, temp);
    say(b);
    lines_.push_back({t_, f.fps});
    now_ = Part{};
}

void Endurance::summary() {
    char b[260];
    for (int i = 0; i < 3; ++i) {
        const Part& p = scenes_[i];
        if (p.ms.empty()) continue;
        const Figures f = figures(p.ms);
        std::snprintf(b, sizeof b, "summary %-5s %5.1f fps, p95 %.1f ms, p99 %.1f ms, %.2f%% over 33.3 ms, slowest %.0f ms, picture %.0f to %.0f%%", kScenes[i].name, f.fps, f.p95, f.p99,
                      100.0f * f.slow / p.ms.size(), *std::max_element(p.ms.begin(), p.ms.end()), 100 * p.smallest, 100 * p.largest);
        say(b);
    }
    // (a whole round of the three scenes at each end would be fairer still, but a short run has only one)
    auto mean = [&](size_t from, size_t to) {
        float sum = 0;
        for (size_t i = from; i < to; ++i) sum += lines_[i].fps;
        return to > from ? sum / (to - from) : 0.0f;
    };
    float least = 999;
    for (const Half& h : lines_) least = std::min(least, h.fps);
    const size_t n = lines_.size(), third = std::max<size_t>(1, n / 3);
    std::snprintf(b, sizeof b, "summary all: first third %.1f fps, last third %.1f, slowest half minute %.1f; battery %.1f to %.1f C (most %.1f), most headroom used %.2f, worst status %d", mean(0, std::min(third, n)),
                  mean(n - std::min(third, n), n), n ? least : 0, tempAtStart_, batteryTemp(), hottest_, worstHeadroom_, worstStatus_);
    say(b);
}

bool Endurance::frame(UI& ui, float dt, float real) {
    if (skip_ > 0) --skip_;
    else {
        t_ += real, inScene_ += real;
        Part& s = scenes_[scene_ % 3];
        now_.ms.push_back(1000 * real), s.ms.push_back(1000 * real);
        for (Part* p : {&now_, &s}) p->smallest = std::min(p->smallest, view_->scale()), p->largest = std::max(p->largest, view_->scale());
        worstHeadroom_ = std::max(worstHeadroom_, view_->headroom());
        view_->adapt(real);
    }
    float sum = 0;
    for (float m : now_.ms) sum += m;
    const bool lap = drive_->laps() > 0 || inScene_ > kLongest, over = t_ >= seconds_;
    if (sum >= 1000 * kLine || ((lap || over) && sum > 10000)) line();
    if (over) {
        if (lines_.empty()) line();
        summary();
        drive_->setAutopilot(false);
        view_->audio.setMaster(0);
        BeginDrawing();  // (the menu comes with the next picture)
        ClearBackground(BLACK);
        return false;
    }
    if (lap) now_ = Part{}, nextScene();
    BeginDrawing();
    if (drive_->frame(ui, std::min(dt, 0.05f)) == Drive::PAUSE) seconds_ = 0;  // the pause button ends it
    return true;
}
