#pragma once
// The car on the road, without any picture or sound: what the practice session steps and what the tests in mobile/tests drive.
#include <string>

#include "assist.hpp"
#include "car.hpp"
#include "conditions.hpp"
#include "settings.hpp"
#include "track.hpp"

class CarSim {
public:
    bool load(const std::string& specPath, std::string* err);
    void conditions(const rr::Track& track, const Settings& s);  // also after a change in the pause menu
    void newSession();                       // the clock and the counts at zero
    void place(float s, float speed = 0);
    void step(const DriverInput& in, float dt);
    void move(const DriverInput& in, const rr::Surface& surf, float dt);  // without the track: for tests on an endless plain
    void pilot(DriverInput* in) const;       // the test driver, along the racing line

    float tempOf(int w) const { return car.wheelTemp[w]; }
    float wearOf(int axle) const { return car.tireWear[axle]; }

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
    bool timing = false, reverse = false;
    float offTime = 0, odo = 0, reverseTimer = 0;
    int wallHits = 0, wheelsOff = 0;
    int wheelType[4] = {0, 0, 0, 0};
    float wheelLat[4] = {0, 0, 0, 0};

private:
    const rr::Track* track_ = nullptr;
    int tyre_ = 2, lineKey_ = -1;
};
