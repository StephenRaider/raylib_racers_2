#include "drive.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "platform.hpp"
#include "raymath.h"
#include "rlgl.h"
#include "shapes.hpp"

namespace {
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
constexpr float kShots = 7.0f, kFade = 0.5f, kGrid = 4.4f;  // s
constexpr float kStep = 1.0f / 240.0f;
TyreSound* gSound = nullptr;
AudioStream gStream{};
void callback(void* buffer, unsigned int frames) {
    if (gSound) gSound->render(static_cast<float*>(buffer), (int)frames);
}
}  // namespace

std::string fmtTime(float t) {
    if (t <= 0) return "-:--.---";
    const int m = (int)(t / 60);
    char b[32];
    std::snprintf(b, sizeof b, "%d:%06.3f", m, t - m * 60);
    return b;
}

void TyreSound::init() {
    if (!IsAudioDeviceReady()) return;
    gStream = LoadAudioStream(44100, 32, 2);
    if (!IsAudioStreamValid(gStream)) return;
    gSound = this, on_ = true;
    SetAudioStreamCallback(gStream, callback);
    PlayAudioStream(gStream);
}

void TyreSound::shutdown() {
    if (!on_) return;
    on_ = false, gSound = nullptr;
    StopAudioStream(gStream), UnloadAudioStream(gStream);
}

bool Drive::init(const std::string& specPath, std::string* err) { return sim_.load(specPath, err); }

void Drive::applySettings() {
    sim_.conditions(track(), *settings_);
    view_->setQuality(settings_->quality);
    view_->audio.setMaster(0.15f * settings_->volume * settings_->volume / 3.0f + 0.05f * settings_->volume);
}

void Drive::setMap(const rr::Track& tr) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < tr.size(); i += 6) {
        const rr::Vec2 p = tr.at(i).p;
        x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
        map_.push_back({p.x, p.y});
    }
    for (Vector2& p : map_) p = {(p.x - x0) / (x1 - x0), 1 - (p.y - y0) / (y1 - y0)};
    mapAspect_ = (x1 - x0) / (y1 - y0);
}

void Drive::start(Settings* settings, bool intro, const std::function<void(float, const char*)>& step) {
    auto at = [&](float f, const char* what) { if (step) step(f, what); };
    settings_ = settings;
    at(0.0f, "Preparing the car");
    view_->setCar(settings_->car);
    at(0.15f, "Setting the weather");
    view_->setConditions(settings_->weather, settings_->tod);
    at(0.45f, "Finding the racing line");
    applySettings();
    at(0.7f, "Going to the grid");
    sim_.newSession();
    time_ = 0;
    placeAt(track().length() - 14.0f);
    haptics_.reset();
    phase_ = intro ? SHOTS : GRID;
    phaseT_ = 0;
    fps_.clear();
}

void Drive::skipIntro() { phase_ = RUN, phaseT_ = 10; }

void Drive::placeAt(float s, float speed) {
    sim_.place(s, speed);
    simAcc_ = 0;
    wheelAngle_ = steerCmd_ = throttleCmd_ = brakeCmd_ = 0;
    wheelPtr_ = -1000;
    publish(0);
    view_->r.stepEffects(view_->race, 0);
}

void Drive::resetToTrack() {
    const float s = loc_.s, lat = clampf(loc_.lateral, -loc_.halfWidth + 3.0f, loc_.halfWidth - 3.0f);
    const float m = sim_.maxS;
    placeAt(s);
    cs_.pos = track().pointAt(s, lat);
    sim_.maxS = m;
    publish(0);
}

// ---------------------------------------------------------------- controls

// As GRID has them: the wheel low on the left, the accelerator lower right with the brake above it. A thumb need not hit
// them: the whole side of the screen belongs to each, and the accelerator's thumb can slide up onto the brake.
struct Drive::Touch {
    Vector2 wheel, gas, brake, left, right, boost, drs;
    float wheelR, gasR, brakeR, arrowR, buttonR;
    Rectangle steerSide, pedalSide;
    float split;  // above it the brake, below it the accelerator
};

