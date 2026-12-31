#include "drive.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "rlgl.h"
#include "spec.hpp"

namespace {
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
float wrapPi(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
Vector3 lerp3(Vector3 a, Vector3 b, float t) { return Vector3Add(a, Vector3Scale(Vector3Subtract(b, a), t)); }
const char* kCamNames[4] = {"DYNAMIC", "FOLLOW", "T-CAM", "NOSE"};
float kmh(float ms) { return ms * 3.6f; }
std::string fmtTime(float t) {
    if (t <= 0) return "--:--.---";
    const int m = (int)(t / 60);
    char b[32];
    std::snprintf(b, sizeof b, "%d:%06.3f", m, t - m * 60);
    return b;
}
bool paved(int t) { return t == RR_SURF_TARMAC || t == RR_SURF_KERB || t == RR_SURF_PIT || t == RR_SURF_RUNOFF; }
}  // namespace

bool Drive::init(const std::string& specPath, World* world, CarLibrary* cars, LitShader* sh, std::string* err) {
    world_ = world; cars_ = cars; sh_ = sh;
    if (!rr::loadCarSpec(specPath, params_, err)) return false;
    inited_ = true;
    return true;
}

void Drive::applyEnv() {
    env_ = makeEnv(settings_->weather, settings_->tod);
    static const float cap[3] = {900, 1500, 2200};
    env_.fogEnd = std::min(env_.fogEnd, cap[settings_->quality]);
    env_.fogStart = std::min(env_.fogStart, env_.fogEnd * 0.4f);
    sh_->setEnv(env_);
}

void Drive::start(Settings* settings) {
    settings_ = settings;
    static int builtWeather = -1, builtTod = -1;
    applyEnv();
    if (builtWeather != settings_->weather || builtTod != settings_->tod) {
        world_->build(env_);
        builtWeather = settings_->weather; builtTod = settings_->tod;
    }
    static const float power[3] = {0.6f, 0.8f, 1.0f};
    params_.torqueScale = power[settings_->power];
    rates_.fuel = 0.0f;
    rates_.tire = settings_->tyreWear ? 1.0f : 0.0f;
    rates_.ambient = env_.night > 0.5f ? 14.0f : (settings_->weather >= W_LIGHT_RAIN ? 16.0f : 26.0f);
    line_.build(world_->track, params_, env_.grip * rr::compoundGrip(settings_->tyre) * 0.95f);

    cs_ = rr::CarState();
    cs_.compound = settings_->tyre;
    cs_.fuel = 25.0f;
    const rr::Compound& comp = rr::compoundInfo(settings_->tyre);
    const float t0 = 0.5f * (comp.tempLo + comp.tempHi);
    for (int i = 0; i < 4; ++i) cs_.wheelTemp[i] = t0;
    cs_.tireTemp[0] = cs_.tireTemp[1] = t0;
    const rr::Track& tr = world_->track;
    const float s0 = tr.length() - 8.0f;
    cs_.pos = tr.pointAt(s0, 0);
    const rr::Vec2 d = tr.dirAt(s0);
    cs_.yaw = std::atan2(d.y, d.x);
    cs_.gear = 1;
    hint_ = tr.indexAt(s0);
    loc_ = tr.locate(cs_.pos, hint_, 20);
    prevS_ = loc_.s;
    lapTimer_ = lastLap_ = bestLap_ = 0;
    laps_ = 0; offTime_ = 0; wallHits_ = 0;
    simAcc_ = 0; time_ = 0;
    paused_ = false; reverse_ = false;
    assist_.reset();
    wheelAngle_ = steerCmd_ = throttleCmd_ = brakeCmd_ = 0;
    wheelPtr_ = gasPtr_ = brakePtr_ = leftPtr_ = rightPtr_ = -1000;
    camInit_ = false;
    rain_.clear();
    updatePose();
    updateCamera(0.0f);
    cars_->trim(settings_->car);
}

void Drive::resetToTrack() {
    const rr::Track& tr = world_->track;
    const float lat = clampf(loc_.lateral, -loc_.halfWidth + 3.0f, loc_.halfWidth - 3.0f);
    cs_.pos = tr.pointAt(loc_.s, lat);
    const rr::Vec2 d = tr.dirAt(loc_.s);
    cs_.yaw = std::atan2(d.y, d.x);
    cs_.vx = cs_.vy = cs_.yawRate = 0;
    cs_.steerAngle = 0;
    cs_.gear = 1;
    cs_.damage = 0;
    reverse_ = false;
    assist_.reset();
    wheelAngle_ = steerCmd_ = 0;
}

// ---------------------------------------------------------------- controls
void Drive::readControls(UI& ui, float dt, DriverInput* in) {
    const float W = ui.W(), H = ui.H();
    const Settings& s = *settings_;
    const float R = 215.0f;
    const bool leftHand = s.leftHanded;
    const float wx = leftHand ? W - 70 - R : 70 + R, wy = H - 40 - R;
    wheelRect_ = {wx - R * 1.35f, wy - R * 1.35f, R * 2.7f, R * 2.7f};
    const float px = leftHand ? 40.0f : W - 40.0f;  // pedals' outer edge
    const float dir = leftHand ? 1.0f : -1.0f;
    auto pedal = [&](float offset, float w, float h) {
        const float x0 = leftHand ? px + offset : px - offset - w;
        return Rectangle{x0, H - 40 - h, w, h};
    };
    gasRect_ = pedal(0, 260, 380);
    brakeRect_ = pedal(300, 250, 270);
    if (s.assists.autoThrottle) gasRect_ = {0, 0, 0, 0};
    (void)dir;
    leftRect_ = {leftHand ? W - 40 - 600.0f : 40.0f, H - 300, 280, 260};
    rightRect_ = {leftHand ? W - 40 - 280.0f : 360.0f, H - 300, 280, 260};

    bool gas = false, brake = false, left = false, right = false;
    Vector2 wheelPos{};
    bool wheelActive = false;
    for (const Pointer& p : ui.pointers()) {
        if (p.pressed && p.down) {
            if (gasRect_.width > 0 && CheckCollisionPointRec(p.pos, gasRect_)) gasPtr_ = p.id;
            else if (CheckCollisionPointRec(p.pos, brakeRect_)) brakePtr_ = p.id;
            else if (s.control == 0) {
                const bool inZone = s.floatingWheel
                    ? (leftHand ? p.pos.x > W * 0.5f : p.pos.x < W * 0.5f) && p.pos.y > H * 0.3f
                    : CheckCollisionPointRec(p.pos, wheelRect_);
                if (inZone && wheelPtr_ == -1000) {
                    wheelPtr_ = p.id;
                    floatCentre_ = s.floatingWheel ? p.pos : Vector2{wx, wy};
                    lastAng_ = 0;
                    floating_ = s.floatingWheel;
                    wheelPos = p.pos;
                    lastAng_ = std::atan2(p.pos.y - floatCentre_.y, p.pos.x - floatCentre_.x);
                }
            } else {
                if (CheckCollisionPointRec(p.pos, leftRect_)) leftPtr_ = p.id;
                else if (CheckCollisionPointRec(p.pos, rightRect_)) rightPtr_ = p.id;
            }
        }
    }
    for (const Pointer& p : ui.pointers()) {
        if (!p.down) {
            if (p.id == gasPtr_) gasPtr_ = -1000;
            if (p.id == brakePtr_) brakePtr_ = -1000;
            if (p.id == wheelPtr_) wheelPtr_ = -1000;
            if (p.id == leftPtr_) leftPtr_ = -1000;
            if (p.id == rightPtr_) rightPtr_ = -1000;
            continue;
        }
        if (p.id == gasPtr_) gas = true;
        if (p.id == brakePtr_) brake = true;
        if (p.id == leftPtr_) left = true;
        if (p.id == rightPtr_) right = true;
        if (p.id == wheelPtr_) { wheelActive = true; wheelPos = p.pos; }
    }
    // pointers that vanished without a release event
    auto alive = [&](int id) { for (const Pointer& p : ui.pointers()) if (p.id == id && p.down) return true; return false; };
    if (gasPtr_ != -1000 && !alive(gasPtr_)) gasPtr_ = -1000;
    if (brakePtr_ != -1000 && !alive(brakePtr_)) brakePtr_ = -1000;
    if (wheelPtr_ != -1000 && !alive(wheelPtr_)) wheelPtr_ = -1000;
    if (leftPtr_ != -1000 && !alive(leftPtr_)) leftPtr_ = -1000;
    if (rightPtr_ != -1000 && !alive(rightPtr_)) rightPtr_ = -1000;

    // keyboard (desktop testing)
    const bool kLeft = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT), kRight = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) gas = true;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) brake = true;

    // steering
    const float maxAngle = (90.0f + 180.0f * s.wheelLock) * DEG2RAD;
    float steerTarget = 0;
    bool steerHeld = false;
    if (s.control == 0 && wheelActive) {
        const Vector2 d = {wheelPos.x - floatCentre_.x, wheelPos.y - floatCentre_.y};
        const float dist = std::hypot(d.x, d.y);
        if (dist > 40.0f) {
            const float ang = std::atan2(d.y, d.x);
            wheelAngle_ += wrapPi(ang - lastAng_);
            lastAng_ = ang;
        }
        wheelAngle_ = clampf(wheelAngle_, -maxAngle, maxAngle);
        steerCmd_ = clampf(wheelAngle_ / maxAngle, -1.0f, 1.0f);
        steerHeld = true;
    } else if (s.control == 0) {
        // the wheel springs back
        const float rate = (2.5f + 12.0f * s.wheelReturn);
        wheelAngle_ *= std::exp(-rate * dt);
        if (std::fabs(wheelAngle_) < 0.002f) wheelAngle_ = 0;
        steerCmd_ = clampf(wheelAngle_ / maxAngle, -1.0f, 1.0f);
        steerHeld = false;
    }
    if (s.control == 1 || kLeft || kRight) {
        const bool l = left || kLeft, r = right || kRight;
        steerTarget = (l ? 1.0f : 0.0f) - (r ? 1.0f : 0.0f);
        const float speed = 1.6f + 5.0f * s.buttonSpeed;
        float rate = speed;
        if (steerTarget == 0 || (steerTarget * steerCmd_ < 0)) rate = speed * 2.4f;  // back to centre / reversing is quicker
        const float diff = steerTarget - steerCmd_;
        steerCmd_ += clampf(diff, -rate * dt, rate * dt);
        if (s.control == 0) {  // keyboard in wheel mode drives the wheel too
            wheelAngle_ = steerCmd_ * maxAngle;
        } else {
            wheelAngle_ = steerCmd_ * 2.2f;
        }
        steerHeld = steerTarget != 0;
    }
    (void)steerHeld;

    // pedals ramp: a pedal does not jump to full
    const float up = 7.0f, down = 14.0f;
    throttleCmd_ += clampf((gas ? 1.0f : 0.0f) - throttleCmd_, -down * dt, up * dt);
    brakeCmd_ += clampf((brake ? 1.0f : 0.0f) - brakeCmd_, -down * dt, 9.0f * dt);
    in->steer = steerCmd_;
    in->throttle = throttleCmd_;
    in->brake = brakeCmd_;
}

