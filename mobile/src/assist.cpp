#include "assist.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
}

void RacingLine::build(const rr::Track& track, const rr::CarParams& p, float gripScale) {
    const int n = track.size();
    ds = track.spacing();
    const int stride = 3;
    const int m = n / stride;
    std::vector<float> l(m, 0.0f), lim(m);
    std::vector<rr::Vec2> pt(m), nrm(m);
    for (int k = 0; k < m; ++k) {
        const auto& s = track.at(k * stride);
        pt[k] = s.p; nrm[k] = s.n;
        lim[k] = std::max(0.0f, s.halfWidth - 2.2f);
    }
    auto blur = [&](std::vector<float>& x, int times) {
        for (int rep = 0; rep < times; ++rep) {
            const std::vector<float> t = x;
            for (int k = 0; k < m; ++k) x[k] = 0.25f * t[(k + m - 1) % m] + 0.5f * t[k] + 0.25f * t[(k + 1) % m];
        }
    };
    {   // where the road's width changes suddenly the line should not: the narrowest nearby counts, then smoothed
        const std::vector<float> t = lim;
        for (int k = 0; k < m; ++k)
            for (int j = -5; j <= 5; ++j) lim[k] = std::min(lim[k], t[(k + j + m) % m]);
        blur(lim, 12);
    }
    for (int it = 0; it < 500; ++it) {
        for (int k = 0; k < m; ++k) {
            const int a = (k + m - 1) % m, b = (k + 1) % m;
            const rr::Vec2 pa = pt[a] + nrm[a] * l[a], pb = pt[b] + nrm[b] * l[b], pk = pt[k] + nrm[k] * l[k];
            const rr::Vec2 mid = (pa + pb) * 0.5f;
            const float d = rr::dot(mid - pk, nrm[k]);
            l[k] = clampf(l[k] + d * 0.5f, -lim[k], lim[k]);
        }
    }
    blur(l, 24);  // (a line without kinks)
    lat.assign(n, 0.0f);
    for (int i = 0; i < n; ++i) {
        const float f = (float)i / stride;
        const int k0 = (int)f % m, k1 = (k0 + 1) % m;
        const float t = f - std::floor(f);
        lat[i] = l[k0] * (1 - t) + l[k1] * t;
    }
    // curvature of the line, then the speed it allows
    std::vector<float> kappa(n), vmax(n);
    for (int i = 0; i < n; ++i) {
        const int w = 4;
        auto P = [&](int j) { const auto& s = track.at(j); return s.p + s.n * lat[track.wrap(j)]; };
        const rr::Vec2 a = P(i - w), b = P(i), c = P(i + w);
        const rr::Vec2 ab = b - a, bc = c - b, ac = c - a;
        const float den = rr::length(ab) * rr::length(bc) * rr::length(ac);
        kappa[i] = den > 1e-6f ? std::fabs(2.0f * rr::cross(ab, bc)) / den : 0.0f;
    }
    {
        std::vector<float> t = kappa;
        for (int i = 0; i < n; ++i) {
            float s = 0;
            for (int j = -6; j <= 6; ++j) s += kappa[track.wrap(i + j)];
            t[i] = s / 13.0f;
        }
        kappa = t;
    }
    const float g = 9.81f, mass = p.mass + 45.0f;
    const float mu = p.tireMu * gripScale * 0.78f;
    const float c = p.downforceCoeff * mu / mass;
    for (int i = 0; i < n; ++i) {
        const float k = kappa[i];
        vmax[i] = (k <= c * 1.001f) ? 95.0f : std::min(95.0f, std::sqrt(mu * g / (k - c)));
    }
    const float aAcc = 9.0f, aBrk = 28.0f * std::min(1.0f, gripScale + 0.1f);
    speed = vmax;
    for (int pass = 0; pass < 3; ++pass) {
        for (int i = 0; i < n; ++i) {  // forward: acceleration limit
            const int j = (i + 1) % n;
            speed[j] = std::min(speed[j], std::sqrt(speed[i] * speed[i] + 2 * aAcc * ds));
        }
        for (int i = n - 1; i >= -n; --i) {  // backward: braking limit, around the lap twice
            const int a = ((i % n) + n) % n, b = (((i + 1) % n) + n) % n;
            speed[a] = std::min(speed[a], std::sqrt(speed[b] * speed[b] + 2 * aBrk * ds));
        }
    }
    built = true;
}

float RacingLine::speedAt(float s) const {
    if (speed.empty()) return 90;
    const int n = (int)speed.size();
    const float f = s / ds;
    const int i = ((int)std::floor(f) % n + n) % n, j = (i + 1) % n;
    const float t = f - std::floor(f);
    return speed[i] * (1 - t) + speed[j] * t;
}
float RacingLine::latAt(float s) const {
    if (lat.empty()) return 0;
    const int n = (int)lat.size();
    const float f = s / ds;
    const int i = ((int)std::floor(f) % n + n) % n, j = (i + 1) % n;
    const float t = f - std::floor(f);
    return lat[i] * (1 - t) + lat[j] * t;
}

