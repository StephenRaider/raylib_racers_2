#include "menu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "raymath.h"

namespace {
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
const char* kLevel[4] = {"OFF", "LOW", "MEDIUM", "HIGH"};
const Color kRed = {215, 30, 38, 255};
std::string upper(std::string s) {
    for (char& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

// ---- small line drawings, k is half their size
void sun(Vector2 c, float k, Color w) {
    DrawRing(c, k * 0.42f, k * 0.5f, 0, 360, 40, w);
    for (int i = 0; i < 8; ++i) {
        const float a = i * PI / 4;
        DrawLineEx({c.x + std::cos(a) * k * 0.68f, c.y + std::sin(a) * k * 0.68f}, {c.x + std::cos(a) * k * 0.95f, c.y + std::sin(a) * k * 0.95f}, 4, w);
    }
}
void cloud(Vector2 c, float k, Color w, bool solid = true) {
    const Vector2 p[4] = {{-0.48f, 0.10f}, {-0.12f, -0.18f}, {0.32f, -0.02f}, {0.58f, 0.18f}};
    const float r[4] = {0.30f, 0.42f, 0.34f, 0.22f};
    if (solid) {  // an outline: the shape in white, then a smaller one in black
        for (int pass = 0; pass < 2; ++pass) {
            const float in = pass ? 5.0f : 0.0f;
            for (int i = 0; i < 4; ++i) DrawCircleV({c.x + p[i].x * k, c.y + p[i].y * k}, r[i] * k - in, pass ? BLACK : w);
            DrawRectangleRec({c.x - 0.48f * k, c.y + 0.1f * k, 1.06f * k, 0.30f * k - in}, pass ? BLACK : w);
        }
    }
}
void drops(Vector2 c, float k, Color w, int n) {
    for (int i = 0; i < n; ++i) {
        const float x = c.x + ((i + 0.5f) / n - 0.5f) * 1.1f * k, y = c.y + k * (0.56f + 0.12f * (i % 2));
        DrawLineEx({x + 6, y}, {x - 6, y + k * 0.30f}, 4, w);
    }
}
void tyreIcon(Vector2 c, float k, Color w, Color band, const char* letter, UI& ui) {
    DrawRing(c, k * 0.86f, k * 0.92f, 0, 360, 60, w);
    DrawRing(c, k * 0.60f, k * 0.74f, 20, 160, 40, band);
    DrawRing(c, k * 0.60f, k * 0.74f, 200, 340, 40, band);
    DrawRing(c, k * 0.44f, k * 0.48f, 0, 360, 48, w);
    ui.text(letter, c.x, c.y, k * 0.62f, w, 1, 0);
}
void wheelIcon(Vector2 c, float k, Color w) {
    DrawRing(c, k * 0.78f, k * 0.92f, 0, 360, 60, w);
    DrawCircleV(c, k * 0.22f, w);
    for (float a : {0.0f, 90.0f, 180.0f}) DrawLineEx(c, {c.x + std::cos(a * DEG2RAD) * k * 0.8f, c.y + std::sin(a * DEG2RAD) * k * 0.8f}, k * 0.13f, w);
}
void arrowsIcon(Vector2 c, float k, Color w) {
    for (float d : {-1.0f, 1.0f}) {
        const Vector2 m = {c.x + d * k * 0.55f, c.y};
        DrawRing(m, k * 0.40f, k * 0.45f, 0, 360, 40, w);
        DrawLineEx({m.x + d * k * 0.16f, m.y}, {m.x - d * k * 0.10f, m.y - k * 0.2f}, 5, w);
        DrawLineEx({m.x + d * k * 0.16f, m.y}, {m.x - d * k * 0.10f, m.y + k * 0.2f}, 5, w);
    }
}
void shield(Vector2 c, float k, Color w) {
    const Vector2 p[] = {{0, -0.9f}, {0.7f, -0.62f}, {0.66f, 0.1f}, {0.4f, 0.58f}, {0, 0.9f}, {-0.4f, 0.58f}, {-0.66f, 0.1f}, {-0.7f, -0.62f}, {0, -0.9f}};
    for (int i = 0; i < 8; ++i) DrawLineEx({c.x + p[i].x * k, c.y + p[i].y * k}, {c.x + p[i + 1].x * k, c.y + p[i + 1].y * k}, 5, w), DrawCircleV({c.x + p[i].x * k, c.y + p[i].y * k}, 2.5f, w);
}
void bars(Vector2 c, float k, Color w, int have, int of) {  // a level: so many of so many bars
    const float gap = k * 0.10f, bw = (1.5f * k - gap * (of - 1)) / of;
    for (int i = 0; i < of; ++i) {
        const float h = k * (0.5f + 1.1f * (i + 1) / of);
        const Rectangle r = {c.x - 0.75f * k + i * (bw + gap), c.y + 0.8f * k - h, bw, h};
        if (i < have) DrawRectangleRec(r, w);
        else DrawRectangleLinesEx(r, 2.5f, w);
    }
}
void gear(Vector2 c, float k, Color w) {
    DrawRing(c, k * 0.45f, k * 0.62f, 0, 360, 48, w);
    for (int i = 0; i < 8; ++i) {
        const float a = (i * 45 + 22.5f) * DEG2RAD;
        DrawLineEx({c.x + std::cos(a) * k * 0.6f, c.y + std::sin(a) * k * 0.6f}, {c.x + std::cos(a) * k * 0.88f, c.y + std::sin(a) * k * 0.88f}, k * 0.2f, w);
    }
}
void flag(Vector2 c, float k, Color w) {
    DrawLineEx({c.x - k * 0.75f, c.y - k * 0.85f}, {c.x - k * 0.75f, c.y + k * 0.9f}, 5, w);
    const float s = k * 0.36f;
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 4; ++x)
            if ((x + y) % 2 == 0) DrawRectangleRec({c.x - k * 0.72f + x * s, c.y - k * 0.82f + y * s, s, s}, w);
    DrawRectangleLinesEx({c.x - k * 0.72f, c.y - k * 0.82f, 4 * s, 3 * s}, 2.5f, w);
}
}  // namespace

void Menu::open(Screen s) {
    inRace_ = s == PAUSED;
    trail_.clear();
    screen_ = s;
    if (s == PAUSED) at_[PAUSED] = 0;
    pos_ = (float)current();
    t_ = 0, grab_ = -1000;
}

void Menu::go(Screen s, bool back) {
    if (!back) trail_.push_back(screen_);
    screen_ = s;
    pos_ = (float)current();
    t_ = 0, grab_ = -1000;
}

int Menu::current() const {
    switch (screen_) {
        case CAR: return s_->car;
        case WEATHER: return s_->weather;
        case TIME: return s_->tod;
        case TYRES: return s_->tyre - 1;
        case AIDS: return s_->preset;
        case CONTROLS: return s_->control;
        default: return at_[screen_];
    }
}

void Menu::chosen(int i) {
    at_[screen_] = i;
    switch (screen_) {
        case CAR: s_->car = i; break;
        case WEATHER: s_->weather = i; break;
        case TIME: s_->tod = i; break;
        case TYRES: s_->tyre = i + 1; break;
        case AIDS:
            if (s_->preset != i) applyPreset(*s_, i);
            break;
        case CONTROLS: s_->control = i; break;
        default: break;
    }
}

std::vector<Menu::Item> Menu::items(std::string* title) {
    UI& ui = *ui_;
    Settings& s = *s_;
    AssistSettings& a = s.assists;
    std::vector<Item> v;
    auto level = [&](const std::string& name, int l, const char* about) {
        v.push_back({name + " - " + kLevel[l], about, [l](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l, 3); }});
    };
    auto onoff = [&](const std::string& name, bool on, const char* about, std::function<void(Vector2, float, Color)> icon) {
        v.push_back({name + (on ? " - ON" : " - OFF"), about, icon});
    };
    auto five = [&](const std::string& name, int l, const char* const (&words)[5], const char* about) {
        v.push_back({name + " - " + words[l], about, [l](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l + 1, 5); }});
    };
    switch (screen_) {
        case MAIN:
            *title = "RAYLIB RACERS GO";
            v = {{"PRACTICE", "Drive alone, for as long as you like. Choose the car, the weather, the hour and the tyres.", flag},
                 {"DRIVING AIDS", "How much the car helps you.", shield},
                 {"CONTROLS", "The steering wheel on the glass or two arrows, and how they feel.", wheelIcon},
                 {"OPTIONS", "Picture and sound.", gear}};
            break;
        case CAR:
            *title = "CHOOSE YOUR CAR";
            for (int i = 0; i < (int)view_->cars().size(); ++i) {
                const CarInfo& c = view_->cars()[i];
                const std::string no = std::to_string(i + 1);
                v.push_back({upper(c.team), "2013 Formula One car, 2.4 litre V8", [&ui, no, col = c.colour](Vector2 p, float k, Color w) {
                    // a slanted plate in the car's colour
                    const float x = k * 0.95f, y = k * 0.55f, sl = k * 0.3f;
                    const Color f = {(unsigned char)(col.r * w.a / 255), (unsigned char)(col.g * w.a / 255), (unsigned char)(col.b * w.a / 255), 255};
                    DrawTriangle({p.x - x + sl, p.y - y}, {p.x - x - sl, p.y + y}, {p.x + x - sl, p.y + y}, f);
                    DrawTriangle({p.x - x + sl, p.y - y}, {p.x + x - sl, p.y + y}, {p.x + x + sl, p.y - y}, f);
                    const bool light = f.r * 0.3f + f.g * 0.6f + f.b * 0.1f > 150;
                    ui.text(no, p.x, p.y, k * 0.9f, light ? Fade(BLACK, 0.85f) : Color{255, 255, 255, w.a}, 1, 0);
                }});
            }
            break;
        case WEATHER:
            *title = "WEATHER";
            v = {{"CLEAR", "Dry road, blue sky.", sun},
                 {"PARTLY CLOUDY", "Dry road, sun and clouds.", [](Vector2 c, float k, Color w) { sun({c.x + k * 0.3f, c.y - k * 0.3f}, k * 0.8f, w); cloud({c.x - k * 0.1f, c.y + k * 0.25f}, k * 0.95f, w); }},
                 {"OVERCAST", "Dry road, soft light.", [](Vector2 c, float k, Color w) { cloud(c, k * 1.15f, w); }},
                 {"DAMP", "The rain has stopped; a dry line is showing.", [](Vector2 c, float k, Color w) { cloud({c.x, c.y - k * 0.1f}, k, w); drops(c, k, w, 2); }},
                 {"RAIN", "A wet road. Intermediates or wets.", [](Vector2 c, float k, Color w) { cloud({c.x, c.y - k * 0.2f}, k, w); drops(c, k, w, 4); }},
                 {"HEAVY RAIN", "Standing water and spray. Wets.", [](Vector2 c, float k, Color w) { cloud({c.x, c.y - k * 0.3f}, k, w); drops({c.x, c.y - k * 0.1f}, k, w, 6); drops({c.x + 8, c.y + k * 0.25f}, k, w, 5); }}};
            break;
        case TIME:
            *title = "TIME OF DAY";
            v = {{"DAY", "The sun is high.", sun},
                 {"DUSK", "The sun is low and the lamps are on.", [](Vector2 c, float k, Color w) {
                      DrawLineEx({c.x - k * 0.95f, c.y + k * 0.35f}, {c.x + k * 0.95f, c.y + k * 0.35f}, 4, w);
                      DrawRing({c.x, c.y + k * 0.35f}, k * 0.45f, k * 0.53f, 180, 360, 30, w);
                      for (float a : {200.0f, 235.0f, 270.0f, 305.0f, 340.0f}) DrawLineEx({c.x + std::cos(a * DEG2RAD) * k * 0.7f, c.y + k * 0.35f + std::sin(a * DEG2RAD) * k * 0.7f}, {c.x + std::cos(a * DEG2RAD) * k * 0.95f, c.y + k * 0.35f + std::sin(a * DEG2RAD) * k * 0.95f}, 4, w);
                  }},
                 {"NIGHT", "Floodlights along the whole lap.", [](Vector2 c, float k, Color w) { DrawCircleV(c, k * 0.72f, w); DrawCircleV({c.x + k * 0.34f, c.y - k * 0.18f}, k * 0.62f, BLACK); }}};
            break;
        case TYRES: {
            *title = "TYRES";
            struct T { const char *name, *letter; Color c; };
            const T t[5] = {{"SOFT", "S", {225, 45, 45, 255}}, {"MEDIUM", "M", {240, 200, 40, 255}}, {"HARD", "H", {235, 235, 235, 255}}, {"INTERMEDIATE", "I", {50, 185, 80, 255}}, {"WET", "W", {50, 120, 230, 255}}};
            int best = 1;
            for (int i = 1; i <= 5; ++i)
                if (tyreGrip(i, s.weather) > tyreGrip(best, s.weather)) best = i;
            for (int i = 0; i < 5; ++i) {
                char b[96];
                const float g = tyreGrip(i + 1, s.weather), top = tyreGrip(best, s.weather);
                if (i + 1 == best) std::snprintf(b, sizeof b, "The most grip in this weather.");
                else std::snprintf(b, sizeof b, "%.0f%% less grip than the best tyre in this weather.", 100 * (1 - g / top));
                v.push_back({t[i].name, b, [&ui, x = t[i]](Vector2 c, float k, Color w) { tyreIcon(c, k * 0.95f, w, ColorAlpha(x.c, w.a / 255.0f), x.letter, ui); }});
            }
            break;
        }
        case EVENT: {
            *title = "NEXT EVENT";
            static const char* w[W_COUNT] = {"clear", "partly cloudy", "overcast", "damp", "rain", "heavy rain"};
            static const char* d[3] = {"day", "dusk", "night"};
            static const char* t[6] = {"", "soft", "medium", "hard", "intermediate", "wet"};
            v = {{"PRACTICE - ARDENNES RING", view_->cars()[s.car].team + ", " + w[s.weather] + ", " + d[s.tod] + ", " + t[s.tyre] + " tyres", [this](Vector2 c, float k, Color col) {
                      drive_->drawMap(*ui_, {c.x - 2.2f * k, c.y - 1.15f * k, 4.4f * k, 2.3f * k}, false, 4, col);
                  }}};
            break;
        }
        case AIDS: {
            *title = "DRIVING AIDS";
            const char* about[5] = {"All aids on high. The car brakes for the corners.", "The aids on medium, and a little braking for the corners.", "The aids on low. The braking is yours.", "No aids and no racing line.", "Your own mix: see the details."};
            for (int i = 0; i < 5; ++i) v.push_back({upper(aidsName(i)), about[i], [i](Vector2 c, float k, Color w) { if (i == 4) gear(c, k * 0.9f, w); else bars(c, k * 0.85f, w, i + 1, 4); }});
            break;
        }
        case AIDS_CUSTOM:
            *title = "DRIVING AIDS: DETAILS";
            level("HANDLING ASSIST", a.steering, "Less lock at speed, and the car turns as the steering asks. Tap to change.");
            level("ABS", a.abs, "Keeps the wheels from locking under braking. Tap to change.");
            level("TRACTION CONTROL", a.tc, "Eases the throttle when the rear wheels spin. Tap to change.");
            level("STABILITY CONTROL", a.stability, "Counter-steers a slide. Tap to change.");
            level("CORNER BRAKING", a.autoBrake, "Brakes when you arrive too fast. Tap to change.");
            onoff("AUTO THROTTLE", a.autoThrottle, "The car accelerates by itself; you steer and brake. Tap to change.", [](Vector2 c, float k, Color w) { DrawRing(c, k * 0.7f, k * 0.8f, 135, 405, 50, w); DrawLineEx(c, {c.x + k * 0.5f, c.y - k * 0.4f}, 6, w); DrawCircleV(c, 7, w); });
            onoff("RACING LINE", a.line, "A line on the road: green, yellow to lift, red to brake. Tap to change.", [](Vector2 c, float k, Color w) {
                for (int i = 0; i < 3; ++i) { const float y = c.y + k * (0.75f - 0.55f * i), x = k * (0.62f - 0.12f * i); DrawLineEx({c.x - x, y}, {c.x, y - k * 0.42f}, 8, w); DrawLineEx({c.x + x, y}, {c.x, y - k * 0.42f}, 8, w); }
            });
            onoff("TYRE WEAR", s.tyreWear, "Worn tyres lose grip. Tap to change.", [](Vector2 c, float k, Color w) { DrawRing(c, k * 0.6f, k * 0.9f, 0, 360, 60, w); });
            {
                static const char* p[3] = {"60%", "80%", "100%"};
                v.push_back({std::string("ENGINE POWER - ") + p[s.power], "Less power makes the car easier. Tap to change.", [l = s.power](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l + 1, 3); }});
            }
            break;
        case CONTROLS:
            *title = "CONTROLS";
            v = {{"WHEEL TOUCH", "Turn the wheel with your left thumb. Accelerate lower right, brake above it.", wheelIcon},
                 {"ARROW TOUCH", "Two arrows on the left steer. Accelerate lower right, brake above it.", arrowsIcon}};
            break;
        case CONTROLS_CUSTOM: {
            *title = s.control == 0 ? "WHEEL TOUCH: DETAILS" : "ARROW TOUCH: DETAILS";
            static const char* turn[5] = {"70 DEGREES", "90 DEGREES", "115 DEGREES", "150 DEGREES", "190 DEGREES"};
            static const char* pace[5] = {"VERY SLOW", "SLOW", "MEDIUM", "QUICK", "VERY QUICK"};
            static const char* size[5] = {"SMALL", "MEDIUM", "LARGE", "LARGER", "LARGEST"};
            static const char* lin[5] = {"NONE", "LITTLE", "MEDIUM", "MUCH", "MOST"};
            if (s.control == 0) {
                five("WHEEL TURN", s.wheelTurn, turn, "How far the wheel turns from the middle to full lock. Tap to change.");
                five("CENTRE SOFTNESS", s.linearity, lin, "How gentle the steering is near the middle. Tap to change.");
                five("SELF CENTRING", s.wheelReturn, pace, "How fast the wheel comes back when you let go. Tap to change.");
                five("WHEEL SIZE", s.wheelSize, size, "Tap to change.");
                onoff("WHEEL UNDER THUMB", s.underThumb, "The wheel comes to wherever your thumb lands. Tap to change.", wheelIcon);
            } else {
                five("STEERING SPEED", s.arrowSpeed, pace, "How fast the steering moves while an arrow is held. Tap to change.");
            }
            onoff("PEDAL SLIDERS", s.slider, "Press higher up for more. Off: a press is the whole pedal. Tap to change.", [](Vector2 c, float k, Color w) {
                for (float x : {-0.4f, 0.4f}) { DrawRectangleLinesEx({c.x + (x - 0.22f) * k, c.y - 0.85f * k, 0.44f * k, 1.7f * k}, 4, w); DrawRectangleRec({c.x + (x - 0.12f) * k, c.y + (x > 0 ? 0.3f : -0.2f) * k, 0.24f * k, (x > 0 ? 0.45f : 0.95f) * k}, w); }
            });
            onoff("MIRRORED", s.mirrored, "Steering on the right, pedals on the left. Tap to change.", [](Vector2 c, float k, Color w) {
                DrawLineEx({c.x, c.y - k * 0.8f}, {c.x, c.y + k * 0.8f}, 3, w); DrawRing({c.x + k * 0.5f, c.y}, k * 0.28f, k * 0.36f, 0, 360, 30, w); DrawCircleV({c.x - k * 0.5f, c.y - k * 0.3f}, k * 0.17f, w); DrawCircleV({c.x - k * 0.5f, c.y + k * 0.3f}, k * 0.22f, w);
            });
            break;
        }
        case OPTIONS: {
            *title = "OPTIONS";
            static const char* q[3] = {"LOW", "MEDIUM", "HIGH"};
            static const char* qa[3] = {"For older phones. Shadows and edges change at the next start of the game. Tap to change.", "For phones such as the Pixel 8a. Shadows and edges change at the next start of the game. Tap to change.", "Everything on. Shadows and edges change at the next start of the game. Tap to change."};
            static const char* vol[5] = {"OFF", "QUIET", "MEDIUM", "LOUD", "FULL"};
            v.push_back({std::string("GRAPHICS - ") + q[s.quality], qa[s.quality], [l = s.quality](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l + 1, 3); }});
            static const char* sz[4] = {"AUTO", "SHARP", "BALANCED", "FAST"};
            static const char* sza[4] = {"The picture gets smaller by itself when the phone can't keep up. Tap to change.", "Always 80% of full size: clearest, and the most work for the phone. Tap to change.", "Always 65% of full size, sharpened. Tap to change.", "Always 50% of full size, sharpened: smoothest and coolest. Tap to change."};
            v.push_back({std::string("RESOLUTION - ") + sz[s.size], sza[s.size], [l = s.size](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l ? 4 - l : 0, 3); }});
            static const char* pc[3] = {"UP TO 60", "EVEN", "30"};
            static const char* pca[3] = {"As many frames as the phone can draw, up to 60 a second: the quickest answer to your steering. Tap to change.", "Always evenly spaced: 60, or 40 or 30 a second where the phone can't hold that. Tap to change.", "30 a second, evenly spaced: the longest play on a battery and the coolest phone. Tap to change."};
            v.push_back({std::string("FRAME RATE - ") + pc[s.pace], pca[s.pace], [l = s.pace](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, 3 - l, 3); }});
            onoff("MOTION BLUR", s.motionBlur, "The road streaks past at speed. LOW graphics never has it. Tap to change.", [](Vector2 c, float k, Color w) { for (int i = -1; i <= 1; ++i) DrawLineEx({c.x - k * (i ? 0.5f : 0.8f), c.y + i * k * 0.4f}, {c.x + k * 0.7f, c.y + i * k * 0.4f}, 7, w); });
            v.push_back({std::string("SOUND - ") + vol[s.volume], "Tap to change.", [l = s.volume](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l, 4); }});
            onoff("SHOW FRAME RATE", s.showFps, "Small figures at the bottom left while driving. Tap to change.", [&ui](Vector2 c, float k, Color w) { ui.text("60", c.x, c.y, k * 1.2f, w, 1, 0); });
            if (!inRace_) v.push_back({"BENCHMARK", "Ten kinds of weather and light in about two minutes: frame rate and temperature.", [](Vector2 c, float k, Color w) { DrawRing(c, k * 0.7f, k * 0.8f, 135, 405, 50, w); DrawLineEx(c, {c.x + k * 0.5f, c.y - k * 0.4f}, 6, w); DrawCircleV(c, 7, w); }});
            break;
        }
        case PAUSED:
            *title = "PAUSED";
            v = {{"CONTINUE", "Back to the car.", [](Vector2 c, float k, Color w) { DrawTriangle({c.x - k * 0.5f, c.y - k * 0.75f}, {c.x - k * 0.5f, c.y + k * 0.75f}, {c.x + k * 0.75f, c.y}, w); }},
                 {"RESTART", "From the grid, with the clock at zero.", [](Vector2 c, float k, Color w) { DrawRing(c, k * 0.58f, k * 0.70f, -60, 210, 40, w); DrawTriangle({c.x + k * 0.05f, c.y - k * 1.0f}, {c.x + k * 0.05f, c.y - k * 0.28f}, {c.x + k * 0.6f, c.y - k * 0.64f}, w); }},
                 {"DRIVING AIDS", "How much the car helps you.", shield},
                 {"CONTROLS", "The steering wheel on the glass or two arrows, and how they feel.", wheelIcon},
                 {"OPTIONS", "Picture and sound.", gear},
                 {"QUIT", "Back to the main menu.", [](Vector2 c, float k, Color w) { DrawLineEx({c.x - k * 0.6f, c.y - k * 0.6f}, {c.x + k * 0.6f, c.y + k * 0.6f}, 9, w); DrawLineEx({c.x + k * 0.6f, c.y - k * 0.6f}, {c.x - k * 0.6f, c.y + k * 0.6f}, 9, w); }}};
            break;
        default: break;
    }
    return v;
}

