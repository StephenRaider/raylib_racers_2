#include "menu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "raymath.h"
#include "shapes.hpp"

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
    soft::ring(c, k * 0.42f, k * 0.5f, 0, 360, 40, w);
    for (int i = 0; i < 8; ++i) {
        const float a = i * PI / 4;
        soft::line({c.x + std::cos(a) * k * 0.68f, c.y + std::sin(a) * k * 0.68f}, {c.x + std::cos(a) * k * 0.95f, c.y + std::sin(a) * k * 0.95f}, 4, w);
    }
}
void cloud(Vector2 c, float k, Color w, bool solid = true) {
    const Vector2 p[4] = {{-0.48f, 0.10f}, {-0.12f, -0.18f}, {0.32f, -0.02f}, {0.58f, 0.18f}};
    const float r[4] = {0.30f, 0.42f, 0.34f, 0.22f};
    if (solid) {  // an outline: the shape in white, then a smaller one in black
        for (int pass = 0; pass < 2; ++pass) {
            const float in = pass ? 5.0f : 0.0f;
            for (int i = 0; i < 4; ++i) soft::circle({c.x + p[i].x * k, c.y + p[i].y * k}, r[i] * k - in, pass ? BLACK : w);
            soft::rect({c.x - 0.48f * k, c.y + 0.1f * k, 1.06f * k, 0.30f * k - in}, pass ? BLACK : w);
        }
    }
}
void drops(Vector2 c, float k, Color w, int n) {
    for (int i = 0; i < n; ++i) {
        const float x = c.x + ((i + 0.5f) / n - 0.5f) * 1.1f * k, y = c.y + k * (0.56f + 0.12f * (i % 2));
        soft::line({x + 6, y}, {x - 6, y + k * 0.30f}, 4, w);
    }
}
void tyreIcon(Vector2 c, float k, Color w, Color band, const char* letter, UI& ui) {
    soft::ring(c, k * 0.86f, k * 0.92f, 0, 360, 60, w);
    soft::ring(c, k * 0.60f, k * 0.74f, 20, 160, 40, band);
    soft::ring(c, k * 0.60f, k * 0.74f, 200, 340, 40, band);
    soft::ring(c, k * 0.44f, k * 0.48f, 0, 360, 48, w);
    ui.text(letter, c.x, c.y, k * 0.62f, w, 1, 0);
}
void wheelIcon(Vector2 c, float k, Color w) {
    soft::ring(c, k * 0.78f, k * 0.92f, 0, 360, 60, w);
    soft::circle(c, k * 0.22f, w);
    for (float a : {0.0f, 90.0f, 180.0f}) soft::line(c, {c.x + std::cos(a * DEG2RAD) * k * 0.8f, c.y + std::sin(a * DEG2RAD) * k * 0.8f}, k * 0.13f, w);
}
void arrowsIcon(Vector2 c, float k, Color w) {
    for (float d : {-1.0f, 1.0f}) {
        const Vector2 m = {c.x + d * k * 0.55f, c.y};
        soft::ring(m, k * 0.40f, k * 0.45f, 0, 360, 40, w);
        soft::line({m.x + d * k * 0.16f, m.y}, {m.x - d * k * 0.10f, m.y - k * 0.2f}, 5, w);
        soft::line({m.x + d * k * 0.16f, m.y}, {m.x - d * k * 0.10f, m.y + k * 0.2f}, 5, w);
    }
}
void shield(Vector2 c, float k, Color w) {
    const Vector2 p[] = {{0, -0.9f}, {0.7f, -0.62f}, {0.66f, 0.1f}, {0.4f, 0.58f}, {0, 0.9f}, {-0.4f, 0.58f}, {-0.66f, 0.1f}, {-0.7f, -0.62f}, {0, -0.9f}};
    for (int i = 0; i < 8; ++i) soft::line({c.x + p[i].x * k, c.y + p[i].y * k}, {c.x + p[i + 1].x * k, c.y + p[i + 1].y * k}, 5, w), soft::circle({c.x + p[i].x * k, c.y + p[i].y * k}, 2.5f, w);
}
void bars(Vector2 c, float k, Color w, int have, int of) {  // a level: so many of so many bars
    const float gap = k * 0.10f, bw = (1.5f * k - gap * (of - 1)) / of;
    for (int i = 0; i < of; ++i) {
        const float h = k * (0.5f + 1.1f * (i + 1) / of);
        const Rectangle r = {c.x - 0.75f * k + i * (bw + gap), c.y + 0.8f * k - h, bw, h};
        if (i < have) soft::rect(r, w);
        else soft::frame(r, 2.5f, w);
    }
}
void gear(Vector2 c, float k, Color w) {
    soft::ring(c, k * 0.45f, k * 0.62f, 0, 360, 48, w);
    for (int i = 0; i < 8; ++i) {
        const float a = (i * 45 + 22.5f) * DEG2RAD;
        soft::line({c.x + std::cos(a) * k * 0.6f, c.y + std::sin(a) * k * 0.6f}, {c.x + std::cos(a) * k * 0.88f, c.y + std::sin(a) * k * 0.88f}, k * 0.2f, w);
    }
}
void flag(Vector2 c, float k, Color w) {
    soft::line({c.x - k * 0.75f, c.y - k * 0.85f}, {c.x - k * 0.75f, c.y + k * 0.9f}, 5, w);
    const float s = k * 0.36f;
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 4; ++x)
            if ((x + y) % 2 == 0) soft::rect({c.x - k * 0.72f + x * s, c.y - k * 0.82f + y * s, s, s}, w);
    soft::frame({c.x - k * 0.72f, c.y - k * 0.82f, 4 * s, 3 * s}, 2.5f, w);
}
void again(Vector2 c, float k, Color w) {
    soft::ring(c, k * 0.58f, k * 0.70f, -60, 210, 40, w);
    soft::triangle({c.x + k * 0.05f, c.y - k * 1.0f}, {c.x + k * 0.05f, c.y - k * 0.28f}, {c.x + k * 0.6f, c.y - k * 0.64f}, w);
}
void leave(Vector2 c, float k, Color w) {
    soft::line({c.x - k * 0.6f, c.y - k * 0.6f}, {c.x + k * 0.6f, c.y + k * 0.6f}, 9, w);
    soft::line({c.x + k * 0.6f, c.y - k * 0.6f}, {c.x - k * 0.6f, c.y + k * 0.6f}, 9, w);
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
    at_[screen_] = i, changed_ = true;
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
                 {"OPTIONS", "Picture and sound.", gear},
                 {"EXIT", "Close the game.", leave}};
            // (only when there is something it would change)
            if ((s.quality != view_->startedAs() || s.safe != view_->startedSafe())) v.insert(v.end() - 1, {"RESTART GAME", "Starts the game again with your new graphics settings.", again});
            break;
        case CAR:
            *title = "CHOOSE YOUR CAR";
            for (int i = 0; i < (int)view_->cars().size(); ++i) {
                const CarInfo& c = view_->cars()[i];
                const std::string no = std::to_string(c.number);
                v.push_back({upper(c.team), std::string(kSeries) + " 2013, 2.4 litre V8", [&ui, no, col = c.colour](Vector2 p, float k, Color w) {
                    // a slanted plate in the car's colour
                    const float x = k * 0.95f, y = k * 0.55f, sl = k * 0.3f;
                    const Color f = {(unsigned char)(col.r * w.a / 255), (unsigned char)(col.g * w.a / 255), (unsigned char)(col.b * w.a / 255), 255};
                    const Vector2 plate[4] = {{p.x - x + sl, p.y - y}, {p.x - x - sl, p.y + y}, {p.x + x - sl, p.y + y}, {p.x + x + sl, p.y - y}};
                    soft::poly(plate, 4, f);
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
                      soft::line({c.x - k * 0.95f, c.y + k * 0.35f}, {c.x + k * 0.95f, c.y + k * 0.35f}, 4, w);
                      soft::ring({c.x, c.y + k * 0.35f}, k * 0.45f, k * 0.53f, 180, 360, 30, w);
                      for (float a : {200.0f, 235.0f, 270.0f, 305.0f, 340.0f}) soft::line({c.x + std::cos(a * DEG2RAD) * k * 0.7f, c.y + k * 0.35f + std::sin(a * DEG2RAD) * k * 0.7f}, {c.x + std::cos(a * DEG2RAD) * k * 0.95f, c.y + k * 0.35f + std::sin(a * DEG2RAD) * k * 0.95f}, 4, w);
                  }},
                 {"NIGHT", "Floodlights along the whole lap.", [](Vector2 c, float k, Color w) { soft::circle(c, k * 0.72f, w); soft::circle({c.x + k * 0.34f, c.y - k * 0.18f}, k * 0.62f, BLACK); }}};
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
        case AIDS_CUSTOM: {
            static const char* tyreWord[4] = {"OFF", "LIGHT", "NORMAL", "FULL"};
            *title = "DRIVING AIDS: DETAILS";
            level("HANDLING ASSIST", a.steering, "The wheel asks no more than the front tyres can hold, and the car turns as you steer. Tap to change.");
            level("ABS", a.abs, "Keeps the wheels from locking under braking. Tap to change.");
            level("TRACTION CONTROL", a.tc, "Eases the throttle when the rear wheels spin. Tap to change.");
            level("STABILITY CONTROL", a.stability, "Slows a slide and keeps it from becoming a spin. Tap to change.");
            level("CORNER BRAKING", a.autoBrake, "Brakes when you arrive too fast. Tap to change.");
            onoff("AUTO THROTTLE", a.autoThrottle, "The car accelerates by itself; you steer and brake. Tap to change.", [](Vector2 c, float k, Color w) { soft::ring(c, k * 0.7f, k * 0.8f, 135, 405, 50, w); soft::line(c, {c.x + k * 0.5f, c.y - k * 0.4f}, 6, w); soft::circle(c, 7, w); });
            onoff("RACING LINE", a.line, "A line on the road: green, yellow to lift, red to brake. Tap to change.", [](Vector2 c, float k, Color w) {
                for (int i = 0; i < 3; ++i) { const float y = c.y + k * (0.75f - 0.55f * i), x = k * (0.62f - 0.12f * i); soft::line({c.x - x, y}, {c.x, y - k * 0.42f}, 8, w); soft::line({c.x + x, y}, {c.x, y - k * 0.42f}, 8, w); }
            });
            onoff("AUTO DRS", a.autoDrs, "Opens the rear wing in the DRS zones. Off: a button. Tap to change.", [](Vector2 c, float k, Color w) { soft::line({c.x - k * 0.8f, c.y + k * 0.45f}, {c.x + k * 0.8f, c.y + k * 0.45f}, 8, w); soft::line({c.x - k * 0.8f, c.y - k * 0.1f}, {c.x + k * 0.8f, c.y - k * 0.5f}, 8, w); });
            onoff("AUTO BOOST", a.autoBoost, "Spends the KERS battery where it gains most. Off: a button. Tap to change.", [](Vector2 c, float k, Color w) { soft::triangle({c.x + k * 0.25f, c.y - k * 0.95f}, {c.x - k * 0.55f, c.y + k * 0.15f}, {c.x + k * 0.1f, c.y + k * 0.15f}, w); soft::triangle({c.x - k * 0.25f, c.y + k * 0.95f}, {c.x + k * 0.55f, c.y - k * 0.15f}, {c.x - k * 0.1f, c.y - k * 0.15f}, w); });
            v.push_back({std::string("TYRE EFFECTS - ") + tyreWord[s.tyreEffect], "How much heat, cold and wear take from the tyres' grip. Tap to change.", [](Vector2 c, float k, Color w) { soft::ring(c, k * 0.6f, k * 0.9f, 0, 360, 60, w); }});
            {
                static const char* p[3] = {"60%", "80%", "100%"};
                v.push_back({std::string("ENGINE POWER - ") + p[s.power], "Less power makes the car easier. Tap to change.", [l = s.power](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l + 1, 3); }});
            }
            break;
        }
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
                for (float x : {-0.4f, 0.4f}) { soft::frame({c.x + (x - 0.22f) * k, c.y - 0.85f * k, 0.44f * k, 1.7f * k}, 4, w); soft::rect({c.x + (x - 0.12f) * k, c.y + (x > 0 ? 0.3f : -0.2f) * k, 0.24f * k, (x > 0 ? 0.45f : 0.95f) * k}, w); }
            });
            onoff("MIRRORED", s.mirrored, "Steering on the right, pedals on the left. Tap to change.", [](Vector2 c, float k, Color w) {
                soft::line({c.x, c.y - k * 0.8f}, {c.x, c.y + k * 0.8f}, 3, w); soft::ring({c.x + k * 0.5f, c.y}, k * 0.28f, k * 0.36f, 0, 360, 30, w); soft::circle({c.x - k * 0.5f, c.y - k * 0.3f}, k * 0.17f, w); soft::circle({c.x - k * 0.5f, c.y + k * 0.3f}, k * 0.22f, w);
            });
            break;
        }
        case OPTIONS: {
            *title = "OPTIONS";
            static const char* q[3] = {"LOW", "MEDIUM", "HIGH"};
            static const char* qa[3] = {"For older phones. Some of it changes with RESTART GAME in the main menu. Tap to change.", "For phones such as the Pixel 8a. Some of it changes with RESTART GAME in the main menu. Tap to change.", "Everything on. Some of it changes with RESTART GAME in the main menu. Tap to change."};
            static const char* vol[5] = {"OFF", "QUIET", "MEDIUM", "LOUD", "FULL"};
            v.push_back({std::string("GRAPHICS - ") + q[s.quality], qa[s.quality], [l = s.quality](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l + 1, 3); }});
            static const char* sz[4] = {"AUTO", "SHARP", "BALANCED", "FAST"};
            static const char* sza[4] = {"The picture gets smaller by itself when the phone can't keep up. Tap to change.", "Always 80% of full size: clearest, and the most work for the phone. Tap to change.", "Always 65% of full size, sharpened. Tap to change.", "Always 50% of full size, sharpened: smoothest and coolest. Tap to change."};
            v.push_back({std::string("RESOLUTION - ") + sz[s.size], sza[s.size], [l = s.size](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l ? 4 - l : 0, 3); }});
            static const char* pc[3] = {"UP TO 60", "EVEN", "30"};
            static const char* pca[3] = {"As many frames as the phone can draw, up to 60 a second: the quickest answer to your steering. Tap to change.", "Always evenly spaced: 60, or 40 or 30 a second where the phone can't hold that. Tap to change.", "30 a second, evenly spaced: the longest play on a battery and the coolest phone. Tap to change."};
            v.push_back({std::string("FRAME RATE - ") + pc[s.pace], pca[s.pace], [l = s.pace](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, 3 - l, 3); }});
            onoff("SAFE GRAPHICS", s.safe, "Only if the 3D picture looks broken on your phone. Needs RESTART GAME in the main menu. Tap to change.", shield);
            onoff("MOTION BLUR", s.motionBlur, "The road streaks past at speed. LOW graphics never has it. Tap to change.", [](Vector2 c, float k, Color w) { for (int i = -1; i <= 1; ++i) soft::line({c.x - k * (i ? 0.5f : 0.8f), c.y + i * k * 0.4f}, {c.x + k * 0.7f, c.y + i * k * 0.4f}, 7, w); });
            static const char* ed[5] = {"AUTO", "OFF", "QUICK", "FINE", "4X MSAA"};
            static const char* eda[5] = {"How stair steps along edges are smoothed: as your graphics level has it. Tap to change.", "No smoothing at all: fastest, edges show their steps. Tap to change.", "The finished picture is smoothed in one quick look. Tap to change.", "Also follows long edges to their ends; a little more work. Tap to change.", "The old way: steadiest thin wires and fences, and by far the most work for the phone. Tap to change."};
            v.push_back({std::string("EDGE SMOOTHING - ") + ed[s.edges], eda[s.edges], [](Vector2 c, float k, Color w) { for (int i = 0; i < 3; ++i) soft::line({c.x + (i - 1.5f) * k * 0.5f, c.y + (0.6f - i * 0.5f) * k}, {c.x + (i - 0.5f) * k * 0.5f, c.y + (0.6f - i * 0.5f) * k}, 6, w); soft::line({c.x - k * 0.75f, c.y + k * 0.85f}, {c.x + k * 0.85f, c.y - k * 0.75f}, 4, w); }});
            v.push_back({std::string("SOUND - ") + vol[s.volume], "Tap to change.", [l = s.volume](Vector2 c, float k, Color w) { bars(c, k * 0.8f, w, l, 4); }});
            static const char* vib[3] = {"OFF", "ON", "NOT ON KERBS"};
            static const char* viba[3] = {"The phone never shakes. Tap to change.", "The phone shakes with the kerbs, a locked wheel, ABS and the grass. Tap to change.", "The phone shakes with a locked wheel, ABS and the grass; the kerbs are only heard. Tap to change."};
            v.push_back({std::string("VIBRATION - ") + vib[s.vibrate], viba[s.vibrate], [](Vector2 c, float k, Color w) { soft::frame({c.x - k * 0.32f, c.y - k * 0.6f, k * 0.64f, k * 1.2f}, 5, w); for (float d : {-1.0f, 1.0f}) soft::line({c.x + d * k * 0.55f, c.y - k * 0.35f}, {c.x + d * k * 0.55f, c.y + k * 0.35f}, 5, w), soft::line({c.x + d * k * 0.78f, c.y - k * 0.2f}, {c.x + d * k * 0.78f, c.y + k * 0.2f}, 5, w); }});
            onoff("SHOW FRAME RATE", s.showFps, "Small figures at the bottom left while driving. Tap to change.", [&ui](Vector2 c, float k, Color w) { ui.text("60", c.x, c.y, k * 1.2f, w, 1, 0); });
            if (!inRace_) v.push_back({"BENCHMARK", "Ten kinds of weather and light in about two minutes: frame rate and temperature.", [](Vector2 c, float k, Color w) { soft::ring(c, k * 0.7f, k * 0.8f, 135, 405, 50, w); soft::line(c, {c.x + k * 0.5f, c.y - k * 0.4f}, 6, w); soft::circle(c, 7, w); }});
            break;
        }
        case PAUSED:
            *title = "PAUSED";
            v = {{"CONTINUE", "Back to the car.", [](Vector2 c, float k, Color w) { soft::triangle({c.x - k * 0.5f, c.y - k * 0.75f}, {c.x - k * 0.5f, c.y + k * 0.75f}, {c.x + k * 0.75f, c.y}, w); }},
                 {"RESTART", "From the grid, with the clock at zero.", again},
                 {"DRIVING AIDS", "How much the car helps you.", shield},
                 {"CONTROLS", "The steering wheel on the glass or two arrows, and how they feel.", wheelIcon},
                 {"OPTIONS", "Picture and sound.", gear},
                 {"QUIT", "Back to the main menu.", leave}};
            break;
        default: break;
    }
    return v;
}

