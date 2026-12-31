#pragma once
#include <string>

#include "assist.hpp"

struct Settings {
    int car = 1;                 // index into the 11 cars (0..10)
    int weather = 0, tod = 1;    // env.hpp
    int tyre = 2;                // RR_TIRE_SOFT 1, MEDIUM 2, HARD 3
    bool tyreWear = false;
    int power = 2;               // 0 60%, 1 80%, 2 100% engine power
    int quality = 1;             // 0 low, 1 medium, 2 high
    int control = 0;             // 0 steering wheel, 1 buttons
    float wheelLock = 0.5f;      // 0..1 -> wheel turns 120..360 degrees from the centre to full steering
    float wheelReturn = 0.6f;    // 0..1 how fast the wheel springs back when you let go
    float buttonSpeed = 0.5f;    // 0..1 how fast the steering moves while a button is held
    bool leftHanded = false;     // pedals on the left, wheel on the right
    bool floatingWheel = false;  // the wheel appears under your thumb
    int camera = 0;              // 0 dynamic follow, 1 follow, 2 t-cam, 3 nose
    int preset = 1;              // 0 rookie, 1 amateur, 2 pro, 3 expert, 4 custom
    AssistSettings assists;
};

void applyPreset(Settings& s, int preset);
const char* presetName(int p);
std::string settingsPath();
void saveSettings(const Settings& s);
void loadSettings(Settings& s);
