#include "conditions.hpp"

#include <algorithm>

float tyreGrip(int tyre, int weather) {
    //                       clear  cloudy overc. damp   rain   heavy
    static const float g[6][W_COUNT] = {{0},
                                        {1.015f, 1.015f, 1.01f, 0.83f, 0.615f, 0.495f},   // soft
                                        {1.00f, 1.00f, 1.00f, 0.82f, 0.61f, 0.49f},   // medium
                                        {0.985f, 0.985f, 0.98f, 0.80f, 0.595f, 0.475f}, // hard
                                        {0.90f, 0.90f, 0.91f, 0.90f, 0.79f, 0.68f},   // intermediate
                                        {0.83f, 0.83f, 0.84f, 0.85f, 0.80f, 0.74f}};  // wet
    return g[std::clamp(tyre, 1, 5)][std::clamp(weather, 0, W_COUNT - 1)];
}
