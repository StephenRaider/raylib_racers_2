#include "renderer2.hpp"
#include "../viewer/dynamic_cam.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>

#include "car_render.hpp"
#include "decals.hpp"
#include "effects.hpp"
#include "gfx.hpp"
#include "liveries.hpp"
#include "presets.hpp"
#include "raymath.h"
#include "rlgl.h"
#include "track_scene.hpp"
#include <chrono>
#include <future>

#include "cam_stats.hpp"
#include "tv_cameras.hpp"

namespace fs = std::filesystem;

namespace {

Vector3 W2(rr::Vec2 v, float h = 0) { return {v.x, h, -v.y}; }
constexpr int kCarModels = 11;  // assets/cars/f1_2013_01 .. 11

const char* kCamNames[CAM_COUNT] = {"FOLLOW", "CINEMATIC", "TV", "HELICOPTER", "TOP DOWN", "ORBIT", "DYNAMIC FOLLOW", "T-CAM", "NOSE", "DIRECTOR"};

}  // namespace

const char* camName(CamMode mode) { return mode >= 0 && mode < CAM_COUNT ? kCamNames[mode] : "?"; }

// A car's colour on the HUD, minimap, pit box and debug lines: its team's.
Color teamColor(int i) {
    const auto& t = liveryTable();
    if (!t.empty()) return t[carLivery(i)].color;
    static const Color c[] = {{220, 35, 35, 255}, {20, 100, 215, 255}, {255, 128, 0, 255}, {0, 135, 95, 255}};
    return c[i % 4];
}

Color teamAccent(int i) { return i % 2 ? Color{30, 30, 35, 255} : Color{245, 245, 245, 255}; }

std::vector<float> loadExhaustImpulse(const std::string& assetsDir) {
    std::vector<float> ir;
    const std::string p = assetsDir + "/sound/exhaust_f1v10.wav";
    if (!fs::exists(p)) return ir;
    Wave wv = LoadWave(p.c_str());
    if (wv.frameCount > 0 && wv.sampleRate == 44100) {
        WaveFormat(&wv, 44100, 32, 1);
        const float* fp = (const float*)wv.data;
        const int n = std::min<int>((int)wv.frameCount, 44100 / 2);  // the first half second
        ir.assign(fp, fp + n);
        float e = 0;
        for (float v : ir) e += v * v;
        const float norm = e > 0 ? 1.0f / std::sqrt(e) : 1.0f;
        for (float& v : ir) v *= norm;  // unit energy: the sound's gain sets the level
        for (int i = n * 3 / 4; i < n; ++i) ir[i] *= 1.0f - (float)(i - n * 3 / 4) / (n - n * 3 / 4);
    }
    UnloadWave(wv);
    return ir;
}

// Shade as a TV camera balanced for daylight shows it: near neutral, so the blue of the sky light is taken back.
static const Vector3 kTvShade = {1.12f, 1.03f, 0.90f};

struct Renderer::Impl {
    gfx::Renderer gr;
    TrackScene scene;
    std::string assets;
    std::vector<std::unique_ptr<CarRender>> cars;
    int keepCars = 0, maxLights = gfx::Renderer::kLights;  // the budget's
    std::vector<std::pair<int, std::unique_ptr<CarRender>>> parked;  // by model, the latest last: cars driven before, still loaded
    std::vector<int> carModel;
    std::vector<int> carSlot;      // the livery slot (team and number) each car was painted for
    std::vector<Color> carPaint;   // the team colour each car was painted with (model 0 only)
    std::vector<const rr::Car*> carPtrs;
    bool synced = false;
    double lastTime = -1;
    int skyIdx = 0;
    bool broadcast = false;  // look 4: neutral TV picture
    std::string trackName;
    std::vector<Preset> presets;
    int preset = -1;         // the one in use, or -1
    const Preset* pre() const { return preset >= 0 ? &presets[preset] : nullptr; }
    void applyPreset(int i);
    Effects fx;
    Decals decals;

    // camera state
    Vector3 eye{}, look{};
    bool init = false;
    CamMode lastMode = CAM_COUNT;
    DynamicCam dynamicCam;
    int lastFocus = -1;
    float orbitYaw = 0.6f, orbitPitch = 0.25f, orbitDist = 9.0f;
    tv::Cameras tvCams;
    int tvSpot = -1;
    float userExposure = 1.0f;  // what , and . made of the look's own exposure
    float tvHeld = 0;  // s the trackside camera on air has been on
    float tvTurn = 0.45f;  // s: how gently the aim passes from car to car
    float tvEnter = 0;  // s left of a still picture that waits for the cars to run into it
    float tvBlind = 0, tvPast = 0;  // s without a sight of the car, and since it left the stretch the camera is there for
    float lensInv = 0, lensTol = 0;  // where the trackside lens is focused and how deep (1/m)
    struct Seen { Vector2 uv{}, v{}; bool ok = false; };
    std::vector<Seen> seen;         // each car's place in the last picture and how it moves across it
    std::map<int, float> tvEase;    // (the speed of each share)
    std::map<int, float> tvShare;   // the cars in its picture and the say each has in the aim
    std::future<void> tvReady;      // the placing of the cameras, on its own thread
    void findCameras();
    bool camerasFor(const rr::Track& track);
    int tvCuts = 0;
    float lastCarS = 0;
    // the operator: where the head points and how fast it turns, where the group is and how fast it seems to move
    // (bearing and height, rad), and the log of the horizontal field of view with its velocity
    float tvYaw = 0, tvPitch = 0, tvYawV = 0, tvPitchV = 0, tvAimYaw = 0, tvAimPitch = 0, tvRate = 0, tvRateP = 0;
    float zoom = 0, zoomV = 0, zoomGoal = 0, drift = 0;
    // helicopter
    float heliClock = 0, heliScan = 0, heliAz = 0, heliAzV = 0, heliWant = 0, heliR = 40, heliRV = 0;
    Vector3 packOff{}, packVel{}, lastCarPos{}, heliVel{};
    void tvCamera(const rr::Race& race, int focus, float dt, Camera3D& c);
    void heliCamera(const rr::Race& race, int focus, float dt, Camera3D& c);
    Vector3 lastCamPos{};
    int lastTvSpot = -1;
    CamStats stats;
    bool haveCamPos = false;
    bool camCut = true;  // the camera jumped this frame (a new shot, car or camera): no motion blur

    // Tyre smoke on a full lock-up: puffs laid down the path of the locked wheels. Viewer only; the
    // sim never sees it.
    bool softWarm = false;  // the smoke has been drawn once
    struct Smoke { Vector3 p, v; float age, life, size0, size1, alpha0, rot, spin; };
    struct WheelTrail { Vector3 last[4]; float carry[4] = {0, 0, 0, 0}; bool valid = false; };
    std::vector<Smoke> smoke;
    std::vector<WheelTrail> trails;
    double smokeTime = -1;
    unsigned smokeRng = 2463534242u;
    float rnd() {
        smokeRng ^= smokeRng << 13, smokeRng ^= smokeRng >> 17, smokeRng ^= smokeRng << 5;
        return (smokeRng >> 8) / 16777216.0f;
    }

    // Post effects for the camera the frame was drawn with (see Renderer::draw).
    void setPost(const Camera3D& cam, const ViewOptions& opt);
    void updateSmoke(const rr::Race& race, float dt);
    // Spray behind the cars in the wet: a capped pool of puffs, picture only.
    struct Drop { Vector3 p, v, axis; float age, life, size0, size1, alpha0, streak, sink, sky, lit; int car; };  // sky, lit: the light that reaches it (< 0: not known yet)
    std::vector<float> murk;   // how thick the spray is, 2.5 m cells in a hash table
    std::vector<unsigned> murkKey;
    void lightSpray();
    std::vector<Drop> spray;
    std::vector<float> sprayCarry;
    double sprayTime = -1;
    Vector3 rainEye{}, rainEyeV{};  // the camera, for the slant of the rain
    double rainTime = -1;
    void updateSpray(const rr::Race& race);
    void prepareWeather(const rr::Race& race, const Camera3D& cam);
    void drawWeather(const rr::Race& race, const Camera3D& cam);
    static float rainLight(double t) { return std::fmod(t, 0.25) < 0.17 ? 1.0f : 0.25f; }  // the rear light flashes at 4 Hz
    Mesh floor{};
    gfx::TextureSet floorSet{};
    Vector3 rearLight(int i) const { return cars[i]->rainLightAt(); }
    Mesh lightLens{}, lightLeds{};  // the rain light: the red cover, and the rows of diodes behind it
    void drawRainLights(const rr::Race& race, const std::function<bool(int)>& seen);
    gfx::TextureSet white{};
    float cineClock = 0;
    Vector3 cineOff{};

    // The model car i drives: its team's stock car, or the Mercedes (also the stand-in for a car the
    // installation does not have) when the team asked for it in its own colour.
    static int modelOf(int i) {
        const auto& t = liveryTable();
        const int m = t.empty() ? 0 : t[carLivery(i)].model;
        return m >= 1 && m <= kCarModels ? m : 2;
    }
    static bool ownColour(int i) {
        const auto& t = liveryTable();
        return t.empty() || t[carLivery(i)].model == 0 || !stockPresent(t[carLivery(i)].model);
    }

    // The car's team (0, 1, ... in the livery table's order) picks its paint scheme, its number goes on it, and the
    // driver wears the colours.
    CarRender::Wish paintOf(int i) const {
        const auto& t = liveryTable();
        const int slot = t.empty() ? 0 : carLivery(i);
        int team = i;
        if (!t.empty()) {
            std::vector<std::string> seen;
            for (const CarLivery& l : t) {
                if (std::find(seen.begin(), seen.end(), l.team) == seen.end()) seen.push_back(l.team);
                if (l.team == t[slot].team) break;
            }
            team = (int)seen.size() - 1;
        }
        return {cars[i].get(), carPaint[i].a != 0, carPaint[i], team % 10, teamColor(i), t.empty() ? i + 1 : t[slot].number};
    }
    void applyPaint(int i) {
        const CarRender::Wish w = paintOf(i);
        if (w.painted) cars[i]->setPaint(w.paint, w.scheme, w.number);
        else cars[i]->clearPaint();
        cars[i]->setDriver(w.team, w.number);
        carSlot[i] = liveryTable().empty() ? 0 : carLivery(i);
    }

    // Glossy lacquer on every car; chrome on the McLaren and metallic silver on the Mercedes in their
    // own team livery (not the Mercedes standing in for a team that asked for its own colour).
    void applyFinish(int i) {
        if (!cars[i]) return;
        CarRender::Finish f;
        f.roughness = 0.3f, f.metalness = 0.1f;
        if (carPaint[i].a == 0 && cars[i]->ownFinish(&f)) {
        } else if (carPaint[i].a == 0 && carModel[i] == 8) {
            f.metalness = 1.0f, f.roughness = 0.08f, f.clearcoat = 0.01f;  // (still a car to the shader: it mirrors tarmac)
        } else if (carPaint[i].a == 0 && carModel[i] == 2) {  // the Mercedes' metallic silver under the lacquer
            f.metalness = 0.7f, f.roughness = 0.28f;
        }
        cars[i]->setFinish(f);
    }

    // TV pictures: the distance goes a pale blue, not the white of the sky at the horizon.
    void paleHaze(float amount) {
        const Vector3 c = gr.ambientColor();
        gr.over.fog = true;
        gr.over.fogColor = Vector3Multiply(c, Vector3Lerp({1, 1, 1}, {0.80f, 0.93f, 1.12f}, amount));
    }

    CarRender* car(int i) { return i >= 0 && i < (int)cars.size() ? cars[i].get() : nullptr; }

    void ensureCars(const rr::Race& race) {
        const int n = (int)race.cars().size();
        if ((int)cars.size() == n) {
            bool same = true;
            for (int i = 0; i < n; ++i)
                if (carModel[i] != modelOf(i)) same = false;
            if (same) {
                for (int i = 0; i < n; ++i) {
                    const Color c = ownColour(i) ? teamColor(i) : Color{0, 0, 0, 0};
                    if (cars[i] && (c.r != carPaint[i].r || c.g != carPaint[i].g || c.b != carPaint[i].b || c.a != carPaint[i].a ||
                                    (!liveryTable().empty() && carSlot[i] != carLivery(i)))) {
                        carPaint[i] = c;
                        applyPaint(i);
                        applyFinish(i);
                    }
                }
                return;
            }
        }
        if (keepCars > 0 && n == 1 && cars.size() == 1 && cars[0] && cars[0]->isOwner()) {
            parked.emplace_back(carModel[0], std::move(cars[0]));
        }
        unloadCars();
        carModel.assign(n, 0);
        carPaint.assign(n, Color{0, 0, 0, 0});
        carSlot.assign(n, 0);
        std::vector<CarRender*> loaded(kCarModels + 1, nullptr);  // by model: the car that owns its meshes
        for (int i = 0; i < n; ++i) {
            const int want = modelOf(i);
            carModel[i] = want;
            // the models bundled with the game; any other team's car wears the Mercedes
            int m = want;
            char dir[64];
            std::snprintf(dir, sizeof dir, "/cars/f1_2013_%02d", m);
            if (!loaded[m] && !fs::exists(assets + dir + "/car.json")) {
                m = 2;
                std::snprintf(dir, sizeof dir, "/cars/f1_2013_%02d", m);
            }
            const auto kept = std::find_if(parked.begin(), parked.end(), [&](const auto& k) { return k.first == want; });
            if (n == 1 && kept != parked.end()) {
                cars.push_back(std::move(kept->second));
                parked.erase(kept);
                continue;
            }
            cars.push_back(std::make_unique<CarRender>());
            if (loaded[m]) {
                cars[i]->shareFrom(*loaded[m]);
                continue;
            }
            CarRender::Finish paint;
            std::string err;
            if (cars[i]->load(assets + dir, paint, &err)) {
                loaded[m] = cars[i].get();
                cars[i]->prepareTyres();
            } else {
                std::fprintf(stderr, "car %d: %s\n", i, err.c_str());
                cars[i].reset();
            }
        }
        std::vector<CarRender::Wish> wishes;
        for (int i = 0; i < n; ++i)
            if (cars[i]) {
                carPaint[i] = ownColour(i) ? teamColor(i) : Color{0, 0, 0, 0};
                wishes.push_back(paintOf(i));
            }
        CarRender::prepare(wishes);
        while ((int)parked.size() > keepCars) parked.front().second->unload(), parked.erase(parked.begin());
        for (int i = 0; i < n; ++i)
            if (cars[i]) {
                applyPaint(i);
                applyFinish(i);
            }
    }

