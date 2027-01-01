#pragma once
// raylib's flat shapes with soft edges: over the width of one pixel of the screen they fade out, so that they are smooth without
// the window being multisampled. The same arguments as raylib's; angles in degrees, clockwise from the right.
#include "raylib.h"

namespace soft {
extern float pixel;  // how wide a pixel of the screen is in the units drawn in (UI::begin2D sets it)
void poly(const Vector2* p, int n, Color c);  // convex, either way round
void ring(Vector2 c, float inner, float outer, float from, float to, int segments, Color col);
void circle(Vector2 c, float radius, Color col);
void line(Vector2 a, Vector2 b, float thick, Color c);
void triangle(Vector2 a, Vector2 b, Vector2 d, Color c);
void rect(Rectangle r, Color c);
void frame(Rectangle r, float thick, Color c);                 // DrawRectangleLinesEx
void rounded(Rectangle r, float roundness, int segments, Color c);
// The steering wheel, one picture made once: R to the outside of its rim, turned by deg.
void wheel(Vector2 c, float R, float deg, float alpha);
// A ribbon, row by row; each has four points across: a faded edge, two full ones, a faded edge.
struct Strip {
    explicit Strip(Color c);
    ~Strip();
    void row(const Vector2 (&p)[4], bool visible = true);  // visible: false for the faded end of an open one
private:
    Color c_;
    Vector2 last_[4]{};
    bool have_ = false, lastSeen_ = true;
};
}  // namespace soft
