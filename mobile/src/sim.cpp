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
    feel = &carFeel(2013);
    feel->apply(params);
    shift_ = params.shiftTime;
    return true;
}

void CarSim::conditions(const rr::Track& track, const Settings& s) {
    track_ = &track;
    aids = s.assists;
    static const float power[3] = {0.6f, 0.8f, 1.0f};
    torque_ = power[s.power];
    rates.fuel = rates.tire = 0.0f;
    tyre_ = s.tyre;
    grip = tyreGrip(s.tyre, s.weather);
    wet = s.weather >= W_RAIN ? 1.0f : s.weather == W_DAMP ? 0.6f : 0.0f;
    rates.ambient = s.tod == T_NIGHT ? 15.0f : wet > 0 ? 17.0f : 26.0f;
    tyres.setup(feel->tyres, s.tyre, s.weather, s.tod, s.tyreEffect);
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
    tyres.fresh();
    faults.clear();
}

void CarSim::place(float s, float speed) {
    const rr::Track& tr = *track_;
    const rr::Vec2 d = tr.dirAt(s);
    car = rr::CarState();
    // (RR2's own tyre stays new, warm and a medium: what the real one does is in `grip` and `tyres`)
    car.compound = RR_TIRE_MEDIUM;
    car.fuel = 25.0f;
    for (float& t : car.wheelTemp) t = 105;
    car.tireTemp[0] = car.tireTemp[1] = 105;
    car.kersCharge = params.kersStore;
    drsAsked_ = drsHeld_ = false, lockUp = spinUp = 0;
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
    in->steer = clampf(delta / params.maxSteer / Assist::reach(car, params, *feel, aids.steering, grip * tyres.axle(0), 0), -1.0f, 1.0f);
    const float vt = line.speedAt(std::fmod(loc.s + v * 0.35f, tr.length())) * 0.96f * pace * std::sqrt(std::min(tyres.axle(0), tyres.axle(1)));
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
        mu *= paved(type) ? grip * tyres.grip(w) : 0.9f * (1.0f - 0.18f * wet);  // (0.9: grass and gravel, whatever the tyre)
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
        car.kersDeployed = car.kersHarvested = 0;  // (the rules count both by the lap)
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
    RRControl ctl = assist.apply(di, car, params, *feel, grip, tyres, line, loc.s, loc.lateral, aids, dt, &report);
    // reverse: hold the brake when stopped
    if (std::fabs(car.vx) < 1.0f && di.brake > 0.6f && di.throttle < 0.1f) reverseTimer += dt; else if (di.throttle > 0.1f) { reverseTimer = 0; reverse = false; } else if (car.vx > 3.0f) { reverseTimer = 0; reverse = false; }
    if (reverseTimer > 0.6f) reverse = true;
    if (reverse) {
        ctl.gear = -1;
        ctl.accel = di.brake;
        ctl.brake = 0;
    }
    boosts(di, &ctl);
    faults.step(ctl.accel, dt);
    params.torqueScale = torque_ * faults.power();
    params.shiftTime = shift_ + 0.25f * faults.bad[CarFaults::GEARBOX];
    ctl.brake *= 1 - 0.3f * faults.bad[CarFaults::BRAKES];
    ctl.kers *= 1 - faults.bad[CarFaults::BOOST];
    // The engine's map: never much more than the rear tyres could take when new and warm, with or without traction control, so that a
    // phone's all-or-nothing accelerator makes the tail step out rather than snap round. Cold or worn tyres it knows only half of:
    // there the wheels spin.
    if (!reverse) {
        const int g = std::clamp(car.gear, 1, params.numGears) - 1;
        const float gearing = params.gearRatios[g] * params.finalDrive * params.drivetrainEff / params.wheelRadius;
        const float push = params.engineTorque(std::max(car.rpm, params.idleRpm)) * gearing;
        const float take = params.tireMu * grip * (0.5f + 0.5f * tyres.axle(1)) * (car.wheelLoad[2] + car.wheelLoad[3]);
        const float cornering = clampf(std::fabs(car.slipAngle[1]) / 0.12f, 0, 1);
        if (push > 1.0f && take > 1.0f) {
            ctl.accel = std::min(ctl.accel, (1.04f - 0.22f * cornering) * take / push);
            if (push > 0.8f * take) ctl.kers = 0;  // (no use for more)
        }
    }
    rr::stepCar(car, params, ctl, true, surf, rates, dt);
    car.tireTemp[0] = car.tireTemp[1] = 105;
    for (float& t : car.wheelTemp) t = 105;
    shape(di, ctl, dt);

    const float v = std::fabs(car.vx);
    const float front = car.gripUse[0], rear = car.gripUse[1];
    // a front wheel stands still when the brakes ask more than the tyre has, a rear one spins when the engine does
    const float lock = ctl.brake > 0.3f && v > 4 ? clampf((front - 1.12f) * 2.5f, 0, 1) : 0;
    const float spin = ctl.accel > 0.3f && std::fabs(car.slipAngle[1]) < 0.5f ? clampf((rear - 1.05f) * 2.0f, 0, 1) : 0;
    lockUp += (lock - lockUp) * std::min(1.0f, dt * 25), spinUp += (spin - spinUp) * std::min(1.0f, dt * 25);
    tyres.step(car.gripUse, car.wheelLoad, v, lock, wheelsOff < 2, dt);
}

