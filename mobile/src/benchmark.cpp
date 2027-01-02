#include "benchmark.hpp"
#include "lab.hpp"
#include "liveries.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>

#include "gfx.hpp"
#include "platform.hpp"

#ifndef RR_VERSION  // (CMakeLists.txt reads it from android/app/build.gradle)
#define RR_VERSION "?"
#endif

namespace {
struct Scene { const char* name; int weather, tod, tyre; };
const Scene kScenes[] = {
    {"CLEAR, DAY", W_CLEAR, T_DAY, TY_MEDIUM},     {"PARTLY CLOUDY, DAY", W_CLOUDY, T_DAY, TY_MEDIUM}, {"OVERCAST, DAY", W_OVERCAST, T_DAY, TY_MEDIUM},
    {"DAMP, DAY", W_DAMP, T_DAY, TY_INTER},        {"RAIN, DAY", W_RAIN, T_DAY, TY_WET},               {"HEAVY RAIN, DAY", W_HEAVY, T_DAY, TY_WET},
    {"CLEAR, DUSK", W_CLEAR, T_DUSK, TY_MEDIUM},   {"RAIN, DUSK", W_RAIN, T_DUSK, TY_WET},             {"CLEAR, NIGHT", W_CLEAR, T_NIGHT, TY_MEDIUM},
    {"HEAVY RAIN, NIGHT", W_HEAVY, T_NIGHT, TY_WET}};
constexpr int kCount = (int)(sizeof kScenes / sizeof kScenes[0]);
constexpr int kFew[] = {0, 4, 8, 9};  // with more cars: clear day, rain by day, clear night, heavy rain at night
constexpr float kWarm = 2.0f;

// Android's own words for how hot the phone is (PowerManager's thermal status).
const char* const kQuality[3] = {"LOW", "MEDIUM", "HIGH"};
const char* heatName(int h) {
    static const char* n[] = {"NORMAL", "WARM", "HOT", "VERY HOT", "CRITICAL", "CRITICAL", "CRITICAL"};
    return h < 0 ? "-" : n[std::min(h, 6)];
}
std::string degrees(float t) {
    char b[24];
    std::snprintf(b, sizeof b, "%.1f C", t);
    return t > 0 ? b : "-";
}
// The day and the time, by the phone's clock.
std::string now() {
    const std::time_t t = std::time(nullptr);
    char b[40] = "";
    if (const std::tm* l = std::localtime(&t)) std::strftime(b, sizeof b, "%d %b %Y %H:%M", l);
    return b;
}
const char* shaders() { return gfx::gSafe ? "safe" : gfx::gTrouble.empty() ? "all working" : "some refused"; }
}  // namespace

void Benchmark::start(const Settings& s, View* view, Drive* drive) {
    s_ = s, view_ = view, drive_ = drive;
    applyPreset(s_, 1);
    s_.camera = 0, s_.power = 2, s_.tyreEffect = 0, s_.showFps = false;
    rows_.clear(), ms_.clear();
    scene_ = 0, t_ = 0, card_ = true, done_ = stopped_ = false;
    tempAtStart_ = batteryTemp(), phone_ = deviceInfo();
}

int Benchmark::next(int scene) const {
    if (cars <= 1) return scene + 1;
    for (int k : kFew)
        if (k > scene) return k;
    return kCount;
}

void Benchmark::begin() {
    const Scene& c = kScenes[scene_];
    s_.weather = c.weather, s_.tod = c.tod, s_.tyre = c.tyre;
    auto& all = view_->race.carsForReplay();
    all.resize(1), drive_->others = nullptr;
    drive_->start(&s_, false);
    drive_->skipIntro();
    drive_->setAutopilot(true);
    if (cars > 1) {
        std::vector<int> wear;
        for (int i = 0; i < cars; ++i) wear.push_back((s_.car + i) % kStockCars);
        setCarLiveries(wear);
        all.resize((size_t)cars, all[0]), drive_->others = [this] { putCarsAhead(*view_, 9); };
    }
    drive_->placeAt(600, 55);
    view_->fullPicture();
    ms_.clear(), t_ = 0, card_ = false;
}