Menu::Out Menu::enter(int i) {
    Settings& s = *s_;
    AssistSettings& a = s.assists;
    auto up = [](int& v, int n) { v = (v + 1) % n; };
    switch (screen_) {
        case MAIN: go(i == 0 ? CAR : i == 1 ? AIDS : i == 2 ? CONTROLS : OPTIONS); break;
        case CAR: go(WEATHER); break;
        case WEATHER: go(TIME); break;
        case TIME: {
            // tyres that suit the weather to begin with
            int best = 1;
            for (int k = 1; k <= 5; ++k)
                if (tyreGrip(k, s.weather) > tyreGrip(best, s.weather) + 1e-4f) best = k;
            if (tyreGrip(s.tyre, s.weather) < 0.93f * tyreGrip(best, s.weather)) s.tyre = best;
            go(TYRES);
            break;
        }
        case TYRES: go(EVENT); break;
        case EVENT: return GO;
        case AIDS:
            if (i == 4) go(AIDS_CUSTOM);
            else { Out o = STAY; back(&o); return o; }
            break;
        case AIDS_CUSTOM: {
            int* lv[5] = {&a.steering, &a.abs, &a.tc, &a.stability, &a.autoBrake};
            if (i < 5) up(*lv[i], 4);
            else if (i == 5) a.autoThrottle = !a.autoThrottle;
            else if (i == 6) a.line = !a.line;
            else if (i == 7) s.tyreWear = !s.tyreWear;
            else up(s.power, 3);
            if (i < 7) s.preset = 4;
            break;
        }
        case CONTROLS: { Out o = STAY; back(&o); return o; }
        case CONTROLS_CUSTOM: {
            if (s.control == 0) {
                int* lv[4] = {&s.wheelTurn, &s.linearity, &s.wheelReturn, &s.wheelSize};
                if (i < 4) { up(*lv[i], 5); break; }
                if (i == 4) { s.underThumb = !s.underThumb; break; }
                i -= 5;
            } else {
                if (i == 0) { up(s.arrowSpeed, 5); break; }
                i -= 1;
            }
            if (i == 0) s.slider = !s.slider;
            else s.mirrored = !s.mirrored;
            break;
        }
        case OPTIONS:
            if (i == 0) up(s.quality, 3), view_->setQuality(s.quality);
            else if (i == 1) up(s.size, 4), view_->setPicture(s.size, s.motionBlur);
            else if (i == 2) up(s.pace, 3), view_->setPace(s.pace);
            else if (i == 3) s.motionBlur = !s.motionBlur, view_->setPicture(s.size, s.motionBlur);
            else if (i == 4) up(s.volume, 5);
            else if (i == 5) s.showFps = !s.showFps;
            else return BENCHMARK;
            break;
        case PAUSED:
            if (i == 0) return CONTINUE;
            if (i == 1) return RESTART;
            if (i == 5) return QUIT;
            go(i == 2 ? AIDS : i == 3 ? CONTROLS : OPTIONS);
            break;
        default: break;
    }
    return STAY;
}

