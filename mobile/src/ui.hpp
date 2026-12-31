#pragma once
// Touch input and the few widgets the menus need. Everything is laid out in a logical 1080-high screen
// (the width follows the phone's shape) and scaled to the real screen.
#include <string>
#include <vector>

#include "raylib.h"

struct Pointer {
    int id = 0;
    Vector2 pos{};     // logical pixels
    Vector2 start{};
    bool pressed = false, down = false, released = false;
    float held = 0;
    float moved = 0;
};

struct Palette {
    Color bg{14, 14, 18, 255}, panel{26, 26, 32, 235}, panel2{38, 38, 46, 255}, line{70, 70, 80, 255};
    Color red{226, 30, 38, 255}, redDark{150, 18, 24, 255}, white{245, 245, 245, 255}, grey{160, 160, 170, 255};
    Color green{60, 200, 90, 255}, amber{250, 190, 40, 255};
};

class UI {
public:
    void init(const std::string& fontPath);
    void shutdown();
    // Call at the start of each frame, before drawing or asking for taps.
    void beginFrame();
    float scale() const { return scale_; }
    float W() const { return W_; }
    float H() const { return H_; }
    const std::vector<Pointer>& pointers() const { return ptrs_; }
    const Palette& pal() const { return pal_; }

    // drawing (logical coordinates); the caller wraps the UI in begin2D/end2D
    void begin2D();
    void end2D();
    void text(const std::string& s, float x, float y, float size, Color c, int align = 0);  // 0 left, 1 centre, 2 right
    float textWidth(const std::string& s, float size);
    void panel(Rectangle r, Color c, float round = 0.12f);
    void outline(Rectangle r, Color c, float thick = 2, float round = 0.12f);

    // widgets
    bool tapped(Rectangle r);                      // a finger went down and up inside r without sliding away
    bool button(Rectangle r, const std::string& label, bool primary = false, float size = 38);
    bool chip(Rectangle r, const std::string& label, bool selected, float size = 34);  // returns tapped
    bool toggle(Rectangle r, const std::string& label, bool* value);
    bool slider(Rectangle r, const std::string& label, float* value, const std::string& valueText);
    // A row of options; returns true when the choice changed.
    bool segmented(Rectangle r, const std::vector<std::string>& labels, int* value);
    bool isDownIn(Rectangle r) const;

private:
    Font font_{};
    bool fontOk_ = false;
    float scale_ = 1, W_ = 1920, H_ = 1080;
    std::vector<Pointer> ptrs_;
    Palette pal_;
    int activeSlider_ = -1;
    int sliderCounter_ = 0;
    Vector2 tapPos_{};
};