bool Benchmark::frame(UI& ui, float dt) {
    if (done_) {
        results(ui);
        if (ui.outlined({ui.W() * 0.5f - 360, ui.H() - 110, 340, 62}, "SHARE")) shareText(report());
        const bool leave = ui.outlined({ui.W() * 0.5f + 20, ui.H() - 110, 340, 62}, "DONE") || IsKeyPressed(KEY_BACK) || IsKeyPressed(KEY_ESCAPE);
        ui.end2D();
        return !leave;
    }
    char b[160];
    if (card_) {  // said before the conditions load, which takes a moment
        BeginDrawing();
        ClearBackground(BLACK);
        ui.begin2D();
        std::snprintf(b, sizeof b, "BENCHMARK  %d / %d", scene_ + 1, kCount);
        ui.text(b, ui.W() * 0.5f, ui.H() * 0.45f, 34, Fade(WHITE, 0.6f), 1, 8);
        ui.text(kScenes[scene_].name, ui.W() * 0.5f, ui.H() * 0.52f, 56, WHITE, 1, 6);
        ui.end2D();
        if ((t_ += 1) >= 2) begin();  // (once the card is on the glass)
        return true;
    }
    BeginDrawing();
    const Drive::Out out = drive_->frame(ui, std::min(dt, 0.05f));
    t_ += dt;
    if (t_ > std::min(kWarm, seconds / 3)) ms_.push_back(1000 * dt);
    float sum = 0;
    for (float m : ms_) sum += m;
    const float fps = ms_.empty() ? 0 : 1000 * ms_.size() / std::max(sum, 1.0f);
    ui.begin2D();
    std::snprintf(b, sizeof b, "BENCHMARK %d / %d   %s", scene_ + 1, kCount, kScenes[scene_].name);
    ui.text(b, ui.W() * 0.5f, 50, 30, WHITE, 1, 4);
    std::snprintf(b, sizeof b, "%.0f FPS   %s   PAUSE TO STOP", fps, resolution().c_str());
    ui.text(ms_.empty() ? "GETTING UP TO SPEED" : b, ui.W() * 0.5f, 92, 26, Fade(WHITE, 0.75f), 1, 2);
    ui.end2D();
    if (t_ >= seconds) {
        std::sort(ms_.begin(), ms_.end());
        const size_t slow = std::max<size_t>(1, ms_.size() / 100);  // the slowest hundredth
        float worst = 0;
        for (size_t i = 0; i < slow && i < ms_.size(); ++i) worst += ms_[ms_.size() - 1 - i];
        Row r{kScenes[scene_].name, fps, worst > 0 ? 1000 * slow / worst : 0, batteryTemp(), thermalStatus()};
        auto at = [](const std::vector<float>& v, float share) { return v.empty() ? 0.0f : v[std::min(v.size() - 1, (size_t)(share * (float)v.size()))]; };
        TraceLog(LOG_INFO, "RRGO benchmark: %-20s %5.1f fps, slowest 1%% %5.1f, battery %.1f C, heat %d, median %.2f ms, p95 %.2f, p99 %.2f, worst %.1f, %d frames", r.name.c_str(), r.fps, r.low, r.temp, r.heat,
                 at(ms_, 0.5f), at(ms_, 0.95f), at(ms_, 0.99f), at(ms_, 1), (int)ms_.size());
        static std::vector<float> all;  // (every scene together: enough frames for the slowest thousandth)
        if (!scene_) all.clear();
        all.insert(all.end(), ms_.begin(), ms_.end()), std::sort(all.begin(), all.end());
        float tail = 0;
        const size_t few1000 = std::max<size_t>(1, all.size() / 1000);
        for (size_t i = 0; i < few1000 && i < all.size(); ++i) tail += all[all.size() - 1 - i];
        TraceLog(LOG_INFO, "RRGO benchmark so far: %d frames, median %.2f ms, p95 %.2f, p99 %.2f, slowest 0.1%% %.1f fps", (int)all.size(), at(all, 0.5f), at(all, 0.95f), at(all, 0.99f), tail > 0 ? 1000 * few1000 / tail : 0);
        rows_.push_back(r);
        if (shots) {
            Image im = LoadImageFromScreen();
            int size = 0;
            if (unsigned char* png = ExportImageToMemory(im, ".png", &size)) {
                if (FILE* f = std::fopen(TextFormat("%s/shot_%d.png", rrDataDir(), scene_ + 1), "wb")) std::fwrite(png, 1, (size_t)size, f), std::fclose(f);
                MemFree(png);
            }
            UnloadImage(im);
        }
        t_ = 0, card_ = true;
        static const char* const few = std::getenv("RR_BENCH_SCENES");  // (to look at the results without waiting for all)
        if ((scene_ = next(scene_)) >= (few ? std::atoi(few) : kCount)) finish();
    } else if (out == Drive::PAUSE) stopped_ = true, finish();
    return true;
}

