#include "lab.hpp"

#include "effects.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "gfx.hpp"
#include "liveries.hpp"
#include "platform.hpp"

#ifndef RR_VERSION
#define RR_VERSION "?"
#endif

namespace {
double wall() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double spent(clockid_t which) {
    timespec t{};
    clock_gettime(which, &t);
    return 1e3 * (double)t.tv_sec + 1e-6 * (double)t.tv_nsec;
}
// Of /proc/self/status, MB.
int memory(const char* what) {
    std::ifstream in("/proc/self/status");
    for (std::string l; std::getline(in, l);)
        if (!l.compare(0, std::strlen(what), what)) return std::atoi(l.c_str() + std::strlen(what) + 1) / 1024;
    return 0;
}
const std::pair<const char*, int> kKinds[] = {
    {"road", gfx::Lab::ROAD}, {"paint", gfx::Lab::PAINT}, {"kerbs", gfx::Lab::KERBS}, {"barriers", gfx::Lab::BARRIERS}, {"ground", gfx::Lab::GROUND}, {"farland", gfx::Lab::FARLAND},
    {"structures", gfx::Lab::STRUCTURES}, {"props", gfx::Lab::PROPS}, {"signs", gfx::Lab::SIGNS}, {"crowd", gfx::Lab::CROWD}, {"glass", gfx::Lab::GLASS}, {"buildings", gfx::Lab::BUILDINGS},
    {"marks", gfx::Lab::MARKS}, {"lamps", gfx::Lab::LAMPS}};
std::vector<std::string> split(const std::string& s, char by) {
    std::vector<std::string> out;
    std::stringstream in(s);
    for (std::string w; std::getline(in, w, by);)
        if (!w.empty()) out.push_back(w);
    return out;
}
std::string passText() {
    std::string s;
    char b[80];
    for (const auto& p : gfx::prof::passes())
        if (p.frames) std::snprintf(b, sizeof b, "%s%s=%.3f", s.empty() ? "" : ";", p.name, p.ms), s += b;
    return s;  // (added up; divided by the frames where it is used)
}
}  // namespace

float Timed::mean() const {
    double sum = 0;
    for (float m : ms) sum += m;
    return ms.empty() ? 0 : (float)(sum / (double)ms.size());
}
float Timed::at(float share) const {
    if (ms.empty()) return 0;
    std::vector<float> s = ms;
    std::sort(s.begin(), s.end());
    return s[std::min(s.size() - 1, (size_t)(share * (float)s.size()))];
}

bool labSet(Renderer::Budget& b, const std::string& key, const std::string& value, bool* display) {
    const float v = (float)std::atof(value.c_str());
    const int n = (int)v;
    gfx::Lab& l = gfx::lab;
    auto is = [&](const char* k) { return key == k; };
    if (is("msaa")) b.msaa = n;
    else if (is("scale")) b.scale = v / 100;  // (% of the screen's side)
    else if (is("edges")) b.edges = n;  // (0 none, 1 quick, 2 fine; with msaa=1)
    else if (is("sharpen")) b.upscale = v;
    else if (is("blur")) b.motionBlur = n != 0;
    else if (is("ao")) b.ao = n != 0;
    else if (is("hazeblur")) b.hazeBlur = n != 0;
    else if (is("compact")) b.compact = n != 0;
    else if (is("lights")) b.lights = n;
    else if (is("reach")) b.nearReach = v;
    else if (is("far")) b.farReach = v;
    else if (is("trees")) b.treeReach = v;
    else if (is("nearevery")) b.nearEvery = std::max(1, n);
    else if (is("leave")) b.leaveOut |= (unsigned)n;
    else if (is("display")) { if (display) *display = n != 0; }
    else if (is("bloom")) l.bloom = v;
    else if (is("grade")) l.grade = v;
    else if (is("vignette")) l.vignette = v;
    else if (is("flattone")) l.flatTone = n != 0;
    else if (is("sky")) l.noSky = !n;
    else if (is("marks")) l.noMarks = !n;
    else if (is("spray")) l.noSpray = !n;
    else if (is("dust")) Effects::hideDust = !n;
    else if (is("halos")) l.noHalos = !n;
    else if (is("rain")) l.noRain = !n;
    else if (is("texture")) l.texture = value == "1x1";
    else if (is("level")) l.level = n;
    else if (is("mips")) l.mips = n;
    else if (is("aniso")) l.aniso = n;
    else if (is("carshadow")) l.carShadow = value == "full" ? 1 : value == "box" ? 2 : value == "simple" ? 3 : value == "simplefar" ? 4 : 0;
    else if (is("carlod")) l.carLodOld = !n;  // (0: as up to 0.7)
    else if (is("carparts")) l.carParts = n;
    else if (is("onlycar")) l.onlyCar = n;
    else if (is("notcar")) l.notCar = n;
    else if (is("nearradius")) l.nearRadius = v;
    else if (is("nearmap")) l.shadowMap[0] = n;
    else if (is("farmap")) l.shadowMap[1] = n;
    else if (is("carmap")) l.shadowMap[2] = n;
    else if (is("shader")) {
        for (const std::string& w : split(value, '+')) l.shader += (l.shader.empty() ? "" : " ") + w;
    } else if (is("hide")) {
        for (const std::string& w : split(value, '+')) {
            if (w == "trees") { b.leaveOut |= 1; continue; }
            bool known = false;
            for (const auto& [k, kind] : kKinds)
                if (w == k) l.hide |= 1u << kind, known = true;
            if (!known) return false;
        }
    } else return false;
    return true;
}