void Drive::autopilotInput(DriverInput* in) {
    const rr::Track& tr = world_->track;
    const float v = std::max(cs_.vx, 0.0f);
    const float la = 8.0f + 0.45f * v;
    const float s2 = std::fmod(loc_.s + la, tr.length());
    const float lat = line_.latAt(s2);
    const rr::Vec2 target = tr.pointAt(s2, lat);
    const rr::Vec2 d = rr::rotate(target - cs_.pos, -cs_.yaw);
    const float alpha = std::atan2(d.y, std::max(d.x, 0.1f));
    const float delta = std::atan2(2.0f * params_.wheelbase() * std::sin(alpha), la);
    in->steer = clampf(delta / params_.maxSteer, -1.0f, 1.0f);
    const float vt = line_.speedAt(std::fmod(loc_.s + v * 0.35f, tr.length())) * 0.96f;
    if (v < vt) { in->throttle = clampf((vt - v) * 0.5f + 0.15f, 0.0f, 1.0f); in->brake = 0; }
    else { in->throttle = 0; in->brake = clampf((v - vt) * 0.25f, 0.0f, 1.0f); }
}

// ---------------------------------------------------------------- physics
void Drive::physicsStep(const DriverInput& in, float dt) {
    const rr::Track& tr = world_->track;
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
        mu *= paved(type) ? env_.grip : (1.0f - 0.18f * env_.wet);
        surf.wheelMu[w] = mu;
        surf.wheelDrag[w] = props.drag * 0.25f;
        if (!paved(type)) ++wheelsOff_;
        wheels_[w].pos = p;
        wheels_[w].type = type;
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
    RRControl ctl = assist_.apply(di, cs_, params_, line_, loc_.s, loc_.lateral, settings_->assists, dt, &report_);
    // reverse: hold the brake when stopped
    if (std::fabs(cs_.vx) < 1.0f && di.brake > 0.6f && di.throttle < 0.1f) reverseTimer_ += dt; else if (di.throttle > 0.1f) { reverseTimer_ = 0; reverse_ = false; } else if (cs_.vx > 3.0f) { reverseTimer_ = 0; reverse_ = false; }
    if (reverseTimer_ > 0.6f) reverse_ = true;
    if (reverse_) {
        ctl.gear = -1;
        ctl.accel = di.brake;
        ctl.brake = 0;
    }
    rr::stepCar(cs_, params_, ctl, true, surf, rates_, dt);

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
    // laps
    const float L = tr.length();
    if (prevS_ > L * 0.75f && loc_.s < L * 0.25f) {
        if (laps_ > 0 || lapTimer_ > 5.0f) {
            lastLap_ = lapTimer_;
            if (bestLap_ <= 0 || lapTimer_ < bestLap_) bestLap_ = lapTimer_;
        }
        ++laps_;
        lapTimer_ = 0;
    }
    prevS_ = loc_.s;
    lapTimer_ += dt;
    if (wheelsOff_ >= 4) offTime_ += dt;
}

