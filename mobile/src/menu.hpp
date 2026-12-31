#pragma once
// The pre-race screens: a left tab column, the settings, the car on show and a big START.
#include "cars.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "world.hpp"

class Menu {
public:
    void init(LitShader* sh, CarLibrary* cars);
    // Returns true when START was pressed.
    bool frame(UI& ui, Settings& s, float dt);
    int tab = 0;

private:
    void drawScene(UI& ui, Settings& s, float dt);
    void drawTabs(UI& ui, Settings& s);
    void tabDrive(UI& ui, Settings& s, Rectangle r);
    void tabCar(UI& ui, Settings& s, Rectangle r);
    void tabConditions(UI& ui, Settings& s, Rectangle r);
    void tabControls(UI& ui, Settings& s, Rectangle r);
    void tabAssists(UI& ui, Settings& s, Rectangle r);
    LitShader* sh_ = nullptr;
    CarLibrary* cars_ = nullptr;
    float angle_ = 0.6f, carSlide_ = 0;
    EnvLook studio_;
    int shownCar_ = -1;
    float swipeStartX_ = 0;
};
