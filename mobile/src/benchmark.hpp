#pragma once
// The benchmark: the test driver takes the car through the same piece of road in ten kinds of weather and light, while the
// frame rate and the phone's temperature are noted. The picture keeps its full size, so that runs can be compared.
#include <string>
#include <vector>

#include "drive.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "view.hpp"

class Benchmark {
public:
    void start(const Settings& s, View* view, Drive* drive);
    // Draws one picture. False when it is over (the results have been closed).
    bool frame(UI& ui, float dt);
    float seconds = 12;  // for each scene, the first two of them not counted

private:
    struct Row { std::string name; float fps = 0, low = 0, temp = 0; int heat = -1; };
    void begin();        // the next scene
    void finish();       // writes the results down
    void results(UI& ui);

    View* view_ = nullptr;
    Drive* drive_ = nullptr;
    Settings s_;
    std::vector<Row> rows_;
    std::vector<float> ms_;
    int scene_ = 0;
    float t_ = 0, tempAtStart_ = 0;
    bool card_ = true, done_ = false, stopped_ = false;
};
