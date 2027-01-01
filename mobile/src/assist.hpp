#pragma once
// Driver aids: ABS, traction control, stability control, steering help, corner braking and auto throttle.
// Each one is separate, has a strength level 0 (off) .. 3, and can be switched on its own.
#include <vector>

#include "car.hpp"
#include "tyres.hpp"
#include "track.hpp"

struct AssistSettings {
    int abs = 2, tc = 2, stability = 2, steering = 2, autoBrake = 1;  // 0 off, 1 low, 2 medium, 3 high
    bool autoThrottle = false;
    bool line = true;   // show the racing line
    bool autoDrs = true, autoBoost = true;  // the wing and KERS by themselves
};

// The racing line and the speed it can be driven at, one value per track sample.
struct RacingLine {
    std::vector<float> lat;    // lateral offset from the centre line, m (+ left)
    std::vector<float> speed;  // m/s
    float ds = 1;
    bool built = false;
    void build(const rr::Track& track, const rr::CarParams& p, float gripScale);
    float speedAt(float s) const;
    float latAt(float s) const;
};

struct DriverInput {
    float steer = 0;     // -1 .. 1, + = left
    float throttle = 0;  // 0 .. 1
    float brake = 0;     // 0 .. 1
    bool boost = false, drs = false;  // the buttons, when those are not left to the car
};

struct AssistReport {
    bool abs = false, tc = false, stability = false, autoBrake = false;
};

class Assist {
public:
    void reset();
    // The share of the car's full lock that the wheel's full turn gives at this speed: the tightest line the front tyres can
    // hold and a little more (feel.slipRoom). into: how far the car slides the way it is steered, rad: to catch it there is more.
    static float reach(const rr::CarState& c, const rr::CarParams& p, const CarFeel& f, int level, float grip, float into);
    // The command to give the car this physics step.
    RRControl apply(const DriverInput& in, const rr::CarState& c, const rr::CarParams& p, const CarFeel& f, float grip, const Tyres& tyres, const RacingLine& line,
                    float trackS, float lateral, const AssistSettings& a, float dt, AssistReport* rep);

private:
    float absF_ = 1, tcF_ = 1;
};
