#include "settings.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "raylib.h"
#include "platform.hpp"

const char* presetName(int p) {
    static const char* n[] = {"Rookie", "Amateur", "Pro", "Expert", "Custom"};
    return n[p < 0 ? 0 : p > 4 ? 4 : p];
}

void applyPreset(Settings& s, int p) {
    AssistSettings& a = s.assists;
    switch (p) {
        case 0: a = {3, 3, 3, 3, 3, true, true}; break;
        case 1: a = {2, 2, 2, 2, 1, false, true}; break;
        case 2: a = {1, 1, 1, 1, 0, false, true}; break;
        case 3: a = {0, 0, 0, 0, 0, false, false}; break;
        default: break;
    }
    s.preset = p;
}

std::string settingsPath() {
return std::string(rrDataDir()) + "/rr_mobile_settings.txt";
}

void saveSettings(const Settings& s) {
    FILE* f = std::fopen(settingsPath().c_str(), "w");
    if (!f) return;
    std::fprintf(f, "car %d\nweather %d\ntod %d\ntyre %d\ntyreWear %d\npower %d\nquality %d\ncontrol %d\n", s.car, s.weather, s.tod,
                 s.tyre, s.tyreWear, s.power, s.quality, s.control);
    std::fprintf(f, "wheelLock %.3f\nwheelReturn %.3f\nbuttonSpeed %.3f\nleftHanded %d\nfloatingWheel %d\ncamera %d\npreset %d\n",
                 s.wheelLock, s.wheelReturn, s.buttonSpeed, s.leftHanded, s.floatingWheel, s.camera, s.preset);
    const AssistSettings& a = s.assists;
    std::fprintf(f, "abs %d\ntc %d\nstability %d\nsteering %d\nautoBrake %d\nautoThrottle %d\nline %d\n", a.abs, a.tc, a.stability,
                 a.steering, a.autoBrake, a.autoThrottle, a.line);
    std::fclose(f);
}

void loadSettings(Settings& s) {
    FILE* f = std::fopen(settingsPath().c_str(), "r");
    if (!f) return;
    char key[64];
    float v;
    while (std::fscanf(f, "%63s %f", key, &v) == 2) {
        const int i = (int)v;
        AssistSettings& a = s.assists;
        if (!std::strcmp(key, "car")) s.car = i;
        else if (!std::strcmp(key, "weather")) s.weather = i;
        else if (!std::strcmp(key, "tod")) s.tod = i;
        else if (!std::strcmp(key, "tyre")) s.tyre = i;
        else if (!std::strcmp(key, "tyreWear")) s.tyreWear = i != 0;
        else if (!std::strcmp(key, "power")) s.power = i;
        else if (!std::strcmp(key, "quality")) s.quality = i;
        else if (!std::strcmp(key, "control")) s.control = i;
        else if (!std::strcmp(key, "wheelLock")) s.wheelLock = v;
        else if (!std::strcmp(key, "wheelReturn")) s.wheelReturn = v;
        else if (!std::strcmp(key, "buttonSpeed")) s.buttonSpeed = v;
        else if (!std::strcmp(key, "leftHanded")) s.leftHanded = i != 0;
        else if (!std::strcmp(key, "floatingWheel")) s.floatingWheel = i != 0;
        else if (!std::strcmp(key, "camera")) s.camera = i;
        else if (!std::strcmp(key, "preset")) s.preset = i;
        else if (!std::strcmp(key, "abs")) a.abs = i;
        else if (!std::strcmp(key, "tc")) a.tc = i;
        else if (!std::strcmp(key, "stability")) a.stability = i;
        else if (!std::strcmp(key, "steering")) a.steering = i;
        else if (!std::strcmp(key, "autoBrake")) a.autoBrake = i;
        else if (!std::strcmp(key, "autoThrottle")) a.autoThrottle = i != 0;
        else if (!std::strcmp(key, "line")) a.line = i != 0;
    }
    std::fclose(f);
    auto cl = [](int& x, int lo, int hi) { x = x < lo ? lo : x > hi ? hi : x; };
    cl(s.car, 0, 10); cl(s.weather, 0, 3); cl(s.tod, 0, 3); cl(s.tyre, 1, 3); cl(s.power, 0, 2); cl(s.quality, 0, 2);
    cl(s.control, 0, 1); cl(s.camera, 0, 3); cl(s.preset, 0, 4);
    cl(s.assists.abs, 0, 3); cl(s.assists.tc, 0, 3); cl(s.assists.stability, 0, 3); cl(s.assists.steering, 0, 3);
    cl(s.assists.autoBrake, 0, 3);
}