Drive::Touch Drive::layout(const UI& ui) const {
    const float W = ui.W(), H = ui.H();
    static const float size[5] = {165, 190, 215, 245, 280};
    Touch t{};
    t.wheelR = size[settings_->wheelSize];
    t.gasR = 118, t.brakeR = 98, t.arrowR = 96;
    const bool m = settings_->mirrored;
    auto X = [&](float x) { return m ? W - x : x; };
    t.wheel = {X(std::max(t.wheelR + 60, 330.0f)), H - t.wheelR - 34};
    t.left = {X(170), H - 190}, t.right = {X(430), H - 190};
    if (m) std::swap(t.left, t.right);
    t.gas = {X(W - 185), H - 190};
    t.brake = {X(W - 185), H - 480};
    t.split = H - 335;
    // (beside the accelerator, so that its thumb can lie on both)
    t.buttonR = 64;
    t.boost = {X(W - 385), H - 118}, t.drs = {X(W - 385), H - 272};
    t.steerSide = {m ? W * 0.62f : 0, H * 0.22f, W * 0.38f, H * 0.78f};
    t.pedalSide = {m ? 0 : W * 0.68f, H * 0.22f, W * 0.32f, H * 0.78f};
    return t;
}

void Drive::readControls(UI& ui, float dt, DriverInput* in) {
    const Settings& s = *settings_;
    const Touch t = layout(ui);
    float gas = 0, brake = 0;
    arrowL_ = arrowR_ = boostHeld_ = drsHeld_ = false;
    bool holding = false;
    for (const Pointer& p : ui.pointers()) {
        if (!p.down) continue;
        if (CheckCollisionPointRec(p.start, t.pedalSide)) {
            const bool onBoost = !s.assists.autoBoost && CheckCollisionPointCircle(p.pos, t.boost, t.buttonR * 1.15f);
            const bool onDrs = !s.assists.autoDrs && CheckCollisionPointCircle(p.pos, t.drs, t.buttonR * 1.15f);
            if (onBoost || onDrs) {
                boostHeld_ = boostHeld_ || onBoost, drsHeld_ = drsHeld_ || onDrs, gas = 1;
                continue;
            }
            const bool top = p.pos.y < t.split;
            float v = 1;
            if (s.slider) v = top ? clampf((t.split - p.pos.y) / 230.0f, 0.1f, 1) : clampf((ui.H() - 40 - p.pos.y) / 220.0f, 0.1f, 1);
            (top ? brake : gas) = std::max(top ? brake : gas, v);
        } else if (CheckCollisionPointRec(p.start, t.steerSide)) {
            if (s.control == 1) {
                const float mid = 0.5f * (t.left.x + t.right.x);
                (p.pos.x < mid ? arrowL_ : arrowR_) = true;
                continue;
            }
            if (p.pressed && wheelPtr_ == -1000) {
                wheelPtr_ = p.id;
                wheelLast_ = p.pos;
                // (under the thumb: taken by its upper rim, so there is room to turn either way)
                wheelAt_ = s.underThumb ? Vector2{p.pos.x, std::min(p.pos.y + 0.75f * t.wheelR, ui.H() - 0.6f * t.wheelR)} : t.wheel;
                wheelMoved_ = s.underThumb;
            }
            if (p.id != wheelPtr_) continue;
            holding = true;
            // The rim follows the thumb: it turns by the part of the thumb's way that runs round the hub. Near the hub,
            // where that would spin it, the thumb counts as if it were further out.
            const Vector2 r = Vector2Subtract(wheelLast_, wheelAt_), d = Vector2Subtract(p.pos, wheelLast_);
            const float rr = std::max(r.x * r.x + r.y * r.y, 0.45f * t.wheelR * t.wheelR);
            wheelAngle_ += (r.x * d.y - r.y * d.x) / rr;
            wheelLast_ = p.pos;
        }
    }
    if (!holding) wheelPtr_ = -1000;
    if (!s.underThumb) wheelMoved_ = false;

    // keyboard (desktop testing)
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) gas = 1;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) brake = 1;
    if (!s.assists.autoBoost && IsKeyDown(KEY_LEFT_SHIFT)) boostHeld_ = true;
    if (!s.assists.autoDrs && IsKeyDown(KEY_E)) drsHeld_ = true;
    const bool kl = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT), kr = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);

    static const float turn[5] = {70, 90, 115, 150, 190};
    const float maxAngle = turn[s.wheelTurn] * DEG2RAD;
    if (s.control == 0 && !kl && !kr) {
        wheelAngle_ = clampf(wheelAngle_, -maxAngle, maxAngle);
        if (!holding) {
            static const float back[5] = {3, 5, 8, 12, 18};
            const float move = back[s.wheelReturn] * dt;
            wheelAngle_ *= std::exp(-0.6f * move);
            wheelAngle_ -= clampf(wheelAngle_, -0.25f * move, 0.25f * move);
        }
        // turned to the right (clockwise) is a negative steer; gentler about the centre as asked
        static const float bend[5] = {1.0f, 1.15f, 1.35f, 1.6f, 2.0f};
        const float x = wheelAngle_ / maxAngle;
        steerCmd_ = -std::copysign(std::pow(std::fabs(x), bend[s.linearity]), x);
    } else {
        const bool l = arrowL_ || kl, r = arrowR_ || kr;
        const float target = (l ? 1.0f : 0.0f) - (r ? 1.0f : 0.0f);
        static const float speed[5] = {1.6f, 2.3f, 3.2f, 4.5f, 6.5f};
        steerCmd_ = arrowSteer(steerCmd_, target, speed[s.arrowSpeed], cs_.vx, dt);
        wheelAngle_ = -steerCmd_ * maxAngle;
    }
    // a pedal pressed on glass has no travel: it is given a little
    const float up = s.slider ? 14.0f : 6.0f;
    throttleCmd_ += clampf(gas - throttleCmd_, -14.0f * dt, up * dt);
    brakeCmd_ += clampf(brake - brakeCmd_, -16.0f * dt, (s.slider ? 16.0f : 9.0f) * dt);
    in->boost = boostHeld_, in->drs = drsHeld_;
    in->steer = steerCmd_, in->throttle = throttleCmd_, in->brake = brakeCmd_;
}

