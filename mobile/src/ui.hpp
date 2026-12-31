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

enum Sign { S_NONE, S_BACK, S_TICK, S_PAUSE, S_RESET, S_CAMERA };

class UI {
public:
    void init(const std::string& assets);
    void shutdown();
    // Call at the start of each frame, before drawing or asking for taps.
    void beginFrame();
    float scale() const { return scale_; }
    float W() const { return W_; }
    float H() const { return H_; }
    const std::vector<Pointer>& pointers() const { return ptrs_; }
    // For tests: fingers on the glass, in screen pixels.
    void setFake(const std::vector<std::pair<int, Vector2>>& f) { fake_ = f; }

    // Drawing, in logical coordinates; the caller wraps it in begin2D/end2D. y is a text's middle; align 0 left, 1 centre, 2 right.
    void begin2D();
    void end2D();
    void text(const std::string& s, float x, float y, float size, Color c, int align = 0, float spacing = 1);
    float textWidth(const std::string& s, float size, float spacing = 1);
    // RR2's figures: y is the top; label = the italic; a hairline of shade round it so that white reads on white.
    void fig(const std::string& s, float x, float y, float size, Color c, int align, bool label);
    float figWidth(const std::string& s, float size, bool label);
    void line(Vector2 a, Vector2 b, float thick, Color c);
    void ring(Vector2 c, float radius, float thick, Color col, float from = 0, float to = 360);  // degrees, clockwise from the right

    bool tapped(Rectangle r) const;  // a finger went down and up inside r without sliding away
    bool tappedAnywhere() const;
    bool isDownIn(Rectangle r) const;
    bool outlined(Rectangle r, const std::string& label);                 // a small outlined button
    bool round(Vector2 c, float radius, int sign, float alpha = 1);       // a round one with a sign in it

private:
    Font font_{}, label_{};
    bool fontOk_ = false;
    float scale_ = 1, W_ = 1920, H_ = 1080;
    std::vector<Pointer> ptrs_;
    std::vector<std::pair<int, Vector2>> fake_;
};