void Benchmark::finish() {
    done_ = true, tempAtEnd_ = batteryTemp(), when_ = now();
    drive_->setAutopilot(false);
    if (cars > 1) drive_->others = nullptr, view_->race.carsForReplay().resize(1), setCarLiveries({s_.car});
    view_->quiet();
    if (FILE* f = std::fopen((std::string(rrDataDir()) + "/benchmark.txt").c_str(), "w")) {
        std::fputs(report().c_str(), f);
        std::fclose(f);
    }
}

// The 3D picture as it is drawn and the screen it is stretched over.
std::string Benchmark::resolution() const {
    char b[96];
    const float k = view_->scale();
    std::snprintf(b, sizeof b, "%.0f x %.0f (%.0f%%) ON %d x %d", k * GetScreenWidth(), k * GetScreenHeight(), 100 * k, GetScreenWidth(), GetScreenHeight());
    return b;
}

std::string Benchmark::report() const {
    char b[256];
    std::string s = "Raylib Racers GO " RR_VERSION ", benchmark" + std::string(stopped_ ? " (stopped early)" : "") + ", " + when_ + "\n" + phone_ + "\n";
    std::snprintf(b, sizeof b, "%s, graphics %s, screen up to %d Hz, shaders %s, %s, Ardennes Ring\n", resolution().c_str(), kQuality[std::clamp(view_->startedAs(), 0, 2)], screenBestHz(), shaders(), view_->cars()[s_.car].team.c_str());
    s += b;
    float sum = 0;
    for (const Row& r : rows_) sum += r.fps;
    std::snprintf(b, sizeof b, "Average %.0f FPS, battery %s to %s\n", rows_.empty() ? 0 : sum / rows_.size(), degrees(tempAtStart_).c_str(), degrees(tempAtEnd_).c_str());
    s += b;
    for (const Row& r : rows_) std::snprintf(b, sizeof b, "%s: %.0f FPS, slowest 1%% %.0f, %s, %s\n", r.name.c_str(), r.fps, r.low, degrees(r.temp).c_str(), heatName(r.heat)), s += b;
    if (s_.safe) s += "Safe graphics on\n";
    if (!gfx::gTrouble.empty()) s += "Shader trouble:\n" + gfx::gTrouble;
    return s;
}

void Benchmark::results(UI& ui) {
    BeginDrawing();
    ClearBackground(BLACK);
    ui.begin2D();
    const float W = ui.W(), mid = W * 0.5f, x[5] = {mid - 700, mid + 60, mid + 270, mid + 480, mid + 700};
    ui.text(stopped_ ? "BENCHMARK, STOPPED EARLY" : "BENCHMARK", mid, 46, 42, WHITE, 1, 10);
    ui.text("RAYLIB RACERS GO " RR_VERSION, x[0], 46, 28, WHITE, 0, 2);
    ui.text(when_, x[4], 46, 26, Fade(WHITE, 0.85f), 2, 1);
    const Color dim = Fade(WHITE, 0.55f);
    float sum = 0;
    for (const Row& r : rows_) sum += r.fps;
    char b[200];
    std::snprintf(b, sizeof b, "%s   GRAPHICS %s   AVERAGE %.0f FPS   BATTERY %s TO %s", resolution().c_str(), kQuality[std::clamp(view_->startedAs(), 0, 2)], rows_.empty() ? 0 : sum / rows_.size(), degrees(tempAtStart_).c_str(), degrees(tempAtEnd_).c_str());
    view_->quiet();
    ui.text(phone_, mid, 92, 28, Fade(WHITE, 0.85f), 1, 1);
    ui.text(b, mid, 126, 25, dim, 1, 2);
    std::snprintf(b, sizeof b, "%s   ARDENNES RING   SCREEN UP TO %d HZ   SHADERS %s", view_->cars()[s_.car].team.c_str(), screenBestHz(), shaders());
    for (char* c = b; *c; ++c)
        if (*c >= 'a' && *c <= 'z') *c -= 32;
    ui.text(b, mid, 158, 25, dim, 1, 2);
    const char* const head[5] = {"CONDITIONS", "FPS", "SLOWEST 1%", "BATTERY", "HEAT"};
    for (int k = 0; k < 5; ++k) ui.text(head[k], x[k], 204, 24, dim, k ? 2 : 0, 2);
    ui.line({x[0], 226}, {x[4], 226}, 1.5f, dim);
    for (size_t i = 0; i < rows_.size(); ++i) {
        const Row& r = rows_[i];
        const float y = 266 + 65.5f * i;
        // (below 50 yellow, below 40 red)
        const Color c = r.fps < 40 ? Color{235, 60, 50, 255} : r.fps < 50 ? Color{245, 195, 50, 255} : WHITE;
        ui.text(r.name, x[0], y, 30, WHITE, 0, 2);
        std::snprintf(b, sizeof b, "%.0f", r.fps);
        ui.text(b, x[1], y, 34, c, 2);
        std::snprintf(b, sizeof b, "%.0f", r.low);
        ui.text(b, x[2], y, 30, Fade(WHITE, 0.8f), 2);
        ui.text(degrees(r.temp), x[3], y, 30, Fade(WHITE, 0.8f), 2);
        ui.text(heatName(r.heat), x[4], y, 30, r.heat >= 3 ? Color{235, 60, 50, 255} : Fade(WHITE, 0.8f), 2);
    }
}