void Drive::updatePose() {
    const rr::Track& tr = world_->track;
    Vector3 W[4];
    for (int w = 0; w < 4; ++w) {
        const rr::TrackLoc wl = tr.locate(wheels_[w].pos, loc_.idx, 25);
        const float lat = clampf(wl.lateral, -wl.halfWidth - 6.0f, wl.halfWidth + 6.0f);
        W[w] = toWorld(wheels_[w].pos, tr.heightAt(wl.s, lat));
    }
    const Vector3 frontC = Vector3Scale(Vector3Add(W[0], W[1]), 0.5f), rearC = Vector3Scale(Vector3Add(W[2], W[3]), 0.5f);
    const Vector3 leftC = Vector3Scale(Vector3Add(W[0], W[2]), 0.5f), rightC = Vector3Scale(Vector3Add(W[1], W[3]), 0.5f);
    Vector3 f = Vector3Normalize(Vector3Subtract(frontC, rearC));
    Vector3 l = Vector3Normalize(Vector3Subtract(leftC, rightC));
    Vector3 u = Vector3Normalize(Vector3CrossProduct(f, l));
    if (u.y < 0) u = Vector3Negate(u);
    l = Vector3Normalize(Vector3CrossProduct(u, f));
    fwd_ = f; left_ = l; up_ = u;
    carPos_ = Vector3Scale(Vector3Add(Vector3Add(W[0], W[1]), Vector3Add(W[2], W[3])), 0.25f);
}

