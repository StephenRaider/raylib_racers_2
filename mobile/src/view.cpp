#include "view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "effects.hpp"
#include "liveries.hpp"
#include "mini_json.hpp"
#include "pacer.hpp"
#include "platform.hpp"
#include "raymath.h"

namespace {
// What each quality level pays for. Scale is of a 1080-line picture.
struct Tier { float scale; int msaa, detail, nearMap, farMap, carMap; bool ao, blur, haze; float nearReach, farReach; int nearEvery = 2; bool farWhole = false; int edges = 0; float trees = 1; int mips = 4; };
Tier kTiers[3] = {
    {0.60f, 1, 0, 1024, 2048, 512, false, false, false, 0.30f, 0.55f, 2, true, 2, 0.45f, 2},
    {0.65f, 1, 1, 2048, 2048, 1024, false, true, false, 0.85f, 1.0f, 2, true, 2, 0.85f},
    {0.90f, 1, 2, 2048, 2048, 1024, false, true, false, 1.0f, 1.0f, 2, false, 2},
};
bool gWide = false, gNightTrees = true;
}  // namespace

bool View::init(const rr::Track& track, const rr::CarParams& car, const std::string& assets, const std::string& ownAssets, int quality, std::string* err) {
    assets_ = assets, own_ = ownAssets;
    loadStockCars(assets);
    std::vector<CarLivery> table;
    for (int m = 1; m <= kStockCars; ++m) {
        char p[96];
        std::snprintf(p, sizeof p, "/cars/f1_2013_%02d/car.json", m);
        std::ifstream in(assets + p);
        std::stringstream ss;
        ss << in.rdbuf();
        CarInfo c;
        const mjson::Value j = mjson::parse(ss.str());
        c.team = j["livery_of"].str(), c.number = (int)j["number"].num(m);
        if (c.team.empty()) c.team = "Car " + std::to_string(m);
        c.colour = stockColour(m);
        cars_.push_back(c);
        CarLivery l;
        l.team = l.key = c.team, l.number = c.number, l.color = c.colour, l.model = m;
        table.push_back(l);
    }
    setLiveryTable(table);
    race.setupPractice(track, car);
    setCarLiveries({0});
    car_ = 0;

    const Tier& t = kTiers[std::clamp(quality, 0, 2)];
    r.budget.detail = t.detail;
    r.budget.nearMap = t.nearMap, r.budget.farMap = t.farMap, r.budget.carMap = t.carMap, r.budget.farWhole = t.farWhole;
    reach_ = t.nearReach, r.budget.farReach = t.farReach;
    r.budget.tvCameras = false;
    r.budget.compact = !gWide;
    r.budget.lights = quality == 0 ? 3 : quality == 1 ? 6 : 12;
    r.budget.keepCars = quality > 0 ? 3 : 1;  // (some 65 MB each)
    gfx::gMips = t.mips;  // (before the pictures load)
    setQuality(quality), started_ = quality_, startedSafe_ = gfx::gSafe;
    if (!r.init(track, 1, assets, err)) return false;
    base_ = r.presets();

    audio.engine = EngineSynth::V8;
    audio.heightOf = carHeightForSound;
    audio.setReverb(0.22f);
    audio.setExhaustImpulse(loadExhaustImpulse(assets), 1.5f);
    audio.setMaster(0.6f);
    audio.init();
    return true;
}

void View::shutdown() {
    audio.shutdown();
    r.shutdown();
}

void View::setQuality(int quality) {
    // (a level holds whole from the start of the game to its end: half of it could change while running, which mixed two levels)
    quality_ = started_ >= 0 ? started_ : std::clamp(quality, 0, 2);
    const Tier& t = kTiers[quality_];
    static const float kSizes[4] = {0, 0.80f, 0.65f, 0.50f};
    const Governor::Look look = governor_.look();
    const float lines = 1080.0f / std::max(1, GetScreenHeight()), full = std::min(1.0f, (size_ ? kSizes[size_] : t.scale) * lines);
    r.budget.scale = full * (size_ ? 1.0f : look.scale);
    r.budget.room = full;  // (made this large once; a smaller picture uses a part of it, so that changing it costs nothing)
    r.budget.nearReach = reach_ * look.reach;
    r.budget.ao = t.ao, r.budget.motionBlur = t.blur && blur_, r.budget.upscale = 1.6f, r.budget.hazeBlur = t.haze;
    r.budget.nearEvery = t.nearEvery;
    r.budget.treeReach = t.trees * (gNightTrees && tod_ == T_NIGHT ? 0.55f : 1.0f);  // (in the dark they are outlines)
    // (edge smoothing: as the level says, or none, quick, fine, or the multisampling there was up to 0.6)
    static const int kEdges[5][2] = {{0, 0}, {1, 0}, {1, 1}, {1, 2}, {4, 0}};  // (samples, smoothing of the finished picture)
    r.budget.msaa = edges_ ? kEdges[edges_][0] : t.msaa, r.budget.edges = edges_ ? kEdges[edges_][1] : t.edges;
    plain_ = r.budget;
}

