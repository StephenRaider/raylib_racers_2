#pragma once
#include <string>

#include "assist.hpp"

struct Settings {
    int car = 7;                 // index into the 11 cars (0..10)
    int weather = 1, tod = 0;    // conditions.hpp
    int tyre = 2;                // soft 1, medium 2, hard 3, intermediate 4, wet 5
    int tyreEffect = 2;          // what heat and wear do to the tyres: 0 nothing, 1 light, 2 normal, 3 full
    int vibrate = 1;             // the phone shakes with a locked wheel, ABS, the grass and the kerbs; 2: not with the kerbs; 0 never
    int power = 2;               // 0 60%, 1 80%, 2 100% engine power
    int quality = 1;             // 0 low, 1 medium, 2 high
    bool safe = false;           // plain graphics for a phone that shows a broken picture (gfx::gSafe)
    int size = 0;                // the picture: 0 by the frame rate, 1 sharp, 2 balanced, 3 fast
    int edges = 0;               // edge smoothing: 0 as the graphics level has it, 1 none, 2 quick, 3 fine, 4 multisampling
    bool motionBlur = true;
    int pace = 0;                // frames a second: 0 up to 60, 1 always even, 2 an even 30 (Governor::Pace)
    bool perfHint = true;        // tell Android the main thread's work time (not in the menu: --hint 0 turns it off)
    bool showFps = false;
    int volume = 3;              // 0..4
    int control = 0;             // 0 wheel touch, 1 arrow touch
    // each 0..4, 2 is the middle
    int wheelTurn = 2;           // how far the wheel turns from the centre to full lock: 70..190 degrees
    int wheelReturn = 3;         // how fast the wheel springs back when let go
    int wheelSize = 2;
    int linearity = 2;           // 0: the wheel's angle as it is .. 4: much gentler about the centre
    int arrowSpeed = 2;          // how fast the steering moves while an arrow is held
    bool mirrored = false;       // pedals on the left, wheel on the right
    bool underThumb = false;     // the wheel comes to where the thumb lands
    bool slider = false;         // the pedals go by how far up they are pressed
    int camera = 0;              // 0 dynamic follow, 1 follow, 2 T-cam, 3 nose
    int preset = 1;              // 0 rookie, 1 amateur, 2 pro, 3 expert, 4 custom
    AssistSettings assists;
};

void applyPreset(Settings& s, int preset);
const char* aidsName(int p);
void saveSettings(const Settings& s);
void loadSettings(Settings& s);
