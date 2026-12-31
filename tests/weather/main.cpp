// The weather model: the same rain for the same seed, water that rises and dries within its bounds, a dry race
// that never changes, and the helpers robots use (rr_weather.h) agreeing with the simulation.
#include <cmath>
#include <cstdio>

#include "../../bots/common/rr_weather.h"
#include "car.hpp"
#include "weather.hpp"

static int bad = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++bad; }
}

int main() {
    using namespace rr;
    // Grip: the table's dry column is the compounds' own grip, and the host and the robots' helper agree.
    for (int c = RR_TIRE_SOFT; c < RR_NUM_TIRES; ++c) {
        check(std::fabs(rr_water_grip(c, 0) - compoundGrip(c)) < 1e-6f, "dry grip is the compound's");
        check(waterGrip(c, 0) == 1.0f, "no water, no change at all");
        for (float w = 0; w < 4; w += 0.05f)
            check(std::fabs(compoundGrip(c) * waterGrip(c, w) - rr_water_grip(c, w)) < 1e-5f, "host and helper agree on grip");
    }
    // The right tyre for the water.
    check(rr_best_tire(0, 1) == RR_TIRE_SOFT, "slicks are best in the dry");
    check(rr_best_tire(0.25f, 1) == RR_TIRE_INTER, "intermediates are best on a damp road");
    check(rr_best_tire(1.0f, 1) == RR_TIRE_WET && rr_best_tire(3.0f, 1) == RR_TIRE_WET, "full wets are best in rain");

    for (const WeatherInfo& k : weatherList()) {
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            Weather a, b, held;
            a.setup(k.name, seed, 600, false);
            b.setup(k.name, seed, 600, false);
            held.setup(k.name, seed, 600, true);
            const float start = held.water();
            const bool dry = std::string(k.name) == "dry";
            check(a.on() == !dry, "only dry is off");
            float most = 0, last = 0;
            for (int i = 0; i < 60000; ++i) {  // 600 s
                const double t = i * 0.01;
                const float before = a.water();
                if (i % 5000 == 0) {  // what a robot would expect 20 s from now, if the rain stays
                    float w = a.water();
                    const float r = a.rainAt(t);
                    for (int n = 0; n < 2000; ++n) w = waterStep(w, r, 0.01f);
                    check(std::fabs(w - rr_water_ahead(a.water(), r, 20)) < 0.01f, "helper predicts the water");
                }
                a.step(t, 0.01f);
                b.step(t, 0.01f);
                held.step(t, 0.01f);
                if (a.water() != b.water()) { check(false, "same seed, same rain"); break; }
                check(a.water() >= 0 && a.water() <= RR_WATER_FULL && a.rain() >= 0 && a.rain() <= 1, "water and rain within bounds");
                check(std::fabs(a.water() - before) < 0.01f, "water changes smoothly");
                most = std::max(most, a.water());
                last = a.water();
            }
            check(std::fabs(held.water() - start) < 1e-3f, "practice and qualifying keep the conditions of the start");
            const std::string n = k.name;
            if (dry) check(most == 0, "dry stays dry");
            if (n == "rain_later") check(start == 0 && last > 0.5f, "rain_later starts dry and ends wet");
            if (n == "drying") check(start > 0.9f && last < 0.1f, "drying starts wet and ends dry");
            if (n == "wet") check(std::fabs(last - 1.0f) < 0.05f, "wet keeps about 1 mm");
            if (n == "damp") check(std::fabs(last - 0.25f) < 0.03f, "damp keeps about 0.25 mm");
        }
    }
    std::printf(bad ? "%d checks failed\n" : "weather OK\n", bad);
    return bad ? 1 : 0;
}
