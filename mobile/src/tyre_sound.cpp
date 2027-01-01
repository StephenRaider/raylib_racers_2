#include "tyre_sound.hpp"

#include <algorithm>
#include <cmath>

#include "sim.hpp"

namespace {
constexpr float kRate = 44100, kTwoPi = 6.2831853f;
float ramp(float v, float a, float b) { return std::clamp((v - a) / (b - a), 0.0f, 1.0f); }
}  // namespace

TyreVoice tyreVoice(const CarSim& s) {
    TyreVoice v;
    v.speed = std::fabs(s.car.vx), v.wet = s.wet;
    const float moving = ramp(v.speed, 5, 15), road = s.wheelsOff >= 3 ? 0 : 1 - 0.25f * s.wheelsOff;
    float use = 0;
    for (int a = 0; a < 2; ++a) use = std::max(use, s.car.gripUse[a] * (1 + 1.2f * (1 - s.tyres.axle(a))));
    v.scrub = ramp(use, 0.86f, 1.12f) * moving * road;
    v.squeal = ramp(use, 1.08f, 1.40f) * moving * road;
    v.lock = s.lockUp * moving * road, v.spin = s.spinUp * ramp(v.speed, 1, 5) * road;
    int kerb = 0;
    for (int t : s.wheelType) kerb += t == RR_SURF_KERB;
    v.kerb = (kerb ? 0.55f + 0.15f * std::min(kerb, 3) : 0) * ramp(v.speed, 2, 12);
    return v;
}

void TyreSound::update(const TyreVoice& v, float master) {
    const float x[8] = {v.scrub, v.squeal, v.lock, v.spin, v.speed, v.wet, master, v.kerb};
    for (int i = 0; i < 8; ++i) want_[i].store(x[i], std::memory_order_relaxed);
    left_.store((int)(0.25f * kRate), std::memory_order_relaxed);
}

void TyreSound::render(float* out, int frames) {
    const int left = left_.load(std::memory_order_relaxed);
    float want[8];
    for (int i = 0; i < 8; ++i) want[i] = left > 0 ? want_[i].load(std::memory_order_relaxed) : i == 4 ? now_[i] : 0;
    if (left > 0) left_.store(left - frames, std::memory_order_relaxed);
    if (now_[0] + now_[1] + now_[2] + now_[3] + now_[7] < 1e-3f && want[0] + want[1] + want[2] + want[3] + want[7] < 1e-3f) {
        std::fill(out, out + 2 * frames, 0.0f);  // (most of the time)
        return;
    }
    const float ease = 1 - std::exp(-1 / (0.035f * kRate));
    const float sp = std::min(want[4] / 60, 1.3f);
    // the pitches: the faster the slide the higher; a locked wheel lower and rougher
    const float f0 = (620 + 170 * sp + 110 * want[1]) * (1 - 0.32f * want[2]) * (1 + 0.16f * want[3]);
    for (int i = 0; i < frames; ++i) {
        for (int k = 0; k < 8; ++k) now_[k] += (want[k] - now_[k]) * ease;
        rng_ ^= rng_ << 13, rng_ ^= rng_ >> 17, rng_ ^= rng_ << 5;
        const float n = (float)(int)rng_ / 2147483648.0f;
        // rubber over stone: noise through a band that opens with the speed
        band1_ += (n - band1_) * (0.07f + 0.07f * sp), smooth_ += (band1_ - smooth_) * (0.10f + 0.08f * sp), band2_ += (smooth_ - band2_) * 0.03f;
        const float scrub = 1.5f * (smooth_ - band2_) * (0.5f + 0.5f * sp);
        // the squeal: three voices a little out of tune that never hold their note
        drift_ += (n - drift_) * 0.0012f;
        const float f = f0 * (1 + 1.6f * drift_);
        static const float ratio[3] = {1, 1.037f, 1.52f};
        float q = 0;
        for (int k = 0; k < 3; ++k) {
            ph_[k] += f * ratio[k] / kRate;
            ph_[k] -= (float)(int)ph_[k];
            const float s = ph_[k] < 0.5f ? 4 * ph_[k] - 1 : 3 - 4 * ph_[k];  // (a triangle: near enough to a sine)
            q += s * (1.5f - 0.5f * s * s) * (k == 2 ? 0.35f : 0.6f);
        }
        lp_ += (std::fabs(n) - lp_) * 0.004f;  // its loudness flutters
        growl_ += (38 + 30 * sp) / kRate, growl_ -= (float)(int)growl_;
        const float rough = 1 - 0.55f * now_[2] * (growl_ < 0.5f ? 1 : 0);
        const float tone = std::max(std::max(now_[1], 0.9f * now_[2]), 0.8f * now_[3]);
        const float dry = 1 - 0.92f * now_[5];
        float y = now_[0] * scrub * 0.85f + tone * (dry * q * (0.10f + 0.22f * lp_) + scrub * (0.5f + 1.2f * now_[5])) * rough;
        if (now_[7] > 1e-3f) {
            // the kerbs: a knock at every stripe, ringing in the floor and the suspension, high enough for a phone's speaker
            stripe_ += now_[4] / 2.0f / kRate;
            if (stripe_ >= 1) stripe_ -= (float)(int)stripe_, knock_ = 1, hit_ = 0.8f + 0.3f * std::fabs(n);
            knock_ *= 0.9972f;  // (gone in some 8 ms)
            const float push = knock_ * hit_ * (0.35f + 0.65f * n);
            static const float w[2] = {kTwoPi * 430 / kRate, kTwoPi * 1180 / kRate};
            for (int k = 0; k < 2; ++k) body_[k][0] += w[k] * body_[k][1], body_[k][1] += w[k] * (push - body_[k][0] - 0.22f * body_[k][1]);
            y += now_[7] * (1.0f + 0.6f * sp) * (1.5f * body_[0][1] + 1.0f * body_[1][1] + 0.35f * push);
        }
        y *= now_[6];
        y = y / (1 + std::fabs(y));
        out[2 * i] = out[2 * i + 1] = y;
    }
}

Pulse Haptics::next(const CarSim& s, float dt, bool kerbs) {
    if ((wait_ -= dt) > 0) return {};
    const float v = std::fabs(s.car.vx);
    int kerb = 0, grass = 0;
    for (int t : s.wheelType) kerb += t == RR_SURF_KERB, grass += t == RR_SURF_GRASS || t == RR_SURF_GRAVEL || t == RR_SURF_DIRT;
    Pulse p;
    float gap = 0;
    ++beat_;
    if (v < 3) { wait_ = 0.05f; return {}; }
    if (s.lockUp > 0.35f) p = {60, 110 + (int)(110 * s.lockUp)}, gap = 0.065f;
    else if (kerb && kerbs) p = {22, 70 + 30 * std::min(kerb, 3)}, gap = std::clamp(5.0f / v, 0.075f, 0.16f);          // the stripes, as far as a motor can follow
    else if (grass) p = {beat_ % 3 ? 30 : 45, 45 + 22 * grass}, gap = beat_ % 2 ? 0.085f : 0.12f;            // uneven
    else if (s.report.abs) p = {16, 80}, gap = 0.1f;
    else if (s.spinUp > 0.4f) p = {18, 60}, gap = 0.085f;
    wait_ = gap > 0 ? gap : 0.03f;
    return p;
}