void labSetAll(Renderer::Budget& b, const std::string& changes, bool* display) {
    std::stringstream in(changes);
    for (std::string w; in >> w;) {
        const size_t eq = w.find('=');
        if (eq == std::string::npos || !labSet(b, w.substr(0, eq), w.substr(eq + 1), display)) TraceLog(LOG_WARNING, "RRGO lab: what is \"%s\"?", w.c_str());
    }
}

// ---------------------------------------------------------------- the tests

// The file:  "rounds N", "seconds S", "shots 0/1" for all of it; "group NAME" and lines of tests below it; "place NAME key=value ... : GROUP GROUP ..."
// A test:    "the name | key=value key=value".    # starts a remark.
bool Lab::start(View* view, Drive* drive, const Settings& s, const std::string& name) {
    view_ = view, drive_ = drive, s_ = s, name_ = name, dir_ = sharedDir() + "/lab";
    std::ifstream in(dir_ + "/" + name + ".txt");
    if (!in) in.clear(), in.open("assets/lab/" + name + ".txt");
    if (!in) in.clear(), in.open("mobile/assets/lab/" + name + ".txt");
    if (!in) { TraceLog(LOG_ERROR, "RRGO lab: no list of tests called %s", name.c_str()); return false; }
    std::map<std::string, std::vector<Test>> groups;
    std::string group;
    for (std::string line; std::getline(in, line);) {
        line = line.substr(0, line.find('#'));
        while (!line.empty() && std::isspace((unsigned char)line.back())) line.pop_back();
        if (line.empty()) continue;
        std::stringstream words(line);
        std::string first;
        words >> first;
        if (const size_t bar = line.find('|'); bar != std::string::npos) {
            std::string n = line.substr(0, bar);
            while (!n.empty() && n.back() == ' ') n.pop_back();
            groups[group].push_back({n.substr(std::min(n.find_first_not_of(' '), n.size())), line.substr(bar + 1)});
        } else if (first == "rounds") words >> rounds_;
        else if (first == "seconds") words >> seconds_;
        else if (first == "shots") words >> shots_;
        else if (first == "norest") words >> noRest_;
        else if (first == "group") words >> group;
        else if (first == "place") {
            Place p;
            words >> p.name;
            p.tests.push_back({"as it is", ""});
            bool which = false;
            for (std::string w; words >> w;) {
                if (w == ":") which = true;
                else if (which) {
                    if (!groups.count(w)) TraceLog(LOG_WARNING, "RRGO lab: no group %s", w.c_str());
                    p.tests.insert(p.tests.end(), groups[w].begin(), groups[w].end());
                } else if (const size_t eq = w.find('='); eq != std::string::npos) p.at[w.substr(0, eq)] = w.substr(eq + 1);
            }
            places_.push_back(p);
        } else TraceLog(LOG_WARNING, "RRGO lab: cannot read \"%s\"", line.c_str());
    }
    std::error_code ec;
    std::filesystem::create_directories(dir_ + "/shots", ec);
    applyPreset(s_, 1);
    s_.power = 2, s_.tyreEffect = 0, s_.showFps = false, s_.vibrate = 0;
    if (FILE* f = std::fopen((dir_ + "/" + name_ + ".csv").c_str(), "w")) {
        std::fprintf(f, "# %s, version %s, quality %d, window %d x %d\n", deviceInfo().c_str(), RR_VERSION, s_.quality, GetScreenWidth(), GetScreenHeight());
        std::fputs("row,place,test,changes,round,timers,frames,mean_ms,median_ms,p95_ms,p99_ms,most_ms,main_cpu_ms,all_cpu_ms,until_swap_ms,draws_shadow,draws_scene,draws_other,ktris_shadow,ktris_scene,ktris_other,"
                   "materials,lights,footprints,picture_w,picture_h,memory_mb,battery_c,thermal,headroom,passes_ms\n", f);
        std::fclose(f);
    } else { TraceLog(LOG_ERROR, "RRGO lab: cannot write to %s", dir_.c_str()); return false; }
    TraceLog(LOG_INFO, "RRGO lab: %s, %d places, results in %s", name.c_str(), (int)places_.size(), dir_.c_str());
    go();
    return true;
}

