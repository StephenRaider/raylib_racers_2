#include "drive.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "raymath.h"
#include "rlgl.h"
#include "spec.hpp"

namespace {
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
bool paved(int t) { return t == RR_SURF_TARMAC || t == RR_SURF_KERB || t == RR_SURF_PIT || t == RR_SURF_RUNOFF; }
constexpr float kShots = 7.0f, kFade = 0.5f, kGrid = 4.4f;  // s
constexpr float kStep = 1.0f / 240.0f;
}  // namespace

std::string fmtTime(float t) {
    if (t <= 0) return "-:--.---";
    const int m = (int)(t / 60);
    char b[32];
    std::snprintf(b, sizeof b, "%d:%06.3f", m, t - m * 60);
    return b;
}

bool Drive::init(const std::string& specPath, std::string* err) {
    if (!rr::loadCarSpec(specPath, params_, err)) return false;
    // The feel of a phone racer rather than of the desktop's simulation: the tyres let go late and gently, a slide keeps
    // most of its grip and downforce and can be caught, and the front answers at once.
    params_.tireC = 1.16f;
    params_.tireB = 24.0f;
    params_.aeroYawLoss = 0.3f;
    params_.steerRate = 3.6f;
    params_.muLoadDrop *= 0.6f;
    return true;
}