// Small, and the same in every view: a turn of the picture's own, so that near and far move alike.
void Drive::shakeCamera(float dt) {
    int kerbs = 0;
    for (int t : wheelType_) kerbs += t == RR_SURF_KERB;
    const float v = std::max(cs_.vx, 0.0f);
    const float dive = clampf(-cs_.ax / 45.0f, 0, 1) * clampf(v / 15, 0, 1), kerb = std::min(kerbs, 2) * 0.5f * clampf(v / 30, 0, 1);
    dive_ += (dive - dive_) * (1 - std::exp(-dt / 0.13f)), kerb_ += (kerb - kerb_) * (1 - std::exp(-dt / 0.05f));
    shakeT_ = std::fmod(shakeT_ + dt, 100.0f);
    Camera3D& c = view_->r.camera;
    const float far = Vector3Distance(c.position, c.target);
    const float jolt = kerb_ * (0.6f * std::sin(shakeT_ * 71) + 0.4f * std::sin(shakeT_ * 113 + 1));
    c.target.y -= far * std::tan((1.1f * dive_ + 0.22f * jolt) * DEG2RAD);
    c.position.y += 0.012f * jolt;
}

// ahead: s since the last physics step, so that the picture runs evenly at any frame rate
void Drive::publish(float ahead) {
    rr::Car& c = view_->race.carsForReplay()[0];
    c.phys = params_;
    c.state = cs_;
    c.state.pos += cs_.velWorld() * ahead;
    c.state.yaw += cs_.yawRate * ahead;
    for (int w = 0; w < 4; ++w) c.state.wheelTemp[w] = sim_.tyres.temp[w];
    c.state.compound = settings_->tyre;  // (the lettering on the tyres: 4 and 5 are the intermediates and the wets)
    c.control.steer = lastInput_.steer, c.control.accel = lastInput_.throttle, c.control.brake = lastInput_.brake;
    c.trackS = loc_.s, c.lateral = loc_.lateral, c.halfWidth = loc_.halfWidth;
    c.onTrack = wheelsOff_ < 3;
    c.surface = wheelType_[0];
    for (int w = 0; w < 4; ++w) c.wheelSurf[w] = wheelType_[w], c.wheelLat[w] = wheelLat_[w];
    c.collisions = wallHits_;
    c.lapsDone = laps_;
    view_->race.setPracticeTime(time_ + ahead);
    if (others) others();
}