// More cars, in two files in front of the one that is driven, at its speed.
void putCarsAhead(View& view, float gap) {
    auto& all = view.race.carsForReplay();
    const rr::Track& tr = view.race.track();
    for (int i = 1; i < (int)all.size(); ++i) {
        rr::Car& c = all[i];
        c = all[0];
        const float s = std::fmod(all[0].trackS + gap * (float)((i + 1) / 2), tr.length()), lat = i & 1 ? 2.6f : -2.6f;
        const rr::Vec2 d = tr.dirAt(s);
        c.state.pos = tr.pointAt(s, lat), c.state.yaw = std::atan2(d.y, d.x), c.state.yawRate = 0;
        c.trackS = s, c.lateral = lat;
    }
}

void Lab::go() {
    gfx::lab = gfx::Lab();
    if (++place_ >= (int)places_.size()) return;
    const Place& p = places_[place_];
    auto num = [&](const char* k, float otherwise) { const auto it = p.at.find(k); return it == p.at.end() ? otherwise : (float)std::atof(it->second.c_str()); };
    s_.weather = (int)num("weather", 0), s_.tod = (int)num("time", 0), s_.camera = (int)num("cam", 0), s_.car = (int)num("car", 7);
    s_.tyre = s_.weather >= W_RAIN ? TY_WET : s_.weather == W_DAMP ? TY_INTER : TY_MEDIUM;
    Effects::dustTest = num("dust", 0) > 0, Effects::thinDust = num("dust", 0) != 1;  // (1: thrown up the old way, 2: the new way)
    cars_ = (int)num("cars", 1), gap_ = num("gap", 9);
    auto& all = view_->race.carsForReplay();
    all.resize(1);
    drive_->others = nullptr;
    drive_->start(&s_, false);
    drive_->skipIntro();
    drive_->setAutopilot(true);
    std::vector<int> wear;
    for (int i = 0; i < cars_; ++i) wear.push_back((s_.car + i) % kStockCars);
    setCarLiveries(wear);
    if (cars_ > 1) all.resize((size_t)cars_, all[0]), drive_->others = [this] { putCarsAhead(*view_, gap_); };
    drive_->placeAt(num("s", 600), num("speed", 55));
    view_->fullPicture();
    settle_ = (int)num("frames", 75), round_ = 0, turn_ = -1;
    TraceLog(LOG_INFO, "RRGO lab: place %d of %d, %s, %d tests", place_ + 1, (int)places_.size(), p.name.c_str(), (int)p.tests.size());
}

