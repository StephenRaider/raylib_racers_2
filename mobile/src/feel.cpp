#include "feel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {
const CarFeel kCars[] = {
    {"2013", 2013,
     /* tireMu, B, C        */ 1.62f, 24.0f, 1.16f,
     /* front, rear grip    */ 0.96f, 1.04f,
     /* downforce, front    */ 3.05f, 0.43f,
     /* aeroYawLoss, drop   */ 0.3f, 0.6f,
     /* brakes, front share */ 32000, 0.61f,
     /* steerRate           */ 4.5f,
     /* slipRoom            */ {0.23f, 0.21f, 0.165f, 0.11f},
     /* turnIn, settle      */ 1.2f, 45.0f,
     /* slide, back, grip   */ 0.40f, 1.0f, 12.0f,
     /* trailTurn           */ 0.22f,
     {{{0, 0, 0, 1, 0, 0},
       {5, 85, 105, 18, 0, -45},     // soft
       {8, 95, 115, 28, 0, -50},     // medium
       {12, 105, 125, 42, 0, -55},   // hard
       {9, 65, 95, 16, 38, 0},       // intermediate
       {10, 50, 80, 14, 55, 0}}}},   // wet
};
}  // namespace

const CarFeel& carFeel(int year) {
    const CarFeel* best = &kCars[0];
    for (const CarFeel& c : kCars)
        if (std::abs(c.year - year) < std::abs(best->year - year)) best = &c;
    return *best;
}

void CarFeel::apply(rr::CarParams& p) const {
    p.tireMu = tireMu, p.tireB = tireB, p.tireC = tireC;
    p.frontGrip = frontGrip, p.rearGrip = rearGrip;
    p.downforceCoeff = downforceCoeff, p.downforceFront = downforceFront;
    p.aeroYawLoss = aeroYawLoss, p.muLoadDrop *= loadDrop;
    p.maxBrakeForce = maxBrakeForce, p.brakeFront = brakeFront;
    p.steerRate = steerRate;
}

float arrowSteer(float now, float target, float rate, float speed, float dt) {
    rate /= 1 + 0.5f * std::max(speed, 0.0f) / 80;  // (slower at speed)
    constexpr float kBite = 0.3f, kQuick = 1.9f, kBack = 2.4f;
    for (int i = 0; i < 4 && dt > 1e-6f; ++i) {     // (piece by piece: to the middle, through the bite, and on)
        const float to = target == 0 || target * now < 0 ? 0 : target * (std::fabs(now) < kBite - 1e-5f ? kBite : 1);
        const float r = rate * (to == 0 ? kBack : std::fabs(to) < 1 ? kQuick : 1);
        const float d = to - now, move = std::min(std::fabs(d), r * dt);
        now = move >= std::fabs(d) ? to : now + std::copysign(move, d);
        dt -= move / r;
        if (now == target) break;
    }
    return now;
}