Menu::Out Menu::enter(int i) {
    Settings& s = *s_;
    AssistSettings& a = s.assists;
    changed_ = true;
    auto up = [](int& v, int n) { v = (v + 1) % n; };
    switch (screen_) {
        case MAIN:
            if (i == 4 && (s.quality != view_->startedAs() || s.safe != view_->startedSafe())) return RELAUNCH;
            if (i >= 4) return EXIT;
            go(i == 0 ? CAR : i == 1 ? AIDS : i == 2 ? CONTROLS : OPTIONS);
            break;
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
            else if (i == 7) a.autoDrs = !a.autoDrs;
            else if (i == 8) a.autoBoost = !a.autoBoost;
            else if (i == 9) up(s.tyreEffect, 4);
            else up(s.power, 3);
            if (i < 9) s.preset = 4;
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
            else if (i == 3) s.safe = !s.safe;
            else if (i == 4) s.motionBlur = !s.motionBlur, view_->setPicture(s.size, s.motionBlur);
            else if (i == 5) up(s.edges, 5), view_->setEdges(s.edges);
            else if (i == 6) up(s.volume, 5);
            else if (i == 7) up(s.vibrate, 3);
            else if (i == 8) s.showFps = !s.showFps;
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
    const float W = ui.W(), H = ui.H();
    BeginDrawing();
    ClearBackground(BLACK);
    if (inRace_) drive_->still(ui);
    else {
        // Another car: the old one fades to black, the new one is loaded there once the row has come to rest on it, and fades in.
        const bool other = shownCar_ != s_->car, rest = screen_ != CAR || (grab_ == -1000 && std::fabs(pos_ - s_->car) < 0.02f);
        carFade_ = clampf(carFade_ + (other ? -dt / 0.16f : dt / 0.35f), 0, 1);
        if (shownCar_ < 0 || (other && carFade_ <= 0 && rest)) shownCar_ = s_->car, view_->setCar(s_->car);
        view_->setTyre(s_->tyre);
        view_->studio(dt);
    }
    ui.begin2D();
    // The car (or the track) is the picture; the choices are a column down the right side, bent like the edge of a wheel.
    const float px = W * 0.58f;  // where the column's shade is full
    if (!inRace_ && carFade_ < 1) DrawRectangleRec({0, 0, W + 2, H + 2}, Fade(BLACK, 1 - carFade_ * carFade_ * (3 - 2 * carFade_)));
    if (inRace_) DrawRectangleRec({0, 0, W + 2, H + 2}, Fade(BLACK, 0.45f));
    DrawRectangleGradientH((int)(px - W * 0.14f), 0, (int)(W * 0.14f) + 1, (int)H + 2, Fade(BLACK, 0), Fade(BLACK, 0.86f));
    DrawRectangleRec({px, 0, W - px + 2, H + 2}, Fade(BLACK, 0.86f));
    DrawRectangleGradientV(0, (int)(H * 0.56f), (int)W + 2, (int)(H * 0.20f), Fade(BLACK, 0), Fade(BLACK, 0.80f));
    DrawRectangle(0, (int)(H * 0.56f) + (int)(H * 0.20f), (int)W + 2, (int)(H * 0.24f) + 4, Fade(BLACK, 0.80f));

    std::string title;
    std::vector<Item> v = items(&title);
    const int n = (int)v.size();
    const float fade = clampf(t_ / 0.25f, 0, 1);
    const float row = H * 0.5f, ix = px + W * 0.062f;
    int now = std::clamp(at_[screen_] = std::clamp(current(), 0, n - 1), 0, n - 1);
    // (where the items are doors rather than choices, one tap goes through)
    const bool direct = screen_ == MAIN || screen_ == PAUSED;

    // The chosen one always stands in the middle, large; the others get smaller and closer together away from it.
    constexpr float kNear = 212, kFar = 118;
    auto place = [](float d) { const float a = std::fabs(d); return std::copysign(a < 1 ? a * kNear : kNear + (a - 1) * kFar, d); };
    auto under = [](float y) { const float a = std::fabs(y); return std::copysign(a < kNear ? a / kNear : 1 + (a - kNear) / kFar, y); };

    // the column under the finger
    const Rectangle band = {px - 40, 0, W - px + 40, H};
    int hit = -1;
    bool tapped = false;
    for (const Pointer& p : ui.pointers()) {
        if (p.pressed && grab_ == -1000 && CheckCollisionPointRec(p.pos, band)) grab_ = p.id, grabPos_ = pos_, dragging_ = false, speed_ = 0;
        if (p.id != grab_) continue;
        if (p.down) {
            if (p.moved > 24) dragging_ = true;
            if (dragging_) {
                const float was = pos_;
                pos_ = clampf(grabPos_ - (p.pos.y - p.start.y) / 150, -0.35f, n - 0.65f);
                if (dt > 0) speed_ += ((pos_ - was) / dt - speed_) * 0.35f;
            }
        } else {
            grab_ = -1000;
            if (dragging_) {  // (a flick carries on for a few more)
                const int to = std::clamp((int)std::lround(pos_ + clampf(speed_ * 0.16f, -4, 4)), 0, n - 1);
                if (to != now) chosen(to), now = to;
            } else if (t_ > 0.2f) hit = (int)std::lround(pos_ + under(p.pos.y - row)), tapped = true;
        }
    }
    if (IsKeyPressed(KEY_DOWN)) hit = now + 1;
    if (IsKeyPressed(KEY_UP)) hit = now - 1;
    if (IsKeyPressed(KEY_ENTER)) hit = now;
    if (!(grab_ != -1000 && dragging_)) pos_ += (now - pos_) * (1 - std::exp(-11.0f * dt));

    // what this screen is about, top left
    soft::rect({80, 66, 8, 62}, Fade(kRed, fade));
    ui.text(title, 112, 98, 50, Fade(WHITE, 0.97f * fade), 0, 5);
    static const Screen way[5] = {CAR, WEATHER, TIME, TYRES, EVENT};
    for (int i = 0, at = -1; i < 5; ++i)
        if (way[i] == screen_)
            for (at = 0; at < 5; ++at) soft::rect({112 + at * 74.0f, 148, 62, 5}, at <= i ? Fade(WHITE, 0.9f * fade) : Fade(WHITE, 0.22f * fade));

    for (int i = 0; i < n && screen_ != EVENT; ++i) {
        const float d = i - pos_, far = std::fabs(d), y = row + place(d);
        if (y < -80 || y > H + 80) continue;
        const float near = clampf(1 - far, 0, 1), focus = near * near * (3 - 2 * near), small = 1 - 0.09f * std::min(std::max(far - 1, 0.0f), 4.0f);
        const float edge = clampf((H * 0.5f + 30 - std::fabs(y - row)) / 150, 0, 1);
        const float x = ix - 26 * focus + 9 * std::min(far * far, 16.0f), k = 38 * small + 48 * focus;
        const unsigned char a = (unsigned char)(255 * fade * edge * (0.42f * small + 0.58f * focus));
        v[i].icon({x, y}, k, Color{255, 255, 255, a});
        // a setting stands under its name ("ABS - HIGH"); a long name gets smaller rather than leaving the screen
        const size_t dash = v[i].name.find(" - ");
        const std::string name = v[i].name.substr(0, dash), set = dash == std::string::npos ? "" : v[i].name.substr(dash + 3);
        const float tx = x + k + 38, room = W - tx - 44;
        float size = 32 * small + 30 * focus;
        size = std::min(size, size * room / std::max(ui.textWidth(name, size, 2), 1.0f));
        const float lift = set.empty() ? 0 : 0.42f * size;
        ui.text(name, tx, y - lift, size, Color{255, 255, 255, a}, 0, 2);
        if (!set.empty()) ui.text(set, tx, y - lift + size * 0.92f, size * 0.72f, Color{(unsigned char)(255 - 10 * focus), (unsigned char)(255 - 175 * focus), (unsigned char)(255 - 170 * focus), a}, 0, 2);
    }
    if (screen_ != EVENT) soft::rect({px - 5, row - 78, 10, 156}, Fade(kRed, fade));
    soft::rect({px - 0.75f, 0, 1.5f, H}, Fade(WHITE, 0.20f));

    // the chosen one in words, bottom left
    const Item& it = v[now];
    const float say = fade * clampf(1 - 2.5f * std::fabs(pos_ - now), 0, 1);
    if (screen_ == EVENT) it.icon({px + (W - px) * 0.5f, H * 0.46f}, W * 0.072f, Fade(WHITE, 0.95f * fade));
    if (screen_ == EVENT) ui.text(it.name, 80, H * 0.735f, 52, Fade(WHITE, say), 0, 3);
    {   // (in two lines where it needs them)
        std::string one = it.about, two;
        const float room = px - 80 - W * 0.03f;
        while (ui.textWidth(one, 33, 0.5f) > room) {
            const size_t cut = one.rfind(' ');
            if (cut == std::string::npos) break;
            two = one.substr(cut + 1) + (two.empty() ? "" : " " + two), one.resize(cut);
        }
        ui.text(one, 80, H * 0.79f, 33, Fade(WHITE, 0.68f * say), 0, 0.5f);
        if (!two.empty()) ui.text(two, 80, H * 0.79f + 40, 33, Fade(WHITE, 0.68f * say), 0, 0.5f);
    }

    // buttons under it
    const float by = H - 132, bh = 76;
    float bx = 80;
    bool pressed = false;
    if (screen_ != MAIN) {
        if (ui.round({bx + 38, by + 38}, 38, S_BACK)) pressed = true, back(&out);
        bx += 110;
    }
    auto button = [&](const char* label, bool main) {
        const Rectangle r = {bx, by, 290, bh};
        if (main) soft::rect(r, ui.isDownIn(r) ? Color{160, 20, 28, 255} : kRed);
        const bool hitIt = ui.outlined(r, label);
        bx += 314;
        pressed = pressed || hitIt;
        return hitIt;
    };
    const bool step = screen_ == CAR || screen_ == WEATHER || screen_ == TIME || screen_ == TYRES;
    if (!pressed && step && button("NEXT", true)) out = enter(now);
    if (!pressed && screen_ == EVENT && button("DRIVE", true)) out = enter(now);
    if (!pressed && screen_ == MAIN && button("QUICK START", true)) go(EVENT);
    if (!pressed && screen_ == AIDS && button("VIEW DETAILS", false)) go(AIDS_CUSTOM);
    if (!pressed && screen_ == CONTROLS && button("CUSTOMISE", false)) go(CONTROLS_CUSTOM);
    if (!pressed && screen_ == CAR && button("RANDOM", false)) chosen(GetRandomValue(0, n - 1));
    if (!pressed) {
        if (screen_ == EVENT && tapped) hit = -1;
        if (hit >= 0 && hit < n && hit != now) {
            chosen(hit);
            if (direct && tapped) out = enter(hit);
        } else if (hit == now) out = enter(now);
        else if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACK)) back(&out);
    }
    ui.end2D();
    return out;
}
