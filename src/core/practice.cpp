// One car alone on a track, driven from outside: what the Android practice game (mobile/) gives RR2's renderer and
// sound, which draw a Race. Built instead of race.cpp, so that no robots, rules or results come with it.
#include "race.hpp"

namespace rr {

Race::~Race() = default;

void Race::setupPractice(const Track& track, const CarParams& car) {
    track_ = track;
    cars_.assign(1, Car{});
    cars_[0].name = "You";
    cars_[0].phys = car;
    cars_[0].position = 1;
    order_ = {0};
    cfg_.rubber = false;
    time_ = 0;
}

}  // namespace rr
