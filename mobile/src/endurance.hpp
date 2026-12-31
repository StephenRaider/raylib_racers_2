#pragma once
// The long run (--endurance MINUTES): the test driver goes round in the clear, in rain and at night by turns, with the governor
// and the frame rate as in play, while every half minute one line about speed, picture and heat goes to the log and to
// endurance.txt. (The benchmark is the other thing: full picture size, uncapped, for comparing builds.)
#include <string>
#include <vector>

#include "drive.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "view.hpp"

class Endurance {
public:
    void start(View* view, Drive* drive, const Settings& s, float minutes);
    bool frame(UI& ui, float dt, float real);  // dt: the game's step, real: what the clock says. False: over

private:
    struct Part {
        std::vector<float> ms;
        float smallest = 1, largest = 0;  // the picture
    };
    void nextScene();
    void line();      // the last half minute
    void summary();
    void say(const char* text);

    View* view_ = nullptr;
    Drive* drive_ = nullptr;
    Settings s_;
    int scene_ = -1;
    float seconds_ = 0, t_ = 0, inScene_ = 0, tempAtStart_ = 0, hottest_ = 0, worstHeadroom_ = -1;
    int worstStatus_ = -1;
    Part now_, scenes_[3];
    struct Half { float t, fps; };
    std::vector<Half> lines_;
    int skip_ = 0;
};
