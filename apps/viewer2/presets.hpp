#pragma once
// Weather and time-of-day presets for the picture (assets/presets/*.json, docs/visual_overhaul/PRESETS.md).
// They change how a race looks and nothing else. A race with weather of its own (--weather) drives the picture itself:
// see Renderer::Impl::followWeather.
#include <string>
#include <vector>

#include "raylib.h"

struct Preset {
    std::string name, title;
    std::vector<std::string> skies;  // the first one present in assets/sky is used
    float skyIntensity = 1.0f, exposure = 1.0f;
    // sun (or, at night, the floodlights' main direction)
    bool ownSun = false;             // sunColor times sunIntensity is the irradiance; otherwise the sky's own sun
    Vector3 sunColor{1, 1, 1};
    float sunIntensity = 1.0f;
    float sunElevation = -1.0f;      // degrees; < 0: the sky's own
    float sunAzimuth = 0;            // degrees from the middle of the sky picture
    bool hasAzimuth = false, sunDisc = true;
    float shadowDeepen = 0.5f;
    float fogDensity = 0.00022f, mist = 0;
    bool hasFogColor = false;        // (else the sky's own at the horizon, bluer as `tv` goes up)
    Vector3 fogColor{0, 0, 0};
    float neutral = 1, grade = 1, tv = 0, vignette = 0.12f, bloom = 0.15f, bloomThreshold = 1.0f;
    float saturation = 1, contrast = 0;
    float lensBlur = 8.0f, hazeBlur = 0.8f;  // px at 1080 lines
    float wetness = 0, dryLine = 0, puddles = 0, rain = 0, spray = 0;
    bool lamps = false;
    float floodKey = 0;              // how much of the sun above is really the floodlights: 0 dusk, 1 night
    Vector3 floodFill{0, 0, 0};      // light from all the masts together
    float lampPower = 0;             // the glints and halos of single lamps
    bool weather() const { return wetness > 0 || lamps; }
};

// All presets: the known ones in their usual order, then any others by name.
std::vector<Preset> loadPresets(const std::string& assetsDir);
// The preset assets/presets/tracks.json names for this track ("" if none), by file name or by the track's own name.
std::string trackPreset(const std::string& assetsDir, const std::string& trackName);