// ---------------------------------------------------------------- frame
Drive::Out Drive::frame(UI& ui, float dtReal) {
    const float dt = std::min(dtReal, 0.05f);
    phaseT_ += dt;
    Renderer& r = view_->r;
    if (phase_ == SHOTS) {
        if (phaseT_ > 0.6f && ui.tappedAnywhere() && phaseT_ < kShots) phaseT_ = kShots;
        if (phaseT_ > kShots + kFade) phase_ = GRID, phaseT_ = 0;
        time_ += dt;
        publish(0);
        if (headless_) return STAY;
        introShot(std::min(phaseT_, kShots));
        const bool blur = r.budget.motionBlur;
        r.budget.motionBlur = false;
        r.overlay3d = nullptr;
        view_->frame();
        r.budget.motionBlur = blur;
        view_->audio.update(view_->race, r.camera, 0, true, dt);
        ui.begin2D();
        drawIntro(ui, phaseT_);
        ui.end2D();
        return STAY;
    }
    if (phase_ == GRID && phaseT_ > kGrid) phase_ = RUN, phaseT_ = 0;

    DriverInput in;
    readControls(ui, dt, &in);
    if (phase_ == GRID) in.brake = 1, in.throttle *= 0.6f;  // (revs, but it stays where it is)
    lastInput_ = in;
    if (phase_ == RUN) {
        simAcc_ += dt;
        while (simAcc_ >= kStep) {
            if (autopilot_) sim_.pilot(&in), lastInput_ = in;
            sim_.step(in, kStep);
            simAcc_ -= kStep;
            time_ += kStep;
        }
        if (autopilot_) {
            stuck_ = (std::fabs(cs_.vx) < 2.0f && time_ > 3.0f) ? stuck_ + dt : 0.0f;
            if (stuck_ > 2.5f) resetToTrack(), stuck_ = 0, ++resets_;
        }
        if (IsKeyPressed(KEY_R)) resetToTrack();
        publish(simAcc_);
    } else {
        time_ += dt;
        cs_.rpm = params_.idleRpm + (9000 - params_.idleRpm) * lastInput_.throttle;
        cs_.steerAngle = steerCmd_ * params_.maxSteer;
        publish(0);
    }
    if (headless_) return STAY;
    if (IsKeyPressed(KEY_C)) settings_->camera = (settings_->camera + 1) % 4, camNote_ = 1.6f;
    static const CamMode mode[4] = {CAM_DYNAMIC, CAM_CHASE, CAM_TCAM, CAM_NOSE};
    r.updateCamera(view_->race, 0, mode[settings_->camera], dt);
    r.overlay3d = settings_->assists.line && !clean ? std::function<void()>([this] { drawLine(); }) : nullptr;
    shakeCamera(dt);
    view_->frame();
    view_->audio.update(view_->race, r.camera, 0, true, dt);
    if (phase_ == RUN) {
        tyreSound_.update(tyreVoice(sim_), 0.25f * settings_->volume * 0.55f);
        if (settings_->vibrate && !autopilot_)
            if (const Pulse p = haptics_.next(sim_, dt, settings_->vibrate == 1); p.ms > 0) vibrate(p.ms, p.strength);
    }

    Out out = STAY;
    gfx::prof::mark("hud");
    if (clean || (view_->r.budget.leaveOut & 32)) return STAY;
    ui.begin2D();
    const float fadeIn = phase_ == GRID ? clampf(1 - phaseT_ / 0.7f, 0, 1) : 0;
    drawHud(ui, phase_ == GRID ? clampf((phaseT_ - 0.5f) * 2, 0, 1) * clampf((kGrid - phaseT_) * 2, 0, 1) : 0);
    const float W = ui.W(), H = ui.H();
    if (ui.round({W - 294, 74}, 40, S_PAUSE, 0.5f) || IsKeyPressed(KEY_P) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACK)) out = PAUSE;
    if (ui.round({W - 184, 74}, 40, S_RESET, 0.5f) && phase_ == RUN) resetToTrack();
    if (ui.round({W - 74, 74}, 40, S_CAMERA, 0.5f)) settings_->camera = (settings_->camera + 1) % 4, camNote_ = 1.6f;
    if (fadeIn > 0) DrawRectangle(0, 0, (int)W + 2, (int)H + 2, Fade(BLACK, fadeIn));
    ui.end2D();
    camNote_ -= dt;
    return out;
}

