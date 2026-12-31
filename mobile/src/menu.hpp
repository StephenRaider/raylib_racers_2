#pragma once
// The screens before the track and the pause menu, laid out as GRID Autosport's on phones: black, the car above, one
// question a screen, one row of choices with the chosen one in the middle (mobile/docs/GRID_MOBILE_UI_REFERENCE.md).
#include <functional>
#include <string>
#include <vector>

#include "drive.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "view.hpp"

class Menu {
public:
    enum Screen { MAIN, CAR, WEATHER, TIME, TYRES, EVENT, AIDS, AIDS_CUSTOM, CONTROLS, CONTROLS_CUSTOM, OPTIONS, PAUSED, SCREENS };
    enum Out { STAY, GO, CONTINUE, RESTART, QUIT };
    void init(View* view, Drive* drive, Settings* s) { view_ = view, drive_ = drive, s_ = s; }
    void open(Screen s);
    void focus(int item) { chosen(item), pos_ = (float)item; }
    Out frame(UI& ui, float dt);              // draws all of it, the picture above too
    static void loading(UI& ui, Drive& d, const rr::Track& track);  // the card while the track is made ready

private:
    struct Item {
        std::string name, about;
        std::function<void(Vector2 c, float k, Color col)> icon;  // k: half its size
    };
    void go(Screen s, bool back = false);
    std::vector<Item> items(std::string* title);
    int current() const;                      // the choice in the middle when the screen opens
    void chosen(int i);                       // the row has come to rest on it
    Out enter(int i);                         // the middle one was tapped
    void back(Out* out);

    View* view_ = nullptr;
    Drive* drive_ = nullptr;
    Settings* s_ = nullptr;
    UI* ui_ = nullptr;
    Screen screen_ = MAIN;
    std::vector<Screen> trail_;
    int at_[SCREENS] = {};
    float pos_ = 0, t_ = 0;
    int grab_ = -1000;
    float grabPos_ = 0;
    bool inRace_ = false, dragging_ = false;
    int shownCar_ = -1;
};