// KERS and DRS, by the driver's buttons or by themselves.
void CarSim::boosts(const DriverInput& in, RRControl* ctl) {
    const float v = car.vx;
    drsZone = false;
    if (track_ && wet < 0.5f)
        for (const RRDrsZone& z : track_->drsZones()) {
            const float from = z.start_s, to = z.end_s;
            drsZone = drsZone || (to > from ? loc.s >= from && loc.s < to : loc.s >= from || loc.s < to);
        }
    const bool straight = std::fabs(car.steerAngle) < 0.05f && std::fabs(car.slipAngle[1]) < 0.06f;
    if (in.drs && !drsHeld_) drsAsked_ = !drsAsked_;
    drsHeld_ = in.drs;
    if (!drsZone || ctl->brake > 0.02f || reverse) drsAsked_ = false;
    car.drsOpen = drsZone && (aids.autoDrs ? ctl->accel > 0.9f && straight && v > 30 : drsAsked_);
    if (aids.autoBoost) {
        // where it gives the most time: pulling away at middling speeds, and the more freely the fuller the store
        const float full = params.kersStore > 0 ? car.kersCharge / params.kersStore : 0;
        ctl->kers = ctl->accel > 0.95f && straight && v > 25 && v < 52 + 25 * full && full > 0.08f ? 1.0f : 0.0f;
    } else ctl->kers = in.boost ? 1.0f : 0.0f;
}

void CarFaults::step(float throttle, float dt) {
    heat = bad[OVERHEAT] > 0 ? clampf(heat + (throttle > 0.7f ? dt / 25 : -dt / 15), 0, 1) : 0;
    for (int k = 0; k < KINDS; ++k)
        if (bad[k] > 0 && (left[k] -= dt) <= 0) bad[k] = left[k] = 0;
}

// The arcade layer. It only ever works on how fast the car turns, so the tyres still decide how fast a corner can be taken, and it
// follows the steering wheel: nothing here steers.
void CarSim::shape(const DriverInput& in, const RRControl& ctl, float dt) {
    const float v = car.vx, road = (float)(4 - wheelsOff) / 4;
    if (v < 6 || reverse) return;
    const CarFeel& f = *feel;
    const float front = grip * tyres.axle(0);
    const float hold = params.tireMu * front * (9.81f + params.downforceCoeff * v * v / params.mass) / v;  // rad/s the tyres can keep up
    static const float help[4] = {0, 0.5f, 1.2f, 3.0f};
    const float beta = std::atan2(car.vy, v);
    // to what the steering asks; a light foot on the brake helps the nose in
    const float trail = ctl.brake > 0.02f ? f.trailTurn * clampf(ctl.brake * 5, 0, 1) * clampf((0.75f - ctl.brake) * 2.5f, 0, 1) : 0;
    const float want = clampf(v * std::tan(car.steerAngle) / params.wheelbase(), -hold, hold) * (1 + trail);
    car.yawRate += (want - car.yawRate) * std::min(1.0f, (f.turnIn * (1 + 3 * trail) + help[aids.steering]) * road * dt);
    // turning faster than the tyres can hold is the beginning of a spin
    const float most = hold * (1.02f + trail);
    if (std::fabs(car.yawRate) > most) car.yawRate -= std::copysign(std::fabs(car.yawRate) - most, car.yawRate) * std::min(1.0f, f.settle * road * dt);
    // A slide grows slowly and comes back without a whip. The stability aid makes it slower still, and ends it at an angle.
    static const float calm[4] = {1, 0.75f, 0.5f, 0.3f}, limit[4] = {9, 0.35f, 0.20f, 0.12f};
    const int e = aids.stability;
    const float slip = car.yawRate - clampf(car.ay / v, -hold, hold);  // how fast the nose leaves the way it goes
    const bool grows = slip * beta < 0;
    const float near = e > 0 ? clampf((limit[e] - std::fabs(beta)) / (0.5f * limit[e]), 0, 1) : 1;
    const float into = in.steer * beta > 0.01f ? 0.5f : 1.0f;           // the driver has caught it: half as fast again
    const float allow = (grows ? f.slideRate * calm[e] * near * into : f.backRate);
    if (std::fabs(beta) > 0.03f && std::fabs(slip) > allow) {
        car.yawRate -= std::copysign(std::fabs(slip) - allow, slip) * std::min(1.0f, f.slideGrip * road * dt);
        if (grows && e > 0 && std::fabs(beta) > 0.06f) report.stability = true;
    }
    if (std::fabs(beta) > 0.10f) {
        const float k = 0.25f + help[aids.steering] + 0.8f * e;         // ...and the car regains its way
        car.vy *= 1 - std::min(1.0f, k * road * dt);
    }
}
