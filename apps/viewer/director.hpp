#pragma once
// The TV director (camera F9): watches the race and cuts to whatever is worth
// seeing: incidents, imminent overtakes, packs, battles and pit stops, with the leader
// when nothing is happening. It picks a car and a shot; the renderer films it.
#include <string>
#include <vector>

#include "race.hpp"
#include "renderer.hpp"

class Director {
public:
    void reset();
    // Call every frame with the frame time (real seconds).
    void update(const rr::Race& race, float dt);
    int focus() const { return focus_; }
    CamMode shot() const { return shot_; }
    // How long the trackside angle on air has been on (s), when the renderer knows: no cut away from one just taken.
    void angleHeld(float seconds) { angle_ = seconds; }
    const std::string& caption() const { return caption_; }

private:
    struct Story {
        int kind = 0;       // see the enum in director.cpp
        int car = -1;       // the car to film
        int other = -1;     // the car it is fighting with, if any
        float score = 0;
        std::string caption;
    };
    std::vector<Story> stories(const rr::Race& race);
    void cut(const Story& s, bool fromAbove = false);
    void turnTo(const Story& s);
    bool inPicture(const rr::Race& race, const Story& s) const;

    int focus_ = -1;
    CamMode shot_ = CAM_TV;
    std::string caption_;
    Story current_;
    float held_ = 0;        // s on the current story
    float shotHeld_ = 0;    // s on the current shot
    float over_ = 0;        // s since there was last something to the story
    float scan_ = 0;        // s until the next look round
    float tvRun_ = 0;       // s on the trackside cameras since the last other angle
    float angle_ = 99.0f;   // s, see angleHeld()
    float ledAt_ = 0;       // race time the leader was last on air
    bool opened_ = false;   // the opening lap has had its helicopter shot
    std::vector<float> aired_;         // race time each car was last the one filmed
    int aux_ = 0;           // helicopter and onboard shots taken, to vary them
    // what the cars were doing at the last look
    std::vector<int> collisions_, pit_;
    std::vector<bool> dnf_;
    std::vector<float> interval_;      // s to the car ahead
    std::vector<float> incidentUntil_; // race time an incident stays news
    std::vector<std::string> incident_;
    double lastTime_ = -1;
};