void Drive::frozen(UI& ui, bool display) {
    view_->frame();
    if (!display) return;
    gfx::prof::pass("enlarging, display");
    ui.begin2D();
    drawHud(ui, 0);
    ui.end2D();
}

void Drive::still(UI& ui) {
    (void)ui;
    view_->r.budget.motionBlur = false;
    view_->frame();
    view_->setQuality(settings_->quality);
    view_->audio.update(view_->race, view_->r.camera, 0, false, 1 / 60.0f);
}

// ---------------------------------------------------------------- drawing

// Two looks at the place before the start: the car on the grid, and the climb out of the valley.
void Drive::introShot(float t) {
    Renderer& r = view_->r;
    const rr::Track& tr = track();
    r.updateCamera(view_->race, 0, CAM_CHASE, 0);
    Camera3D c{};
    c.up = {0, 1, 0};
    c.projection = CAMERA_PERSPECTIVE;
    auto at = [&](float s, float lat, float up) {
        s = std::fmod(s + tr.length(), tr.length());
        const rr::Vec2 p = tr.pointAt(s, lat);
        const Vector3 v = {p.x, 0, -p.y};
        return Vector3{v.x, r.groundHeight(v.x, v.z) + up, v.z};
    };
    const float half = 0.5f * kShots, sc = track().length() - 14.0f;
    if (t < half) {
        const float u = t / half;
        c.position = at(sc + 8.5f - 1.6f * u, -4.2f, 0.75f);
        c.target = Vector3Add(r.carOrigin(0), {0, 0.55f, 0});
        // (the car stands right of the black panel)
        const Vector3 f = Vector3Normalize(Vector3Subtract(c.target, c.position)), side = Vector3CrossProduct(f, {0, 1, 0});
        c.target = Vector3Subtract(c.target, Vector3Scale(side, 1.5f));
        c.fovy = 34;
    } else {
        const float u = (t - half) / half;
        c.position = at(880, -11.0f, 2.6f);
        const Vector3 a = at(985, 0, 2.0f), b = at(1090, 0, 6.0f);
        c.target = Vector3Lerp(a, b, 0.25f + 0.5f * u);
        c.fovy = 42 - 3 * u;
    }
    r.camera = c;
}

// A ribbon that lies on the road from the car on: its points stay where they are on the track, and its colour runs smoothly
// from green over yellow to red, so nothing in it jumps from one picture to the next.
void Drive::drawLine() {
    if (!line_.built) return;
    const rr::Track& tr = track();
    lineV_ += (std::max(cs_.vx, 0.0f) - lineV_) * std::min(1.0f, GetFrameTime() * 6.0f);
    const float v = lineV_, from = loc_.s + (settings_->camera >= 2 ? 5.0f : 2.5f);
    constexpr float kFar = 280.0f, kHalf = 0.30f, kSoft = 0.14f;
    struct Row { Vector3 p[4]; Color c; };
    auto rowAt = [&](float at) {
        const float s = std::fmod(at, tr.length()), d = at - loc_.s, vt = line_.speedAt(s);
        // what it would take to be down to the corner's speed there, as a share of the brakes
        const float need = v > vt ? (v * v - vt * vt) / (2 * 28.0f * grip_ * std::max(d, 12.0f)) : 0.0f;
        const float yellow = clampf((need - 0.22f) / 0.20f, 0, 1), red = clampf((need - 0.52f) / 0.22f, 0, 1);
        auto mix = [&](float g, float y, float r) { const float a = g + (y - g) * yellow; return (unsigned char)(a + (r - a) * red); };
        Row w;
        w.c = {mix(60, 245, 235), mix(215, 190, 45), mix(85, 30, 35), (unsigned char)(185 * clampf((at - from) / 6.0f, 0, 1) * clampf((kFar - d) / 110.0f, 0, 1))};
        const float lat = line_.latAt(s), up = 0.03f + 0.0006f * d;
        const float side[4] = {kHalf + kSoft, kHalf, -kHalf, -kHalf - kSoft};
        for (int k = 0; k < 4; ++k) {
            const rr::Vec2 q = tr.pointAt(s, lat + side[k]);
            w.p[k] = {q.x, tr.heightAt(s, lat + side[k]) + up, -q.y};
        }
        return w;
    };
    rlSetTexture(0);
    rlBegin(RL_TRIANGLES);
    Row a = rowAt(from);
    for (float at = from; at < loc_.s + kFar;) {
        const float step = at - loc_.s < 60 ? 2.0f : at - loc_.s < 140 ? 4.0f : 8.0f;
        at = (std::floor(at / step + 0.001f) + 1) * step;
        const Row b = rowAt(at);
        for (int k = 0; k < 3; ++k) {
            auto put = [&](const Row& r, int i) { rlColor4ub(r.c.r, r.c.g, r.c.b, i == 1 || i == 2 ? r.c.a : 0), rlVertex3f(r.p[i].x, r.p[i].y, r.p[i].z); };
            put(a, k), put(b, k), put(b, k + 1), put(a, k), put(b, k + 1), put(a, k + 1);
        }
        a = b;
    }
    rlEnd();
}