void Lab::begin() {
    const int n = (int)places_[place_].tests.size();
    if (turn_ < 0 || ++turn_ >= (int)order_.size()) {
        if (turn_ >= 0) ++round_;
        // round 0 makes the programs and the pictures, then `rounds_` are timed, then one with the graphics chip's own clock
        turn_ = 0, order_.clear();
        if (round_ > rounds_ + 1) { go(); return; }
        if (!round_) for (int i = 0; i < n; ++i) order_.push_back(i);
        else {
            order_.push_back(0);
            for (int i = 1; i < n; ++i) {
                // (each round starts somewhere else and every other one goes the other way: none always follows the same one)
                const int k = (i - 1 + (round_ - 1) * (n - 1) / std::max(1, rounds_)) % (n - 1);
                order_.push_back(1 + (round_ & 1 ? k : n - 2 - k));
                if (i % 6 == 0 || i == n - 1) order_.push_back(0);
            }
        }
    }
    const Test& t = places_[place_].tests[order_[turn_]];
    gfx::lab = gfx::Lab();
    gfx::lab.motion = 55.0f / 60;
    Effects::hideDust = false;
    display_ = true;
    view_->r.budget = view_->plain();
    labSetAll(view_->r.budget, t.changes, &display_);
    // (a picture of another size than there is room for: that room is made, as a build with that size would have it)
    if (view_->r.budget.scale != view_->plain().scale) view_->r.budget.room = view_->r.budget.scale;
    if (timers_) gfx::prof::passTimers(false), timers_ = false;
    t_.clear(), since_ = 0, warm_ = 0, skip_ = round_ ? 6 : 10;  // (a phone shows, and a picture of it holds, what was drawn some frames ago)
}

static void savePicture(const std::string& dir, Image& im, const std::string& name) {
    std::string f = name;
    for (char& c : f)
        if (!std::isalnum((unsigned char)c) && c != '.') c = '_';
    int size = 0;
    if (unsigned char* png = ExportImageToMemory(im, ".png", &size)) {
        if (FILE* out = std::fopen((dir + "/shots/" + f + ".png").c_str(), "wb")) std::fwrite(png, 1, (size_t)size, out), std::fclose(out);
        MemFree(png);
    }
}