void Menu::back(Out* out) {
    if (!trail_.empty()) {
        const Screen s = trail_.back();
        trail_.pop_back();
        go(s, true);
    } else if (screen_ == PAUSED) *out = CONTINUE;
}

Menu::Out Menu::frame(UI& ui, float dt) {
    ui_ = &ui;
    dt = std::min(dt, 0.05f);  // (the picture after a load took long: nothing should leap)
    t_ += dt;
    Out out = STAY;
    const float W = ui.W(), H = ui.H(), mid = W * 0.5f;
    BeginDrawing();
    ClearBackground(BLACK);
    if (inRace_) drive_->still(ui);
    else {
        // Another car: the old one fades to black, the new one is loaded there once the row has come to rest on it, and fades in.
        const bool other = shownCar_ != s_->car, rest = screen_ != CAR || (grab_ == -1000 && std::fabs(pos_ - s_->car) < 0.02f);
        carFade_ = clampf(carFade_ + (other ? -dt / 0.16f : dt / 0.35f), 0, 1);
        if (shownCar_ < 0 || (other && carFade_ <= 0 && rest)) shownCar_ = s_->car, view_->setCar(s_->car);
        view_->studio(dt);
    }
    ui.begin2D();
    const float top = H * 0.40f;
    if (!inRace_ && carFade_ < 1) DrawRectangleRec({0, 0, W + 2, top + 2}, Fade(BLACK, 1 - carFade_ * carFade_ * (3 - 2 * carFade_)));
    if (inRace_) DrawRectangleRec({0, 0, W + 2, top}, Fade(Color{70, 70, 74, 255}, 0.55f));
    DrawRectangleGradientV(0, (int)(top - H * 0.10f), (int)W + 2, (int)(H * 0.10f) + 1, Fade(BLACK, 0), BLACK);
    DrawRectangleRec({0, top, W + 2, H - top + 2}, BLACK);

    std::string title;
    std::vector<Item> v = items(&title);
    const int n = (int)v.size();
    const float fade = clampf(t_ / 0.25f, 0, 1);
    const Color hair = Fade(WHITE, 0.55f);
    const float gap = 340, row = H * 0.605f, k = 74;
    int now = std::clamp(at_[screen_] = std::clamp(current(), 0, n - 1), 0, n - 1);

    // the row under the finger
    const Rectangle band = {0, H * 0.51f, W, H * 0.22f};
    int hit = -1;
    for (const Pointer& p : ui.pointers()) {
        if (p.pressed && grab_ == -1000 && CheckCollisionPointRec(p.pos, band)) grab_ = p.id, grabPos_ = pos_, dragging_ = false;
        if (p.id != grab_) continue;
        if (p.down) {
            if (p.moved > 30) dragging_ = true;
            if (dragging_) pos_ = clampf(grabPos_ - (p.pos.x - p.start.x) / gap, -0.35f, n - 0.65f);
        } else {
            grab_ = -1000;
            if (dragging_) {
                const float d = pos_ - grabPos_;
                const int to = std::clamp((int)std::lround(grabPos_ + (std::fabs(d) < 0.6f ? (d > 0.18f ? 1 : d < -0.18f ? -1 : 0) : d)), 0, n - 1);
                if (to != now) chosen(to), now = to;
            } else if (t_ > 0.2f) hit = (int)std::lround(pos_ + (p.pos.x - mid) / gap);
        }
    }
    if (IsKeyPressed(KEY_RIGHT)) hit = now + 1;
    if (IsKeyPressed(KEY_LEFT)) hit = now - 1;
    if (IsKeyPressed(KEY_ENTER)) hit = now;
    if (!(grab_ != -1000 && dragging_)) pos_ += (now - pos_) * (1 - std::exp(-13.0f * dt));

    ui.text(title, mid, H * 0.447f, 40, Fade(WHITE, 0.95f * fade), 1, 11);
    ui.line({mid - W * 0.30f, H * 0.488f}, {mid + W * 0.30f, H * 0.488f}, 1.5f, hair);
    for (int i = 0; i < n; ++i) {
        const float d = i - pos_, x = mid + d * gap;
        if (x < -gap || x > W + gap) continue;
        const float near = clampf(1 - std::fabs(d), 0, 1);
        const float edge = clampf((W * 0.5f - std::fabs(x - mid)) / 260, 0, 1);
        // (greyed towards black and not see-through, so that shapes laid over each other stay clean)
        const unsigned char a = (unsigned char)(255 * fade * edge * (0.25f + 0.75f * near));
        v[i].icon({x, row}, k * (0.78f + 0.22f * near), Color{255, 255, 255, a});
    }
    const Item& it = v[now];
    const float say = fade * clampf(1 - 2.5f * std::fabs(pos_ - now), 0, 1);
    ui.text(it.name, mid, H * 0.713f, 36, Fade(WHITE, say), 1, 6);
    ui.line({mid - 90, H * 0.746f}, {mid + 90, H * 0.746f}, 3, kRed);
    ui.text(it.about, mid, H * 0.777f, 27, Fade(WHITE, 0.62f * say), 1, 1);
    ui.line({mid - W * 0.30f, H * 0.812f}, {mid + W * 0.30f, H * 0.812f}, 1.5f, hair);

    // small buttons under it
    const float by = H * 0.852f, bh = 58;
    auto one = [&](const char* label) { return ui.outlined({mid - 170, by, 340, bh}, label); };
    if (screen_ == MAIN && one("QUICK START")) go(EVENT);
    else if (screen_ == AIDS && one("VIEW DETAILS")) go(AIDS_CUSTOM);
    else if (screen_ == CONTROLS && one("CUSTOMISE")) go(CONTROLS_CUSTOM);
    else if (screen_ == CAR && one("RANDOM")) chosen(GetRandomValue(0, n - 1));
    else {
        if (hit == now) out = enter(now);
        else if (hit >= 0 && hit < n) chosen(hit);
        const bool top0 = screen_ == MAIN;
        if ((!top0 && ui.round({96, H - 92}, 46, S_BACK)) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACK)) back(&out);
        else if ((screen_ == CAR || screen_ == WEATHER || screen_ == TIME || screen_ == TYRES || screen_ == EVENT) && ui.round({W - 96, H - 92}, 46, S_TICK)) out = enter(now);
    }
    ui.end2D();
    return out;
}