void Drive::drawMap(UI& ui, Rectangle r, bool car, float thick, Color c) {
    float w = r.width, h = r.height;
    if (w / h > mapAspect_) w = h * mapAspect_;
    else h = w / mapAspect_;
    const float x = r.x + 0.5f * (r.width - w), y = r.y + 0.5f * (r.height - h);
    const int n = (int)map_.size();
    auto P = [&](int i) { const Vector2& m = map_[((i % n) + n) % n]; return Vector2{x + m.x * w, y + m.y * h}; };
    // one ribbon, mitred at its joints (a line and a disc for each point were 2300 draw calls)
    const int step = std::max(1, n / (r.width > 400 ? 288 : 144)), m = n / step;
    {
        soft::Strip ribbon(c);
        auto side = [&](int k) {
            const Vector2 a = P(((k + m - 1) % m) * step), b = P((k % m) * step), d = P(((k + 1) % m) * step);
            const Vector2 u = Vector2Normalize(Vector2Subtract(b, a)), v = Vector2Normalize(Vector2Subtract(d, b));
            const Vector2 t = Vector2Normalize(Vector2Add(u, v)), nn = {-t.y, t.x};
            const float half = 0.5f * thick / std::max(0.5f, nn.x * -u.y + nn.y * u.x);
            const float in = std::max(half - 0.5f * soft::pixel, 0.0f), out = half + 0.5f * soft::pixel;
            const Vector2 p[4] = {Vector2Add(b, Vector2Scale(nn, out)), Vector2Add(b, Vector2Scale(nn, in)), Vector2Subtract(b, Vector2Scale(nn, in)), Vector2Subtract(b, Vector2Scale(nn, out))};
            ribbon.row(p);
        };
        for (int k = 0; k <= m; ++k) side(k);
    }
    // the line across the road where the lap starts
    const Vector2 d = Vector2Normalize(Vector2Subtract(P(1), P(-1)));
    ui.line({P(0).x - d.y * thick * 2.6f, P(0).y + d.x * thick * 2.6f}, {P(0).x + d.y * thick * 2.6f, P(0).y - d.x * thick * 2.6f}, thick, c);
    if (car) {
        const Vector2 p = P((int)(loc_.idx / 6.0f + 0.5f));
        soft::circle(p, 9, BLACK);
        soft::circle(p, 7, Color{230, 40, 40, 255});
    }
}

namespace {
// (see-through enough that the road shows behind them; what is pressed gets stronger)
void pedalRing(UI& ui, Vector2 c, float R, float value, Color col, float alpha) {
    const float v = clampf(value, 0, 1);
    soft::circle(c, R, Fade(BLACK, 0.10f * alpha));
    soft::circle(c, (R - 7) * std::sqrt(v), Fade(col, 0.30f * alpha));
    ui.ring(c, R, 6, Fade(col, (0.40f + 0.35f * v) * alpha));
}
void arrow(UI& ui, Vector2 c, float R, float dir, bool down, float alpha) {
    soft::circle(c, R, Fade(down ? WHITE : BLACK, (down ? 0.20f : 0.10f) * alpha));
    ui.ring(c, R, 4, Fade(WHITE, 0.42f * alpha));
    const float k = R * 0.42f;
    const Color w = Fade(WHITE, (down ? 0.75f : 0.5f) * alpha);
    soft::triangle({c.x + dir * k * 0.8f, c.y}, {c.x - dir * k * 0.5f, c.y - k * 0.85f}, {c.x - dir * k * 0.5f, c.y + k * 0.85f}, w);
}
}  // namespace