    // the cars that share meshes first, then the ones that own them
    void unloadCars() {
        for (int pass = 0; pass < 2; ++pass)
            for (auto& c : cars)
                if (c && (c->isOwner() == (pass == 1))) c->unload();
        cars.clear();
    }
    void unloadParked() {
        for (auto& k : parked) k.second->unload();
        parked.clear();
    }

    void sync(const rr::Race& race, float dt) {
        if (synced) return;
        synced = true;
        ensureCars(race);
        carPtrs.clear();
        for (const rr::Car& c : race.cars()) carPtrs.push_back(&c);
        const double t = race.time();
        float step = lastTime < 0 ? 0.0f : (float)(t - lastTime);
        if (step < 0 || step > 0.25f) step = 0.0f;  // a jump (replay, scrub, restart): no spring time
        lastTime = t;
        (void)dt;
        for (int i = 0; i < (int)cars.size(); ++i)
            if (cars[i]) {
                cars[i]->update(race.cars()[i], race.track(), scene, step);
            }
    }
};

namespace {
Renderer::Impl* gImpl = nullptr;
}

float carHeightForSound(const rr::Car& car) {
    if (gImpl)
        for (size_t i = 0; i < gImpl->carPtrs.size(); ++i)
            if (gImpl->carPtrs[i] == &car && gImpl->cars[i]) return gImpl->cars[i]->origin().y + 0.6f;
    return 0.6f;
}

Renderer::Renderer() : p_(new Impl) {}
Renderer::~Renderer() = default;

bool Renderer::init(const rr::Track& track, unsigned seed, const std::string& assetsDir, std::string* err) {
    p_->assets = assetsDir;
    p_->trackName = track.name();
    p_->presets = loadPresets(assetsDir);
    p_->fx.setUseHeights(true);
    gImpl = p_.get();
    p_->gr.setBudget(budget.detail, budget.nearMap, budget.farMap, budget.carMap, budget.farWhole);
    const auto side = [this](int px) { return std::max(2, (int)(px * budget.scale + 0.5f)); };
    if (!p_->gr.init(side(GetScreenWidth()), side(GetScreenHeight()), err, budget.msaa)) return false;
    p_->keepCars = budget.keepCars, p_->maxLights = std::clamp(budget.lights, 1, (int)gfx::Renderer::kLights);
    p_->scene.setReach(budget.nearReach, budget.farReach, budget.treeReach);
    gfx::tick("sky");
    if (!p_->gr.loadSky(assetsDir + "/sky", "kloofendal_partly_cloudy", err)) return false;
    if (!p_->scene.build(track, assetsDir, seed ? seed : 1, err, [this] { if (budget.tvCameras) p_->findCameras(); })) return false;
    return true;
}

void Renderer::stepEffects(const rr::Race& race, float dt) {
    p_->fx.update(race, dt);
    p_->updateSpray(race);
    p_->updateSmoke(race, dt > 0 ? dt : -1.0f);  // (shot mode calls this as it runs the race up to the saved frame)
}

void Renderer::setLook(int look) {
    static const char* skies[] = {"kloofendal_partly_cloudy", "mud_road", "overcast_soil"};
    Impl& p = *p_;
    const int n = 5 + (int)p.presets.size();
    look = ((look % n) + n) % n;
    if (look >= 5) {
        p.applyPreset(look - 5);
        return;
    }
    if (p.preset >= 0) {  // back to a plain look
        p.preset = -1;
        const gfx::Renderer fresh;
        p.gr.over = fresh.over;
        p.gr.weather = fresh.weather;
        p.gr.skyIntensity = fresh.skyIntensity, p.gr.sunIntensity = fresh.sunIntensity;
        p.gr.fogDensity = fresh.fogDensity, p.gr.shadowDeepen = fresh.shadowDeepen;
        p.gr.shadeColour = fresh.shadeColour;
        p.scene.setLamps(false);
        p.spray.clear();
    }
    std::string err;
    // five looks: the three skies, then the partly cloudy sky again as a hazy low-sun look (3) and as a
    // neutral, crisp "broadcast" look (4): TV exposure, natural colour, a light vignette, little blur
    if (p.gr.loadSky(p.assets + "/sky", skies[(look == 3 || look == 4) ? 0 : look], &err)) {
        p.skyIdx = look;
        p.gr.haze = look == 3 ? 1.0f : 0.0f;
        p.broadcast = look == 4;
        p.gr.exposure = look == 4 ? 1.05f : 0.8f;
        const gfx::Renderer fresh;
        p.gr.over = fresh.over;
        p.gr.fogDensity = fresh.fogDensity;
        p.gr.shadowDeepen = fresh.shadowDeepen, p.gr.shadeColour = fresh.shadeColour;
        if (look == 4) {
            p.gr.shadowDeepen = 0.05f, p.gr.shadeColour = kTvShade;
            p.gr.fogDensity = 0.00042f;
            p.paleHaze(1.0f);
        }
    }
}

bool Renderer::setPreset(const std::string& name) {
    for (size_t i = 0; i < p_->presets.size(); ++i)
        if (p_->presets[i].name == name) {
            setLook(5 + (int)i);
            return true;
        }
    std::fprintf(stderr, "no preset \"%s\"; there are:", name.c_str());
    for (const Preset& q : p_->presets) std::fprintf(stderr, " %s", q.name.c_str());
    std::fprintf(stderr, "\n");
    return false;
}

std::string Renderer::defaultPreset() const { return trackPreset(p_->assets, p_->trackName); }

void Renderer::Impl::applyPreset(int i) {
    const Preset& q = presets[i];
    std::string err;
    bool sky = false;
    for (const std::string& s : q.skies)
        if (!sky && fs::exists(assets + "/sky/" + s + ".json")) sky = gr.loadSky(assets + "/sky", s, &err);
    if (!sky) std::fprintf(stderr, "preset %s: none of its skies is in assets/sky, keeping the last one\n", q.name.c_str());
    skyIdx = 5 + i;
    preset = i;
    broadcast = true;
    gr.haze = 0;
    gr.exposure = q.exposure;
    gr.skyIntensity = q.skyIntensity;
    gr.fogDensity = q.fogDensity;
    gr.sight = q.fogDensity >= 0.005f ? std::max(4.5f / q.fogDensity, 420.0f) : 0.0f;  // (there the fog lets a fiftieth through; in rain it is thin up to 480 m, see the shader)
    gr.shadowDeepen = q.shadowDeepen;
    gr.shadeColour = q.tv > 0 && !q.lamps ? kTvShade : gfx::Renderer().shadeColour;
    gr.sunIntensity = q.ownSun ? 1.0f : q.sunIntensity;
    gfx::Renderer::SkyOverride o;
    o.sun = q.ownSun;
    o.irradiance = Vector3Scale(q.sunColor, q.sunIntensity);
    o.elevation = q.sunElevation >= 0 ? q.sunElevation * DEG2RAD : -1.0f;
    o.hasAzimuth = q.hasAzimuth;
    o.azimuth = q.sunAzimuth * DEG2RAD;
    o.disc = q.sunDisc;
    o.fog = q.hasFogColor;
    o.fogColor = q.fogColor;
    o.mist = q.mist;
    gr.over = o;
    if (q.tv > 0 && !q.hasFogColor) paleHaze(q.tv);
    gfx::Renderer::Weather w;
    w.on = q.weather();
    if (w.on) {
        const TrackScene::GroundMap& m = scene.groundMap();
        w.groundMap = m.tex, w.mapRect = m.rect, w.mapY = m.y;
        w.wetness = q.wetness, w.dryLine = q.dryLine, w.puddles = q.puddles, w.rain = q.rain;
        w.floodKey = q.floodKey, w.floodFill = q.floodFill;
    }
    gr.weather = w;
    // (no floodlight mast between a TV camera and the cars it films)
    if (q.lamps && tvReady.valid()) tvReady.get();
    scene.setLamps(q.lamps, [this](Vector3 foot, float top) { return tvCams.inTheWay(foot, top); });
    spray.clear();
    std::printf("preset: %s (picture only)\n", q.title.c_str());
}

void Renderer::adjustLighting(bool nextSky, float turn, float exposureFactor) {
    Impl& p = *p_;
    if (nextSky) {
        setLook(p.skyIdx + 1);
        p.gr.exposure = std::clamp(p.gr.exposure * p.userExposure, 0.2f, 3.0f);
    }
    p.userExposure = std::clamp(p.userExposure * exposureFactor, 0.25f, 4.0f);
    p.gr.skyYaw += turn;
    p.gr.exposure = std::clamp(p.gr.exposure * exposureFactor, 0.2f, 3.0f);
}

void Renderer::shutdown() {
    if (gImpl == p_.get()) gImpl = nullptr;
    if (p_->tvReady.valid()) p_->tvReady.wait();
    p_->unloadCars();
    p_->unloadParked();
    p_->decals.release();
    for (Mesh* m : {&p_->lightLens, &p_->lightLeds})
        if (m->vertexCount) UnloadMesh(*m);
    if (p_->white.ok()) gfx::unloadTextureSet(p_->white);
    if (p_->floor.vertexCount) UnloadMesh(p_->floor);
    if (p_->floorSet.ok()) gfx::unloadTextureSet(p_->floorSet);
    p_->scene.unload();
    p_->gr.shutdown();
}



// Placing the cameras takes a few seconds of looking around: done beside the game while it loads and starts, and only
// waited for by the first picture that needs them. The scene's track, ground and occluders do not change meanwhile.
void Renderer::Impl::findCameras() {
    tvReady = std::async(std::launch::async, [this] {
        const auto t0 = std::chrono::steady_clock::now();
        tvCams.build(scene.track(), [this](float x, float z) { return scene.groundHeight(x, z); }, &scene.occluders());
        int n[tv::KINDS] = {};
        for (const tv::Spot& s : tvCams.spots) ++n[s.kind];
        std::printf("tv cameras: %d (%d long, %d exit, %d wide, %d head, %d side, %d grid) in %.1f s, for a %.0f s lap\n", (int)tvCams.spots.size(), n[0], n[1],
                    n[2], n[3], n[4], n[5], std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), tvCams.lapTime());
    });
}

// The cameras, for this race's track: a restart or the next session brings a Track object of its own.
bool Renderer::Impl::camerasFor(const rr::Track& track) {
    if (tvReady.valid()) tvReady.get();
    return tvCams.follow(track);
}