void Assist::reset() { absF_ = tcF_ = 1; steerSmooth_ = escSteer_ = 0; }

float Assist::reach(const rr::CarState& c, const rr::CarParams& p, int level, float grip) {
    if (level <= 0) return 1;
    static const float slip[4] = {0, 0.22f, 0.165f, 0.105f};  // rad the front tyres may be asked to slip
    const float v = std::max(c.vx, 6.0f);
    const float a = p.tireMu * grip * (9.81f + p.downforceCoeff * v * v / p.mass);  // m/s2 the tyres can give
    return clampf((std::atan(p.wheelbase() * a / (v * v)) + slip[level]) / p.maxSteer, 0.1f, 1.0f);
}

RRControl Assist::apply(const DriverInput& in, const rr::CarState& c, const rr::CarParams& p, float grip, const RacingLine& line,
                        float trackS, float lateral, const AssistSettings& a, float dt, AssistReport* rep) {
    RRControl out{};
    AssistReport r{};
    const float v = std::fabs(c.vx);
    float steer = in.steer, thr = in.throttle, brk = in.brake;

    // --- handling assist: full lock on the wheel is the tightest line the front tyres can hold at this speed, and no more
    steer *= reach(c, p, a.steering, grip);

    // --- corner speed: brakes for you (and lifts) when you carry too much speed into a corner
    const float vTarget = line.built ? line.speedAt(trackS) : 95.0f;
    if (a.autoBrake > 0 && line.built && std::fabs(lateral) < 30.0f) {
        static const float margin[4] = {0, 0.20f, 0.08f, 0.0f};
        static const float maxBrk[4] = {0, 0.40f, 0.7f, 1.0f};
        const float over = v - vTarget * (1.0f + margin[a.autoBrake]);
        if (over > 0) {
            const float want = clampf(over * 0.10f, 0.0f, maxBrk[a.autoBrake]);
            if (want > brk) { brk = want; r.autoBrake = true; }
            thr *= clampf(1.0f - over * 0.2f, 0.0f, 1.0f);
        }
    }
    // --- throttle for you
    if (a.autoThrottle) {
        const float over = v - vTarget;
        thr = clampf(1.0f - std::max(0.0f, over) * 0.12f, 0.0f, 1.0f);
        if (brk > 0.05f) thr = 0;
    }
    if (brk > 0.05f) thr = std::min(thr, 1.0f - brk);

    // --- stability: counter-steers a slide and lifts when the rear lets go
    float escSteerTarget = 0;
    if (a.stability > 0 && v > 8.0f) {
        static const float gain[4] = {0, 0.35f, 0.65f, 1.15f};
        const float beta = std::atan2(c.vy, std::max(v, 1.0f));
        const float dead = 0.05f;
        const float mag = std::max(0.0f, std::fabs(beta) - dead);
        escSteerTarget = clampf((beta < 0 ? -mag : mag) / std::max(p.maxSteer, 0.1f) * gain[a.stability], -0.6f, 0.6f);
        if (mag > 0.02f) r.stability = true;
        if (c.gripUse[1] > 1.1f) {
            static const float lift[4] = {0, 0.2f, 0.45f, 1.0f};
            thr *= 1.0f - lift[a.stability] * clampf(c.gripUse[1] - 1.1f, 0.0f, 1.0f);
        }
    }
    escSteer_ += (escSteerTarget - escSteer_) * clampf(dt * 12.0f, 0.0f, 1.0f);
    steer = clampf(steer + escSteer_, -1.0f, 1.0f);

    // --- ABS: eases the brakes when a tyre is past its grip
    if (a.abs > 0 && brk > 0.02f) {
        static const float thr0[4] = {9, 1.16f, 1.09f, 0.99f};
        const float gu = std::max(c.gripUse[0], c.gripUse[1]);
        if (gu > thr0[a.abs]) absF_ -= 5.0f * dt; else absF_ += 6.0f * dt;
        absF_ = clampf(absF_, 0.35f, 1.0f);
        if (absF_ < 0.95f) r.abs = true;
        brk *= absF_;
    } else {
        absF_ = std::min(1.0f, absF_ + 6.0f * dt);
    }
    // --- traction control: eases the throttle when the rear spins
    if (a.tc > 0 && thr > 0.02f) {
        static const float thr1[4] = {9, 1.18f, 1.10f, 0.99f};
        if (c.gripUse[1] > thr1[a.tc]) tcF_ -= 5.0f * dt; else tcF_ += 3.0f * dt;
        tcF_ = clampf(tcF_, 0.15f, 1.0f);
        if (tcF_ < 0.95f) r.tc = true;
        thr *= tcF_;
    } else {
        tcF_ = std::min(1.0f, tcF_ + 3.0f * dt);
    }

    out.steer = steer;
    out.accel = clampf(thr, 0.0f, 1.0f);
    out.brake = clampf(brk, 0.0f, 1.0f);
    out.gear = 0;
    if (rep) *rep = r;
    return out;
}
