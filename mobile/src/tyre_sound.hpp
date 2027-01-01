#pragma once
// The sound of the player's tyres: a scrub as they near their limit, a squeal past it, a growl from a locked wheel and a howl
// from spinning ones, and the rattle of the kerbs. All of it oscillators and noise, like RR2's other sounds (grass, gravel and
// the kerbs' deep hum, which a phone's small speaker can't play, are in apps/viewer/surface_sound). And what the phone's motor does with the same events.
#include <atomic>

class CarSim;

struct TyreVoice {
    float scrub = 0, squeal = 0, lock = 0, spin = 0;  // 0..1 each
    float speed = 0;                                  // m/s
    float wet = 0;                                    // 1: water takes the squeal away and leaves a hiss
    float kerb = 0;                                   // how much of the car is on the kerbs
};
TyreVoice tyreVoice(const CarSim& sim);  // cold and worn tyres are heard sooner

class TyreSound {
public:
    void init();       // after InitAudioDevice; without a device it does nothing
    void shutdown();
    void update(const TyreVoice& v, float master);  // once a frame; it falls silent by itself when that stops
    void render(float* out, int frames);            // interleaved stereo, 44100 a second

private:
    std::atomic<float> want_[8] = {};
    std::atomic<int> left_{0};   // samples until it gives up waiting for update()
    float now_[8] = {};
    float ph_[3] = {}, band1_ = 0, smooth_ = 0, band2_ = 0, lp_ = 0, drift_ = 0, growl_ = 0;
    float stripe_ = 0, knock_ = 0, hit_ = 1, body_[2][2] = {};  // the kerbs: where between two stripes, the knock, what it rings in
    unsigned rng_ = 77777u;
    bool on_ = false;
};

// One push of the phone's motor.
struct Pulse { int ms = 0, strength = 0; };  // strength 1..255; 0 ms: none
class Haptics {
public:
    void reset() { *this = Haptics(); }
    // What to start now, if anything: never before the last one has ended, so at most some 12 a second.
    Pulse next(const CarSim& sim, float dt, bool kerbs);  // kerbs: these too

private:
    float wait_ = 0;
    int beat_ = 0;
};
