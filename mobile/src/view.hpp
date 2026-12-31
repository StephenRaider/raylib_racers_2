#pragma once
// RR2's own renderer (apps/viewer2) showing the one car of a practice session, with a budget a phone can pay.
#include <string>
#include <vector>

#include "race.hpp"
#include "renderer2.hpp"
#include "race_audio.hpp"
#include "settings.hpp"

struct CarInfo {
    std::string team;
    Color colour{200, 200, 200, 255};
};

// The weathers and times of day of the menus, and how much grip a tyre has in each.
enum Weather { W_CLEAR, W_CLOUDY, W_OVERCAST, W_DAMP, W_RAIN, W_HEAVY, W_COUNT };
enum TimeOfDay { T_DAY, T_DUSK, T_NIGHT, T_COUNT };
enum Tyre { TY_SOFT = 1, TY_MEDIUM, TY_HARD, TY_INTER, TY_WET };
float tyreGrip(int tyre, int weather);  // 1 = a medium slick on a dry road

class View {
public:
    bool init(const rr::Track& track, const rr::CarParams& car, const std::string& assets, const std::string& ownAssets, int quality, std::string* err);
    void shutdown();
    const std::vector<CarInfo>& cars() const { return cars_; }

    void setQuality(int quality);              // the parts that can change while running
    void setCar(int i);                        // 0..10
    void setConditions(int weather, int tod);  // leaves the studio
    void studio(float dt);                     // the menus' picture: the car turning in a dark room
    void frame();                              // the track, from r.camera
    void setPicture(int size, bool blur);      // size: 0 by the frame rate, 1..3 always sharp, balanced, fast
    void adapt(float dt);                      // steps the picture's size to hold the frame rate
    const Renderer::Budget& plain() const { return plain_; }  // what the quality level asks for
    void fullPicture() { step_ = floorStep_ = 0, slow_ = good_ = 0, avg_ = 1 / 60.0f, setQuality(quality_); }  // undoes adapt()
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
    int quality_ = 1, car_ = -1, weather_ = -1, tod_ = -1;
    bool inStudio_ = false;
    std::vector<Preset> base_;                 // as loaded, before any mixing
    float angle_ = 0.55f;
    float slow_ = 0, good_ = 0, avg_ = 1 / 60.0f;
    int step_ = 0, floorStep_ = 0;
};
// For the benchmark: changes one value of a quality level before the view is made ("scale", "msaa", "reach" ...).
void tuneTier(int quality, const std::string& what, float v);