void tuneTier(int quality, const std::string& what, float v) {
    Tier& t = kTiers[std::clamp(quality, 0, 2)];
    if (what == "scale") t.scale = v;
    else if (what == "msaa") t.msaa = (int)v;
    else if (what == "edges") t.edges = (int)v;  // (0 none, 1 quick, 2 fine; goes with msaa=1)
    else if (what == "detail") t.detail = (int)v;
    else if (what == "near") t.nearMap = (int)v;
    else if (what == "blur") t.blur = v > 0;
    else if (what == "carshadow") gfx::lab.carShadow = (int)v;  // (3: one simple mesh for every car)
    else if (what == "ao") t.ao = v > 0;
    else if (what == "haze") t.haze = v > 0;
    else if (what == "reach") t.nearReach = v;
    else if (what == "far") t.farReach = v;
    else if (what == "trees") t.trees = v, gNightTrees = false;  // (1: as up to 0.6, at night too)
    else if (what == "farwhole") t.farWhole = v > 0, t.farMap = v > 0 ? 2048 : 1024;  // (0: the far shadow map follows the camera)
    else if (what == "nearevery") t.nearEvery = std::max(1, (int)v);  // (1: the near shadows are drawn every frame)
    else if (what == "half") gfx::gHalf = v > 0;
    else if (what == "smoke") gfx::gSmokeTest = v > 0;       // every tyre smokes all the time
    else if (what == "dust") Effects::dustTest = v > 0;       // every tyre throws up dust all the time
    else if (what == "dustcheap") Effects::thinDust = v > 0;  // (0: as before 0.6.1, lit puffs)
    else if (what == "smokehalf") gfx::gSmokeHalf = v > 0;
    else if (what == "cloudtex") gfx::gCloudTex = v > 0;
    else if (what == "safe") gfx::gSafe = v > 0;
    else if (what == "lite") gfx::gLite = v > 0;            // (0: every surface with the full light, as up to 0.6)
    else if (what == "softshadow") gfx::gSoftShadows = v > 0;  // (1: HIGH's wide shadow filter, as up to 0.6)
    else if (what == "compact") gWide = v <= 0;             // (0: HIGH's light in 64 bits, as up to 0.6)
    else if (what == "carlod") gfx::lab.carLodOld = v <= 0;  // (0: cars get simpler as late as up to 0.7)
    else if (what == "kinds") gfx::gKinds = v > 0;
    else if (what == "mips") t.mips = (int)v;  // (gfx::gMips)
}

void View::setPicture(int size, bool blur) {
    size_ = std::clamp(size, 0, 3), blur_ = blur;
    governed_ = -1;
    setQuality(quality_);
}

void View::setEdges(int edges) { edges_ = std::clamp(edges, 0, 4), setQuality(quality_); }

void View::setPace(int pace) { pace_ = std::clamp(pace, 0, 2), governed_ = -1; }

void View::adapt(float dt) {
    const bool heavy = weather_ >= W_DAMP || tod_ != T_DAY;
    if (governed_ != (int)heavy) {
        governed_ = heavy;
        governor_.start((Governor::Pace)pace_, heavy, !no40_ && pace::bestHz() >= 118 && pace::screenHz() > 0, size_ != 0);
        setQuality(quality_);
    }
    governor_.allow40(!no40_ && pace::bestHz() >= 118 && pace::screenHz() > 0);
    if ((heatIn_ -= dt) <= 0) {  // (Android asks not to be asked more often than every 10 s)
        heatIn_ = 10.5f;
        headroom_ = thermalHeadroom(10);
        governor_.heat(headroom_, thermalStatus());
    }
    if (governor_.frame(dt)) {
        setQuality(quality_);
        TraceLog(LOG_INFO, "RRGO governor: picture %.0f%%, near detail %.0f%%, aiming at %d FPS, heat stage %d", 100 * scale(), 100 * r.budget.nearReach, governor_.rate(), governor_.heatStage());
    }
    // a screen that was asked for 40 and stays at 60 Hz (the player's setting, a power saver) cannot show it evenly
    wait40_ = governor_.rate() == 40 && pace::screenHz() > 0 && pace::screenHz() < 100 ? wait40_ + dt : 0;
    if (wait40_ > 3) governor_.cannot40(), no40_ = true, wait40_ = 0, TraceLog(LOG_INFO, "RRGO governor: the screen stays at %.0f Hz, 30 instead of 40", pace::screenHz());
}