// The trackside camera: which one is on air, and what its operator makes of it. The camera is a person's: it looks at a
// group of cars rather than at one, follows with a quick but late hand, leaves small wanderings alone, is slow on the
// zoom, and stays on the cars as they run away from it until there is nothing left to see, whoever could take them by then.
void Renderer::Impl::tvCamera(const rr::Race& race, int focus, float dt, Camera3D& c) {
    if (!camerasFor(race.track())) return;
    const rr::Track& tr = race.track();
    const rr::Car& me = race.cars()[focus];
    CarRender* cr = car(focus);
    const Vector3 o = Vector3Add(cr->origin(), {0, 0.6f, 0});
    const Vector3 fwd = cr->forward();
    const float speed = std::hypot(me.state.vx, me.state.vy), s = me.trackS;
    const bool other = init && focus != lastFocus;  // (another car of the same picture: no cut)
    const bool jumped = init && !other && std::fabs(std::remainder(s - lastCarS, tr.length())) > 60.0f;  // replay, scrub
    lastCarS = s;
    tvHeld += dt;

    bool cut = !init || jumped || tvSpot < 0, sees = true;
    if (!cut) {
        const tv::Spot& t = tvCams.spots[tvSpot];
        const float d = Vector3Distance(t.pos, o);
        sees = d < 480.0f && tvCams.clearLine(t.pos, o);
        tvBlind = sees ? 0.0f : tvBlind + dt;
        tvPast = tvCams.covers(t, s) ? 0.0f : tvPast + dt;
        // how long it watches the cars go: not the same every time
        const float linger = 2.6f + 2.6f * (float)((uint32_t)(tvCuts * 2654435761u) >> 16) / 65536.0f;
        // (a view that is lost is held a moment too: they might come out again)
        cut = (tvBlind > 1.1f && tvHeld >= 4.0f) || tvBlind > 2.5f || (tvPast > linger && tvHeld >= 7.0f) ||
              (tvPast > 0 && d > (t.kind == tv::WIDE ? 330.0f : 430.0f) && tvHeld >= 5.0f) || (tvHeld > 26.0f && speed > 15.0f);
    }
    if (cut) {
        float until = s;
        int next = tvCams.choose(init && !jumped ? tvSpot : -1, s, o, false, tvCuts, &until);
        // nobody is ready for the car: the camera on air holds it as long as it sees it
        if (next >= 0 && init && !jumped && tvSpot >= 0 && !tvCams.covers(tvCams.spots[next], s) && sees &&
            Vector3Distance(tvCams.spots[tvSpot].pos, o) < 400.0f)
            next = tvSpot;
        if (next >= 0 && (next != tvSpot || !init || jumped)) {
            tvSpot = next, tvHeld = 0, ++tvCuts;
            tvBlind = tvPast = 0, sees = true;
            tvShare.clear();
        } else {
            cut = false;
        }
    }
    const tv::Spot& spot = tvCams.spots[tvSpot];
    const Vector3 rel = Vector3Subtract(o, spot.pos);
    const float d = std::max(Vector3Length(rel), 6.0f), flat = std::max(std::hypot(rel.x, rel.z), 4.0f);
    const float yaw = std::atan2(rel.x, rel.z), pitch = std::atan2(rel.y, flat);
    const float aspect = (float)std::max(GetScreenWidth(), 1) / std::max(GetScreenHeight(), 1);
    const Vector3 toCar = Vector3Scale(rel, 1.0f / d);
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(toCar, {0, 1, 0}));
    const float side = std::fabs(Vector3DotProduct(fwd, right));  // how much of the car's length shows

    // Who is in the picture: the cars about the followed one, as many as the lens takes in without making them small.
    // Each has a share in the aim that grows and fades, so that nobody joins or leaves with a jerk.
    struct Member { int i; float gap; };
    std::vector<Member> near;
    for (int i = 0; i < (int)race.cars().size(); ++i) {
        if (i == focus || !car(i) || race.cars()[i].dnf) continue;
        const float gap = Vector3Distance(Vector3Add(car(i)->origin(), {0, 0.6f, 0}), o);
        const auto held = tvShare.find(i);  // (one it is turning away from still counts, wherever it is)
        if (gap < 120.0f || (!cut && held != tvShare.end() && held->second > 0.004f)) near.push_back({i, gap});
    }
    std::sort(near.begin(), near.end(), [](const Member& a, const Member& b) { return a.gap < b.gap; });
    const float lone = 1.30f * tv::lens(spot.kind, d, side, -toCar.y);  // (loose: an operator leaves room to be wrong in)
    const float half = std::atan(tv::apparent(side) * 0.5f / d);
    float hfov = lone, x0 = 0, x1 = 0, y0 = 0, y1 = 0;  // the group, in angles from the followed car
    std::map<int, float> want;
    want[focus] = sees ? 1.0f : 0.0f;
    struct Angle { float x, y; };
    std::map<int, Angle> at;
    at[focus] = {0, 0};
    bool open = true;
    for (const Member& m : near) {
        const Vector3 p = Vector3Add(car(m.i)->origin(), {0, 0.6f, 0}), r = Vector3Subtract(p, spot.pos);
        const float ax = -std::remainder(std::atan2(r.x, r.z) - yaw, 2 * PI);  // + right
        const float ay = std::atan2(r.y, std::hypot(r.x, r.z)) - pitch;
        at[m.i] = {ax, ay};
        if (!open || m.gap >= 120.0f) continue;
        const float a0 = std::min(x0, ax), a1 = std::max(x1, ax), b0 = std::min(y0, ay), b1 = std::max(y1, ay);
        const float need = std::max((a1 - a0 + 2 * half) / 0.80f, (b1 - b0 + 2 * half) * aspect / 0.62f);
        const bool had = tvShare.count(m.i) && tvShare[m.i] > 0.3f;
        if (std::fabs(ax) > 0.7f || need > lone * ((spot.kind == tv::WIDE ? 1.9f : 2.3f) + (had ? 0.4f : 0.0f))) { open = false; continue; }
        if (!tvCams.clearLine(spot.pos, p)) continue;  // still behind a fence
        x0 = a0, x1 = a1, y0 = b0, y1 = b1;
        hfov = std::max(hfov, need);
        want[m.i] = 0.8f;
    }
    for (auto& [i, share] : tvShare)
        if (!want.count(i)) want[i] = 0.0f;
    // the further round the next car is, the longer the head takes to get there
    if (cut) tvTurn = 0.45f, tvEase.clear();
    else if (other)
        if (const auto was = at.find(lastFocus); was != at.end())
            tvTurn = std::clamp(0.45f + 0.30f * std::fabs(was->second.x) / std::exp(zoom), 0.45f, 1.0f);
    float sum = 0, midX = 0, midY = 0;
    for (const auto& [i, w] : want) {
        float& share = tvShare[i];
        if (cut) share = w;
        else tv::damp(share, tvEase[i], w, 2.0f * tvTurn, dt), share = std::max(share, 0.0f);  // (starts and stops softly)
        if (const auto p = at.find(i); p != at.end()) sum += share, midX += share * p->second.x, midY += share * p->second.y;
        else share = 0;
    }

    auto toH = [aspect](float vdeg) { return 2.0f * std::atan(std::tan(vdeg * DEG2RAD * 0.5f) * aspect); };
    // (it sees a car coming close before it is: the lens is on its way open by then)
    for (float t : {0.5f, 1.0f}) {
        const float soon = std::max(6.0f, Vector3Length(Vector3Add(rel, Vector3Scale(fwd, speed * t))));
        if (soon < d) hfov = std::max(hfov, 0.8f * tv::lens(spot.kind, soon, std::max(side, 0.6f), -toCar.y));
    }
    hfov = std::clamp(hfov, toH(1.6f), toH(50.0f));
    // Cars that go away are mostly let go: zooming after them takes their speed out of the picture. In one shot of three
    // the operator goes after them all the same, for the look of it.
    const bool chase = tvCuts % 3 == 2;
    const bool leaving = Vector3DotProduct(fwd, toCar) > 0.2f;
    if (leaving && !chase && !cut) hfov = std::max(hfov, std::min(std::exp(zoom), 3.2f * hfov));
    // the zoom: opened in time for a car that comes close, closed again without hurry, so that cars going away get small
    if (cut) zoomGoal = std::log(hfov), zoom = zoomGoal + 0.058f, zoomV = 0;
    else if (sees) {
        zoomGoal += (std::log(hfov) - zoomGoal) * (1.0f - std::exp(-dt / 0.22f));  // (the hand on the ring does not jerk)
        // from one pace to the other over a band, not at a line
        const float open = std::clamp((zoomGoal - zoom) / 0.12f, 0.0f, 1.0f);
        const float in = chase && leaving ? 2.4f : 4.2f;
        tv::damp(zoom, zoomV, zoomGoal, in + (std::clamp(1.1f * d / std::max(speed, 1.0f), 0.45f, 1.6f) - in) * open, dt);
    } else zoom += zoomV * dt, zoomV *= std::exp(-dt / 0.3f);  // (the hand comes to rest)
    const float h = std::exp(zoom), v = 2.0f * std::atan(std::tan(h * 0.5f) / aspect);

    // The aim, as a bearing of the camera's own. The operator sees where the group is and how fast it moves, the latter a
    // moment late, and swings the head after it like a weight on a spring.
    if (sum > 0.15f) midX /= sum, midY /= sum;
    const float heading = Vector3DotProduct(fwd, right);  // + : moving to the right of the picture
    const float aimYaw = yaw - midX - 0.07f * h * heading, aimPitch = pitch + midY + 0.05f * v;
    if (cut || sum > 0.15f) {
        const float last = tvAimYaw, lastP = tvAimPitch;
        tvAimYaw = aimYaw, tvAimPitch = aimPitch;
        if (cut || dt <= 0) {
            // (already panning with them when the picture comes on)
            tvRate = -0.9f * speed * heading / flat, tvRateP = 0;
        } else {
            const float seen = std::clamp(std::remainder(aimYaw - last, 2 * PI) / dt, -4.0f, 4.0f), seenP = std::clamp((aimPitch - lastP) / dt, -2.0f, 2.0f);
            const float late = 1.0f - std::exp(-dt / 0.32f);
            tvRate += (seen - tvRate) * late, tvRateP += (seenP - tvRateP) * late;
        }
    } else {  // nothing to see: the head runs out on the way it was going
        tvRate *= std::exp(-dt / 0.7f), tvRateP *= std::exp(-dt / 0.4f);
        tvAimYaw += tvRate * dt, tvAimPitch += tvRateP * dt;
    }
    if (cut) {
        const float off = 0.05f - 0.10f * (float)(tvCuts % 3) * 0.5f;
        tvYaw = tvAimYaw + off * h, tvPitch = tvAimPitch, tvYawV = tvRate, tvPitchV = tvRateP;
        // now and then the picture is there first, the cars burst into it and the head whips round after them
        tvEnter = 0;
        if (tvCuts % 3 == 1 && std::fabs(tvRate) > 0.35f * h && speed > 25.0f) {
            tvEnter = 1.6f;
            tvYaw = tvAimYaw + std::copysign(0.62f * h, tvRate), tvYawV = tvPitchV = 0;
        }
    } else if (tvEnter > 0) {
        tvEnter -= dt;
        const float ex = std::remainder(tvAimYaw - tvYaw, 2 * PI);
        if (ex * tvRate > 0 || std::fabs(ex) < 0.05f * h) tvEnter = 0;  // they are in it: go
    } else {
        for (float left = dt; left > 1e-5f; left -= 1.0f / 240) {
            const float step = std::min(left, 1.0f / 240);
            const float ex = std::remainder(tvAimYaw - tvYaw, 2 * PI), ey = tvAimPitch - tvPitch;
            // near enough is left alone; the nearer the group gets to the edge the harder the pull
            auto stiff = [](float e) { const float t = std::clamp((e - 0.03f) / 0.30f, 0.0f, 1.0f); return 1.1f + 4.6f * t * t * (3 - 2 * t) + 22.0f * std::clamp(e - 0.33f, 0.0f, 0.4f); };
            const float wx = stiff(std::fabs(ex) / h), wy = stiff(std::fabs(ey) / v);
            tvYawV += (wx * wx * ex + 2 * 0.75f * std::max(wx, 2.2f) * (tvRate - tvYawV)) * step;
            tvPitchV += (wy * wy * ey + 2 * 0.85f * std::max(wy, 2.2f) * (tvRateP - tvPitchV)) * step;
            tvYaw += tvYawV * step, tvPitch += tvPitchV * step;
        }
        // (a car may brush the edge of the picture, but the group is not lost altogether)
        if (sum > 0.15f) {
            const float ex = std::remainder(tvAimYaw - tvYaw, 2 * PI), ey = tvAimPitch - tvPitch;
            // (dragged along at the edge, the head keeps the speed it is dragged with)
            const float was = tvYaw, wasP = tvPitch, rate = 1.0f / std::max(dt, 1e-3f), keep = 1.0f - std::exp(-dt / 0.08f);
            if (std::fabs(ex) > 0.55f * h) tvYaw = tvAimYaw - std::copysign(0.55f * h, ex), tvYawV += (std::remainder(tvYaw - was, 2 * PI) * rate) * keep;
            if (std::fabs(ey) > 0.42f * v) tvPitch = tvAimPitch - std::copysign(0.42f * v, ey), tvPitchV += ((tvPitch - wasP) * rate) * keep;
        }
    }
    drift += dt;
    const float ay = tvYaw + h * (0.0040f * std::sin(drift * 0.83f) + 0.0022f * std::sin(drift * 2.1f + 1.0f));
    const float ap = tvPitch + v * (0.0036f * std::sin(drift * 0.67f + 2.0f) + 0.0020f * std::sin(drift * 1.9f));
    c.position = spot.pos;
    c.target = Vector3Add(spot.pos, Vector3Scale({std::sin(ay) * std::cos(ap), std::sin(ap), std::cos(ay) * std::cos(ap)}, d));
    c.fovy = v * RAD2DEG;
}

