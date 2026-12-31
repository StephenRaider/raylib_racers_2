#include "weather.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace rr {

const std::vector<WeatherInfo>& weatherList() {
    static const std::vector<WeatherInfo> list = {
        {"dry", "Dry", "no rain"},
        {"damp", "Damp", "a drizzle that keeps the road damp: intermediates"},
        {"wet", "Wet", "steady rain: full wet tyres"},
        {"storm", "Heavy rain", "heavy rain and a lot of water: full wet tyres"},
        {"rain_later", "Dry, then rain", "starts dry, the rain comes during the race"},
        {"drying", "Wet, then dry", "starts wet, the rain stops and the road dries"},
        {"changeable", "Changeable", "showers come and go"},
    };
    return list;
}

int weatherIndex(const std::string& name) {
    if (name.empty()) return 0;
    const auto& l = weatherList();
    for (size_t i = 0; i < l.size(); ++i)
        if (name == l[i].name) return (int)i;
    return -1;
}

float waterHeld(float rain) { return rain > 0 ? RR_WATER_FULL * std::pow(std::min(rain, 1.0f), RR_WATER_RAIN_POWER) : 0.0f; }

float waterStep(float water, float rain, float dt) {
    const float held = waterHeld(rain);
    if (water < held) return water + (held - water) * std::min(1.0f, dt / RR_WATER_RISE_TIME);
    return std::max(held, water - ((water - held) / RR_WATER_DRAIN_TIME + RR_WATER_DRY_RATE) * dt);
}

float waterGrip(int compound, float water) {
    if (water <= 0) return 1.0f;
    static const float depth[] = RR_WATER_DEPTHS;
    static const float grip[RR_NUM_TIRES][4] = RR_WATER_GRIP;
    const float* g = grip[compound > 0 && compound < RR_NUM_TIRES ? compound : RR_TIRE_MEDIUM];
    const int n = (int)std::size(depth);
    if (water >= depth[n - 1]) return g[n - 1] / g[0];
    int i = 0;
    while (water > depth[i + 1]) ++i;
    const float u = (water - depth[i]) / (depth[i + 1] - depth[i]);
    return (g[i] + (g[i + 1] - g[i]) * u) / g[0];
}

void Weather::setup(const std::string& name, uint64_t seed, float raceSeconds, bool hold) {
    *this = Weather{};
    const int k = weatherIndex(name);
    if (k <= 0) return;
    on_ = true;
    // splitmix64: its own numbers, the same on every machine, and the race's other random draws stay as they were
    uint64_t state = seed ^ 0x7261696e77617465ull;
    auto rnd = [&](float lo, float hi) {
        uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        z ^= z >> 31;
        return lo + (hi - lo) * (float)((double)(z >> 11) * 0x1.0p-53);
    };
    const double T = std::max(60.0f, raceSeconds);
    const std::string n = weatherList()[k].name;
    if (n == "damp") keys_ = {{0, 0.212f}};
    else if (n == "wet") keys_ = {{0, 0.503f}};
    else if (n == "storm") keys_ = {{0, 1.0f}};
    else if (n == "rain_later") {
        const double at = T * rnd(0.22f, 0.45f);
        const float hard = rnd(0.45f, 0.75f);
        keys_ = {{0, 0.0f}, {at, 0.0f}, {at + 90, hard}};
    } else if (n == "drying") {
        const double at = T * rnd(0.08f, 0.22f);
        keys_ = {{0, 0.503f}, {at, 0.503f}, {at + 40, 0.0f}};
    } else {  // changeable: showers with dry spells between them
        const bool wetStart = rnd(0, 1) < 0.4f;
        double t = 0;
        float r = wetStart ? rnd(0.3f, 0.55f) : 0.0f;
        keys_.push_back({0, r});
        for (int i = 0; i < 12 && t < 1.5 * T; ++i) {
            t += std::max(90.0, T * (r > 0 ? rnd(0.12f, 0.3f) : rnd(0.15f, 0.35f)));
            keys_.push_back({t, r});
            r = r > 0 ? 0.0f : rnd(0.25f, 0.8f);
            t += r > 0 ? 90 : 40;  // rain sets in more slowly than it stops
            keys_.push_back({t, r});
        }
    }
    if (hold) keys_.resize(1);
    rain_ = keys_[0].second;
    water_ = waterHeld(rain_);
}

float Weather::rainAt(double time) const {
    if (keys_.empty()) return 0;
    if (time <= keys_.front().first) return keys_.front().second;
    for (size_t i = 1; i < keys_.size(); ++i)
        if (time < keys_[i].first) {
            const auto &a = keys_[i - 1], &b = keys_[i];
            return a.second + (b.second - a.second) * (float)((time - a.first) / (b.first - a.first));
        }
    return keys_.back().second;
}

void Weather::step(double time, float dt) {
    if (!on_) return;
    rain_ = rainAt(time);
    water_ = waterStep(water_, rain_, dt);
}

}  // namespace rr
