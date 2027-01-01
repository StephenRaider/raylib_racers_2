#include "sim.hpp"

#include <algorithm>
#include <cmath>

#include "spec.hpp"

namespace {
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
bool paved(int t) { return t == RR_SURF_TARMAC || t == RR_SURF_KERB || t == RR_SURF_PIT || t == RR_SURF_RUNOFF; }
}  // namespace

bool CarSim::load(const std::string& specPath, std::string* err) {
    if (!rr::loadCarSpec(specPath, params, err)) return false;
    // The feel of a phone racer rather than of the desktop's simulation: the tyres let go late and gently, a slide keeps
    // most of its grip and downforce and can be caught, and the front answers at once.
    params.tireC = 1.16f;
    params.tireB = 24.0f;
    params.aeroYawLoss = 0.3f;
    params.steerRate = 3.6f;
    params.muLoadDrop *= 0.6f;
    return true;
}

void CarSim::conditions(const rr::Track& track, const Settings& s) {
    track_ = &track;
    aids = s.assists;
    static const float power[3] = {0.6f, 0.8f, 1.0f};
    params.torqueScale = power[s.power];
    rates.fuel = 0.0f;
    rates.tire = s.tyreWear ? 1.0f : 0.0f;
    tyre_ = s.tyre;
    grip = tyreGrip(s.tyre, s.weather);
    wet = s.weather >= W_RAIN ? 1.0f : s.weather == W_DAMP ? 0.6f : 0.0f;
    rates.ambient = s.tod == T_NIGHT ? 15.0f : wet > 0 ? 17.0f : 26.0f;
    const int key = s.tyre * 10 + s.weather;
    if (key != lineKey_) {
        lineKey_ = key;
        line.build(track, params, grip * 0.95f);
    }
}

void CarSim::newSession() {
    laps = 0, offTime = 0, wallHits = 0, odo = 0;
    lapTimer = lastLap = bestLap = 0;
    timing = false;
}

void CarSim::place(float s, float speed) {
    const rr::Track& tr = *track_;
    const rr::Vec2 d = tr.dirAt(s);
    car = rr::CarState();
    car.compound = std::min(tyre_, 3);
    car.fuel = 25.0f;
    const rr::Compound& comp = rr::compoundInfo(car.compound);
    const float t0 = 0.5f * (comp.tempLo + comp.tempHi);
    for (float& t : car.wheelTemp) t = t0;
    car.tireTemp[0] = car.tireTemp[1] = t0;
    car.pos = tr.pointAt(s, 0);
    car.yaw = std::atan2(d.y, d.x);
    car.vx = speed;
    car.gear = 1;
    hint = tr.indexAt(s);
    loc = tr.locate(car.pos, hint, 20);
    prevS = loc.s, maxS = 0;
    reverse = false;
    assist.reset();
}

void CarSim::pilot(DriverInput* in) const {
    const rr::Track& tr = *track_;
    const float v = std::max(car.vx, 0.0f);
    const float la = 8.0f + 0.45f * v;
    const float s2 = std::fmod(loc.s + la, tr.length());
    const float lat = line.latAt(s2);
    const rr::Vec2 target = tr.pointAt(s2, lat);
    const rr::Vec2 d = rr::rotate(target - car.pos, -car.yaw);
    const float alpha = std::atan2(d.y, std::max(d.x, 0.1f));
    const float delta = std::atan2(2.0f * params.wheelbase() * std::sin(alpha), la);
    in->steer = clampf(delta / params.maxSteer / Assist::reach(car, params, aids.steering, grip), -1.0f, 1.0f);
    const float vt = line.speedAt(std::fmod(loc.s + v * 0.35f, tr.length())) * 0.96f;
    if (v < vt) { in->throttle = clampf((vt - v) * 0.5f + 0.15f, 0.0f, 1.0f); in->brake = 0; }
    else { in->throttle = 0; in->brake = clampf((v - vt) * 0.25f, 0.0f, 1.0f); }
}