Vector3 Drive::worldPos(rr::Vec2 p, float lat, float s) const {
    return toWorld(p, world_->track.heightAt(s, lat));
}

// ---------------------------------------------------------------- camera
void Drive::updateCamera(float dt) {
    const int mode = settings_->camera;
    const float v = std::fabs(cs_.vx);
    const float k = (dt <= 0) ? 1.0f : 1.0f;
    (void)k;
    Vector3 pos, target;
    float fov = 62;
    if (mode == 2) {          // t-cam: above and behind the driver
        pos = Vector3Add(carPos_, Vector3Add(Vector3Scale(up_, 1.42f), Vector3Scale(fwd_, -0.35f)));
        target = Vector3Add(Vector3Add(pos, Vector3Scale(fwd_, 30.0f)), Vector3Scale(up_, -1.2f));
        fov = 74;
        cam_.up = up_;
        camInit_ = false;
        camPos_ = pos;
    } else if (mode == 3) {   // nose
        pos = Vector3Add(carPos_, Vector3Add(Vector3Scale(up_, 0.46f), Vector3Scale(fwd_, 2.45f)));
        target = Vector3Add(pos, Vector3Add(Vector3Scale(fwd_, 30.0f), Vector3Scale(up_, -0.3f)));
        fov = 82;
        cam_.up = up_;
        camInit_ = false;
        camPos_ = pos;
    } else {
        // chase cameras follow a smoothed heading
        const float target_yaw = (mode == 0 && v > 6.0f) ? cs_.yaw + 0.55f * std::atan2(cs_.vy, std::max(cs_.vx, 1.0f)) : cs_.yaw;
        if (!camInit_) { camYaw_ = cs_.yaw; camInit_ = true; camPos_ = carPos_; }
        const float rate = (mode == 0) ? 5.0f : 9.0f;
        camYaw_ += wrapPi(target_yaw - camYaw_) * (dt <= 0 ? 1.0f : 1.0f - std::exp(-rate * dt));
        const Vector3 dir = {std::cos(camYaw_), 0, -std::sin(camYaw_)};
        const float dist = (mode == 0) ? 5.4f + v * 0.010f : 8.2f + v * 0.012f;
        const float h = (mode == 0) ? 1.55f : 2.7f;
        Vector3 want = Vector3Add(Vector3Subtract(carPos_, Vector3Scale(dir, dist)), {0, h, 0});
        const float ky = (dt <= 0) ? 1.0f : 1.0f - std::exp(-12.0f * dt);
        camPos_.x = want.x; camPos_.z = want.z;
        camPos_.y += (want.y - camPos_.y) * ky;
        pos = camPos_;
        target = Vector3Add(Vector3Add(carPos_, Vector3Scale(dir, (mode == 0) ? 9.0f : 6.0f)), {0, (mode == 0) ? 0.9f : 0.8f, 0});
        fov = (mode == 0) ? 64.0f + std::min(v, 90.0f) * 0.16f : 58.0f + std::min(v, 90.0f) * 0.06f;
        cam_.up = {0, 1, 0};
    }
    cam_.position = pos;
    cam_.target = target;
    cam_.fovy = fov;
    cam_.projection = CAMERA_PERSPECTIVE;
}

