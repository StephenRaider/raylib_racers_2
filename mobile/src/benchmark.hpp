#pragma once
// The benchmark: the test driver takes the car through the same piece of road in ten kinds of weather and light, while the
// frame rate and the phone's temperature are noted. The picture keeps its full size, so that runs can be compared.
#include <string>
#include <vector>

#include "drive.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "view.hpp"

// For tuning (--compare): laps at the same piece of road with one setting changed at a time, taking turns every few seconds, so
// that the phone's heat weighs on all of them alike. Uncapped; the log gets each one's mean.
class Compare {
public:
    void start(View* view, Drive* drive, const Settings& s);
    bool frame(UI& ui, float dt);  // false: done
    float seconds = 3;             // a turn
private:
    View* view_ = nullptr;
    Drive* drive_ = nullptr;
    Settings s_;
    int turn_ = -1;
    float t_ = 99;
    std::vector<std::vector<float>> ms_;
};

class Benchmark {
public:
    void start(const Settings& s, View* view, Drive* drive);
    // Draws one picture. False when it is over (the results have been closed).
    bool frame(UI& ui, float dt);
    bool shots = false;  // keeps a picture of every scene as shot_N.png in the app's own folder
    float seconds = 12;  // for each scene, the first two of them not counted
    int cars = 1;        // --cars: more of them drive in front, in the four scenes of kFew (a full grid's picture, not its physics)

private:
    struct Row { std::string name; float fps = 0, low = 0, temp = 0; int heat = -1; };
    void begin();        // the next scene
    int next(int scene) const;
    void finish();       // writes the results down
    void results(UI& ui);
    std::string resolution() const;
    std::string report() const;  // the results as a text to send

    std::string phone_;          // what it ran on
    std::string when_;
    float tempAtEnd_ = 0;

    View* view_ = nullptr;
    Drive* drive_ = nullptr;
    Settings s_;
    std::vector<Row> rows_;
    std::vector<float> ms_;
    int scene_ = 0;
    float t_ = 0, tempAtStart_ = 0;
    bool card_ = true, done_ = false, stopped_ = false;
};