void Drive::drawHud(UI& ui, float hints) {
    const float W = ui.W(), H = ui.H();
    const Settings& s = *settings_;
    const Color w = Fade(WHITE, 0.95f), g = Fade(WHITE, 0.62f);
    char b[64];
    // thin shades at the top so that white reads on a white sky
    DrawRectangleGradientV(0, 0, (int)W, 210, Fade(BLACK, 0.42f), Fade(BLACK, 0));

    drawMap(ui, {56, 48, 300, 170}, true, 3.0f, Fade(WHITE, 0.9f));
    const Touch t = layout(ui);
    {   // the figures beside the car, between the controls
        const float l0 = s.control == 0 ? t.wheel.x - t.wheelR : t.left.x - t.arrowR, l1 = s.control == 0 ? t.wheel.x + t.wheelR : t.right.x + t.arrowR;
        const float p0 = std::min(t.gas.x - t.gasR, s.assists.autoBoost && s.assists.autoDrs ? 1e9f : t.boost.x - t.buttonR),
                    p1 = std::max(t.gas.x + t.gasR, s.assists.autoBoost && s.assists.autoDrs ? 0.0f : t.boost.x + t.buttonR);
        drawFigures(ui, s.mirrored ? p1 : l1, s.mirrored ? l0 : p0);
    }

    // the controls
    const float show = 1.0f;
    if (s.control == 0) soft::wheel(wheelMoved_ ? wheelAt_ : t.wheel, t.wheelR, wheelAngle_ * RAD2DEG, 0.55f * show);
    else arrow(ui, t.left, t.arrowR, -1, arrowL_, show), arrow(ui, t.right, t.arrowR, 1, arrowR_, show);
    if (!s.assists.autoThrottle) pedalRing(ui, t.gas, t.gasR, throttleCmd_, {70, 215, 90, 255}, show);
    pedalRing(ui, t.brake, t.brakeR, brakeCmd_, {235, 50, 45, 255}, show);
    auto button = [&](const char* name, Vector2 c, bool can, float on) {
        const float a = can ? 1.0f : 0.45f;
        pedalRing(ui, c, t.buttonR, on, WHITE, a);
        ui.text(name, c.x, c.y, 26, Fade(WHITE, 0.75f * a), 1, 1);
    };
    if (!s.assists.autoBoost && params_.kersPower > 0) button("BOOST", t.boost, cs_.kersCharge > 1000, cs_.kersPowerNow > 1000 ? 1.0f : 0.0f);
    if (!s.assists.autoDrs && params_.drsDragScale < 1) button("DRS", t.drs, sim_.drsZone, cs_.drsFlap);
    if (hints > 0) {
        const Color h = Fade(WHITE, hints);
        ui.text(s.control == 0 ? "TURN THE WHEEL" : "STEER", s.control == 0 ? t.wheel.x : 0.5f * (t.left.x + t.right.x), (s.control == 0 ? t.wheel.y - t.wheelR : t.left.y - t.arrowR) - 44, 28, h, 1, 3);
        const int al = s.mirrored ? 0 : 2;
        const float dx = s.mirrored ? 1.0f : -1.0f;
        if (!s.assists.autoThrottle) ui.text("ACCELERATE", t.gas.x + dx * (t.gasR + 26), t.gas.y, 28, h, al, 3);
        ui.text("BRAKE", t.brake.x + dx * (t.brakeR + 26), t.brake.y - 96, 28, h, al, 3);
    }

    // 3, 2, 1
    if (phase_ == GRID) {
        const float left = kGrid - phaseT_;
        if (left < 3) {
            const float u = left - std::floor(left);
            std::snprintf(b, sizeof b, "%d", (int)std::ceil(left));
            ui.text(b, W * 0.5f, H * 0.36f, 120, Fade(WHITE, clampf(u * 3, 0, 1) * clampf((1 - u) * 6, 0, 1)), 1, 0);
        }
    } else if (phase_ == RUN && phaseT_ < 1.0f) {
        ui.text("GO", W * 0.5f, H * 0.36f, 110, Fade(WHITE, 1 - phaseT_), 1, 8);
    }
    if (reverse_) ui.text("REVERSE", W * 0.5f, H * 0.30f, 34, w, 1, 6);
    if (camNote_ > 0) {
        static const char* n[4] = {"DYNAMIC FOLLOW", "FOLLOW", "T-CAM", "NOSE"};
        ui.text(n[s.camera], W * 0.5f, 190, 32, Fade(WHITE, clampf(camNote_ * 2, 0, 1)), 1, 6);
    }
    if (s.showFps) {
        fps_.push_back(GetFrameTime());
        if (fps_.size() > 60) fps_.erase(fps_.begin());
        float sum = 0, worst = 0;
        for (float f : fps_) sum += f, worst = std::max(worst, f);
        std::snprintf(b, sizeof b, "%.0f FPS   WORST %.0f MS   PICTURE %.0f%%", fps_.size() / std::max(sum, 1e-3f), 1000 * worst, 100 * view_->scale());
        ui.text(b, 56, H - 24, 22, g, 0, 1);
    }
}