// ---------------------------------------------------------------- frame
bool Drive::frame(UI& ui, float dtReal) {
    const float dt = std::min(dtReal, 0.05f);
    DriverInput in;
    if (!paused_) {
        readControls(ui, dt, &in);
        if (autopilot_) autopilotInput(&in);
        lastInput_ = in;
        simAcc_ += dt;
        const float step = 1.0f / 120.0f;
        int guard = 0;
        while (simAcc_ >= step && guard++ < 24) {
            if (autopilot_) autopilotInput(&in);
            physicsStep(in, step);
            simAcc_ -= step;
            time_ += step;
        }
        if (autopilot_) {
            stuck_ = (std::fabs(cs_.vx) < 2.0f && time_ > 3.0f) ? stuck_ + dt : 0.0f;
            if (stuck_ > 2.5f) { resetToTrack(); stuck_ = 0; ++resets_; }
        }
        updatePose();
        updateCamera(dt);
    } else {
        updateCamera(0.0f);
    }
    if (IsKeyPressed(KEY_C)) settings_->camera = (settings_->camera + 1) % 4;
    if (IsKeyPressed(KEY_R)) resetToTrack();
    if (IsKeyPressed(KEY_P) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACK)) paused_ = !paused_;
    rainDt_ = paused_ ? 0.0f : dt;
    exit_ = false;
    if (!headless_) render(ui);
    return exit_;
}

// ---------------------------------------------------------------- drawing
void Drive::drawLine() {
    if (!settings_->assists.line || !line_.built) return;
    const rr::Track& tr = world_->track;
    const float v = std::fabs(cs_.vx);
    const int n = tr.size();
    const int i0 = loc_.idx + (settings_->camera >= 2 ? 14 : 5);
    const int count = 160, stepI = 2;
    Vector3 prevL{}, prevR{};
    bool have = false;
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlBegin(RL_TRIANGLES);
    for (int k = 0; k <= count; ++k) {
        const int i = (i0 + k * stepI) % n;
        const float s = tr.at(i).s;
        const rr::TrackSample& sm = tr.at(i);
        const float lat = line_.lat[i];
        const float vt = line_.speed[i];
        // green: you can carry the speed, amber: lift, red: brake
        Color c = GREEN;
        const float over = v - vt;
        if (over > 8.0f) c = {235, 40, 40, 255};
        else if (over > 1.0f) c = {250, 190, 40, 255};
        else c = {60, 210, 110, 255};
        const float fade = 1.0f - (float)k / count;
        c.a = (unsigned char)(200 * std::min(1.0f, fade * 2.2f));
        const float w = 0.42f;
        const float lift = 0.06f + 0.0007f * k * stepI;
        Vector3 L = toWorld(sm.p + sm.n * (lat + w), tr.heightAt(s, lat + w) + lift);
        Vector3 R = toWorld(sm.p + sm.n * (lat - w), tr.heightAt(s, lat - w) + lift);
        if (have) {
            rlColor4ub(c.r, c.g, c.b, c.a);
            rlVertex3f(prevL.x, prevL.y, prevL.z); rlVertex3f(prevR.x, prevR.y, prevR.z); rlVertex3f(R.x, R.y, R.z);
            rlVertex3f(prevL.x, prevL.y, prevL.z); rlVertex3f(R.x, R.y, R.z); rlVertex3f(L.x, L.y, L.z);
        }
        prevL = L; prevR = R; have = true;
    }
    rlEnd();
    rlEnableBackfaceCulling();
}

