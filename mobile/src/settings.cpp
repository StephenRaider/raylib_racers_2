#include "settings.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "platform.hpp"

const char* aidsName(int p) {
    static const char* n[] = {"Rookie", "Amateur", "Pro", "Expert", "Custom"};
    return n[std::clamp(p, 0, 4)];
}

void applyPreset(Settings& s, int p) {
    AssistSettings& a = s.assists;
    switch (p) {
        case 0: a = {3, 3, 3, 3, 3, false, true, true, true}; break;
        case 1: a = {2, 2, 2, 2, 1, false, true, true, true}; break;
        case 2: a = {1, 1, 1, 1, 0, false, true, true, true}; break;
        case 3: a = {0, 0, 0, 0, 0, false, false, false, false}; break;
        default: break;
    }
    s.preset = p;
}

namespace {
struct Item { const char* key; int* i; bool* b; int lo, hi; };
// Every setting with its name in the file.
template <class F> void each(Settings& s, const F& f) {
    AssistSettings& a = s.assists;
    const Item all[] = {
        {"car", &s.car, nullptr, 0, 10}, {"weather", &s.weather, nullptr, 0, 5}, {"tod", &s.tod, nullptr, 0, 2},
        {"tyre", &s.tyre, nullptr, 1, 5}, {"tyreEffect", &s.tyreEffect, nullptr, 0, 3}, {"vibrate", &s.vibrate, nullptr, 0, 2}, {"power", &s.power, nullptr, 0, 2},
        {"quality", &s.quality, nullptr, 0, 2}, {"safe", nullptr, &s.safe, 0, 1}, {"size", &s.size, nullptr, 0, 3}, {"edges", &s.edges, nullptr, 0, 4}, {"motionBlur", nullptr, &s.motionBlur, 0, 1}, {"pace", &s.pace, nullptr, 0, 2}, {"hints", nullptr, &s.perfHint, 0, 1}, {"showFps", nullptr, &s.showFps, 0, 1}, {"volume", &s.volume, nullptr, 0, 4},
        {"control", &s.control, nullptr, 0, 1}, {"wheelTurn", &s.wheelTurn, nullptr, 0, 4}, {"wheelBack", &s.wheelReturn, nullptr, 0, 4},
        {"wheelSize", &s.wheelSize, nullptr, 0, 4}, {"linearity", &s.linearity, nullptr, 0, 4}, {"arrowSpeed", &s.arrowSpeed, nullptr, 0, 4},
        {"mirrored", nullptr, &s.mirrored, 0, 1}, {"underThumb", nullptr, &s.underThumb, 0, 1}, {"slider", nullptr, &s.slider, 0, 1},
        {"camera", &s.camera, nullptr, 0, 3}, {"preset", &s.preset, nullptr, 0, 4}, {"abs", &a.abs, nullptr, 0, 3},
        {"tc", &a.tc, nullptr, 0, 3}, {"stability", &a.stability, nullptr, 0, 3}, {"handling", &a.steering, nullptr, 0, 3},
        {"autoBrake", &a.autoBrake, nullptr, 0, 3}, {"autoThrottle", nullptr, &a.autoThrottle, 0, 1}, {"line", nullptr, &a.line, 0, 1},
        {"autoDrs", nullptr, &a.autoDrs, 0, 1}, {"autoBoost", nullptr, &a.autoBoost, 0, 1}};
    for (const Item& it : all) f(it);
}
std::string path() { return std::string(rrDataDir()) + "/settings2.txt"; }
}  // namespace

void saveSettings(const Settings& s) {
    FILE* f = std::fopen(path().c_str(), "w");
    if (!f) return;
    Settings c = s;
    each(c, [&](const Item& it) { std::fprintf(f, "%s %d\n", it.key, it.i ? *it.i : (int)*it.b); });
    std::fclose(f);
}

void loadSettings(Settings& s) {
    FILE* f = std::fopen(path().c_str(), "r");
    if (!f) return;
    char key[64];
    int v;
    while (std::fscanf(f, "%63s %d", key, &v) == 2)
        each(s, [&](const Item& it) {
            if (std::strcmp(it.key, key)) return;
            v = std::clamp(v, it.lo, it.hi);
            if (it.i) *it.i = v;
            else *it.b = v != 0;
        });
    std::fclose(f);
    if (s.preset < 4) applyPreset(s, s.preset);  // (a preset may have got new parts since it was saved)
}
