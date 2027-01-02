#pragma once
// Finding out what costs what. Lab runs a list of tests (assets/lab/*.txt, or a file put on the phone) on pictures that stand still:
// the car is driven to a spot, everything stops, and the same picture is drawn again and again with one thing changed at a time,
// by turns. Profiler is the same switches by hand, over the game, with the figures beside them.
#include <map>
#include <string>
#include <vector>

#include "drive.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "view.hpp"

// Sets one thing of the picture ("msaa=1", "hide=trees", "shader=NO_FOG"): see README.md. False: there is no such thing.
bool labSet(Renderer::Budget& b, const std::string& key, const std::string& value, bool* display = nullptr);
void labSetAll(Renderer::Budget& b, const std::string& changes, bool* display = nullptr);  // (spaces between them)

// What a row of frames took.
struct Timed {
    std::vector<float> ms;
    double cpu = 0, all = 0, hand = 0;  // ms, added up: the main thread's work, the whole program's, until the frame was handed over
    void clear() { *this = Timed(); }
    float mean() const, at(float share) const;  // at(0.5): the median
};

void putCarsAhead(View& view, float gap);  // the race's other cars in two files in front of the driven one (no drivers, no physics)

class Lab {
public:
    // name: a file of the lab folder without .txt. False: there is none, or it cannot be read.
    bool start(View* view, Drive* drive, const Settings& s, const std::string& name);
    bool frame(UI& ui);  // false: done
private:
    struct Test { std::string name, changes; };
    struct Place { std::string name; std::map<std::string, std::string> at; std::vector<Test> tests; };
    void go();           // to the next place
    void begin();        // the next turn
    void note();         // writes the turn down
    void picture(const std::string& name);
    View* view_ = nullptr;
    Drive* drive_ = nullptr;
    Settings s_;
    std::string name_, dir_;
    std::vector<Place> places_;
    std::vector<int> order_;  // this round's tests; 0 is "as it is", which comes up again and again
    int place_ = -1, round_ = 0, turn_ = -1, settle_ = 0, skip_ = 0, rounds_ = 3, row_ = 0, cars_ = 1;
    float seconds_ = 0.8f, gap_ = 9, warm_ = 0;
    bool display_ = true, timers_ = false, noRest_ = false;
    int shots_ = 1;
    double last_ = 0, cpu0_ = 0, all0_ = 0, since_ = 0, rest_ = 0;
    Timed t_;
};

class Profiler {
public:
    void before(View* view);          // in a frame, ahead of the track
    void draw(UI& ui, View* view);    // after it
    bool on = false;
private:
    std::vector<char> set_;
    std::string log_;
    double last_ = 0, cpu0_ = 0, all0_ = 0, next_ = 0;
    bool list_ = false, timers_ = false;
    Timed now_;
    std::vector<std::string> lines_;
};
