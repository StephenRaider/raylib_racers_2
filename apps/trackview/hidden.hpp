#pragma once
// What the land hides from the road, worked out beforehand (rr_mobile --bake-hidden) for the one track of the phone game.
// For each stretch of 20 m, and each square of the country round it, the file holds a height: whatever stands in that
// square and is no higher cannot be seen from anywhere on that stretch. So it knows nothing of clusters, trees or levels
// of detail, and stays right when those change; only the land must be the one it was made for, which load() checks.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "raylib.h"

class HiddenMap {
public:
    static constexpr float kStretch = 20;   // m of track that share a set
    static constexpr float kEye = 3;        // m: side of the squares a camera's place is rounded to
    static constexpr float kEyeUp = 3.5f;   // m above the ground: cameras are lower, or everything is drawn
    static constexpr float kBeyond = 3;     // m a camera may be beyond the barriers
    static constexpr int kGrids = 2;        // the country near the track, and the far one round it
    struct Land {                           // what it is told of the scene
        float x0[kGrids], z0[kGrids], x1[kGrids], z1[kGrids];
        std::function<float(float, float)> ground;               // height of land or road
        std::function<int(float, float)> stretch;                // of the track, for a camera there; -1: too far off
        std::vector<int> stable;                                 // counts that change when the land is built differently (compared to 1%)
        // for baking: every triangle of the land that is drawn at any level of detail; which: near or far
        std::function<void(const std::function<void(int which, const Vector3*)>&)> triangles;
        // and those that lie on the ground (land, road, paint)
        std::function<void(const std::function<void(const Vector3*)>&)> flat;
        int stretches = 0;
    };
    bool load(const std::string& path, const Land& land, std::string* why);
    static bool bake(const std::string& path, const Land& land);
    void clear() { *this = HiddenMap{}; }
    bool ready() const { return stretches_ > 0; }

    // The stretch for a camera at p; -1: no set holds there. Then use(it) before hides().
    int stretchAt(Vector3 p, const Land& land) const;
    void use(int stretch);
    // A box nothing of which can be seen from the stretch in use. flat: what is in it lies on the ground.
    bool hides(Vector3 centre, Vector3 half, bool flat = false) const { return below(now_, centre, half, flat); }
    // The same for the stretches before and after it as well.
    bool hidesAround(Vector3 centre, Vector3 half) const { return below(around_, centre, half, false); }
    int count() const { return stretches_; }

private:
    struct Grid {
        float x0 = 0, z0 = 0, cell = 1;
        int nx = 0, nz = 0, from = 0;  // from: its first square in base_, top_ and now_
    } grid_[kGrids];
    std::vector<float> base_, top_;       // per square: heights count from here; the highest that lies on the ground
    int stretches_ = 0;
    std::vector<unsigned char> steps_;    // for each stretch and square, four bits (kSteps)
    std::vector<float> now_, around_;     // the heights for the stretch in use, and the lowest of those and its neighbours'
    bool below(const std::vector<float>& heights, Vector3 centre, Vector3 half, bool flat) const;
    int in_ = -1;
    static void layout(const Land& land, Grid* g, int* cells);
    static std::vector<float> print(const Land& land);  // heights of the land here and there
};