void Drive::drawRain(float dt) {
    if (env_.rain <= 0.01f) return;
    static const int cnt[3] = {350, 700, 1100};
    const int n = (int)(cnt[settings_->quality] * env_.rain);
    if ((int)rain_.size() != n) {
        rain_.resize(n);
        for (int i = 0; i < n; ++i)
            rain_[i] = {(float)GetRandomValue(-2000, 2000) / 100.0f, (float)GetRandomValue(0, 1800) / 100.0f,
                        (float)GetRandomValue(-2000, 2000) / 100.0f};
    }
    const Vector3 c = cam_.position;
    const float vx = fwd_.x * cs_.vx * 0.015f, vz = fwd_.z * cs_.vx * 0.015f;
    rlDrawRenderBatchActive();
    for (auto& p : rain_) {
        p.y -= 26.0f * dt;
        if (p.y < -3.0f) {
            p.y += 18.0f;
            p.x = (float)GetRandomValue(-2000, 2000) / 100.0f;
            p.z = (float)GetRandomValue(-2000, 2000) / 100.0f;
        }
        const Vector3 a = {c.x + p.x, c.y + p.y, c.z + p.z};
        const Vector3 b = {a.x - vx, a.y + 0.9f, a.z - vz};
        DrawLine3D(a, b, {200, 215, 235, (unsigned char)(70 + 60 * env_.rain)});
    }
}

void Drive::render(UI& ui) {
    BeginDrawing();
    ClearBackground(env_.fog);
    rlSetClipPlanes(0.25, 6000.0);
    BeginMode3D(cam_);
    sh_->setCamera(cam_.position);
    world_->drawSky(cam_.position, *sh_);
    // headlights at night and in heavy rain
    const float lights = env_.night > 0.5f ? 1.0f : (env_.rain > 0.9f ? 0.35f : 0.0f);
    sh_->setHeadlights(Vector3Add(carPos_, Vector3Add(Vector3Scale(up_, 0.55f), Vector3Scale(fwd_, 2.3f))),
                       Vector3Normalize(Vector3Add(fwd_, Vector3Scale(up_, -0.07f))), lights);
    world_->draw(cam_.position, *sh_, env_);
    drawLine();
    // the car
    {
        Matrix m = MatrixIdentity();
        m.m0 = left_.x; m.m1 = left_.y; m.m2 = left_.z;
        m.m4 = up_.x;   m.m5 = up_.y;   m.m6 = up_.z;
        m.m8 = fwd_.x;  m.m9 = fwd_.y;  m.m10 = fwd_.z;
        m.m12 = carPos_.x; m.m13 = carPos_.y + 0.02f; m.m14 = carPos_.z;
        sh_->setSpecular(0.35f + 0.3f * env_.wet);
        cars_->draw(settings_->car, m, cs_.steerAngle, cs_.wheelRot, *sh_);
        sh_->setSpecular(0);
    }
    drawRain(rainDt_);
    EndMode3D();
    ui.begin2D();
    drawHud(ui);
    drawControls(ui);
    if (paused_) drawPause(ui);
    ui.end2D();
    EndDrawing();
}

