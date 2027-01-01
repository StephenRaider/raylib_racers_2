#pragma once
// RR2's own renderer (apps/viewer2) showing the one car of a practice session, with a budget a phone can pay.
#include <string>
#include <vector>

#include "conditions.hpp"
#include "governor.hpp"
#include "race.hpp"
#include "renderer2.hpp"
#include "race_audio.hpp"
#include "settings.hpp"

constexpr const char* kSeries = "Formula Apex";  // the racing series' name, wherever the game says it

struct CarInfo {
    std::string team;
    int number = 0;  // as painted on the car
    Color colour{200, 200, 200, 255};
};

class View {
public:
    bool init(const rr::Track& track, const rr::CarParams& car, const std::string& assets, const std::string& ownAssets, int quality, std::string* err);
    void shutdown();
    const std::vector<CarInfo>& cars() const { return cars_; }

    void setQuality(int quality);              // before init(); from then on it only refreshes, and a new level waits for a restart
    void setCar(int i);                        // 0..10
    void setTyre(int tyre) { race.carsForReplay()[0].state.compound = tyre; }  // what the car in the menus stands on
    void quiet() { audio.update(race, r.camera, 0, false, 1 / 60.0f); }        // (the sound goes on with what it was last told)
    bool startedSafe() const { return startedSafe_; }
    int startedAs() const { return started_; } // the quality level it was started with: shadows and edges keep to that
    void setConditions(int weather, int tod);  // leaves the studio
    void studio(float dt);                     // the menus' picture: the car turning in a dark room
    void frame();                              // the track, from r.camera
    void setPicture(int size, bool blur);      // size: 0 by the frame rate, 1..3 always sharp, balanced, fast
    void setPace(int pace);                    // Governor::Pace
    void adapt(float dt);                      // while driving: what the governor makes of this frame's time, s
    void setEdges(int edges);                 // edge smoothing: 0 as the graphics level says, 1 none, 2 quick, 3 fine, 4 multisampling
    void setLevel(int level) { governor_.put(level), setQuality(quality_); }  // for tests: Governor::look()
    int rate() const { return governor_.rate(); }  // the frames a second to aim at
    const Governor& governor() const { return governor_; }
    float headroom() const { return headroom_; }   // as last asked (below 0: unknown)
    const Renderer::Budget& plain() const { return plain_; }  // what the quality level asks for
    void fullPicture() { governor_.full(), setQuality(quality_); }  // undoes adapt()
    float scale() const { return r.budget.scale; }

    Renderer r;
    rr::Race race;
    RaceAudio audio;

private:
    std::string assets_, own_;
    Renderer::Budget plain_;
    int size_ = 0;
    bool blur_ = true;
    std::vector<CarInfo> cars_;
    int started_ = -1;
    bool startedSafe_ = false;
    int edges_ = 0, quality_ = 1, car_ = -1, weather_ = -1, tod_ = -1;
    bool inStudio_ = false;
    std::vector<Preset> base_;                 // as loaded, before any mixing
    float angle_ = 0.55f;
    Governor governor_;
    int pace_ = 0, governed_ = -1;             // governed_: the conditions it was started for
    float headroom_ = -1, heatIn_ = 3, wait40_ = 0, reach_ = 1;
    bool no40_ = false;  // asked for 40, the screen stayed at 60 Hz
};
// For the benchmark: changes one value of a quality level before the view is made ("scale", "msaa", "reach" ...).
void tuneTier(int quality, const std::string& what, float v);
