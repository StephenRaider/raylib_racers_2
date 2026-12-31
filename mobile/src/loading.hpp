#pragma once
// The loading screens: a picture of the game, the place, what is being done and how far it is.
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "ui.hpp"

class Loading {
public:
    // map draws the track's outline into a rectangle (may be empty)
    void open(UI* ui, const std::string& picture, const std::string& title, const std::string& sub, std::vector<std::pair<std::string, std::string>> rows = {});
    void set(float f, const std::string& what);  // f: 0..1; draws, but at most some 30 times a second
    void step(const char* stage);                // a stage of making the track (gfx::loadTick), between the marks of span()
    void again() { if (!stage_.empty()) step(std::string(stage_).c_str()); }  // still at it
    void span(float from, float to) { from_ = from, to_ = to; }
    void draw();                                 // inside BeginDrawing
    void close();
    float shown() const;                         // s since open()
    std::function<void(UI&, Rectangle)> map;

private:
    void frame(bool now);
    UI* ui_ = nullptr;
    Texture2D pic_{};
    std::string title_, sub_, what_, tip_, stage_;
    std::vector<std::pair<std::string, std::string>> rows_;
    float f_ = 0, bar_ = 0, from_ = 0, to_ = 1;
    double opened_ = 0, last_ = 0, stageAt_ = 0;
};