void Drive::drawControls(UI& ui) {
    if (paused_) return;
    const Palette& P = ui.pal();
    const Settings& s = *settings_;
    auto pedal = [&](Rectangle r, const char* label, float v, Color c) {
        if (r.width <= 0) return;
        ui.panel(r, {20, 20, 24, 150}, 0.12f);
        const Rectangle fill = {r.x, r.y + r.height * (1 - v), r.width, r.height * v};
        BeginScissorMode((int)(r.x * ui.scale()), (int)(r.y * ui.scale()), (int)(r.width * ui.scale()), (int)(r.height * ui.scale()));
        ui.panel({r.x, r.y, r.width, r.height}, {c.r, c.g, c.b, (unsigned char)(70 + 120 * v)}, 0.12f);
        (void)fill;
        EndScissorMode();
        ui.outline(r, {255, 255, 255, 150}, 3, 0.12f);
        ui.text(label, r.x + r.width * 0.5f, r.y + r.height * 0.5f - 22, 44, {255, 255, 255, 220}, 1);
    };
    pedal(gasRect_, "GAS", throttleCmd_, P.green);
    pedal(brakeRect_, "BRAKE", brakeCmd_, P.red);
    if (settings_->assists.autoThrottle) {
        const float x = settings_->leftHanded ? 40.0f : ui.W() - 40.0f - 260;
        ui.text("AUTO GAS", x + 130, ui.H() - 440, 34, P.amber, 1);
    }
    if (s.control == 0) {
        const float R = 215.0f;
        Vector2 c = {wheelRect_.x + wheelRect_.width * 0.5f, wheelRect_.y + wheelRect_.height * 0.5f};
        if (s.floatingWheel && wheelPtr_ != -1000) c = floatCentre_;
        else if (s.floatingWheel) { c = {s.leftHanded ? ui.W() - 70 - R : 70 + R, ui.H() - 40 - R}; }
        const float a = wheelAngle_ * RAD2DEG;
        rlPushMatrix();
        rlTranslatef(c.x, c.y, 0);
        rlRotatef(a, 0, 0, 1);
        DrawRing({0, 0}, R - 38, R, 0, 360, 48, {18, 18, 22, 200});
        DrawRing({0, 0}, R - 38, R - 30, 0, 360, 48, {255, 255, 255, 190});
        DrawRing({0, 0}, R - 5, R, 0, 360, 48, {255, 255, 255, 120});
        // spokes
        for (int k = 0; k < 3; ++k) {
            rlPushMatrix();
            rlRotatef(k * 120.0f + 90.0f, 0, 0, 1);
            DrawRectangle(-9, 0, 18, (int)(R - 36), {18, 18, 22, 210});
            rlPopMatrix();
        }
        DrawCircle(0, 0, 44, {226, 30, 38, 235});
        DrawCircle(0, 0, 30, {18, 18, 22, 230});
        DrawRectangle(-9, (int)-R, 18, 52, {226, 30, 38, 255});  // the 12 o'clock mark
        rlPopMatrix();
    } else {
        auto arrow = [&](Rectangle r, bool left, bool down) {
            ui.panel(r, down ? Color{226, 30, 38, 190} : Color{20, 20, 24, 150}, 0.16f);
            ui.outline(r, {255, 255, 255, 150}, 3, 0.16f);
            const float cx = r.x + r.width * 0.5f, cy = r.y + r.height * 0.5f, d = left ? -1.0f : 1.0f;
            DrawTriangle({cx - d * 55, cy}, {cx + d * 40, cy + 70}, {cx + d * 40, cy - 70}, {255, 255, 255, 230});
        };
        arrow(leftRect_, true, leftPtr_ != -1000 || IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT));
        arrow(rightRect_, false, rightPtr_ != -1000 || IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT));
    }
}