void Drive::applySettings() {
    static const float power[3] = {0.6f, 0.8f, 1.0f};
    params_.torqueScale = power[settings_->power];
    rates_.fuel = 0.0f;
    rates_.tire = settings_->tyreWear ? 1.0f : 0.0f;
    grip_ = tyreGrip(settings_->tyre, settings_->weather);
    wet_ = settings_->weather >= W_RAIN ? 1.0f : settings_->weather == W_DAMP ? 0.6f : 0.0f;
    rates_.ambient = settings_->tod == T_NIGHT ? 15.0f : wet_ > 0 ? 17.0f : 26.0f;
    view_->setQuality(settings_->quality);
    view_->audio.setMaster(0.15f * settings_->volume * settings_->volume / 3.0f + 0.05f * settings_->volume);
    const int key = settings_->tyre * 10 + settings_->weather;
    if (key != lineKey_) {
        lineKey_ = key;
        line_.build(track(), params_, grip_ * 0.95f);
    }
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

void Drive::start(Settings* settings, bool intro) {
    settings_ = settings;
    view_->setCar(settings_->car);
    view_->setConditions(settings_->weather, settings_->tod);
    applySettings();
    laps_ = 0, offTime_ = 0, wallHits_ = 0, odo_ = 0;
    lapTimer_ = lastLap_ = bestLap_ = 0;
    timing_ = false;
    time_ = 0;
    placeAt(track().length() - 14.0f);
    phase_ = intro ? SHOTS : GRID;
    phaseT_ = 0;
    fps_.clear();
}

void Drive::skipIntro() { phase_ = RUN, phaseT_ = 10; }

void Drive::placeAt(float s, float speed) {
    const rr::Track& tr = track();
    const rr::Vec2 d = tr.dirAt(s);
    cs_ = rr::CarState();
    cs_.compound = std::min(settings_->tyre, 3);
    cs_.fuel = 25.0f;
    const rr::Compound& comp = rr::compoundInfo(cs_.compound);
    const float t0 = 0.5f * (comp.tempLo + comp.tempHi);
    for (float& t : cs_.wheelTemp) t = t0;
    cs_.tireTemp[0] = cs_.tireTemp[1] = t0;
    cs_.pos = tr.pointAt(s, 0);
    cs_.yaw = std::atan2(d.y, d.x);
    cs_.vx = speed;
    cs_.gear = 1;
    hint_ = tr.indexAt(s);
    loc_ = tr.locate(cs_.pos, hint_, 20);
    prevS_ = loc_.s, maxS_ = 0;
    simAcc_ = 0;
    reverse_ = false;
    assist_.reset();
    wheelAngle_ = steerCmd_ = throttleCmd_ = brakeCmd_ = 0;
    wheelPtr_ = -1000;
    publish(0);
    view_->r.stepEffects(view_->race, 0);
}

void Drive::resetToTrack() {
    const float s = loc_.s, lat = clampf(loc_.lateral, -loc_.halfWidth + 3.0f, loc_.halfWidth - 3.0f);
    const float m = maxS_;
    placeAt(s);
    cs_.pos = track().pointAt(s, lat);
    maxS_ = m;
    publish(0);
}

// ---------------------------------------------------------------- controls

// As GRID has them: the wheel low on the left, the accelerator lower right with the brake above it. A thumb need not hit
// them: the whole side of the screen belongs to each, and the accelerator's thumb can slide up onto the brake.
struct Drive::Touch {
    Vector2 wheel, gas, brake, left, right;
    float wheelR, gasR, brakeR, arrowR;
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
    t.steerSide = {m ? W * 0.62f : 0, H * 0.22f, W * 0.38f, H * 0.78f};
    t.pedalSide = {m ? 0 : W * 0.68f, H * 0.22f, W * 0.32f, H * 0.78f};
    return t;
}

void Drive::readControls(UI& ui, float dt, DriverInput* in) {
    const Settings& s = *settings_;
    const Touch t = layout(ui);
    float gas = 0, brake = 0;
    arrowL_ = arrowR_ = false;
    bool holding = false;
    for (const Pointer& p : ui.pointers()) {
        if (!p.down) continue;
        if (CheckCollisionPointRec(p.start, t.pedalSide)) {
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
        // (slower at speed; letting go and changing sides is quicker)
        float rate = speed[s.arrowSpeed] / (1.0f + 0.5f * std::max(cs_.vx, 0.0f) / 80.0f);
        if (target == 0 || target * steerCmd_ < 0) rate *= 2.2f;
        steerCmd_ += clampf(target - steerCmd_, -rate * dt, rate * dt);
        wheelAngle_ = -steerCmd_ * maxAngle;
    }
    // a pedal pressed on glass has no travel: it is given a little
    const float up = s.slider ? 14.0f : 6.0f;
    throttleCmd_ += clampf(gas - throttleCmd_, -14.0f * dt, up * dt);
    brakeCmd_ += clampf(brake - brakeCmd_, -16.0f * dt, (s.slider ? 16.0f : 9.0f) * dt);
    in->steer = steerCmd_, in->throttle = throttleCmd_, in->brake = brakeCmd_;
}

void Drive::autopilotInput(DriverInput* in) {
    const rr::Track& tr = track();
    const float v = std::max(cs_.vx, 0.0f);
    const float la = 8.0f + 0.45f * v;
    const float s2 = std::fmod(loc_.s + la, tr.length());
    const float lat = line_.latAt(s2);
    const rr::Vec2 target = tr.pointAt(s2, lat);
    const rr::Vec2 d = rr::rotate(target - cs_.pos, -cs_.yaw);
    const float alpha = std::atan2(d.y, std::max(d.x, 0.1f));
    const float delta = std::atan2(2.0f * params_.wheelbase() * std::sin(alpha), la);
    in->steer = clampf(delta / params_.maxSteer / Assist::reach(cs_, params_, settings_->assists.steering, grip_), -1.0f, 1.0f);
    const float vt = line_.speedAt(std::fmod(loc_.s + v * 0.35f, tr.length())) * 0.96f;
    if (v < vt) { in->throttle = clampf((vt - v) * 0.5f + 0.15f, 0.0f, 1.0f); in->brake = 0; }
    else { in->throttle = 0; in->brake = clampf((v - vt) * 0.25f, 0.0f, 1.0f); }
}

// ---------------------------------------------------------------- physics
void Drive::physicsStep(const DriverInput& in, float dt) {
    const rr::Track& tr = track();
    loc_ = tr.locate(cs_.pos, hint_, 40);
    hint_ = loc_.idx;

    // what each tyre runs on
    rr::Surface surf;
    surf.perWheel = true;
    const float a = params_.cgToFront, b = params_.cgToRear;
    const float tf = params_.trackFront * 0.5f, trr = params_.trackRear * 0.5f;
    const rr::Vec2 local[4] = {{a, tf}, {a, -tf}, {-b, trr}, {-b, -trr}};
    wheelsOff_ = 0;
    for (int w = 0; w < 4; ++w) {
        const rr::Vec2 p = cs_.pos + rr::rotate(local[w], cs_.yaw);
        const rr::TrackLoc wl = tr.locate(p, loc_.idx, 25);
        const int type = tr.surfaceAt(wl.s, wl.lateral, wl.halfWidth);
        const rr::SurfaceProps& props = rr::surfaceProps(type);
        float mu = props.mu;
        mu *= paved(type) ? grip_ : 0.9f * (1.0f - 0.18f * wet_);  // (0.9: grass and gravel, whatever the tyre)
        surf.wheelMu[w] = mu;
        surf.wheelDrag[w] = props.drag * 0.25f;
        if (!paved(type)) ++wheelsOff_;
        wheelType_[w] = type;
        wheelLat_[w] = wl.lateral;
        if (w == 0) surf.type = type;
    }
    surf.muScale = 1.0f;
    if (tr.is3D()) {
        float grade, bank, vcurv;
        tr.shapeAt(loc_.s, &grade, &bank, &vcurv);
        const rr::Vec2 td = tr.dirAt(loc_.s), tn = rr::perpLeft(td);
        const rr::Vec2 grad = td * grade + tn * std::tan(bank);
        const rr::Vec2 fwd = rr::fromAngle(cs_.yaw), left = rr::perpLeft(fwd);
        surf.slopeX = rr::dot(grad, fwd);
        surf.slopeY = rr::dot(grad, left);
        surf.bankY = bank * rr::dot(tn, left);
        surf.vcurv = vcurv * rr::dot(td, fwd) * rr::dot(td, fwd);
    }

    // controls through the aids
    DriverInput di = in;
    RRControl ctl = assist_.apply(di, cs_, params_, grip_, line_, loc_.s, loc_.lateral, settings_->assists, dt, &report_);
    // reverse: hold the brake when stopped
    if (std::fabs(cs_.vx) < 1.0f && di.brake > 0.6f && di.throttle < 0.1f) reverseTimer_ += dt; else if (di.throttle > 0.1f) { reverseTimer_ = 0; reverse_ = false; } else if (cs_.vx > 3.0f) { reverseTimer_ = 0; reverse_ = false; }
    if (reverseTimer_ > 0.6f) reverse_ = true;
    if (reverse_) {
        ctl.gear = -1;
        ctl.accel = di.brake;
        ctl.brake = 0;
    }
    // The engine's map: never much more than the rear tyres can take, with or without traction control, so that a phone's
    // all-or-nothing accelerator makes the tail step out rather than snap round.
    if (!reverse_) {
        const int g = std::clamp(cs_.gear, 1, params_.numGears) - 1;
        const float push = params_.engineTorque(std::max(cs_.rpm, params_.idleRpm)) * params_.torqueScale * params_.gearRatios[g] * params_.finalDrive * params_.drivetrainEff / params_.wheelRadius;
        const float take = params_.tireMu * grip_ * (cs_.wheelLoad[2] + cs_.wheelLoad[3]);
        const float cornering = clampf(std::fabs(cs_.slipAngle[1]) / 0.12f, 0, 1);
        if (push > 1.0f && take > 1.0f) ctl.accel = std::min(ctl.accel, (1.04f - 0.22f * cornering) * take / push);
    }
    rr::stepCar(cs_, params_, ctl, true, surf, rates_, dt);
    // the handling aid: the car turns as fast as the steering asks, within what the tyres can hold, and a slide dies out
    if (settings_->assists.steering > 0 && cs_.vx > 6.0f) {
        static const float gain[4] = {0, 0.8f, 1.8f, 3.2f};
        const float v = cs_.vx, hold = (params_.tireMu * grip_ * (9.81f + params_.downforceCoeff * v * v / params_.mass)) / v;
        const float want = clampf(v * std::tan(cs_.steerAngle) / params_.wheelbase(), -hold, hold);
        const float k = std::min(1.0f, (gain[settings_->assists.steering] * (float)(4 - wheelsOff_) / 4) * dt);
        cs_.yawRate += (want - cs_.yawRate) * k;
        const float beta = std::atan2(cs_.vy, v);
        if (std::fabs(beta) > 0.10f) cs_.vy *= 1 - k;
    }

    // walls
    loc_ = tr.locate(cs_.pos, hint_, 40);
    const int side = loc_.lateral > 0 ? 1 : -1;
    const float wall = tr.barrierOffset(loc_.s, side, loc_.halfWidth) - 1.1f;
    if (std::fabs(loc_.lateral) > wall) {
        const float excess = std::fabs(loc_.lateral) - wall;
        const rr::Vec2 n = tr.pointAt(loc_.s, 1.0f) - tr.pointAt(loc_.s, 0.0f);
        const rr::Vec2 nn = rr::normalize(n) * (float)side;  // outward
        cs_.pos -= nn * excess;
        rr::Vec2 v = cs_.velWorld();
        const float vn = rr::dot(v, nn);
        if (vn > 0) {
            if (vn > 4.0f) ++wallHits_;
            v -= nn * (vn * 1.25f);
            v = v * 0.93f;
            cs_.setVelWorld(v);
            cs_.yawRate *= 0.6f;
        }
    }
    // laps: the clock starts at the line
    const float L = tr.length();
    float ds = loc_.s - prevS_;
    if (ds < -0.5f * L) ds += L;
    else if (ds > 0.5f * L) ds -= L;
    if (std::fabs(ds) < 50.0f) odo_ += std::fabs(ds);
    maxS_ = std::max(maxS_, loc_.s);
    if (timing_) lapTimer_ += dt;
    if (prevS_ > L * 0.75f && loc_.s < L * 0.25f) {
        if (timing_ && maxS_ > 0.9f * L && lapTimer_ > 30.0f) {
            lastLap_ = lapTimer_;
            if (bestLap_ <= 0 || lapTimer_ < bestLap_) bestLap_ = lapTimer_;
        }
        ++laps_;
        timing_ = true;
        lapTimer_ = 0;
        maxS_ = 0;
    }
    prevS_ = loc_.s;
    if (wheelsOff_ >= 4) offTime_ += dt;
}

// ahead: s since the last physics step, so that the picture runs evenly at any frame rate
void Drive::publish(float ahead) {
    rr::Car& c = view_->race.carsForReplay()[0];
    c.phys = params_;
    c.state = cs_;
    c.state.pos += cs_.velWorld() * ahead;
    c.state.yaw += cs_.yawRate * ahead;
    c.state.compound = settings_->tyre;  // (the lettering on the tyres: 4 and 5 are the intermediates and the wets)
    c.control.steer = lastInput_.steer, c.control.accel = lastInput_.throttle, c.control.brake = lastInput_.brake;
    c.trackS = loc_.s, c.lateral = loc_.lateral, c.halfWidth = loc_.halfWidth;
    c.onTrack = wheelsOff_ < 3;
    c.surface = wheelType_[0];
    for (int w = 0; w < 4; ++w) c.wheelSurf[w] = wheelType_[w], c.wheelLat[w] = wheelLat_[w];
    c.collisions = wallHits_;
    c.lapsDone = laps_;
    view_->race.setPracticeTime(time_ + ahead);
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
            if (autopilot_) autopilotInput(&in), lastInput_ = in;
            physicsStep(in, kStep);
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
    r.overlay3d = settings_->assists.line ? std::function<void()>([this] { drawLine(); }) : nullptr;
    view_->frame();
    view_->audio.update(view_->race, r.camera, 0, true, dt);

    Out out = STAY;
    ui.begin2D();
    const float fadeIn = phase_ == GRID ? clampf(1 - phaseT_ / 0.7f, 0, 1) : 0;
    drawHud(ui, phase_ == GRID ? clampf((phaseT_ - 0.5f) * 2, 0, 1) * clampf((kGrid - phaseT_) * 2, 0, 1) : 0);
    const float W = ui.W(), H = ui.H();
    if (ui.round({W * 0.5f - 300, H - 74}, 40, S_PAUSE, 0.75f) || IsKeyPressed(KEY_P) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACK)) out = PAUSE;
    if (ui.round({W * 0.5f + 300, H - 74}, 40, S_RESET, 0.75f) && phase_ == RUN) resetToTrack();
    if (ui.round({W - 74, 74}, 40, S_CAMERA, 0.75f)) settings_->camera = (settings_->camera + 1) % 4, camNote_ = 1.6f;
    if (fadeIn > 0) DrawRectangle(0, 0, (int)W + 2, (int)H + 2, Fade(BLACK, fadeIn));
    ui.end2D();
    camNote_ -= dt;
    return out;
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

void Drive::drawLine() {
    if (!line_.built) return;
    const rr::Track& tr = track();
    const float v = std::max(cs_.vx, 0.0f);
    constexpr float kGap = 7.0f, kFar = 260.0f;
    const float first = std::ceil((loc_.s + (settings_->camera >= 2 ? 6.0f : 3.0f)) / kGap) * kGap;
    rlSetTexture(0);
    rlBegin(RL_TRIANGLES);
    for (float s0 = first; s0 < loc_.s + kFar; s0 += kGap) {
        const float s = std::fmod(s0, tr.length()), d = s0 - loc_.s;
        const float vt = line_.speedAt(s);
        // what it would take to be down to the corner's speed there, as a share of the brakes: red past two thirds of it
        const float need = v > vt ? (v * v - vt * vt) / (2 * 28.0f * grip_ * std::max(d, 1.0f)) : 0.0f;
        const float over = need > 0.66f ? 1.0f : need > 0.33f ? 0.5f : 0.0f;
        Color c = over >= 1 ? Color{235, 45, 35, 255} : over > 0 ? Color{245, 190, 30, 255} : Color{60, 215, 85, 255};
        c.a = (unsigned char)(190 * clampf((kFar - d) / 90.0f, 0, 1));
        const float lat = line_.latAt(s), l2 = line_.latAt(std::fmod(s + 1.6f, tr.length()));
        const float up = 0.035f + 0.0006f * d;
        auto P = [&](float ds, float dl, float base) {
            const float ss = std::fmod(s + ds, tr.length());
            const rr::Vec2 p = tr.pointAt(ss, base + dl);
            return Vector3{p.x, tr.heightAt(ss, base + dl) + up, -p.y};
        };
        // a chevron: two slanted bars that meet at the tip
        const float w = 0.75f, thick = 0.75f;
        const Vector3 tip0 = P(1.6f - thick, 0, l2), tip1 = P(1.6f, 0, l2);
        for (float side : {1.0f, -1.0f}) {
            const Vector3 a0 = P(-thick, side * w, lat), a1 = P(0, side * w, lat);
            rlColor4ub(c.r, c.g, c.b, c.a);
            for (const Vector3& q : {a0, tip0, tip1, a0, tip1, a1}) rlVertex3f(q.x, q.y, q.z);
        }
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
    for (int i = 0; i < n; ++i) ui.line(P(i), P(i + 1), thick, c), DrawCircleV(P(i), thick * 0.5f, c);
    // the line across the road where the lap starts
    const Vector2 d = Vector2Normalize(Vector2Subtract(P(1), P(-1)));
    ui.line({P(0).x - d.y * thick * 2.6f, P(0).y + d.x * thick * 2.6f}, {P(0).x + d.y * thick * 2.6f, P(0).y - d.x * thick * 2.6f}, thick, c);
    if (car) {
        const Vector2 p = P((int)(loc_.idx / 6.0f + 0.5f));
        DrawCircleV(p, 9, BLACK);
        DrawCircleV(p, 7, Color{230, 40, 40, 255});
    }
}

namespace {
void wheelPicture(UI& ui, Vector2 c, float R, float angle, float alpha) {
    const Color w = Fade(WHITE, 0.62f * alpha), soft = Fade(WHITE, 0.20f * alpha);
    const float deg = angle * RAD2DEG;
    DrawCircleV(c, R * 1.06f, Fade(BLACK, 0.16f * alpha));
    ui.ring(c, R * 0.93f, R * 0.17f, w);
    ui.ring(c, R * 0.93f, R * 0.17f, Fade(Color{225, 40, 40, 255}, 0.95f * alpha), deg - 95, deg - 85);  // the mark at the top
    for (float a : {0.0f, 90.0f, 180.0f}) {
        const float t = (a + deg) * DEG2RAD;
        ui.line({c.x + std::cos(t) * R * 0.2f, c.y + std::sin(t) * R * 0.2f}, {c.x + std::cos(t) * R * 0.86f, c.y + std::sin(t) * R * 0.86f}, R * 0.15f, w);
    }
    DrawCircleV(c, R * 0.27f, w);
    DrawCircleV(c, R * 0.17f, Fade(BLACK, 0.35f * alpha));
    ui.ring(c, R * 1.02f, 1.5f, soft);
}
void pedalRing(UI& ui, Vector2 c, float R, float value, Color col, float alpha) {
    DrawCircleV(c, R, Fade(BLACK, 0.18f * alpha));
    DrawCircleV(c, (R - 8) * std::sqrt(clampf(value, 0, 1)), Fade(col, 0.45f * alpha));
    ui.ring(c, R, 9, Fade(col, (0.65f + 0.3f * value) * alpha));
}
void arrow(UI& ui, Vector2 c, float R, float dir, bool down, float alpha) {
    DrawCircleV(c, R, Fade(down ? WHITE : BLACK, (down ? 0.28f : 0.18f) * alpha));
    ui.ring(c, R, 5, Fade(WHITE, 0.7f * alpha));
    const float k = R * 0.42f;
    ui.line({c.x + dir * k * 0.8f, c.y}, {c.x - dir * k * 0.45f, c.y - k}, 9, Fade(WHITE, 0.85f * alpha));
    ui.line({c.x + dir * k * 0.8f, c.y}, {c.x - dir * k * 0.45f, c.y + k}, 9, Fade(WHITE, 0.85f * alpha));
}
}  // namespace

void Drive::drawHud(UI& ui, float hints) {
    const float W = ui.W(), H = ui.H();
    const Settings& s = *settings_;
    const Color w = Fade(WHITE, 0.95f), g = Fade(WHITE, 0.62f);
    const Color red = {230, 40, 40, 255};
    char b[64];
    // thin shades at the top so that white reads on a white sky
    DrawRectangleGradientV(0, 0, (int)W, 210, Fade(BLACK, 0.42f), Fade(BLACK, 0));

    // top left: the session, the lap, the map
    ui.text("PRACTICE", 56, 52, 36, w, 0, 3);
    std::snprintf(b, sizeof b, "LAP %d", std::max(1, laps_));
    ui.text(b, 56, 92, 27, g, 0, 2);
    drawMap(ui, {56, 128, 300, 170}, true, 3.0f, Fade(WHITE, 0.9f));

    // top right: the times
    const float tx = W - 160;
    auto row = [&](const char* k, const std::string& v, float y, Color c) {
        ui.text(k, tx - 205, y, 24, g, 0, 2);
        ui.text(v, tx, y, 31, c, 2, 1);
    };
    row("TIME", timing_ ? fmtTime(std::max(lapTimer_, 0.001f)) : "-:--.---", 50, w);
    row("LAST", fmtTime(lastLap_), 90, w);
    row("BEST", fmtTime(bestLap_), 130, bestLap_ > 0 && lastLap_ == bestLap_ ? Color{190, 90, 235, 255} : w);

    // top middle: where the steering is
    {
        const Vector2 c = {W * 0.5f, 260};
        ui.ring(c, 200, 3, Fade(WHITE, 0.45f), -120, -60);
        const float a = -90 - 30 * steerCmd_;
        ui.ring(c, 200, 7, w, std::min(a, -90.0f), std::max(a, -90.0f));
        const Vector2 p = {c.x + std::cos(a * DEG2RAD) * 200, c.y + std::sin(a * DEG2RAD) * 200};
        DrawCircleV(p, 9, w);
    }

    const Touch t = layout(ui);
    // the rev arc with the speed in it, beside the pedals
    {
        const Vector2 c = {s.mirrored ? 500.0f : W - 500, H * 0.5f + 5};
        const float R = 124, from = 135, to = 360 + 25;
        const float frac = clampf((cs_.rpm - params_.idleRpm * 0.6f) / (params_.maxRpm - params_.idleRpm * 0.6f), 0, 1), end = from + (to - from) * frac;
        const float hot = from + (to - from) * 0.88f;
        DrawCircleV(c, R + 14, Fade(BLACK, 0.20f));
        ui.ring(c, R, 3, Fade(WHITE, 0.5f), from, hot);
        ui.ring(c, R, 3, red, hot, to);
        ui.ring(c, R - 9, 13, frac > 0.93f ? red : w, from, end);
        std::snprintf(b, sizeof b, "%.0f", speedKmh());
        ui.text(b, c.x, c.y - 14, 92, w, 1, 0);
        ui.text("KM/H", c.x, c.y + 40, 22, g, 1, 3);
        ui.text(reverse_ ? "R" : cs_.vx < 0.3f && phase_ != RUN ? "N" : std::to_string(cs_.gear), c.x + 60, c.y + 92, 66, frac > 0.93f ? red : w, 1, 0);
        ui.text("GEAR", c.x - 8, c.y + 98, 20, g, 1, 2);
        // the aids that are at work
        const struct { const char* n; bool on; int have; } aid[3] = {{"ABS", report_.abs, s.assists.abs}, {"TC", report_.tc, s.assists.tc}, {"ESC", report_.stability, s.assists.stability}};
        float x = c.x - 78;
        for (const auto& k : aid) {
            if (k.have) ui.text(k.n, x, c.y + 158, 24, k.on ? Color{250, 200, 50, 255} : Fade(WHITE, 0.35f), 1, 1);
            x += 78;
        }
    }

    // the controls
    const float show = 1.0f;
    if (s.control == 0) wheelPicture(ui, wheelMoved_ ? wheelAt_ : t.wheel, t.wheelR, wheelAngle_, show);
    else arrow(ui, t.left, t.arrowR, -1, arrowL_, show), arrow(ui, t.right, t.arrowR, 1, arrowR_, show);
    if (!s.assists.autoThrottle) pedalRing(ui, t.gas, t.gasR, throttleCmd_, {70, 215, 90, 255}, show);
    pedalRing(ui, t.brake, t.brakeR, brakeCmd_, {235, 50, 45, 255}, show);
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
    std::snprintf(b, sizeof b, "Grand Prix, %.2f km", track().length() / 1000);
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
