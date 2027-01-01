#include "tyres.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
float smooth(float t) { return t = clampf(t, 0, 1), t * t * (3 - 2 * t); }
constexpr float kMost = 1.25f;
// What a clean, quick lap asks of the most loaded tyre on average (`act` below); handling_test prints it.
constexpr float kClean[2] = {0.46f, 0.60f};  // front, rear
constexpr float kLapSeconds = 126;  // ...and how long that lap takes
constexpr float kEffect[4] = {0, 0.6f, 1.0f, 1.35f};
}  // namespace

void Tyres::setup(const TyreFeel& feel, int tyre, int weather, int tod, int effect) {
    feel_ = &feel, tyre_ = std::clamp(tyre, 1, 5), effect_ = std::clamp(effect, 0, 3);
    const TyreData& d = data();
    // what the day does to a tyre that is driven cleanly, degrees
    static const float sky[W_COUNT] = {5, 0, -3, -10, -14, -18}, hour[T_COUNT] = {0, -4, -10};
    static const float water[W_COUNT] = {0, 0, 0, 0.4f, 1, 1.15f};
    const float wet = water[std::clamp(weather, 0, W_COUNT - 1)];
    const bool rainTyre = tyre_ >= 4;
    env_ = sky[std::clamp(weather, 0, W_COUNT - 1)] + hour[std::clamp(tod, 0, T_COUNT - 1)];
    if (rainTyre) env_ = 0.5f * env_ + 8 * (wet >= 0.99f);  // (their windows are for such days)
    env_ += d.wetHeat * std::min(wet, 1.0f) + d.dryHeat * (1 - std::min(wet, 1.0f));
    wearK_ = 1 + 0.02f * std::max(env_, 0.0f) * (rainTyre ? 1.5f : 1.0f);
    feelGrip();
}

void Tyres::fresh() {
    for (int w = 0; w < 4; ++w) temp[w] = data().lo - 0.95f * feel_->coldSpan, wear[w] = 0, act_[w] = kClean[w / 2];
    if (effect_ == 0) warm();
    feelGrip();
}

void Tyres::warm() {
    for (int w = 0; w < 4; ++w) temp[w] = 0.5f * (data().lo + data().hi), act_[w] = kClean[w / 2];
    feelGrip();
}

float Tyres::wornLoss(float w) const {
    const TyreFeel& f = *feel_;
    // straight pieces through the three stages: slow, then faster, then no further
    if (w <= 0.6f) return f.fadeLoss * w / 0.6f;
    if (w <= 1.0f) return f.fadeLoss + (f.lifeLoss - f.fadeLoss) * (w - 0.6f) / 0.4f;
    return f.lifeLoss + (f.goneLoss - f.lifeLoss) * clampf((w - 1) / (kMost - 1), 0, 1);
}
float Tyres::heatLoss(float t) const {
    const TyreFeel& f = *feel_;
    if (t < data().lo) return f.coldLoss * smooth((data().lo - t) / f.coldSpan);
    return f.hotLoss * smooth((t - data().hi) / f.hotSpan);
}
float Tyres::heat(int w) const {
    const float l = temp[w] < data().lo ? -heatLoss(temp[w]) / feel_->coldLoss : heatLoss(temp[w]) / feel_->hotLoss;
    return l;
}
float Tyres::worn() const { return std::max(std::max(wear[0], wear[1]), std::max(wear[2], wear[3])); }

void Tyres::feelGrip() {
    for (int w = 0; w < 4; ++w)
        grip_[w] = effect_ ? (1 - kEffect[effect_] * wornLoss(wear[w])) * (1 - kEffect[effect_] * heatLoss(temp[w])) : 1.0f;
}

void Tyres::step(const float use[2], const float load[4], float speed, float lock, bool road, float dt) {
    if (effect_ == 0) return;
    const TyreFeel& f = *feel_;
    const TyreData& d = data();
    const float vn = clampf(speed / 50.0f, 0, 1.5f), mid = 0.5f * (d.lo + d.hi);
    for (int w = 0; w < 4; ++w) {
        const int a = w / 2;
        const float share = load[w] / std::max(0.5f * (load[2 * a] + load[2 * a + 1]), 1.0f);  // 1 = half of the axle's
        const float u = std::min(use[a], 1.0f);
        const float work = vn * (0.25f + 0.75f * u * u) * (0.35f + 0.65f * share);
        // past its grip: a slide heats the tyre that carries the load, a lock-up the one that does not
        float slide = clampf((use[a] - 1.03f) * 1.6f, 0, 1) * std::min(vn, 1.0f) * (0.4f + 0.6f * share);
        if (a == 0 && lock > 0) slide = std::max(slide, lock * std::min(vn, 1.0f) * (share < 1 ? 1.0f : 0.6f));
        if (!road) slide *= 0.25f;
        // Driven cleanly it settles in the middle of its window (and the day's degrees off it); driven slowly, below.
        act_[w] += (work - act_[w]) * std::min(1.0f, dt / 25.0f);
        const float want = mid + env_ + 60 * clampf(act_[w] / kClean[a] - 1, -0.9f, 0.15f);
        const float tau = temp[w] > want && temp[w] > mid ? f.cool : d.warm;
        temp[w] += (want - temp[w]) * dt / tau + f.slideHeat * slide * dt;
        temp[w] = clampf(temp[w], 10, d.hi + 1.35f * f.hotSpan);
        const float hot = std::max(heat(w), 0.0f), cold = std::max(-heat(w), 0.0f);
        wear[w] = std::min(kMost, wear[w] + dt / (d.laps * kLapSeconds) * wearK_ * (work / kClean[a] + f.slideWear * slide * 2) * (1 + f.hotWear * hot + 0.1f * cold));
    }
    feelGrip();
}