void Drive::drawHud(UI& ui) {
    const Palette& P = ui.pal();
    const float W = ui.W(), H = ui.H();
    const float v = std::fabs(cs_.vx);
    // --- top left: lap times
    ui.panel({30, 26, 420, 150}, {12, 12, 16, 170}, 0.1f);
    ui.text("LAP " + std::to_string(laps_ + 1), 52, 34, 30, P.grey);
    ui.text(fmtTime(lapTimer_), 52, 66, 56, P.white);
    ui.text("LAST " + fmtTime(lastLap_), 52, 128, 26, P.grey);
    ui.text("BEST " + fmtTime(bestLap_), 250, 128, 26, bestLap_ > 0 ? P.amber : P.grey);

    // --- top right: pause, camera, reset
    const Rectangle bPause = {W - 30 - 110, 26, 110, 90}, bCam = {W - 30 - 110 - 250, 26, 240, 90}, bReset = {W - 30 - 110 - 250 - 250, 26, 240, 90};
    ui.panel(bPause, {12, 12, 16, 190}, 0.2f);
    DrawRectangle((int)(bPause.x + 36), (int)(bPause.y + 26), 14, 38, P.white);
    DrawRectangle((int)(bPause.x + 62), (int)(bPause.y + 26), 14, 38, P.white);
    if (ui.tapped(bPause) && !paused_) paused_ = true;
    if (ui.button(bCam, kCamNames[settings_->camera], false, 32) && !paused_) settings_->camera = (settings_->camera + 1) % 4;
    if (ui.button(bReset, "RESET", false, 32) && !paused_) resetToTrack();

    // --- right of the car: speed with the rev arc
    const float cx = W * 0.5f + 330, cy = H - 215;
    const float rpmF = clampf((cs_.rpm - params_.idleRpm) / (params_.maxRpm - params_.idleRpm), 0.0f, 1.0f);
    DrawRing({cx, cy}, 118, 132, 135, 405, 60, {10, 10, 14, 150});
    const Color arcC = rpmF > 0.9f ? P.red : P.white;
    if (rpmF > 0.01f) DrawRing({cx, cy}, 118, 132, 135, 135 + 270 * rpmF, 60, arcC);
    ui.text(std::to_string((int)kmh(v)), cx, cy - 56, 96, P.white, 1);
    ui.text("km/h", cx, cy + 36, 28, P.grey, 1);
    ui.text(cs_.gear < 0 ? "R" : cs_.gear == 0 ? "N" : std::to_string(cs_.gear), cx + 138, cy + 60, 64, P.red, 0);

    // --- left of the car: the four tyres (temperature colour, wear) and the aids
    const float tx = W * 0.5f - 330;
    const rr::Compound& comp = rr::compoundInfo(cs_.compound);
    for (int w = 0; w < 4; ++w) {
        const float x = tx - 100 + (w % 2) * 108, y = cy - 120 + (w / 2) * 138;
        const float t = cs_.wheelTemp[w];
        Color c = t < comp.tempLo - 5 ? Color{70, 140, 235, 255} : t > comp.tempHi + 5 ? P.red : P.green;
        ui.panel({x, y, 92, 124}, {12, 12, 16, 170}, 0.2f);
        DrawRectangle((int)x + 12, (int)y + 12, 68, 78, c);
        ui.text(std::to_string((int)t), x + 46, y + 30, 32, {10, 10, 14, 255}, 1);
        const float wear = clampf(cs_.tireWear[w / 2], 0.0f, 1.0f);
        DrawRectangle((int)x + 12, (int)y + 100, 68, 10, {50, 50, 56, 255});
        DrawRectangle((int)x + 12, (int)y + 100, (int)(68 * (1 - wear)), 10, P.white);
    }
    ui.text(settings_->tyre == 1 ? "SOFT" : settings_->tyre == 2 ? "MEDIUM" : "HARD", tx + 10, cy + 148, 28, P.grey, 1);
    // aid lights
    struct Light { const char* n; bool on; bool active; };
    const AssistSettings& a = settings_->assists;
    const Light lights[4] = {{"ABS", a.abs > 0, report_.abs}, {"TC", a.tc > 0, report_.tc},
                             {"ESC", a.stability > 0, report_.stability}, {"AUTO BRK", a.autoBrake > 0, report_.autoBrake}};
    float lx = W * 0.5f - 180;
    for (const Light& l : lights) {
        if (!l.on) continue;
        const float w = ui.textWidth(l.n, 24) + 24;
        ui.panel({lx, 36.0f, w, 40}, l.active ? Color{250, 190, 40, 235} : Color{12, 12, 16, 170}, 0.3f);
        ui.text(l.n, lx + w * 0.5f, 42, 24, l.active ? Color{10, 10, 14, 255} : P.grey, 1);
        lx += w + 10;
    }
    if (wheelsOff_ >= 3 && !paused_ && std::fmod(GetTime(), 0.8) < 0.5)
        ui.text("OFF TRACK", W * 0.5f, 110, 54, P.red, 1);
    if (reverse_) ui.text("REVERSE", W * 0.5f, 170, 44, P.amber, 1);
}

void Drive::drawPause(UI& ui) {
    const Palette& P = ui.pal();
    const float W = ui.W(), H = ui.H();
    DrawRectangle(0, 0, (int)W, (int)H, {0, 0, 0, 170});
    const Rectangle pn = {W * 0.5f - 560, 90, 1120, H - 180};
    ui.panel(pn, {20, 20, 26, 245}, 0.04f);
    ui.text("PAUSED", pn.x + 50, pn.y + 28, 64, P.white);
    float y = pn.y + 130;
    if (ui.button({pn.x + 50, y, 320, 100}, "RESUME", true, 40)) paused_ = false;
    if (ui.button({pn.x + 390, y, 320, 100}, "TO GRID", false, 38)) { Settings* s = settings_; start(s); paused_ = false; }
    if (ui.button({pn.x + 730, y, 340, 100}, "EXIT TO MENU", false, 36)) exit_ = true;
    y += 130;
    // aids, switchable while driving
    ui.text("DRIVER AIDS", pn.x + 50, y, 32, P.grey);
    y += 48;
    AssistSettings& a = settings_->assists;
    const std::vector<std::string> lv = {"OFF", "LOW", "MED", "HIGH"};
    bool ch = false;
    auto row = [&](const char* name, int* v) {
        ui.text(name, pn.x + 50, y + 12, 34, P.white);
        ch |= ui.segmented({pn.x + 400, y, 660, 66}, lv, v);
        y += 80;
    };
    row("ABS", &a.abs);
    row("Traction control", &a.tc);
    row("Stability control", &a.stability);
    row("Steering help", &a.steering);
    row("Corner braking", &a.autoBrake);
    const Rectangle t1 = {pn.x + 50, y, 500, 66}, t2 = {pn.x + 570, y, 500, 66};
    ch |= ui.toggle(t1, "Auto gas", &a.autoThrottle);
    ch |= ui.toggle(t2, "Racing line", &a.line);
    if (ch) settings_->preset = 4;
}