void Drive::drawIntro(UI& ui, float t) {
    const float W = ui.W(), H = ui.H();
    const Settings& s = *settings_;
    static const char* weather[W_COUNT] = {"Clear", "Partly cloudy", "Overcast", "Damp, drying line", "Rain", "Heavy rain"};
    static const char* tod[3] = {"Day", "Dusk", "Night"};
    static const char* tyre[6] = {"", "Soft", "Medium", "Hard", "Intermediate", "Wet"};
    const float in = clampf(t / 0.5f, 0, 1), pw = W * 0.31f;
    DrawRectangleRec({0, 0, pw, H}, Fade(BLACK, 0.80f * in));
    const Color w = Fade(WHITE, in), g = Fade(WHITE, 0.6f * in);
    const float x = W * 0.045f;
    ui.text("ARDENNES RING", x, H * 0.16f, 58, w, 0, 4);
    char b[64];
    std::snprintf(b, sizeof b, "%s, %.2f km", kSeries, track().length() / 1000);
    ui.text(b, x, H * 0.16f + 54, 30, g, 0, 1);
    ui.line({x, H * 0.27f}, {pw - x, H * 0.27f}, 1.5f, Fade(WHITE, 0.5f * in));
    drawMap(ui, {x, H * 0.30f, pw - 2 * x, H * 0.24f}, false, 4, w);
    ui.line({x, H * 0.57f}, {pw - x, H * 0.57f}, 1.5f, Fade(WHITE, 0.5f * in));
    const float in2 = clampf((t - 0.8f) / 0.5f, 0, 1);
    float y = H * 0.625f;
    const std::pair<const char*, std::string> rows[] = {{"SESSION", "Practice"}, {"CAR", view_->cars()[s.car].team}, {"WEATHER", weather[s.weather]}, {"TIME", tod[s.tod]}, {"TYRES", tyre[s.tyre]}, {"DRIVING AIDS", aidsName(s.preset)}};
    for (const auto& r : rows) {
        ui.text(r.first, x, y, 23, Fade(WHITE, 0.55f * in2), 0, 2);
        ui.text(r.second, x + pw * 0.31f, y, 28, Fade(WHITE, in2), 0, 0.5f);
        y += 56;
    }
    if (t > 1.2f && t < kShots) ui.text("TAP TO SKIP", W - 60, H - 50, 24, Fade(WHITE, 0.6f), 2, 3);
    // cut between the shots, and out
    const float cut = clampf(1 - std::fabs(t - 0.5f * kShots) / 0.22f, 0, 1);
    if (cut > 0) DrawRectangleRec({pw, 0, W - pw + 2, H}, Fade(BLACK, cut));
    const float out = clampf((t - kShots) / kFade, 0, 1), begin = clampf(1 - t / 0.5f, 0, 1);
    if (std::max(out, begin) > 0) DrawRectangleRec({0, 0, W + 2, H + 2}, Fade(BLACK, std::max(out, begin)));
}
