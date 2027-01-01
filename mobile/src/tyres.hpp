#pragma once
// The four tyres' heat and wear, and what both do to their grip. Made to be noticed rather than to be exact: RR2's own tyre model
// is not used for this (the physics is given a fresh, warm tyre and this grip on top of it).
#include "conditions.hpp"
#include "feel.hpp"

class Tyres {
public:
    // effect: 0 none (always warm and new), 1 light, 2 normal, 3 full
    void setup(const TyreFeel& feel, int tyre, int weather, int tod, int effect);
    void fresh();       // four new ones, as cold as they come to the grid
    void warm();        // in their window, the wear as it is
    // use: how much of each axle's grip is asked for (1 = all of it); load: N on each tyre; lock: 0..1, a front tyre that stands still
    void step(const float use[2], const float load[4], float speed, float lock, bool road, float dt);

    float grip(int w) const { return grip_[w]; }          // 1 = new and warm
    float axle(int a) const { return 0.5f * (grip_[2 * a] + grip_[2 * a + 1]); }
    float temp[4] = {}, wear[4] = {};                     // degrees C; 0 new, 1 at the end of its life, 1.25 at the most
    float heat(int w) const;                              // -1 as cold as can be felt .. 0 right .. 1 as hot
    float worn() const;                                   // the most worn of the four
    const TyreData& data() const { return feel_->tyre[tyre_]; }
    float wornLoss(float wear) const, heatLoss(float temp) const;  // the share of its grip lost

private:
    void feelGrip();
    const TyreFeel* feel_ = nullptr;
    int tyre_ = 2, effect_ = 2;
    float env_ = 0, act_[4] = {}, grip_[4] = {1, 1, 1, 1};
    float wearK_ = 1;
};