// ---------------------------------------------------------------- one setting at a time
namespace {
typedef Renderer::Budget B;
struct Variant { const char* name; void (*set)(B&); };
const Variant kVariants[] = {
    {"as it is", [](B&) {}},
    {"no edge smoothing", [](B& b) { b.msaa = 1; }},
    {"a tiny picture", [](B& b) { b.scale *= 0.3f; }},
    {"no trees", [](B& b) { b.leaveOut = 1; }},
    {"with what hills hide", [](B& b) { b.leaveOut = 64; }},
    {"no scenery, no trees", [](B& b) { b.leaveOut = 2; }},
    {"no car", [](B& b) { b.leaveOut = 4; }},
    {"no scenery shadows", [](B& b) { b.leaveOut = 8; }},
    {"no car shadow", [](B& b) { b.leaveOut = 128; }},
    {"no shadows drawn", [](B& b) { b.leaveOut = 8 | 128; }},  // (they are still looked up, in empty maps)
    {"no wet road, no floodlights", [](B& b) { b.leaveOut = 256; }},
    {"no figures, no buttons", [](B& b) { b.leaveOut = 32; }},
    {"as it is, again", [](B&) {}},
    {"picture 3/4, in part", [](B& b) { b.scale *= 0.75f; }},  // (what the governor does; the difference to the next is what the parts cost)
    {"picture 3/4, own size", [](B& b) { b.scale *= 0.75f, b.room = 0; }},
    {"no sky, no fences", [](B& b) { b.leaveOut = 16; }},
};
constexpr int kVariantCount = (int)(sizeof kVariants / sizeof kVariants[0]), kRounds = 4;
}  // namespace

void Compare::start(View* view, Drive* drive, const Settings& s) {
    view_ = view, drive_ = drive, s_ = s;
    ms_.assign(kVariantCount, {});
    view_->fullPicture();
    drive_->start(&s_, false);
    drive_->skipIntro();
    drive_->setAutopilot(true);
}

bool Compare::frame(UI& ui, float dt) {
    if ((t_ += dt) > seconds) {
        if (++turn_ >= kVariantCount * kRounds) {
            for (int i = 0; i < kVariantCount; ++i) {
                float sum = 0;
                for (float m : ms_[i]) sum += m;
                TraceLog(LOG_INFO, "RRGO compare: %-28s %.2f ms", kVariants[i].name, sum / std::max<size_t>(ms_[i].size(), 1));
            }
            TraceLog(LOG_INFO, "RRGO compare: done, weather %d, time %d, picture %.0f%%, battery %.1f C, heat %d", s_.weather, s_.tod, 100 * view_->plain().scale, batteryTemp(), thermalStatus());
            return false;
        }
        t_ = 0;
        view_->r.budget = view_->plain();
        // (each round starts one further on, so that none always follows the same one)
        kVariants[(turn_ + turn_ / kVariantCount) % kVariantCount].set(view_->r.budget);
        drive_->placeAt(600, 55);
    }
    if (t_ > 0.27f * seconds) ms_[(turn_ + turn_ / kVariantCount) % kVariantCount].push_back(1000 * dt);
    BeginDrawing();
    drive_->frame(ui, std::min(dt, 0.05f));
    return true;
}