void View::setCar(int i) {
    i = std::clamp(i, 0, (int)cars_.size() - 1);
    if (i == car_) return;
    car_ = i;
    setCarLiveries({i});
}

void View::setConditions(int weather, int tod) {
    if (!inStudio_ && weather == weather_ && tod == tod_) return;
    inStudio_ = false, weather_ = weather, tod_ = tod;
    setQuality(quality_);
    auto named = [&](const char* n) {
        for (const Preset& p : base_)
            if (p.name == n) return p;
        return base_.empty() ? Preset{} : base_[0];
    };
    static const char* const names[W_COUNT] = {"clear", "partly_cloudy", "overcast", "damp", "rain", "heavy_rain"};
    const Preset day = named(names[std::clamp(weather, 0, W_COUNT - 1)]);
    Preset p = day;
    if (tod != T_DAY) {
        p = named(tod == T_DUSK ? "dusk" : "night");
        if (weather >= W_OVERCAST) {
            if (tod == T_DUSK) {  // the sun is behind the clouds: grey-blue light and the lamps
                p.skies = {"dusk", "evening"};
                p.sunIntensity *= weather >= W_DAMP ? 0.05f : 0.12f;
                p.sunDisc = false;
                p.skyIntensity *= 0.95f;
                p.exposure *= 1.15f;
                p.fogColor = {0.20f, 0.21f, 0.24f};
                p.saturation = 0.9f;
            }
            p.mist = std::max(p.mist, day.mist);
        }
        p.fogDensity = std::max(p.fogDensity, tod == T_NIGHT ? 0.4f * day.fogDensity : 0.8f * day.fogDensity);
        p.wetness = day.wetness, p.dryLine = day.dryLine, p.puddles = day.puddles, p.rain = day.rain, p.spray = day.spray;
    }
    // In heavy rain the road goes into the grey some 200 m ahead (in rain further off), and what is behind that need not be drawn.
    if (weather == W_HEAVY) p.fogDensity = tod == T_NIGHT ? 0.0110f : 0.0140f;
    if (weather == W_RAIN) p.fogDensity = std::max(p.fogDensity, 0.0050f);
    p.name = "practice";
    r.setPreset(p);
}

void View::studio(float dt) {
    if (!inStudio_) inStudio_ = r.enterStudio(own_ + "/sky", "studio");
    r.updateCamera(race, 0, CAM_CHASE, dt);
    angle_ += dt * 0.16f;
    quiet();
    const rr::CarState& c = race.cars()[0].state;
    const float yaw = angle_ - c.yaw, dist = 11.5f, fov = 24.0f;
    const Vector3 o = Vector3Add(r.carOrigin(0), {0, 0.42f, 0});
    Camera3D cam{};
    cam.fovy = fov;
    cam.projection = CAMERA_PERSPECTIVE;
    cam.up = {0, 1, 0};
    cam.position = Vector3Add(o, {std::cos(yaw) * dist, 1.45f, std::sin(yaw) * dist});
    cam.target = o;
    // the car stands left of the middle and a little high: the choices are on the right, the words below
    const float half = std::tan(0.5f * fov * DEG2RAD) * dist, aspect = (float)GetScreenWidth() / std::max(1, GetScreenHeight());
    const Vector3 side = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(o, cam.position), cam.up));
    cam.target = Vector3Add(cam.target, Vector3Scale(side, 0.40f * half * aspect));
    cam.target.y -= 0.12f * half;
    r.camera = cam;
    r.drawStudio(race, 0);
}

void View::frame() {
    ViewOptions o;
    o.quality = 2;
    o.showPaths = false;
    r.draw(race, 0, o);
}
