#pragma once
// Weather, time of day and tyre choices, and the look and grip that come with them.
#include "raylib.h"

enum Weather { W_CLEAR, W_OVERCAST, W_LIGHT_RAIN, W_HEAVY_RAIN, W_COUNT };
enum TimeOfDay { T_MORNING, T_NOON, T_SUNSET, T_NIGHT, T_COUNT };

const char* weatherName(int w);
const char* timeName(int t);

struct EnvLook {
    Vector3 sunDir;        // towards the sun (or the moon at night), world frame
    Vector3 sunColor;      // light colour x strength
    Vector3 skyAmbient;    // ambient light from above
    Vector3 groundAmbient; // ambient light from below
    Color skyTop, skyHorizon, fog;
    float fogStart, fogEnd;
    float wet;      // 0 dry .. 1 soaked: darker, shinier road
    float rain;     // 0 .. 1 drops in the air
    float grip;     // multiplier on the tarmac's grip
    float night;    // 0 day .. 1 night: headlights on
    float exposure;
    float sunGlow;  // how bright the sun's halo is in the sky
    float cloud;    // 0 clear .. 1 overcast: the sky loses its blue
};

EnvLook makeEnv(int weather, int timeOfDay);
