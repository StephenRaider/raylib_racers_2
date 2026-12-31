/* Rain (ABI 15) for the example robots: what the grip will be on each tyre as the water changes.
 *
 *  - rr_water_grip(): new-tyre grip of a compound in that much water (RR_WATER_GRIP);
 *  - rr_water_ahead(): the water some seconds from now if the rain goes on as it is. Nobody tells a robot
 *    what the sky will do next;
 *  - rr_best_tire(): the compound with the most grip in that much water. */
#ifndef RR_WEATHER_H
#define RR_WEATHER_H
#include <math.h>

#include "rr/robot_api.h"

static inline float rr_water_grip(int compound, float water) {
    static const float depth[4] = RR_WATER_DEPTHS;
    static const float grip[RR_NUM_TIRES][4] = RR_WATER_GRIP;
    const float* g = grip[compound > 0 && compound < RR_NUM_TIRES ? compound : RR_TIRE_MEDIUM];
    int i = 0;
    if (water <= 0.0f) return g[0];
    if (water >= depth[3]) return g[3];
    while (water > depth[i + 1]) ++i;
    return g[i] + (g[i + 1] - g[i]) * (water - depth[i]) / (depth[i + 1] - depth[i]);
}

static inline float rr_water_ahead(float water, float rain, float seconds) {
    const float held = rain > 0.0f ? RR_WATER_FULL * powf(rain, RR_WATER_RAIN_POWER) : 0.0f;
    if (water < held) return held + (water - held) * expf(-seconds / RR_WATER_RISE_TIME);
    {
        /* running off and drying at once: d' = -(d - held) / T - r */
        const float base = held - RR_WATER_DRY_RATE * RR_WATER_DRAIN_TIME;
        const float w = base + (water - base) * expf(-seconds / RR_WATER_DRAIN_TIME);
        return w > held ? w : held;
    }
}

/* slicks 0: only the wet weather tyres are looked at */
static inline int rr_best_tire(float water, int slicks) {
    int best = RR_TIRE_INTER, c;
    for (c = slicks ? RR_TIRE_SOFT : RR_TIRE_INTER; c < RR_NUM_TIRES; ++c)
        if (rr_water_grip(c, water) > rr_water_grip(best, water)) best = c;
    return best;
}

#endif