void Lab::picture(const std::string& name) {
    auto save = [this](Image& i, const std::string& n) { savePicture(dir_, i, n); };
    Image im = LoadImageFromScreen();
    if (shots_ > 1) {  // the middle as the screen shows it, pixel for pixel: the car and the road ahead
        Image part = ImageFromImage(im, {im.width * 0.5f - 600, im.height * 0.5f - 330, 1200, 660});
        ImageFormat(&part, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        save(part, name + "__close");
        UnloadImage(part);
    }
    ImageResize(&im, 1200, 1200 * im.height / std::max(1, im.width));
    ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    save(im, name);
    UnloadImage(im);
}

void Lab::note() {
    const Place& p = places_[place_];
    const Test& t = p.tests[order_[turn_]];
    const double n = std::max<double>(1, (double)t_.ms.size());
    const gfx::Counts& c = gfx::counts;
    std::string changes = t.changes;
    std::replace(changes.begin(), changes.end(), ',', ' ');
    const auto& b = view_->r.budget;
    if (timers_) gfx::prof::passTimers(false);
    if (FILE* f = std::fopen((dir_ + "/" + name_ + ".csv").c_str(), "a")) {
        std::fprintf(f, "%d,%s,%s,%s,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,", ++row_, p.name.c_str(), t.name.c_str(), changes.c_str(), round_, (int)timers_, (int)t_.ms.size(), t_.mean(), t_.at(0.5f), t_.at(0.95f),
                     t_.at(0.99f), t_.at(1), t_.cpu / n, t_.all / n, t_.hand / n);
        std::fprintf(f, "%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%lld,%lld,%d,%d,%d,%.1f,%d,%.2f,%s\n", c.draws[0] / n, c.draws[1] / n, c.draws[2] / n, c.tris[0] / n / 1000, c.tris[1] / n / 1000, c.tris[2] / n / 1000,
                     c.materials / n, c.lights, c.footprints, (int)(GetScreenWidth() * b.scale + 0.5f), (int)(GetScreenHeight() * b.scale + 0.5f), memory("VmRSS:"), batteryTemp(), thermalStatus(), thermalHeadroom(0),
                     timers_ ? passText().c_str() : "");
        std::fclose(f);
    }
    timers_ = false;
}

bool Lab::frame(UI& ui) {
    if (place_ >= (int)places_.size()) {
        if (timers_) gfx::prof::passTimers(false), timers_ = false;
        gfx::lab = gfx::Lab();
        drive_->others = nullptr, drive_->setAutopilot(false);
        view_->race.carsForReplay().resize(1);
        setCarLiveries({s_.car});
        view_->fullPicture();
        TraceLog(LOG_INFO, "RRGO lab: done, %d rows, battery %.1f C, heat %d", row_, batteryTemp(), thermalStatus());
        BeginDrawing();
        ClearBackground(BLACK);
        return false;
    }
    const double now = wall();
    if (rest_ > 0) {  // letting it cool: a dark screen, hardly any work
        BeginDrawing();
        ClearBackground(BLACK);
        ui.begin2D();
        ui.text("COOLING DOWN", ui.W() * 0.5f, ui.H() * 0.5f, 40, Fade(WHITE, 0.5f), 1, 6);
        ui.end2D();
        WaitTime(0.25);
        if (now > rest_ || (thermalStatus() < 1 && batteryTemp() < 37.5f)) rest_ = 0, turn_ = turn_ < 0 ? -1 : turn_, last_ = 0, skip_ = 20;
        return true;
    }
    if (settle_ > 0) {  // on its way to the spot, in even steps, so that it is the same spot each time
        BeginDrawing();
        drive_->frame(ui, 1.0f / 60);
        if (--settle_ == 0) begin();
        last_ = 0;
        return true;
    }
    const double cpu = spent(CLOCK_THREAD_CPUTIME_ID), all = spent(CLOCK_PROCESS_CPUTIME_ID);
    if (last_ > 0 && skip_ <= 0) {
        t_.ms.push_back((float)(now - last_)), t_.cpu += cpu - cpu0_, t_.all += all - all0_;
        since_ += now - last_;
    } else if (last_ > 0 && round_) warm_ += (float)(now - last_);
    last_ = now, cpu0_ = cpu, all0_ = all;
    const bool over = round_ ? since_ >= 1000 * seconds_ && t_.ms.size() >= 12 : skip_ <= 0;
    if (over) {
        const int was = place_;
        static int troubles = gfx::gTroubles;
        if (gfx::gTroubles != troubles) {  // (its figures mean nothing then: another shader stood in for ours)
            troubles = gfx::gTroubles;
            if (FILE* f = std::fopen((dir_ + "/" + name_ + ".csv").c_str(), "a"))
                std::fprintf(f, "# SHADER TROUBLE in %s, %s\n", places_[place_].name.c_str(), places_[place_].tests[order_[turn_]].name.c_str()), std::fclose(f);
        }
        if (round_) note();
        else if (shots_) picture(places_[place_].name + "__" + places_[place_].tests[order_[turn_]].name);
        const int heat = thermalStatus();
        begin();
        last_ = 0;
        if (place_ != was) return true;
        if (round_ && (noRest_ ? heat >= 4 || batteryTemp() > 42.5f : heat >= 2 || batteryTemp() > 41.5f)) { TraceLog(LOG_INFO, "RRGO lab: cooling down from %.1f C, heat %d", batteryTemp(), heat), rest_ = now + 240000; return true; }
    }
    if (skip_ > 0) --skip_;
    if (skip_ <= 0 && round_ && warm_ < 250 && t_.ms.empty()) skip_ = 1;  // (at least a quarter of a second for the chip to get used to it)
    if (skip_ <= 0 && t_.ms.empty() && round_) {
        gfx::counts = gfx::Counts();
        t_.hand = 0;
        if (round_ == rounds_ + 1 && !timers_) timers_ = gfx::prof::passTimers(true);
        if (round_ == rounds_ + 1 && !timers_) { go(); return true; }  // (the chip has no clock to ask: that round is left out)
    }
    BeginDrawing();
    drive_->frozen(ui, display_);
    gfx::prof::pass(nullptr);
    if (skip_ <= 0) t_.hand += wall() - now;
    return true;
}

// ---------------------------------------------------------------- by hand

namespace {
struct Switch { const char* name; const char* changes; };
const Switch kSwitches[] = {
    {"Edge smoothing", "msaa=1"}, {"Motion blur", "blur=0"}, {"Bloom", "bloom=0"}, {"Colour grade", "flattone=1"}, {"Sharp enlarging", "sharpen=0"}, {"Driving display", "display=0"},
    {"All lighting", "shader=UNLIT"}, {"Sunlight", "shader=NO_SUN"}, {"Sky light", "shader=NO_AMBIENT"}, {"Reflections", "shader=NO_REFLECTION"}, {"Haze", "shader=NO_FOG"}, {"Normal maps", "shader=NO_NORMALMAP"},
    {"Shadow look-up", "shader=NO_SHADOW"}, {"Contact shadow", "shader=NO_CONTACT"}, {"Car shadow map", "leave=128"}, {"Scenery shadow maps", "leave=8"},
    {"Lamp highlights", "shader=NO_GLINTS"}, {"Lamp shadows", "shader=NO_FAN"}, {"Wet road", "shader=NO_WET"}, {"Wet reflections", "shader=NO_WETMIRROR"}, {"Spray", "spray=0"}, {"Rain", "rain=0"}, {"Lamp halos", "halos=0"},
    {"Cars", "leave=4"}, {"Trees", "hide=trees"}, {"Ground", "hide=ground+farland"}, {"Road", "hide=road+paint"}, {"Barriers", "hide=barriers"}, {"Buildings", "hide=structures+buildings+glass"},
    {"Spectators", "hide=crowd"}, {"Signs", "hide=signs"}, {"Small things", "hide=props+kerbs+lamps+marks"}, {"Sky", "sky=0"}, {"Skid marks", "marks=0"}, {"Surface pictures", "texture=1x1"}, {"Half-size pictures", "level=1"},
    {"Picture 50%", "scale=50"}, {"Picture 80%", "scale=80"}};
constexpr int kSwitchCount = (int)(sizeof kSwitches / sizeof kSwitches[0]);
}  // namespace

void Profiler::before(View* view) {
    const double now = wall(), cpu = spent(CLOCK_THREAD_CPUTIME_ID), all = spent(CLOCK_PROCESS_CPUTIME_ID);
    if (on && last_ > 0) now_.ms.push_back((float)(now - last_)), now_.cpu += cpu - cpu0_, now_.all += all - all0_;
    last_ = now, cpu0_ = cpu, all0_ = all;
    if (set_.empty()) set_.assign(kSwitchCount, 0);
    if (!on) return;
    gfx::lab = gfx::Lab();
    view->r.budget = view->plain();
    for (int i = 0; i < kSwitchCount; ++i)
        if (set_[i]) labSetAll(view->r.budget, kSwitches[i].changes);
    if (view->r.budget.scale != view->plain().scale) view->r.budget.room = view->r.budget.scale;
}

void Profiler::draw(UI& ui, View* view) {
    gfx::prof::pass(nullptr);
    ui.begin2D();
    const float W = ui.W();
    if (ui.outlined({W * 0.5f - 75, 16, 150, 52}, on ? "CLOSE" : "LAB")) {
        on = !on, last_ = 0, now_.clear(), lines_.clear();
        timers_ = gfx::prof::passTimers(on) && on;
        gfx::counts = gfx::Counts();
        if (!on) gfx::lab = gfx::Lab(), view->r.budget = view->plain();
    }
    if (!on) { ui.end2D(); return; }
    if (wall() > next_ && now_.ms.size() > 5) {
        next_ = wall() + 1000;
        const double n = (double)now_.ms.size();
        const gfx::Counts& c = gfx::counts;
        char b[200];
        lines_.clear();
        auto say = [&](auto... a) { std::snprintf(b, sizeof b, a...), lines_.push_back(b); };
        say("%.1f ms   median %.1f   p95 %.1f   p99 %.1f", now_.mean(), now_.at(0.5f), now_.at(0.95f), now_.at(0.99f));
        say("main thread %.1f ms   all threads %.1f ms", now_.cpu / n, now_.all / n);
        double gpu = 0;
        for (const auto& p : gfx::prof::passes()) gpu += p.ms / n;
        if (timers_) say("graphics chip %.1f ms, of it", gpu);
        else say("%s", "(this chip does not time its passes)");
        for (const auto& p : gfx::prof::passes()) say("   %.2f  %s", p.ms / n, p.name);
        say("draws %.0f scene, %.0f shadows, %.0f other", c.draws[1] / n, c.draws[0] / n, c.draws[2] / n);
        say("triangles %.0f k scene, %.0f k shadows", c.tris[1] / n / 1000, c.tris[0] / n / 1000);
        say("materials %.0f   lights %lld   memory %d MB", c.materials / n, c.lights, memory("VmRSS:"));
        say("battery %.1f C   heat %d   picture %d x %d", batteryTemp(), thermalStatus(), (int)(GetScreenWidth() * view->r.budget.scale + 0.5f), (int)(GetScreenHeight() * view->r.budget.scale + 0.5f));
        // (a line a second, to look at later)
        std::string off;
        for (int i = 0; i < kSwitchCount; ++i)
            if (set_[i]) off += std::string(off.empty() ? "" : "; ") + kSwitches[i].name;
        std::error_code ec;
        std::filesystem::create_directories(sharedDir() + "/lab", ec);
        if (FILE* f = std::fopen((sharedDir() + "/lab/by_hand.csv").c_str(), "a"))
            std::fprintf(f, "%.0f,%.3f,%.3f,%.3f,%.3f,%.3f,%.1f,%.1f,%.1f,%s,%s\n", wall(), now_.mean(), now_.at(0.5f), now_.at(0.95f), now_.cpu / n, gpu, c.draws[1] / n, c.tris[1] / n / 1000, batteryTemp(), off.c_str(), passText().c_str()), std::fclose(f);
        now_.clear();
        gfx::counts = gfx::Counts();
        if (timers_) gfx::prof::passTimers(true);
    }
    const float h = 30;
    DrawRectangleRec({16, 90, 600, 26 + h * (float)lines_.size()}, Fade(BLACK, 0.62f));
    for (size_t i = 0; i < lines_.size(); ++i) ui.text(lines_[i], 32, 118 + h * (float)i, 25, WHITE);
    if (ui.outlined({W * 0.5f + 95, 16, 200, 52}, list_ ? "HIDE LIST" : "SWITCHES")) list_ = !list_;
    if (list_) {
        constexpr int kColumns = 3;
        const int rows = (kSwitchCount + kColumns - 1) / kColumns;
        const float x0 = W - 16 - kColumns * 300, rh = 62;
        DrawRectangleRec({x0, 90, kColumns * 300.0f, rows * rh + 12}, Fade(BLACK, 0.72f));
        for (int i = 0; i < kSwitchCount; ++i) {
            const Rectangle r = {x0 + 300 * (float)(i / rows), 96 + rh * (float)(i % rows), 300, rh};
            if (ui.tapped(r)) set_[i] = !set_[i], now_.clear();
            const bool picture = !std::strncmp(kSwitches[i].name, "Picture", 7) || !std::strncmp(kSwitches[i].name, "Half", 4);  // (these are switched on, the rest off)
            const bool lit = picture ? set_[i] : !set_[i];
            DrawCircleV({r.x + 26, r.y + rh / 2}, 10, lit ? Color{90, 200, 110, 255} : Color{200, 70, 60, 255});
            ui.text(kSwitches[i].name, r.x + 48, r.y + rh / 2, 26, Fade(WHITE, lit ? 1.0f : 0.6f));
        }
    }
    ui.end2D();
}
