#pragma once
// Rain and the water it leaves on the road: one water level for the whole track, in mm.
//
// A scenario (kWeathers) is a short list of rain keyframes placed along the expected length of the race; where
// they fall and how hard it rains come from the race seed and nothing else, so every robot gets the same rain.
// The water rises towards what the rain can hold on the road (RR_WATER_FULL * rain^1.6) and, when the rain
// eases, runs off and dries. Times are a little quicker than in reality, so a short race can change.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "rr/robot_api.h"

namespace rr {

struct WeatherInfo {
    const char* name;   // for --weather and saved files
    const char* title;  // for people
    const char* about;
};
const std::vector<WeatherInfo>& weatherList();  // "dry" first
int weatherIndex(const std::string& name);      // -1 if there is none; "" is dry

float waterHeld(float rain);                           // mm that rain (0..1) keeps on the road
float waterStep(float water, float rain, float dt);    // the water dt seconds later
float waterGrip(int compound, float water);            // grip multiplier of the water for that tyre (1 when dry)

class Weather {
public:
    // raceSeconds: how long the race is expected to take. hold: conditions stay as they are at the start
    // (practice and qualifying).
    void setup(const std::string& name, uint64_t seed, float raceSeconds, bool hold);
    void step(double time, float dt);
    bool on() const { return on_; }          // false: a dry race, nothing here ever changes
    float rain() const { return rain_; }     // 0 none .. 1 heavy
    float water() const { return water_; }   // mm on the road
    float rainAt(double time) const;

private:
    bool on_ = false;
    std::vector<std::pair<double, float>> keys_;  // (time, rain), straight lines between
    float rain_ = 0, water_ = 0;
};

}  // namespace rr
