#include "env.hpp"

#include <cmath>

const char* weatherName(int w) {
    static const char* n[] = {"Clear", "Overcast", "Light rain", "Heavy rain"};
    return n[w < 0 ? 0 : w >= W_COUNT ? W_COUNT - 1 : w];
}
const char* timeName(int t) {
    static const char* n[] = {"Morning", "Noon", "Sunset", "Night"};
    return n[t < 0 ? 0 : t >= T_COUNT ? T_COUNT - 1 : t];
}

namespace {
Vector3 v3(float x, float y, float z) { return {x, y, z}; }
Vector3 mix(Vector3 a, Vector3 b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }
Vector3 mul(Vector3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
Color mixC(Color a, Color b, float t) {
    return {(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
            (unsigned char)(a.b + (b.b - a.b) * t), 255};
}
Color gray(Color c, float t, float level) {  // desaturate towards a grey of `level`
    const float l = (c.r + c.g + c.b) / 3.0f * level;
    return mixC(c, {(unsigned char)l, (unsigned char)l, (unsigned char)l, 255}, t);
}
}  // namespace

EnvLook makeEnv(int weather, int tod) {
    EnvLook e{};
    // Time of day: sun elevation and azimuth, colours of a clear sky.
    float elev = 50, azim = 140;
    Vector3 sunCol{1, 0.96, 0.88};
    Color top{70, 130, 220, 255}, hor{170, 205, 240, 255};
    Vector3 skyA{0.52f, 0.58f, 0.70f}, gndA{0.28f, 0.26f, 0.22f};
    switch (tod) {
        case T_MORNING:
            elev = 18; azim = 100; sunCol = v3(1.0f, 0.82f, 0.62f);
            top = {88, 128, 196, 255}; hor = {236, 196, 160, 255};
            skyA = v3(0.46f, 0.48f, 0.58f); gndA = v3(0.26f, 0.22f, 0.18f);
            e.sunGlow = 1.0f; break;
        case T_NOON:
            elev = 62; azim = 170; e.sunGlow = 0.5f; break;
        case T_SUNSET:
            elev = 7; azim = 255; sunCol = v3(1.0f, 0.55f, 0.28f);
            top = {58, 70, 140, 255}; hor = {250, 150, 90, 255};
            skyA = v3(0.42f, 0.36f, 0.44f); gndA = v3(0.24f, 0.17f, 0.14f);
            e.sunGlow = 1.3f; break;
        case T_NIGHT:
            elev = 35; azim = 200; sunCol = v3(0.10f, 0.14f, 0.26f);
            top = {6, 10, 26, 255}; hor = {20, 28, 52, 255};
            skyA = v3(0.12f, 0.15f, 0.26f); gndA = v3(0.05f, 0.055f, 0.08f);
            e.sunGlow = 0.0f; e.night = 1; break;
    }
    const float er = elev * 3.14159265f / 180, ar = azim * 3.14159265f / 180;
    e.sunDir = v3(std::cos(er) * std::sin(ar), std::sin(er), -std::cos(er) * std::cos(ar));
    e.sunColor = sunCol;
    e.skyAmbient = skyA; e.groundAmbient = gndA;
    e.skyTop = top; e.skyHorizon = hor;
    e.fogStart = 250; e.fogEnd = 1900; e.grip = 1; e.exposure = 1;

    // Weather: clouds take the colour and the sun, rain adds wet, fog and less grip.
    float cloud = 0, wet = 0, rain = 0;
    switch (weather) {
        case W_CLEAR: break;
        case W_OVERCAST: cloud = 0.8f; break;
        case W_LIGHT_RAIN: cloud = 0.92f; wet = 0.6f; rain = 0.4f; e.grip = 0.86f; break;
        case W_HEAVY_RAIN: cloud = 1.0f; wet = 1.0f; rain = 1.0f; e.grip = 0.74f; break;
    }
    const float dark = (tod == T_NIGHT) ? 1.0f : 0.78f;
    e.cloud = cloud; e.wet = wet; e.rain = rain;
    e.sunColor = mul(e.sunColor, 1.0f - 0.82f * cloud);
    e.skyAmbient = mix(e.skyAmbient, mul({0.55f, 0.58f, 0.62f}, tod == T_NIGHT ? 0.18f : tod == T_SUNSET ? 0.55f : 1.0f), cloud * 0.7f);
    e.skyTop = gray(e.skyTop, cloud, tod == T_NIGHT ? 1.0f : 0.95f * dark + 0.2f);
    e.skyHorizon = gray(e.skyHorizon, cloud, tod == T_NIGHT ? 1.0f : 1.0f);
    if (tod != T_NIGHT) {
        e.skyTop = mixC(e.skyTop, {120, 128, 138, 255}, cloud * 0.5f);
        e.skyHorizon = mixC(e.skyHorizon, {170, 176, 184, 255}, cloud * 0.5f);
    }
    e.sunGlow *= 1.0f - cloud;
    e.fog = mixC(e.skyHorizon, e.skyTop, 0.25f);
    e.fogEnd = 1900 - 1150 * rain - 250 * cloud;
    e.fogStart = 250 - 150 * rain;
    if (tod == T_NIGHT) { e.fogEnd *= 0.8f; }
    return e;
}
