#pragma once
// The car on the road, without any picture or sound: what the practice session steps and what the tests in mobile/tests drive.
#include <string>

#include "assist.hpp"
#include "car.hpp"
#include "conditions.hpp"
#include "feel.hpp"
#include "settings.hpp"
#include "track.hpp"
#include "tyres.hpp"

// Something wrong with the car for a while (an event of a later career): each 0 none .. 1 as bad as it gets, with the seconds left.
struct CarFaults {
    enum Kind { POWER, OVERHEAT, BOOST, GEARBOX, BRAKES, KINDS };
    float bad[KINDS] = {}, left[KINDS] = {};
    float heat = 0;       // 0..1, how hot an overheating engine is: full throttle heats it, lifting cools it
    void set(Kind k, float how, float seconds) { bad[k] = how, left[k] = seconds; }
    void clear() { *this = CarFaults(); }
    float power() const { return (1 - 0.35f * bad[POWER]) * (1 - 0.30f * bad[OVERHEAT] * heat); }
    void step(float throttle, float dt);
};

class CarSim {
public:
    bool load(const std::string& specPath, std::string* err);
    void conditions(const rr::Track& track, const Settings& s);  // also after a change in the pause menu
    void newSession();                       // the clock and the counts at zero
    void place(float s, float speed = 0);
    void step(const DriverInput& in, float dt);
    void move(const DriverInput& in, const rr::Surface& surf, float dt);  // without the track: for tests on an endless plain
    void pilot(DriverInput* in) const;       // the test driver, along the racing line

    float tyreNow(int axle) const { return tyres.axle(axle); }
    CarFaults faults;
    Tyres tyres;
    const CarFeel* feel = nullptr;
    float pace = 1;                          // how hard the test driver goes

    rr::CarParams params;
    rr::CarState car;
    AssistSettings aids;
    Assist assist;
    AssistReport report;
    RacingLine line;
    rr::WearRates rates;
    float grip = 1, wet = 0;                 // the tyre in this weather (tyreGrip); how wet the road is
    rr::TrackLoc loc;
    int hint = 0;

    float lapTimer = 0, lastLap = 0, bestLap = 0, prevS = 0, maxS = 0;
    int laps = 0;
    bool drsZone = false;                    // the wing may be open here
    float lockUp = 0, spinUp = 0;            // 0..1, for the sound and the phone's motor
    bool timing = false, reverse = false;
    float offTime = 0, odo = 0, reverseTimer = 0;
    int wallHits = 0, wheelsOff = 0;
    int wheelType[4] = {0, 0, 0, 0};
    float wheelLat[4] = {0, 0, 0, 0};

private:
    void shape(const DriverInput& in, const RRControl& ctl, float dt);  // the arcade layer
    void boosts(const DriverInput& in, RRControl* ctl);
    const rr::Track* track_ = nullptr;
    float torque_ = 1, shift_ = 0;
    bool drsAsked_ = false, drsHeld_ = false;
    int tyre_ = 2, lineKey_ = -1;
};