// The helicopter: high over the side of the track, looking some 50 degrees down at the followed car, the cars running
// with it and the road they are about to take. It holds its bearing and drifts to another only for a better view.
void Renderer::Impl::heliCamera(const rr::Race& race, int focus, float dt, Camera3D& c) {
    const rr::Track& tr = race.track();
    const float L = tr.length(), s = race.cars()[focus].trackS;
    const Vector3 o = car(focus)->origin();
    // the train of cars this one is in, as track distances from it
    std::vector<float> at;
    for (int i = 0; i < (int)race.cars().size(); ++i) {
        if (i == focus || !car(i) || race.cars()[i].dnf || Vector3Distance(car(i)->origin(), o) > 170.0f) continue;
        at.push_back(std::remainder(race.cars()[i].trackS - s, L));
    }
    std::sort(at.begin(), at.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b); });
    float lo = 0, hi = 0;
    for (float a : at)
        if (a > lo - 65.0f && a < hi + 65.0f && std::max(hi, a) - std::min(lo, a) < 170.0f) lo = std::min(lo, a), hi = std::max(hi, a);
    const bool alone = hi - lo < 1.0f;
    auto road = [&](float ds) {
        const float q = std::fmod(s + ds + 2 * L, L);
        const rr::Vec2 p = tr.pointAt(q, 0);
        return Vector3{p.x, tr.heightAt(q, 0), -p.y};
    };
    lo -= 15.0f, hi += alone ? 110.0f : 45.0f;
    Vector3 mid{};
    constexpr int kN = 9;
    for (int k = 0; k < kN; ++k) mid = Vector3Add(mid, Vector3Scale(road(lo + (hi - lo) * k / (kN - 1)), 1.0f / kN));
    float radius = 0;
    for (int k = 0; k < kN; ++k) radius = std::max(radius, Vector3Distance(mid, road(lo + (hi - lo) * k / (kN - 1))));
    radius = std::clamp(radius, 32.0f, alone ? 46.0f : 62.0f);
    Vector3 wantOff = Vector3Subtract(mid, o);
    if (const float l = Vector3Length(wantOff); l > (alone ? 0.5f : 0.75f) * radius)
        wantOff = Vector3Scale(wantOff, (alone ? 0.5f : 0.75f) * radius / l);

    constexpr float kTilt = 52.0f * DEG2RAD, kFov = 30.0f;
    auto stand = [&](Vector3 centre, float az, float r) {
        const float dist = 1.12f * r / std::tan(0.5f * kFov * DEG2RAD) * 0.62f;  // the group across the picture, not up it
        return Vector3Add(centre, {dist * std::cos(kTilt) * std::sin(az), dist * std::sin(kTilt), dist * std::cos(kTilt) * std::cos(az)});
    };
    // the bearing with the clearest view of the next few hundred metres: along the road rather than square across it
    auto look = [&](bool fresh) {
        float best = -1e9f, want = heliWant;
        for (int k = 0; k < 16; ++k) {
            const float az = 2 * PI * k / 16;
            float score = fresh ? 0.0f : -0.9f * std::fabs(std::remainder(az - heliAz, 2 * PI));
            for (int j = 0; j < 8; ++j) {
                const Vector3 p = road(35.0f * j), q = road(35.0f * j + 6.0f);
                const Vector3 dir = Vector3Normalize(Vector3Subtract(q, p));
                const float along = dir.x * std::sin(az) + dir.z * std::cos(az);  // 1: coming towards us
                score += 0.35f * along * (1.6f - along) * 0.6f;
                if (!tvCams.clearLine(stand(p, az, radius), Vector3Add(p, {0, 0.8f, 0}))) score -= 0.7f;
            }
            if (score > best) best = score, want = az;
        }
        heliWant = want;
    };
    if (camerasFor(race.track())) {
        heliScan -= dt;
        if (!init) look(true), heliScan = 1.0f;
        else if (heliScan <= 0) look(false), heliScan = 1.0f;
    }
    if (!init) {
        packOff = wantOff, packVel = {}, heliAz = heliWant, heliAzV = 0, heliR = radius, heliRV = 0, heliClock = 0;
    } else if (focus != lastFocus) {
        packOff = Vector3Add(packOff, Vector3Subtract(lastCarPos, o));  // the same patch of road, then ease over
    }
    lastCarPos = o;
    tv::damp(packOff.x, packVel.x, wantOff.x, 2.2f, dt);
    tv::damp(packOff.y, packVel.y, wantOff.y, 2.2f, dt);
    tv::damp(packOff.z, packVel.z, wantOff.z, 2.2f, dt);
    tv::damp(heliR, heliRV, radius, 3.0f, dt);
    tv::damp(heliAz, heliAzV, heliAz + std::remainder(heliWant - heliAz, 2 * PI), 6.0f, dt);
    heliClock += dt;
    // (the picture drifts behind a car that speeds up or brakes, and catches up)
    const rr::Vec2 vel = race.cars()[focus].state.velWorld();
    if (!init) heliVel = {vel.x, 0, -vel.y};
    const Vector3 behind = Vector3Subtract({vel.x, 0, -vel.y}, heliVel);
    heliVel = Vector3Add(heliVel, Vector3Scale(behind, 1.0f - std::exp(-dt / 1.1f)));
    Vector3 lag = Vector3Scale(behind, -0.55f);
    if (const float l = Vector3Length(lag); l > 0.35f * heliR) lag = Vector3Scale(lag, 0.35f * heliR / l);
    const Vector3 centre = Vector3Add(o, Vector3Add(packOff, lag));
    c.position = stand(centre, heliAz + 0.05f * std::sin(heliClock * 0.3f), heliR);
    c.position.y = std::max(c.position.y, scene.groundHeight(c.position.x, c.position.z) + 40.0f);
    // (the group a little left of the middle and up: the lower right corner is the graphics')
    const Vector3 down = Vector3Normalize(Vector3Subtract(centre, c.position));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(down, {0, 1, 0}));
    c.target = Vector3Add(centre, Vector3Scale(Vector3Subtract(right, Vector3CrossProduct(right, down)), 0.14f * heliR));
    c.fovy = kFov;
}

void Renderer::updateCamera(const rr::Race& race, int focus, CamMode mode, float dt) {
    Impl& p = *p_;
    p.sync(race, dt);
    p.fx.update(race, dt);

    focus = std::clamp(focus, 0, std::max(0, (int)race.cars().size() - 1));
    CarRender* cr = p.car(focus);
    if (!cr) return;
    if (mode != p.lastMode || focus != p.lastFocus) {
        // the trackside and helicopter cameras swing across to a car close by; the rest start afresh
        // (a trackside camera turns to any car it can see from where it stands: one picture, no jump)
        bool near = mode == p.lastMode && (mode == CAM_TV || mode == CAM_HELI) && p.car(p.lastFocus) &&
                    Vector3Distance(p.car(p.lastFocus)->origin(), cr->origin()) < (mode == CAM_HELI ? 110.0f : 90.0f);
        if (!near && mode == CAM_TV && mode == p.lastMode && p.init && p.tvSpot >= 0 && p.tvSpot < (int)p.tvCams.spots.size()) {
            const Vector3 from = p.tvCams.spots[p.tvSpot].pos, at = Vector3Add(cr->origin(), {0, 0.6f, 0});
            near = Vector3Distance(from, at) < 300.0f && p.tvCams.clearLine(from, at);
        }
        if (!near) p.init = false;
        p.lastMode = mode;
    }
    const Vector3 o = cr->origin(), f = cr->forward(), u = cr->up();
    auto local = [&](float x, float y, float z) {
        return Vector3Add(o, Vector3Add(Vector3Scale(cr->left(), x), Vector3Add(Vector3Scale(u, y), Vector3Scale(f, z))));
    };
    Camera3D c{};
    c.up = {0, 1, 0};
    c.projection = CAMERA_PERSPECTIVE;
    c.fovy = 55;
    const float k = 1.0f - std::exp(-std::min(dt, 0.1f) * 7.0f);
    const Vector3 flat = Vector3Normalize({f.x, 0.25f * f.y, f.z});
    switch (mode) {
        case CAM_CINEMATIC: {
            // a new framing every few seconds: low rear three-quarter, alongside, front three-quarter, high behind
            p.cineClock += dt;
            const int shot = (int)(p.cineClock / 6.0f) % 4;
            const float side = ((int)(p.cineClock / 12.0f) % 2) ? 1.0f : -1.0f;
            // The shot is an offset in the car's heading frame (yaw only, so the suspension's bobbing does
            // not shake it), eased from one shot to the next; it is not chased in world space, which
            // lags tens of metres behind at 90 m/s and makes the distance wobble.
            Vector3 want;  // (left, up, forward)
            switch (shot) {
                case 0: want = {side * 2.6f, 0.8f, -6.5f}; break;
                case 1: want = {side * 5.5f, 1.1f, 1.5f}; break;
                case 2: want = {side * 3.0f, 0.7f, 8.0f}; break;
                default: want = {side * 1.0f, 3.6f, -10.0f}; break;
            }
            if (!p.init) p.cineOff = want;
            p.cineOff = Vector3Lerp(p.cineOff, want, 1.0f - std::exp(-std::min(dt, 0.1f) * 2.5f));
            const Vector3 fh = Vector3Normalize({f.x, 0, f.z});
            const Vector3 lh = {fh.z, 0, -fh.x};
            p.eye = Vector3Add(o, Vector3Add(Vector3Scale(lh, p.cineOff.x), Vector3Add({0, p.cineOff.y, 0}, Vector3Scale(fh, p.cineOff.z))));
            p.eye.y = std::max(p.eye.y, p.scene.groundHeight(p.eye.x, p.eye.z) + 0.5f);
            c.position = p.eye;
            c.target = Vector3Add(o, {0, 0.5f, 0});
            c.fovy = shot == 2 ? 44.0f : 52.0f;
            break;
        }
        case CAM_TV:
            p.tvCamera(race, focus, std::min(dt, 0.1f), c);
            break;
        case CAM_HELI:
            p.heliCamera(race, focus, std::min(dt, 0.1f), c);
            break;
        case CAM_TOP: {
            c.position = Vector3Add(o, {0, 105.0f, 0});
            c.target = o;
            c.up = Vector3Normalize({f.x, 0, f.z});
            c.fovy = 40;
            break;
        }
        case CAM_ORBIT: {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
                const Vector2 md = GetMouseDelta();
                p.orbitYaw -= md.x * 0.005f;
                p.orbitPitch = std::clamp(p.orbitPitch + md.y * 0.004f, -0.05f, 1.4f);
            }
            p.orbitDist = std::clamp(p.orbitDist - GetMouseWheelMove() * 0.8f, 3.5f, 40.0f);
            const float yaw = std::atan2(f.x, f.z) + p.orbitYaw;
            c.target = Vector3Add(o, {0, 0.5f, 0});
            c.position = Vector3Add(c.target, {std::sin(yaw) * std::cos(p.orbitPitch) * p.orbitDist, std::sin(p.orbitPitch) * p.orbitDist,
                                               std::cos(yaw) * std::cos(p.orbitPitch) * p.orbitDist});
            c.position.y = std::max(c.position.y, p.scene.groundHeight(c.position.x, c.position.z) + 0.3f);
            c.fovy = 45;
            break;
        }
        case CAM_DYNAMIC: {
            const rr::Car& car = race.cars()[focus];
            const rr::Vec2 v = car.state.velWorld();
            DynamicCam::Input in{o, f, {v.x, 0, -v.y}, car.state.ax, car.state.ay, car.state.yawRate,
                                 std::max(car.state.drsFlap, car.state.kersPowerNow > 1000 ? 1.0f : 0.0f), !car.onTrack};
            if (!p.init) p.dynamicCam.reset();
            p.dynamicCam.update(in, dt, c);
            c.position.y = std::max(c.position.y, p.scene.groundHeight(c.position.x, c.position.z) + 0.6f);
            break;
        }
        case CAM_TCAM:  // above and just behind the driver, the airbox camera of the era
            // (0.5 m, the near plane, behind the helmet: the camera's own housing and the roll hoop are cut away)
            c.position = local(0, 1.14f, cr->head().z - 0.67f);
            c.target = local(0, 0.85f, 25.0f);
            c.up = u;
            c.fovy = 70;
            break;
        case CAM_NOSE:  // on the nose, looking down the road
#ifdef RR_ES3
            // (higher than it was: half a metre ahead, where the picture begins, its lower edge is 0.36 m further down, and on a
            // bump that was under the road)
            c.position = local(0, 0.62f, 2.30f);
            c.target = local(0, 0.40f, 30.0f);
            for (float ahead : {0.0f, 0.6f, 1.2f}) {
                const Vector3 q = Vector3Add(c.position, Vector3Scale(f, ahead));
                const float low = p.scene.groundHeight(q.x, q.z) + 0.50f - c.position.y;
                if (low > 0) c.position.y += low, c.target.y += low;
            }
#else
            c.position = local(0, 0.42f, 2.35f);
            c.target = local(0, 0.35f, 30.0f);
#endif
            c.up = u;
            c.fovy = 72;
            break;
        case CAM_CHASE:
        default: {
            // behind and above, the heading flattened so the camera does not pitch with the car
            const Vector3 want = Vector3Add(Vector3Subtract(o, Vector3Scale(flat, 7.2f)), {0, 2.3f, 0});
            const Vector3 wantLook = Vector3Add(Vector3Add(o, Vector3Scale(flat, 3.0f)), {0, 0.9f, 0});
            if (!p.init) p.eye = want, p.look = wantLook;
            p.eye = Vector3Lerp(p.eye, want, k);
            p.look = Vector3Lerp(p.look, wantLook, std::min(1.0f, k * 2));
            p.eye.y = std::max(p.eye.y, p.scene.groundHeight(p.eye.x, p.eye.z) + 0.8f);
            c.position = p.eye;
            c.target = p.look;
            c.fovy = 58;
            break;
        }
    }
    p.camCut = !p.init || !p.haveCamPos || Vector3Distance(c.position, p.lastCamPos) > 30.0f ||
               (mode == CAM_TV && p.tvSpot != p.lastTvSpot);
    p.lastTvSpot = p.tvSpot;
    p.lastFocus = focus;
    p.lastCamPos = c.position;
    p.haveCamPos = true;
    p.init = true;
    camera = c;
}

void Renderer::sampleCamera(const rr::Race& race, int focus, CamMode mode, float dt) {
    Impl& p = *p_;
    std::vector<CamStats::Car> cars;
    for (int k = 0; k < (int)race.cars().size(); ++k) {
        const int i = k == 0 ? focus : k <= focus ? k - 1 : k;  // the followed one first
        if (const CarRender* c = p.car(i)) cars.push_back({c->origin(), c->forward(), c->left()});
    }
    const char* name = mode == CAM_TV && p.tvSpot >= 0 ? tv::kindName(p.tvCams.spots[p.tvSpot].kind) : mode == CAM_HELI ? "HELI" : "ONBOARD";
    p.stats.sample(race.time(), p.camCut, name, camera, (float)GetScreenWidth() / std::max(GetScreenHeight(), 1), cars, p.scene.occluders(),
                   [&p](float x, float z) { return p.scene.groundHeight(x, z); }, dt);
    p.synced = false;
}