void CarSim::step(const DriverInput& in, float dt) {
    const rr::Track& tr = *track_;
    loc = tr.locate(car.pos, hint, 40);
    hint = loc.idx;

    // what each tyre runs on
    rr::Surface surf;
    surf.perWheel = true;
    const float a = params.cgToFront, b = params.cgToRear;
    const float tf = params.trackFront * 0.5f, trr = params.trackRear * 0.5f;
    const rr::Vec2 local[4] = {{a, tf}, {a, -tf}, {-b, trr}, {-b, -trr}};
    wheelsOff = 0;
    for (int w = 0; w < 4; ++w) {
        const rr::Vec2 p = car.pos + rr::rotate(local[w], car.yaw);
        const rr::TrackLoc wl = tr.locate(p, loc.idx, 25);
        const int type = tr.surfaceAt(wl.s, wl.lateral, wl.halfWidth);
        const rr::SurfaceProps& props = rr::surfaceProps(type);
        float mu = props.mu;
        mu *= paved(type) ? grip : 0.9f * (1.0f - 0.18f * wet);  // (0.9: grass and gravel, whatever the tyre)
        surf.wheelMu[w] = mu;
        surf.wheelDrag[w] = props.drag * 0.25f;
        if (!paved(type)) ++wheelsOff;
        wheelType[w] = type;
        wheelLat[w] = wl.lateral;
        if (w == 0) surf.type = type;
    }
    surf.muScale = 1.0f;
    if (tr.is3D()) {
        float grade, bank, vcurv;
        tr.shapeAt(loc.s, &grade, &bank, &vcurv);
        const rr::Vec2 td = tr.dirAt(loc.s), tn = rr::perpLeft(td);
        const rr::Vec2 grad = td * grade + tn * std::tan(bank);
        const rr::Vec2 fwd = rr::fromAngle(car.yaw), left = rr::perpLeft(fwd);
        surf.slopeX = rr::dot(grad, fwd);
        surf.slopeY = rr::dot(grad, left);
        surf.bankY = bank * rr::dot(tn, left);
        surf.vcurv = vcurv * rr::dot(td, fwd) * rr::dot(td, fwd);
    }

    move(in, surf, dt);

    // walls
    loc = tr.locate(car.pos, hint, 40);
    const int side = loc.lateral > 0 ? 1 : -1;
    const float wall = tr.barrierOffset(loc.s, side, loc.halfWidth) - 1.1f;
    if (std::fabs(loc.lateral) > wall) {
        const float excess = std::fabs(loc.lateral) - wall;
        const rr::Vec2 n = tr.pointAt(loc.s, 1.0f) - tr.pointAt(loc.s, 0.0f);
        const rr::Vec2 nn = rr::normalize(n) * (float)side;  // outward
        car.pos -= nn * excess;
        rr::Vec2 v = car.velWorld();
        const float vn = rr::dot(v, nn);
        if (vn > 0) {
            if (vn > 4.0f) ++wallHits;
            v -= nn * (vn * 1.25f);
            v = v * 0.93f;
            car.setVelWorld(v);
            car.yawRate *= 0.6f;
        }
    }
    // laps: the clock starts at the line
    const float L = tr.length();
    float ds = loc.s - prevS;
    if (ds < -0.5f * L) ds += L;
    else if (ds > 0.5f * L) ds -= L;
    if (std::fabs(ds) < 50.0f) odo += std::fabs(ds);
    maxS = std::max(maxS, loc.s);
    if (timing) lapTimer += dt;
    if (prevS > L * 0.75f && loc.s < L * 0.25f) {
        if (timing && maxS > 0.9f * L && lapTimer > 30.0f) {
            lastLap = lapTimer;
            if (bestLap <= 0 || lapTimer < bestLap) bestLap = lapTimer;
        }
        ++laps;
        timing = true;
        lapTimer = 0;
        maxS = 0;
    }
    prevS = loc.s;
    if (wheelsOff >= 4) offTime += dt;
}


// The controls through the aids, then the car on this surface.
void CarSim::move(const DriverInput& in, const rr::Surface& surf, float dt) {
    DriverInput di = in;
    RRControl ctl = assist.apply(di, car, params, grip, line, loc.s, loc.lateral, aids, dt, &report);
    // reverse: hold the brake when stopped
    if (std::fabs(car.vx) < 1.0f && di.brake > 0.6f && di.throttle < 0.1f) reverseTimer += dt; else if (di.throttle > 0.1f) { reverseTimer = 0; reverse = false; } else if (car.vx > 3.0f) { reverseTimer = 0; reverse = false; }
    if (reverseTimer > 0.6f) reverse = true;
    if (reverse) {
        ctl.gear = -1;
        ctl.accel = di.brake;
        ctl.brake = 0;
    }
    // The engine's map: never much more than the rear tyres can take, with or without traction control, so that a phone's
    // all-or-nothing accelerator makes the tail step out rather than snap round.
    if (!reverse) {
        const int g = std::clamp(car.gear, 1, params.numGears) - 1;
        const float push = params.engineTorque(std::max(car.rpm, params.idleRpm)) * params.torqueScale * params.gearRatios[g] * params.finalDrive * params.drivetrainEff / params.wheelRadius;
        const float take = params.tireMu * grip * (car.wheelLoad[2] + car.wheelLoad[3]);
        const float cornering = clampf(std::fabs(car.slipAngle[1]) / 0.12f, 0, 1);
        if (push > 1.0f && take > 1.0f) ctl.accel = std::min(ctl.accel, (1.04f - 0.22f * cornering) * take / push);
    }
    rr::stepCar(car, params, ctl, true, surf, rates, dt);
    // the handling aid: the car turns as fast as the steering asks, within what the tyres can hold, and a slide dies out
    if (aids.steering > 0 && car.vx > 6.0f) {
        static const float gain[4] = {0, 0.5f, 1.15f, 3.0f};
        const float v = car.vx, hold = (params.tireMu * grip * (9.81f + params.downforceCoeff * v * v / params.mass)) / v;
        const float want = clampf(v * std::tan(car.steerAngle) / params.wheelbase(), -hold, hold);
        const float k = std::min(1.0f, (gain[aids.steering] * (float)(4 - wheelsOff) / 4) * dt);
        car.yawRate += (want - car.yawRate) * k;
        const float beta = std::atan2(car.vy, v);
        if (std::fabs(beta) > 0.10f) car.vy *= 1 - k;
    }
}
