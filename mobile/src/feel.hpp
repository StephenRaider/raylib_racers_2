#pragma once
// Everything that makes one car feel unlike another, in one place: what the phone game changes in RR2's car (specs/*.json), the
// arcade layer over its physics, and its tyres. Another year is another entry in feel.cpp.
#include <string>

#include "car.hpp"

// One compound. Temperatures in degrees C.
struct TyreData {
    float laps;           // how long it lasts, laps of the Ardennes Ring driven cleanly
    float lo, hi;         // where it grips best
    float warm;           // s: how slowly it comes up to temperature
    float dryHeat;        // degrees more on a dry road (wets and intermediates, which have no business there)
    float wetHeat;        // degrees more on a wet one (below 0: slicks, which the water cools)
};

struct TyreFeel {
    TyreData tyre[6];     // 1 soft, 2 medium, 3 hard, 4 intermediate, 5 wet
    float hotLoss = 0.15f, coldLoss = 0.15f;      // the most grip lost by temperature
    float hotSpan = 28, coldSpan = 32;            // degrees beyond the window until all of that is lost
    float fadeLoss = 0.05f, lifeLoss = 0.12f, goneLoss = 0.20f;  // grip lost at 60% of its life, at its end, and from 1.25 lives on
    float cool = 10;      // s: an overheated tyre that is no longer sliding comes back
    float slideHeat = 15; // degrees a second while sliding hard at speed
    float slideWear = 2.2f, hotWear = 0.8f;       // how much faster it wears sliding hard, and overheated
};

struct CarFeel {
    const char* name;
    int year;
    // ---- RR2's car, changed
    float tireMu, tireB, tireC;     // grip; how soon it comes with the slip angle; how little is lost beyond the peak
    float frontGrip, rearGrip;      // a little more at the rear: too fast pushes wide
    float downforceCoeff, downforceFront;
    float aeroYawLoss, loadDrop;    // downforce kept in a slide; the share of RR2's loss of grip under load
    float maxBrakeForce, brakeFront;
    float steerRate;                // rad/s at the road wheels
    // ---- steering: how far past the grip's own angle the wheel's full turn goes at each level of the handling aid (0 off), rad
    float slipRoom[4];
    // ---- the arcade layer: with every aid off too, the same for the front as the driver feels it
    float turnIn;                   // 1/s: how hard the car is drawn to the turning the steering asks for
    float settle;                   // 1/s: turning more than the tyres can hold dies out
    float slideRate, backRate;      // rad/s: the fastest a slide grows, and the fastest it swings back
    float slideGrip;                // 1/s: how firmly those two are kept
    float trailTurn;                // light braking turns the car in by so much more
    TyreFeel tyres;

    void apply(rr::CarParams& p) const;
};
const CarFeel& carFeel(int year);   // the nearest there is

// The steering while an arrow is held: target -1, 0 or 1, rate 1/s. It bites at once and then goes on more slowly; letting go and
// changing sides is quicker still. The same at every frame rate.
float arrowSteer(float now, float target, float rate, float speed, float dt);