Rectangle Renderer::carBox(int focus) const {
    const CarRender* cr = focus >= 0 ? p_->car(focus) : nullptr;
    if (!cr) return {};
    const Vector3 look = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < 8; ++i) {
        const Vector3 at = Vector3Add(cr->origin(), Vector3Add(Vector3Scale(cr->left(), i & 1 ? 0.95f : -0.95f),
                                      Vector3Add(Vector3Scale(cr->up(), i & 2 ? 0.95f : 0.0f), Vector3Scale(cr->forward(), i & 4 ? 2.3f : -2.3f))));
        if (Vector3DotProduct(Vector3Subtract(at, camera.position), look) < 0.5f) return {};
        const Vector2 s = GetWorldToScreen(at, camera);
        x0 = std::min(x0, s.x), x1 = std::max(x1, s.x), y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

std::vector<Renderer::CarMark> Renderer::carMarks() const {
    std::vector<CarMark> out;
    const Vector3 look = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), focal = 0.5f * H / std::tan(camera.fovy * DEG2RAD * 0.5f);
    const Occluders& occ = p_->scene.occluders();
    for (int i = 0; i < (int)p_->cars.size(); ++i) {
        const CarRender* cr = p_->car(i);
        if (!cr) continue;
        const Vector3 top = Vector3Add(cr->origin(), {0, 1.05f, 0});
        const float ahead = Vector3DotProduct(Vector3Subtract(top, camera.position), look);
        if (ahead < 1.0f) continue;
        const bool above = look.y < -0.5f;
        const Vector2 at = GetWorldToScreen(above ? Vector3Add(cr->origin(), {0, 0.4f, 0}) : top, camera);
        const float size = 4.6f * focal / ahead;
        if (at.x < -0.1f * size || at.x > W + 0.1f * size || at.y < 0 || at.y > H + 0.2f * size || size < 12) continue;
        // in sight: neither the scenery nor a brow of the road in between
        const float dist = Vector3Distance(top, camera.position);
        bool seen = occ.hit(camera.position, top, std::min(1.5f, dist)) < 0;
        for (int k = 1; k < 12 && seen; ++k) {
            const Vector3 q = Vector3Lerp(camera.position, top, k / 12.0f);
            seen = q.y > p_->scene.groundHeight(q.x, q.z);
        }
        out.push_back({i, at, size, seen, above});
    }
    return out;
}

float Renderer::angleHeld() const { return p_->tvHeld; }

void Renderer::reportCamera(const std::string& track) const { p_->stats.report(track); }

// What each camera gets, in the picture's own terms:
//  - lens depth of field where the shot is a real lens (cinematic, TV): the car in focus, the
//    background and any fence in front of the lens soft; a longer lens blurs more.
//  - a slight blur of far-off things on every camera that looks along the ground.
//  - camera motion blur where the camera moves or pans (not the top-down and orbit views),
//    with the followed car kept sharp.
//  - a little bloom everywhere.
void Renderer::Impl::setPost(const Camera3D& cam, const ViewOptions& opt) {
    gfx::Renderer::PostParams P;
    P.upscale = gr.post.upscale, P.edges = gr.post.edges;  // (fitTargets() has set these; everything else is the view's)
    if (opt.quality <= 0 || lastFocus < 0) {
        P.camera = opt.tvLook ? 1.0f : 0.0f;
        gr.post = P;
        return;
    }
    const bool full = opt.quality >= 2;
    CarRender* cr = car(lastFocus);
    const bool lens = lastMode == CAM_CINEMATIC || lastMode == CAM_TV;
    const bool ground = lastMode != CAM_TOP;
    const float tanHalf = std::tan(cam.fovy * DEG2RAD * 0.5f);
    P.bloom = 0.35f + 0.1f * gr.haze;
    P.ao = full ? 0.7f : 0.5f;
    P.aoRadius = 0.8f;
    P.grade = 1.0f;
    P.bloomThreshold = 0.7f + 0.3f * gr.haze;
    P.glare = gr.haze;
    if (broadcast) {  // neutral, crisp TV picture: little blur, no heavy vignette, natural colour
        P.neutral = 1.0f;
        P.tv = 1.0f;
        P.vignette = 0.12f;
        P.bloom = 0.15f;
        P.bloomThreshold = 1.0f;
        P.ao = full ? 0.6f : 0.4f;
    }
    const Preset* q = pre();
    if (q) {
        P.grade = q->grade, P.neutral = q->neutral, P.tv = q->tv, P.vignette = q->vignette;
        P.bloom = q->bloom, P.bloomThreshold = q->bloomThreshold;
        P.saturation = q->saturation, P.contrast = q->contrast;
    }

    if (ground) {
        P.hazeCoc = q ? q->hazeBlur : broadcast ? 0.8f : 2.4f;
        P.hazeStart = 70.0f;
        P.hazeEnd = 350.0f;
    }
    if (lens && cr) {
        const Vector3 target = Vector3Add(cr->origin(), {0, 0.5f, 0});
        const float f = std::max(Vector3Distance(cam.position, target), 3.0f);
        constexpr float kHalfCar = 2.7f;  // m: the car stays sharp from nose to tail
        P.focusDist = f;
        P.focusTol = 0.6f * kHalfCar / (f * std::max(f - kHalfCar, 1.0f));
        if (lastMode == CAM_TV) {
            // The operator focuses on the group: each car counts as much as it does in the aim, so the focus moves over
            // to others as gently as the camera does, and never jumps with the car that is being followed.
            float sum = 0, mean = 0, square = 0, own = 0;
            for (const auto& [i, share] : tvShare) {
                if (!car(i)) continue;
                const float to = std::max(Vector3Distance(cam.position, Vector3Add(car(i)->origin(), {0, 0.5f, 0})), 6.0f), inv = 1.0f / to;
                sum += share, mean += share * inv, square += share * inv * inv;
                own += share * 0.6f * kHalfCar / (to * (to - kHalfCar));
            }
            if (sum > 0.02f) {
                mean /= sum;
                // deep enough for most of the group
                lensInv = mean, lensTol = own / sum + std::min(1.2f * std::sqrt(std::max(square / sum - mean * mean, 0.0f)), 0.35f * mean);
            }
            if (lensInv > 0) P.focusDist = 1.0f / lensInv, P.focusTol = lensTol;
        }
        P.lensK = (broadcast ? 95.0f : 70.0f) / tanHalf;  // px per dioptre of defocus: a long lens is shallow
        P.maxCoc = q ? q->lensBlur : broadcast ? 8.0f : 14.0f;
    }
    P.taps = lens ? (full ? 32 : 16) : (full ? 14 : 8);

    // motion blur
    float shutter = 0;
    switch (lastMode) {
        case CAM_DYNAMIC:
        case CAM_CHASE: shutter = 0.45f; break;
        case CAM_CINEMATIC: shutter = 0.35f; break;
        case CAM_TV: shutter = 0.5f; break;
        case CAM_HELI: shutter = 0.3f; break;
        case CAM_TCAM:
        case CAM_NOSE: shutter = 0.5f; break;
        default: break;
    }
    P.camera = opt.tvLook ? 1.0f : 0.0f;
    P.shutter = shutter;
    P.cut = camCut;
    if (shutter > 0 && cr) {
        if (lastMode == CAM_TCAM || lastMode == CAM_NOSE) {
            P.keepDepth = 3.5f;  // the car's own nose and wheels
        } else {
            // Every car is smeared by its own way across the picture, a little: those running with the shot are sharp,
            // whichever of them is being followed.
            const Vector3 look = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
            const float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
            seen.resize(cars.size());
            struct Near { float d; int i; };
            std::vector<Near> order;
            for (int i = 0; i < (int)cars.size(); ++i) {
                Seen& at = seen[i];
                const Vector3 centre = car(i) ? Vector3Add(car(i)->origin(), {0, 0.5f, 0}) : Vector3{};
                const float d = car(i) ? Vector3DotProduct(Vector3Subtract(centre, cam.position), look) : 0;
                if (d < 1.0f) { at.ok = false; continue; }
                const Vector2 sp = GetWorldToScreen(centre, cam);
                const Vector2 uv = {sp.x / W, 1.0f - sp.y / H};
                const Vector2 v = at.ok && !camCut ? Vector2Subtract(uv, at.uv) : Vector2{};
                at.v = at.ok && !camCut ? Vector2Lerp(at.v, v, 0.35f) : v;
                at.uv = uv, at.ok = true;
                if (std::fabs(uv.x - 0.5f) < 1.0f && std::fabs(uv.y - 0.5f) < 1.0f) order.push_back({i == lastFocus ? 0.0f : d, i});
            }
            std::sort(order.begin(), order.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
            for (const Near& n : order) {
                if (P.movers == gfx::Renderer::PostParams::kMovers) break;
                const Seen& at = seen[n.i];
                const float d = std::max(Vector3Distance(cam.position, Vector3Add(car(n.i)->origin(), {0, 0.5f, 0})), 1.0f);
                const float ppm = (H * 0.5f) / (tanHalf * d);  // pixels per metre at the car
                const float smear = lastMode == CAM_TV || n.i != lastFocus ? 0.35f * shutter : 0.0f;
                P.mover[P.movers] = {at.uv.x, at.uv.y, 3.6f * ppm / W, 2.4f * ppm / H};
                P.moverBlur[P.movers++] = {at.v.x * smear, at.v.y * smear, 0, 0};
            }
        }
    }
    gr.post = P;
}

// Smoke from the front or rear tyres when they lock under heavy braking: the brake force asked of the
// axle well past what its tyres can give (not just hard braking), the pedal nearly flat and the car
// still fast. dt < 0 ages the smoke by the sim time since the last call.
void Renderer::Impl::updateSmoke(const rr::Race& race, float dt) {
    const double now = race.time();
    if (dt < 0) dt = smokeTime >= 0 && now > smokeTime ? (float)std::min(now - smokeTime, 0.1) : 0.0f;
    for (auto& s : smoke) {
        s.age += dt;
        s.p = Vector3Add(s.p, Vector3Scale(s.v, dt));
        s.v = Vector3Scale(s.v, 1.0f - std::min(1.0f, 1.4f * dt));
    }
    smoke.erase(std::remove_if(smoke.begin(), smoke.end(), [](const Smoke& s) { return s.age >= s.life; }), smoke.end());

    const bool moved = now > smokeTime;
    const bool jump = smokeTime < 0 || now < smokeTime || now - smokeTime > 0.5;  // a restart, replay scrub or fast-forward
    smokeTime = now;
    if (trails.size() != race.cars().size()) trails.assign(race.cars().size(), WheelTrail{});
    if (jump) {
        smoke.clear();
        for (auto& t : trails) t.valid = false;
    }
    if (!moved) return;
    constexpr float kHalfBase = 1.7f, kHalfTrack = 0.72f, kSpacing = 1.3f;
    constexpr float kLockUse = 1.3f, kFullLock = 2.2f;  // brake force asked / what the axle's tyres can give
    for (size_t i = 0; i < race.cars().size(); ++i) {
        const rr::Car& c = race.cars()[i];
        WheelTrail& tr = trails[i];
        const float cy = std::cos(c.state.yaw), sy = std::sin(c.state.yaw);
        Vector3 now4[4];
        for (int w = 0; w < 4; ++w) {
            const float lx = w < 2 ? kHalfBase : -kHalfBase, ly = (w % 2 == 0) ? kHalfTrack : -kHalfTrack;
            now4[w] = W2(c.state.pos + rr::Vec2{lx * cy - ly * sy, lx * sy + ly * cy});
            now4[w].y = scene.groundHeight(now4[w].x, now4[w].z) + 0.1f;
        }
        const float speed = std::hypot(c.state.vx, c.state.vy);
        const bool braking = c.control.brake > 0.9f && speed > 12.0f && !c.dnf && c.pitState == RR_PIT_NONE;
        if (tr.valid && (braking || gfx::gSmokeTest)) {
            const rr::Vec2 vw = c.state.velWorld();
            const Vector3 vel = {vw.x, 0, -vw.y};
            const float fast = std::clamp((speed - 8.0f) / 25.0f, 0.0f, 1.0f);  // a car crawling to a stop barely smokes
            for (int axle = 0; axle < 2; ++axle) {
                const float k = gfx::gSmokeTest ? fast : std::clamp((c.state.gripUse[axle] - kLockUse) / (kFullLock - kLockUse), 0.0f, 1.0f) * fast;
                if (k <= 0) continue;
                for (int w = 2 * axle; w < 2 * axle + 2; ++w) {
                    const Vector3 a = tr.last[w], b = now4[w];
                    const float len = Vector3Distance(a, b);
                    if (len > 25.0f || len < 1e-4f) continue;
                    if (Effects::thinDust && (c.wheelSurf[w] == RR_SURF_GRASS || c.wheelSurf[w] == RR_SURF_GRAVEL || c.wheelSurf[w] == RR_SURF_DIRT)) continue;  // (dust there, no smoke)
                    tr.carry[w] += len;
                    while (tr.carry[w] >= kSpacing && smoke.size() < 600) {
                        tr.carry[w] -= kSpacing;
                        const float u = 1.0f - tr.carry[w] / len;  // where along this step the puff falls
                        Smoke s;
                        s.p = Vector3Lerp(a, b, std::clamp(u, 0.0f, 1.0f));
                        s.p.x += (rnd() - 0.5f) * 0.3f;
                        s.p.z += (rnd() - 0.5f) * 0.3f;
                        s.p.y += 0.1f + rnd() * 0.25f;
                        s.v = Vector3Add(Vector3Scale(vel, 0.12f), {(rnd() - 0.5f) * 1.6f, 0.9f + rnd() * 1.2f, (rnd() - 0.5f) * 1.6f});
                        s.age = 0;
                        s.life = 1.2f + rnd() * 0.8f + 0.5f * k;
                        s.size0 = 0.5f + 0.3f * rnd();
                        s.size1 = 2.2f + 1.2f * k + 1.0f * rnd();
                        s.alpha0 = 0.14f + 0.26f * k;
                        s.rot = rnd() * 6.2832f;
                        s.spin = (rnd() - 0.5f) * 0.8f;
                        smoke.push_back(s);
                    }
                }
            }
        } else {
            for (float& v : tr.carry) v = 0;
        }
        for (int w = 0; w < 4; ++w) tr.last[w] = now4[w];
        tr.valid = true;
    }
}

// Spray, in three layers: jets, which every tyre throws up and back in streaks and which last a moment; the plume, which
// the diffuser and the rear wing pull up into a tail that rises above the car and trails it for a hundred metres; and the
// mist that is left hanging over the road and drifts off with the wind. How much depends on the speed.
void Renderer::Impl::updateSpray(const rr::Race& race) {
    const Preset* q = pre();
    const double now = race.time();
    const float dt = sprayTime >= 0 && now > sprayTime ? (float)(now - sprayTime) : 0.0f;
    const bool jump = sprayTime < 0 || now < sprayTime || now - sprayTime > 0.5;
    sprayTime = now;
    if (!q || q->spray <= 0) { spray.clear(); return; }
    if (sprayCarry.size() != race.cars().size() || jump) sprayCarry.assign(race.cars().size(), 0.0f), spray.clear();
    if (dt <= 0 || jump) return;
    const float drag = std::exp(-1.5f * dt);
    const Vector3 wind = {1.6f, 0, 0.7f};
    for (Drop& s : spray) {
        s.age += dt;
        s.v = Vector3Add(Vector3Scale(Vector3Subtract(s.v, wind), drag), wind);
        s.v.y -= s.sink * dt;
        s.p = Vector3Add(s.p, Vector3Scale(s.v, dt));
    }
    spray.erase(std::remove_if(spray.begin(), spray.end(), [](const Drop& s) { return s.age >= s.life; }), spray.end());
    constexpr size_t kMax = 4200;
    for (size_t i = 0; i < race.cars().size(); ++i) {
        const rr::Car& c = race.cars()[i];
        const float v = std::hypot(c.state.vx, c.state.vy);
        float k = std::clamp((v - 8.0f + 5.0f * q->rain) / (58.0f - 20.0f * q->rain), 0.0f, 1.0f) * q->spray;
        if (c.dnf || k <= 0.01f) continue;
        // a far-off car makes do with fewer, larger puffs and no jets
        const Vector3 here = W2(c.state.pos);
        const float far = haveCamPos ? std::hypot(here.x - lastCamPos.x, here.z - lastCamPos.z) : 0.0f;
#if defined(RR_ES3)
        // (phones: the spray of the cars close by is what one sees; further on the murk hides it)
        constexpr float kSeen = 100.0f, kFine = 45.0f;
        k *= std::clamp((kSeen - far) / 45.0f, 0.0f, 1.0f);
        if (k <= 0.01f) continue;
#else
        constexpr float kFine = 260.0f;
#endif
        if (far > 1100.0f) continue;
        const bool fine = far < kFine;
        const float gap = fine ? 1.5f : far < 500.0f ? 2.6f : 4.5f;
        sprayCarry[i] += v * dt;
        const rr::Vec2 vw = c.state.velWorld();
        const Vector3 vel = {vw.x, 0, -vw.y}, dir = Vector3Scale(vel, 1.0f / std::max(v, 1.0f)), out = {-dir.z, 0, dir.x};
        const float cy = std::cos(c.state.yaw), sy = std::sin(c.state.yaw), fast = std::min(1.0f, v / 75.0f);
        auto at = [&](float lx, float ly, float up) {
            Vector3 p = W2(c.state.pos + rr::Vec2{lx * cy - ly * sy, lx * sy + ly * cy});
            p.y = scene.groundHeight(p.x, p.z) + up;
            return p;
        };
        while (sprayCarry[i] >= gap && spray.size() < kMax) {
            sprayCarry[i] -= gap;
            const float back = sprayCarry[i];
            Drop s{};
            s.sky = s.lit = -1, s.car = (int)i;
            if (fine)
                for (int w = 0; w < 4; ++w) {  // the jets: front left, front right, rear left, rear right
                    const bool rear = w >= 2;
                    const float side = w % 2 ? -1.0f : 1.0f;
                    s.p = at((rear ? -2.05f : 1.25f) - back - 0.5f * rnd(), side * (rear ? 0.78f : 0.82f), 0.25f + 0.35f * rnd());
                    const float lift = (rear ? 4.2f : 1.9f) * (0.55f + 0.7f * rnd()) * (0.15f + 0.85f * fast);
                    // (W2 turns y about: the car's left is -out)
                    const Vector3 aside = Vector3Scale(out, -side * (rear ? 0.8f : 2.4f) * rnd());
                    s.v = Vector3Add(Vector3Scale(vel, (rear ? 0.42f : 0.55f) + 0.15f * rnd()), Vector3Add(aside, {0, lift, 0}));
                    s.axis = Vector3Normalize(Vector3Add(Vector3Scale(dir, -1.0f), {0, rear ? 0.42f : 0.2f, 0}));
                    s.sink = 5.0f;
                    s.age = 0, s.life = (rear ? 0.5f : 0.28f) * (0.5f + 0.9f * rnd());
                    s.size0 = rear ? 0.5f : 0.35f, s.size1 = (rear ? 2.1f : 1.1f) * (0.8f + 0.4f * rnd());
                    s.alpha0 = (rear ? 0.065f : 0.07f) * std::sqrt(k);
                    s.streak = 1;
                    spray.push_back(s);
                }
            // the plume
            const float wide = fine ? 1.0f : gap / 2.0f;
            s.p = at(-2.3f - back, (rnd() - 0.5f) * 2.0f, 0.15f + 0.9f * rnd());
            const float lift = 3.9f * (0.12f + 1.1f * rnd()) * (0.12f + 0.88f * fast);
            s.v = Vector3Add(Vector3Scale(vel, 0.30f + 0.14f * rnd()), {(rnd() - 0.5f) * 3.0f, lift, (rnd() - 0.5f) * 3.0f});
            s.axis = dir;
            s.sink = 0.8f;
            s.life = (1.3f + 1.1f * rnd()) * (0.55f + 0.65f * k);
            s.size0 = 1.2f + 0.9f * fast + 0.5f * rnd(), s.size1 = (2.0f + 4.2f * fast + 1.4f * rnd()) * std::sqrt(wide);
            s.alpha0 = std::min(0.22f, (0.105f + 0.045f * q->rain) * std::sqrt(k) * (0.75f + 0.45f * rnd()));
            s.streak = 0;
            spray.push_back(s);
            // the mist it leaves
            if (rnd() < 0.22f * wide) {
                s.p = at(-4.0f - back, (rnd() - 0.5f) * 3.0f, 1.0f + rnd());
                s.v = Vector3Add(Vector3Scale(vel, 0.16f), {0, 0.9f, 0});
                s.sink = 0.05f;
                s.life = (2.4f + 1.8f * rnd()) * (0.5f + 0.5f * k);
                s.size0 = 3.0f, s.size1 = 5.0f + 9.0f * fast;
                s.alpha0 = (0.035f + 0.025f * q->rain) * k;
                spray.push_back(s);
            }
        }
        sprayCarry[i] = std::min(sprayCarry[i], gap);
    }
}

// The bright things near the view that wet road and lacquer mirror, and the cars' colours for theirs.
void Renderer::Impl::prepareWeather(const rr::Race& race, const Camera3D& cam) {
    auto& w = gr.weather;
    const Preset& q = *pre();
    w.time = (float)std::fmod(race.time(), 600.0);
    w.lights.clear();
    const Vector3 to = Vector3Subtract(cam.target, cam.position);
    const float reach = std::clamp(Vector3Length(to), 40.0f, 400.0f);
    const Vector3 dir = Vector3Normalize(to);
    // how far a point is from the line of sight
    auto off = [&](Vector3 p) {
        const float t = std::clamp(Vector3DotProduct(Vector3Subtract(p, cam.position), dir), 0.0f, reach + 40.0f);
        return Vector3Distance(p, Vector3Add(cam.position, Vector3Scale(dir, t)));
    };
    struct Cand { float d; Vector3 p, c; };
    std::vector<Cand> c;
    if (q.wetness > 0) {
        const float on = rainLight(race.time());
        for (int i = 0; i < (int)cars.size(); ++i)
            if (cars[i] && !race.cars()[i].dnf) {
                // (seen from ahead the car itself is in the way)
                const Vector3 p = rearLight(i), back = Vector3Negate(cars[i]->forward());
                const float k = on * std::clamp(Vector3DotProduct(Vector3Normalize(Vector3Subtract(cam.position, p)), back) * 3.0f, 0.0f, 1.0f);
                if (k > 0.01f) c.push_back({off(p), p, {2.2f * k, 0.05f * k, 0.03f * k}});
            }
        std::sort(c.begin(), c.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
        if (c.size() > 8) c.resize(8);
    }
    if (q.lamps) {
        std::vector<Cand> l;
        constexpr float kReach = 170.0f;
        for (const Vector3& h : scene.lampHeads())
            if (const float d = off(h); d < kReach) {
                const float e = 330.0f * q.lampPower * std::min(1.0f, (1.0f - d / kReach) * 4.0f);
                l.push_back({d, h, {e, e * 1.03f, e * 1.06f}});
            }
        std::sort(l.begin(), l.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
        const size_t room = maxLights > (int)c.size() ? maxLights - c.size() : 0;
        if (maxLights < gfx::Renderer::kLights && l.size() > room)  // (with few of them each has to fade before the next takes its place)
            for (size_t i = 0; i < room; ++i) l[i].c = Vector3Scale(l[i].c, std::clamp((l[room].d - l[i].d) / (0.2f * l[room].d + 1.0f), 0.0f, 1.0f));
        for (size_t i = 0; i < l.size() && i < room; ++i) c.push_back(l[i]);
    }
    for (const Cand& x : c) w.lights.push_back({x.p, x.c});

}

// How much light gets into the spray: the drops are poured into 2.5 m cells, and from each one the way up to the sky and
// the way to the sun are followed through them. The heart and the foot of a plume are darker than its crest, and its far
// side than the one the sun is on: that, more than anything, makes it look thick.
void Renderer::Impl::lightSpray() {
    constexpr unsigned kCells = 1u << 14;
    static constexpr float kCell = 2.5f;  // (static: MSVC wants it captured otherwise)
    murk.assign(kCells, 0.0f), murkKey.assign(kCells, 0u);
    auto cell = [&](int x, int y, int z, bool make) -> float* {
        const unsigned key = ((unsigned)(x & 0xfff) << 18 | (unsigned)(z & 0xfff) << 6 | (unsigned)(y & 0x3f)) + 1u;
        for (unsigned h = key * 2654435761u >> 18, n = 0; n < 24; h = (h + 1) & (kCells - 1), ++n) {
            if (murkKey[h] == key) return &murk[h];
            if (!murkKey[h]) {
                if (!make) return nullptr;
                murkKey[h] = key;
                return &murk[h];
            }
        }
        return nullptr;
    };
    auto fl = [](float v) { return (int)std::floor(v / kCell); };
    for (const Drop& s : spray) {
        const float t = s.age / s.life, size = s.size0 + (s.size1 - s.size0) * std::sqrt(t);
        const float amount = s.alpha0 * (1.0f - t) * std::min(size * size / (kCell * kCell), 5.0f) * (s.streak > 0 ? 0.3f : 1.0f);
        // (shared between the two nearest cells each way up, so that it does not jump as a drop rises)
        const float y = s.p.y / kCell - 0.5f, f = y - std::floor(y);
        const int x = fl(s.p.x), z = fl(s.p.z), y0 = (int)std::floor(y);
        if (float* c = cell(x, y0, z, true)) *c += amount * (1 - f);
        if (float* c = cell(x, y0 + 1, z, true)) *c += amount * f;
    }
    const Vector3 L = gr.sun().dir;
    for (Drop& s : spray) {
        auto through = [&](Vector3 d) {
            float sum = 0;
            for (int i = 1; i <= 3; ++i) {
                const Vector3 q = Vector3Add(s.p, Vector3Scale(d, kCell * (i - 0.3f)));
                if (const float* c = cell(fl(q.x), fl(q.y), fl(q.z), false)) sum += *c;
            }
            return sum;
        };
        const float sky = 0.36f + 0.64f * std::exp(-0.55f * through({0, 1, 0})), lit = std::exp(-0.6f * through(L));
        s.sky = s.sky < 0 ? sky : s.sky + (sky - s.sky) * 0.2f;
        s.lit = s.lit < 0 ? lit : s.lit + (lit - s.lit) * 0.2f;
    }
}

// After the resolve: the spray, then the halos of lamps and rear lights over it.
void Renderer::Impl::drawWeather(const rr::Race& race, const Camera3D& cam) {
    const Preset& q = *pre();
    std::vector<gfx::Renderer::Soft> list;
    const bool onboard = lastMode == CAM_TCAM || lastMode == CAM_NOSE;
#if defined(RR_ES3)
    const float sprayScreens = gfx::gDetail == 0 ? 1.5f : gfx::gDetail == 1 ? 3.0f : spray.empty() && gfx::gSmokeHalf ? 6.0f : 8.0f;
#else
    const float sprayScreens = 8.0f;
#endif
    if (!spray.empty() || !smoke.empty() || !softWarm) {
        const TrackScene::GroundMap& m = scene.groundMap();
        list.reserve(spray.size() + smoke.size());
        lightSpray();
        std::vector<int> rank(race.cars().size(), 2);
        for (int i = 0; i < (int)rank.size(); ++i) {
            const Vector3 at = W2(race.cars()[i].state.pos);
            if (i == lastFocus) rank[i] = 0;
            else if (std::hypot(at.x - cam.position.x, at.z - cam.position.z) < 45.0f) rank[i] = 1;
        }
        for (const Drop& s : spray) {
            if (gfx::lab.noSpray) break;
            const float t = s.age / s.life;
            const float grow = std::sqrt(t), fade = std::min(1.0f, s.age / (s.streak > 0 ? 0.02f : 0.06f)) * (1.0f - t) * (1.0f - 0.35f * t);
            const float young = s.streak > 0 ? 1.4f : std::max(0.0f, 1.0f - s.age / 0.7f);
            const float lit = q.lamps && q.floodKey > 0 ? 0.12f + 0.88f * m.floodAt(s.p.x, s.p.z) : 1.0f;
            list.push_back({s.p, s.axis, s.size0 + (s.size1 - s.size0) * grow, 1.6f * young, s.alpha0 * fade, {lit * s.sky, s.streak, lit * s.lit}, rank[s.car]});
        }
        // the driver finishes a shader when it is first drawn with, for up to 0.1 s: one unseen puff in the first picture
        if (!softWarm) list.push_back({Vector3Add(cam.position, Vector3Scale(Vector3Normalize(Vector3Subtract(cam.target, cam.position)), 8.0f)), {0, 1, 0}, 1.0f, 0, 0.006f, {0.5f, 0, 0.5f}});
        softWarm = true;
        // tyre smoke, in the same air; on a wet road a locked wheel makes hardly any
        for (const Smoke& s : smoke) {
            const float t = s.age / s.life, fade = std::min(1.0f, s.age / 0.12f) * std::pow(1.0f - t, 1.5f);
            const float lit = q.lamps && q.floodKey > 0 ? 0.12f + 0.88f * m.floodAt(s.p.x, s.p.z) : 1.0f;
            list.push_back({s.p, {0, 1, 0}, s.size0 + (s.size1 - s.size0) * std::sqrt(t), 0, s.alpha0 * fade * 0.13f * (1.0f - 0.8f * q.wetness), {0.7f * lit, 0, 0.7f * lit}});
        }
        const Vector3 sun = gr.sun().irradiance;
        const Vector3 light = Vector3Add(Vector3Scale(gr.ambientColor(), 1.25f), Vector3Scale(q.floodFill, 0.22f));
        const float grey = (light.x + light.y + light.z) / 3;  // water is white: only a hint of the sky's colour
        const float blown = (float)std::fmod(race.time(), 600.0);
        gr.drawSoft(list, Vector3Lerp({grey * 0.98f, grey, grey * 1.03f}, light, 0.2f), sprayScreens, false, Vector3Scale(sun, 0.20f), {1.6f * blown, 0.5f * blown, 0.7f * blown});
        list.clear();
    }
    // phones: dust off the grass and the gravel as clouds too, each tone in a go of its own (puffs lit like the road, hundreds over one another, were far too slow)
    if (Effects::thinDust && !Effects::hideDust && !gfx::lab.noSpray) {
        const Vector3 sun = gr.sun().irradiance, sky = Vector3Scale(gr.ambientColor(), 1.1f);
        const float blown = (float)std::fmod(race.time(), 600.0);
        std::vector<Color> tones;
        for (const Effects::Particle& s : fx.particles())
            if (s.kind == 1 && std::none_of(tones.begin(), tones.end(), [&](const Color& c) { return c.r == s.col.r && c.b == s.col.b; })) tones.push_back(s.col);
        for (const Color& c : tones) {
            for (const Effects::Particle& s : fx.particles()) {
                if (s.kind != 1 || s.col.r != c.r || s.col.b != c.b) continue;
                const float t = s.age / s.life, fade = std::min(1.0f, s.age / 0.08f) * std::pow(1.0f - t, 1.3f);
                const float lit = q.lamps && q.floodKey > 0 ? 0.12f + 0.88f * scene.groundMap().floodAt(s.p.x, s.p.z) : 1.0f;
                list.push_back({s.p, {0, 1, 0}, 2.0f * s.size * 1.5f, 0, c.a / 255.0f * fade * 0.28f, {0.9f * lit, 0, 0.9f * lit}});
            }
            auto lin = [](unsigned char v) { return std::pow(v / 255.0f, 2.2f); };
            const float pale = (lin(c.r) + lin(c.g) + lin(c.b)) / 3;  // (fine dust is paler than the ground it comes from)
            const Vector3 tone = Vector3Scale(Vector3Lerp({lin(c.r), lin(c.g), lin(c.b)}, {pale, pale, pale}, 0.55f), 1.5f);
            const Vector3 light = Vector3Add(sky, Vector3Scale(q.floodFill, 0.22f));
            gr.drawSoft(list, Vector3Multiply(light, tone), std::min(sprayScreens, 3.0f) / tones.size(), false, Vector3Scale(Vector3Multiply(sun, tone), 0.30f), {1.6f * blown, 0.5f * blown, 0.7f * blown});
            list.clear();
        }
    }
    if (q.wetness > 0 && !gfx::lab.noHalos) {
        const float on = rainLight(race.time()), mist = 0.25f + 0.75f * q.spray;
        for (int i = 0; i < (int)cars.size(); ++i) {
            if (!cars[i] || race.cars()[i].dnf || (onboard && i == lastFocus)) continue;
            const Vector3 p = rearLight(i), d = Vector3Subtract(cam.position, p);
            const float facing = Vector3DotProduct(Vector3Normalize(d), Vector3Negate(cars[i]->forward()));
            if (facing < 0.05f) continue;
            const float a = std::min(1.0f, facing * 2.0f) * on;
            const Vector3 at = Vector3Add(p, Vector3Scale(Vector3Normalize(d), 0.15f));
            list.push_back({at, {}, 0.35f + 0.75f * mist, 0, 0.26f * a, {1.0f, 0.10f, 0.05f}});
        }
        gr.drawSoft(list, {3.0f, 3.0f, 3.0f}, 1.0f, true);
        list.clear();
    }
    if (q.lamps && q.lampPower > 0 && !gfx::lab.noHalos) {
        for (const Vector3& h : scene.lampHeads()) {
            const Vector3 d = Vector3Subtract(cam.position, h);
            const float z = Vector3Length(d);
            if (z > 1500.0f) continue;
            // (a halo keeps a little size far off, as a bright point does in a lens)
            list.push_back({Vector3Add(h, Vector3Scale(d, 1.2f / z)), {}, 5.0f + 0.018f * z + 6.0f * q.rain, 0, 0.24f * q.lampPower, {0.93f, 0.97f, 1.0f}});
        }
        for (const Vector3& h : scene.smallLamps()) {
            const Vector3 d = Vector3Subtract(cam.position, h);
            const float z = Vector3Length(d);
            if (z > 600.0f || z < 2.0f) continue;
            list.push_back({Vector3Add(h, Vector3Scale(d, 0.3f / z)), {}, 0.9f + 0.007f * z, 0, 0.30f * q.lampPower * (1.0f - z / 600.0f), {1.0f, 0.72f, 0.42f}});
        }
        gr.drawSoft(list, {1.6f, 1.6f, 1.6f}, 1.5f, true);
    }
    const double now = race.time(), past = now - rainTime;
    if (past > 0 || past < -1e-6) {
        rainEyeV = !camCut && past > 1e-4 && past < 0.2 ? Vector3Scale(Vector3Subtract(cam.position, rainEye), (float)(1.0 / past)) : Vector3{};
        rainEye = cam.position, rainTime = now;
    }
    if (q.rain > 0 && lastMode != CAM_TOP && !gfx::lab.noRain) {
        const Vector3 light = Vector3Add(Vector3Scale(gr.ambientColor(), 1.15f), Vector3Scale(q.floodFill, 0.30f));
        gr.drawRain(q.rain, light, {1.3f, -8.5f, 0.7f}, (float)std::fmod(now, 600.0), rainEyeV);
    }
}

void Renderer::fitTargets() {
    p_->gr.setTargets(budget.msaa, budget.compact);
    p_->gr.post.upscale = budget.upscale, p_->gr.post.edges = budget.edges;
    p_->scene.setReach(budget.nearReach, budget.farReach, budget.treeReach);
    const int w = std::max(2, (int)(GetScreenWidth() * budget.scale + 0.5f)), h = std::max(2, (int)(GetScreenHeight() * budget.scale + 0.5f));
#if defined(RR_ES3)
    const float room = std::max(budget.room, budget.scale);
    p_->gr.resize(w, h, std::max(2, (int)(GetScreenWidth() * room + 0.5f)), std::max(2, (int)(GetScreenHeight() * room + 0.5f)));
#else
    if (w != p_->gr.width() || h != p_->gr.height()) p_->gr.resize(w, h);
#endif
}

const std::vector<Preset>& Renderer::presets() const { return p_->presets; }

void Renderer::setPreset(const Preset& q) {
    auto& all = p_->presets;
    size_t i = 0;
    while (i < all.size() && all[i].name != q.name) ++i;
    if (i == all.size()) all.push_back(q);
    else all[i] = q;
    p_->applyPreset((int)i);
}

Vector3 Renderer::carOrigin(int focus) const {
    CarRender* c = p_->car(focus);
    return c ? c->origin() : Vector3{};
}
float Renderer::groundHeight(float x, float z) const { return p_->scene.groundHeight(x, z); }

bool Renderer::enterStudio(const std::string& skyDir, const std::string& sky) {
    std::string err;
    gfx::Renderer& g = p_->gr;
    if (!g.loadSky(skyDir, sky, &err)) return false;
    const gfx::Renderer fresh;
    g.over = fresh.over, g.weather = fresh.weather;
    g.haze = 0, g.fogDensity = 0, g.shadowDeepen = 0;
    g.skyIntensity = 1.0f, g.sunIntensity = 1.0f, g.exposure = 1.25f;
    g.over.sun = true, g.over.disc = false;
    g.over.irradiance = {2.2f, 2.2f, 2.3f};
    g.over.elevation = 62 * DEG2RAD, g.over.hasAzimuth = true, g.over.azimuth = 0.7f;
    g.over.fog = true, g.over.fogColor = {0, 0, 0};
    p_->preset = -1, p_->skyIdx = 0;
    p_->spray.clear(), p_->smoke.clear();
    return true;
}

void Renderer::drawStudio(const rr::Race& race, int focus) {
    Impl& p = *p_;
    p.sync(race, 0);
    fitTargets();
    CarRender* c = p.car(focus);
    if (!c) return;
    const Vector3 o = c->origin();
    p.gr.lookFrom(camera, o.y - 1);
    for (int cascade : {(int)gfx::Renderer::kCarCascade, 0, 1}) {  // (the others: empty, so nothing of the track is left in them)
        p.gr.beginShadows(o, cascade == gfx::Renderer::kCarCascade ? 6.0f : 40.0f, cascade);
        if (cascade == gfx::Renderer::kCarCascade) c->drawShadow(p.gr);
        p.gr.endShadows();
    }
    p.gr.blobs.assign(1, {o.x, o.z, race.cars()[focus].state.yaw, o.y, c->roadTilt()});
    p.gr.beginScene(camera);
    if (!p.floor.vertexCount) {  // a dark, polished floor that fades out into the room
        gfx::MeshBuilder mb;
        constexpr int kN = 48;
        constexpr int kR = 6;
        for (int r = 0; r <= kR; ++r)
            for (int i = 0; i < kN; ++i) {
                const float a = i * 2 * PI / kN, u = (float)r / kR, d = 8.5f * u;
                gfx::Vertex v{};
                v.p = {std::cos(a) * d, 0, std::sin(a) * d};
                v.n = {0, 1, 0};
                v.uv = {v.p.x, v.p.z};
                v.c[0] = v.c[1] = v.c[2] = 255, v.c[3] = (unsigned char)(255 * (1 - u) * (1 - u) * (1 + 0.6f * u));
                mb.add(v);
            }
        for (int r = 0; r < kR; ++r)
            for (int i = 0; i < kN; ++i) {
                const int j = (i + 1) % kN, a = r * kN;
                mb.tri(a + i, a + kN + j, a + kN + i);
                mb.tri(a + i, a + j, a + kN + j);
            }
        p.floor = mb.build()[0];
        Image im = GenImageColor(1, 1, WHITE);
        p.floorSet = gfx::flatTextureSet(LoadTextureFromImage(im), 0.42f);
        UnloadImage(im);
    }
    c->draw(p.gr);
    gfx::Material m;
    m.layer[0] = &p.floorSet;
    m.tint = {0.010f, 0.010f, 0.011f};
    m.normalStrength = 0;
    m.decal = true;
    m.doubleSided = true;
    Matrix at = c->body();
    at.m12 = o.x, at.m13 = o.y - 0.012f, at.m14 = o.z;
    p.gr.draw(p.floor, m, at);
    p.gr.blobs.clear();
    p.gr.endScene();
    gfx::Renderer::PostParams P;
    P.neutral = 1, P.grade = 0.4f, P.vignette = 0.25f, P.bloom = 0.10f, P.bloomThreshold = 1.2f;
    p.gr.post = P;
    rlViewport(0, 0, GetRenderWidth(), GetRenderHeight());
    p.gr.present(0, 0, GetScreenWidth(), GetScreenHeight());
    p.synced = false;
}

// The light on the tail that the rules want lit in the wet, on the panel each model has for it. Dark when it is dry.
void Renderer::Impl::drawRainLights(const rr::Race& race, const std::function<bool(int)>& seen) {
    if (!white.ok()) {
        Image im = GenImageColor(1, 1, WHITE);
        white = gfx::flatTextureSet(LoadTextureFromImage(im), 0.4f);
        UnloadImage(im);
    }
    if (!lightLens.vertexCount) {
        // flat rounded patches that look back, on a panel 1 wide and 1 high (built here for their tangents)
        auto patch = [](gfx::MeshBuilder& mb, Vector3 at, float rx, float ry, float corner) {
            constexpr int kArc = 4;
            auto vert = [&](float x, float y) {
                gfx::Vertex v{};
                v.p = {at.x + x, at.y + y, at.z};
                v.n = {0, 0, -1};
                v.uv = {v.p.x, v.p.y};
                v.c[0] = v.c[1] = v.c[2] = v.c[3] = 255;
                return mb.add(v);
            };
            const auto mid = vert(0, 0);
            auto first = mid, last = mid;
            for (int k = 0; k < 4 * (kArc + 1); ++k) {
                const int q = k / (kArc + 1);
                const float a = 0.5f * PI * (q + (float)(k % (kArc + 1)) / kArc);
                const float cx = (q == 0 || q == 3 ? 1.0f : -1.0f) * rx * (1 - corner), cy = (q < 2 ? 1.0f : -1.0f) * ry * (1 - corner);
                const auto now = vert(cx + rx * corner * std::cos(a), cy + ry * corner * std::sin(a));
                if (k) mb.tri(mid, now, last);
                else first = now;
                last = now;
            }
            mb.tri(mid, first, last);
        };
        gfx::MeshBuilder lens, leds;
        patch(lens, {0, 0, -0.004f}, 0.47f, 0.47f, 0.18f);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 3; ++col) patch(leds, {(col - 1) * 0.29f, (row - 2) * 0.178f, -0.006f}, 0.105f, 0.075f, 1.0f);
        lightLens = lens.build()[0];
        lightLeds = leds.build()[0];
    }
    const Preset* q = pre();
    const bool wet = gr.weather.on && q && q->wetness > 0;
    const float on = wet ? rainLight(race.time()) : 0.0f;
    gfx::Material lens, leds;
    lens.layer[0] = leds.layer[0] = &white;
    lens.normalStrength = leds.normalStrength = 0;
    lens.doubleSided = leds.doubleSided = true;
    lens.tint = {0.20f, 0.008f, 0.006f}, leds.tint = {0.85f, 0.045f, 0.03f};
    lens.glow = 6.0f * on, leds.glow = 11.0f * on;
    if (!wet) leds.tint = {0.22f, 0.012f, 0.010f}, lens.tint = {0.06f, 0.005f, 0.005f};
    gfx::Material whole = lens;  // from afar the diodes run together
    whole.tint = Vector3Lerp(lens.tint, leds.tint, 0.4f), whole.glow = 9.0f * on;
    for (int i = 0; i < (int)cars.size(); ++i) {
        if (!cars[i] || !seen(i)) continue;
        const bool near = gr.pixelSize(rearLight(i)) < 0.012f;
        if (!near && !wet) continue;
        gfx::Material a = near ? lens : whole, b = leds;
        if (race.cars()[i].dnf) a.glow = b.glow = 0;
        gr.draw(lightLens, a, cars[i]->rainLight());
        if (near) gr.draw(lightLeds, b, cars[i]->rainLight());
    }
}

void Renderer::draw(const rr::Race& race, int focus, const ViewOptions& opt) {
    Impl& p = *p_;
    p.sync(race, 0);

    (void)focus;
    fitTargets();
    p.maxLights = std::clamp(budget.lights, 1, (int)gfx::Renderer::kLights);
    const Camera3D& cam = camera;
    const Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    // a retired car has been taken off the track: no body, no shadow
    auto shown = [&](int i) { return p.cars[i] && i < (int)race.cars().size() && !race.cars()[i].dnf; };

    // shadows: a sharp cascade round the view's middle, a coarse one out to about a kilometre
    // (kept between frames, see beginFarShadows), and a fine one just for the cars round
    // the one in view (the middle cascade's 5 cm texels and bias lose an F1 car's shadow under it)
    const float kCarRadius = 12.0f;
    int lookAt = -1;
    {
        float best = 1e9f;
        for (int i = 0; i < (int)p.cars.size(); ++i)
            if (shown(i)) {
                const float d = Vector3Distance(p.cars[i]->origin(), cam.target);
                if (d < best) best = d, lookAt = i;
            }
        if (lookAt >= 0 && (best > 8.0f || Vector3Distance(p.cars[lookAt]->origin(), cam.position) > 150.0f)) lookAt = -1;
#if defined(RR_ES3)
        // the car that is driven before one just ahead of it, nearer to what the camera looks at
        if (shown(0) && Vector3Distance(p.cars[0]->origin(), cam.position) < 12.0f) lookAt = 0;
#endif
    }
    {
        // the ground that the near cascade reaches: a slanted column round its middle, 110 m in radius
        const Vector3 sun = p.gr.sun().dir;
        Vector3 at = Vector3Add(cam.position, Vector3Scale(fwd, 60.0f));
        const float low = std::max(sun.y, 0.15f), drop = std::max(at.y - p.scene.groundHeight(at.x, at.z), 0.0f) / low;
        at = Vector3Subtract(at, Vector3Scale(sun, drop));
        p.gr.lookFrom(cam, p.scene.lowestGround(at, 110.0f / low + 20.0f));
    }
    gfx::prof::mark("shadows cars");
    gfx::prof::pass("car shadow map");
#if defined(RR_ES3)
    p.gr.sizeShadowMaps();
#endif
    auto drawn = [&](int i) { return (gfx::lab.onlyCar < 0 || gfx::lab.onlyCar == i) && gfx::lab.notCar != i; };
    auto boxOf = [&](int i) {
        const Vector3 o = p.cars[i]->origin();
        return BoundingBox{Vector3Subtract(o, {3.6f, 1.5f, 3.6f}), Vector3Add(o, {3.6f, 2.5f, 3.6f})};
    };
    std::vector<char> fine(p.cars.size(), 0);
    if (lookAt >= 0) {
        Vector3 c = p.cars[lookAt]->origin();
#if defined(RR_ES3)
        // (so far forward that it takes in the two just ahead as well)
        if (p.cars.size() > 1 && lookAt == 0) c = Vector3Add(c, Vector3Scale(p.cars[0]->forward(), 4.5f));
#endif
        for (int i = 0; i < (int)p.cars.size(); ++i)
            fine[i] = shown(i) && Vector3Distance(p.cars[i]->origin(), c) < kCarRadius - 3.5f;
        p.gr.beginShadows(c, kCarRadius, gfx::Renderer::kCarCascade);
        for (int i = 0; i < (int)p.cars.size(); ++i)
            if (fine[i] && drawn(i) && !(budget.leaveOut & 128) && p.gr.inShadowView(boxOf(i))) p.cars[i]->drawShadow(p.gr);
        p.gr.endShadows();
    }
    gfx::prof::mark("shadows near");
    gfx::prof::pass("near shadow map");
    // under floodlights only the cars throw shadows: the light comes from masts all round, over the fences and trees
    const bool night = (p.pre() && p.pre()->floodKey > 0.5f) || (budget.leaveOut & 8);
    p.scene.leaveOutTrees(budget.leaveOut & 1);
#if defined(RR_ES3)
    p.scene.useHidden(!(budget.leaveOut & 64));
#endif
    const Vector3 middle = Vector3Add(cam.position, Vector3Scale(fwd, 60.0f));
    bool drawNear = true;
#if defined(RR_ES3)
    bool moving = false;  // something else than scenery is in it: drawn every frame
    for (int i = 0; i < (int)p.cars.size(); ++i) moving = moving || (shown(i) && !fine[i]);
    if (!moving) drawNear = p.gr.beginNearShadows(middle, gfx::lab.nearRadius, (night ? 1 : 0) | (p.pre() && p.pre()->lamps ? 2 : 0) | (int)(budget.leaveOut & 1) << 2, night, budget.nearEvery);
    else
#endif
    p.gr.beginShadows(middle, gfx::lab.nearRadius, 0);
    if (drawNear) {
        if (!night) p.scene.drawShadows(p.gr);
        for (int i = 0; i < (int)p.cars.size(); ++i)
            if (shown(i) && !fine[i] && drawn(i) && !(budget.leaveOut & 128) && p.gr.inShadowView(boxOf(i))) p.cars[i]->drawShadow(p.gr);
        p.gr.endShadows();
    }
    gfx::prof::mark("shadows far");
    gfx::prof::pass("far shadow map");
    int slice = 0, slices = 1;
#if defined(RR_ES3)
    if (budget.farWhole) {
        if (p.gr.beginWholeShadows([&] { return p.scene.casterBoxes(); }, (night ? 1 : 0) | (p.pre() && p.pre()->lamps ? 2 : 0) | (int)(budget.leaveOut & 1) << 2)) {
            if (!night) p.scene.drawShadows(p.gr);
            p.gr.endShadows();
        }
    } else
#endif
    if (p.gr.beginFarShadows(Vector3Add(cam.position, Vector3Scale(fwd, 550.0f)), 750.0f, night ? 1 : 0, &slice, &slices)) {
        if (!night) p.scene.drawShadows(p.gr, slice, slices);
        p.gr.endShadows();
    }

    // contact shadows under the cars nearest the camera, and on their own lower bodies
    struct Near { float d; int i; };
    std::vector<Near> near;
    for (int i = 0; i < (int)p.cars.size(); ++i)
        if (shown(i)) near.push_back({Vector3Distance(p.cars[i]->origin(), cam.position), i});
    std::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
    p.gr.blobs.clear();
    if (near.size() > gfx::Renderer::kBlobs) near.resize(gfx::Renderer::kBlobs);
    // (every fragment goes through the list: only the ones that reach into the view, 20 m for their reflections in wet road)
    const float reach = p.gr.weather.on ? 20.5f : 6.5f;
    near.erase(std::remove_if(near.begin(), near.end(), [&](const Near& c) {
        const Vector3 o = p.cars[c.i]->origin();
        return !p.gr.willSee({Vector3Subtract(o, {reach, 6, reach}), Vector3Add(o, {reach, 6, reach})});
    }), near.end());
    for (int k = 0; k < (int)near.size(); ++k) {
        const Vector3 o = p.cars[near[k].i]->origin();
        p.gr.blobs.push_back({o.x, o.z, race.cars()[near[k].i].state.yaw, o.y, p.cars[near[k].i]->roadTilt()});
        const Color c = teamColor(near[k].i);
        p.gr.weather.blobTint[k] = {std::pow(c.r / 255.0f, 2.2f) * 0.5f + 0.02f, std::pow(c.g / 255.0f, 2.2f) * 0.5f + 0.02f, std::pow(c.b / 255.0f, 2.2f) * 0.5f + 0.02f};
    }
    const bool dry = (budget.leaveOut & 256) && p.gr.weather.on;
    if (dry) p.gr.weather.on = false;  // (given back below)
    const bool weather = p.gr.weather.on;
    if (weather) p.prepareWeather(race, cam);
    gfx::prof::mark("scene");
    gfx::prof::pass("scene");
    p.gr.beginScene(cam);
    if (!(budget.leaveOut & 2)) p.scene.draw(p.gr);
    gfx::prof::mark("cars");
    for (int i = 0; i < (int)p.cars.size(); ++i)
        if (shown(i) && p.gr.inView(boxOf(i)) && drawn(i) && !(budget.leaveOut & 4)) p.cars[i]->draw(p.gr);
    p.gr.blobs.clear();
    p.drawRainLights(race, [&](int i) { return shown(i) && p.gr.inView(boxOf(i)); });
    gfx::prof::mark("decals");
    p.fx.setLevel(opt.quality);
    if (!gfx::lab.noMarks) p.decals.draw(p.gr, p.fx, race, cam.position);
    gfx::prof::mark("sky, smoke");
    if (!(budget.leaveOut & 16) && !gfx::lab.noSky) p.gr.drawSky();
    if (!(budget.leaveOut & 16)) p.scene.drawCutouts(p.gr);  // fences go over the sky and the cars behind them
    if (overlay3d) p.gr.immediate(overlay3d);
    p.updateSmoke(race, std::min(GetFrameTime(), 0.1f));
    if (!p.pre()) {  // no presets, no light for the clouds: plain puffs (otherwise drawWeather draws the smoke)
        std::vector<gfx::Renderer::Puff> puffs;
        puffs.reserve(p.smoke.size());
        for (const auto& s : p.smoke) {
            const float t = s.age / s.life;
            const float fade = std::min(1.0f, s.age / 0.12f) * std::pow(1.0f - t, 1.5f);
            puffs.push_back({s.p, s.size0 + (s.size1 - s.size0) * std::sqrt(t), s.alpha0 * fade, s.rot + s.spin * s.age});
        }
        p.gr.drawPuffs(puffs);
    }
    gfx::prof::mark("resolve");
    p.gr.endScene();
    if (p.pre() && (weather || !p.smoke.empty() || (Effects::thinDust && !p.fx.particles().empty()) || !p.softWarm)) {
        gfx::prof::mark("spray, halos");
        gfx::prof::pass("spray, rain, halos");
        if (weather) p.updateSpray(race);
#if defined(RR_ES3)
        p.gr.softHalf(!weather && gfx::gSmokeHalf);
        p.gr.holdSoft(true);
#endif
        p.drawWeather(race, camera);
        p.gr.holdSoft(false);
    }
    gfx::prof::mark("post");
    p.setPost(camera, opt);
    if (!budget.ao) p.gr.post.ao = 0;
    if (!budget.motionBlur) p.gr.post.shutter = 0;
    if (!budget.hazeBlur) p.gr.post.hazeCoc = 0;
    if (const gfx::Lab& l = gfx::lab; true) {
        if (l.bloom >= 0) p.gr.post.bloom = l.bloom;
        if (l.grade >= 0) p.gr.post.grade = l.grade;
        if (l.vignette >= 0) p.gr.post.vignette = l.vignette;
        if (l.flatTone) p.gr.post.grade = p.gr.post.vignette = p.gr.post.tv = p.gr.post.glare = p.gr.post.contrast = 0, p.gr.post.neutral = p.gr.post.saturation = 1;
        if (l.motion > 0) p.gr.post.cut = false;
    }

    rlViewport(0, 0, GetRenderWidth(), GetRenderHeight());
    p.gr.present(0, 0, GetScreenWidth(), GetScreenHeight());
    if (dry) p.gr.weather.on = true;
    p.synced = false;
}
