#include "menu.hpp"

#include <cmath>
#include <cstdio>

#include "rlgl.h"

namespace {
const char* kTabs[5] = {"DRIVE", "CAR", "CONDITIONS", "CONTROLS", "ASSISTS"};
std::string carName(const CarLibrary& c, int i) {
    char b[48];
    std::snprintf(b, sizeof b, "TEAM %02d", i + 1);
    (void)c;
    return b;
}
const char* kColourNames[11] = {"Red", "Silver", "Navy", "Orange", "Black", "Blue", "Green", "Papaya", "Scarlet", "Blue", "Maroon"};
}  // namespace

void Menu::init(LitShader* sh, CarLibrary* cars) {
    sh_ = sh;
    cars_ = cars;
    studio_ = makeEnv(W_CLEAR, T_NOON);
    studio_.sunDir = Vector3Normalize({0.5f, 0.75f, 0.65f});
    studio_.sunColor = {1.15f, 1.1f, 1.0f};
    studio_.skyAmbient = {0.62f, 0.64f, 0.70f};
    studio_.groundAmbient = {0.22f, 0.20f, 0.20f};
    studio_.fog = {14, 14, 18, 255};
    studio_.fogStart = 40;
    studio_.fogEnd = 90;
    studio_.exposure = 1.0f;
}

void Menu::drawScene(UI& ui, Settings& s, float dt) {
    angle_ += dt * 0.35f;
    ClearBackground({14, 14, 18, 255});
    Camera3D cam{};
    const float aspect = ui.W() / ui.H();
    // car sits right of centre: shift the view target sideways
    cam.fovy = 34;
    cam.projection = CAMERA_PERSPECTIVE;
    cam.up = {0, 1, 0};
    const float shift = 0.36f * (aspect / 1.78f);
    const float r = 8.6f;
    const Vector3 c = {std::sin(angle_) * r, 1.7f, std::cos(angle_) * r};
    const Vector3 right = {std::cos(angle_), 0, -std::sin(angle_)};
    cam.position = Vector3Add(c, Vector3Scale(right, -shift * 6.0f));
    cam.target = Vector3Add({0, 0.5f, 0}, Vector3Scale(right, -shift * 6.0f));
    rlSetClipPlanes(0.3, 200.0);
    BeginMode3D(cam);
    sh_->setEnv(studio_);
    sh_->setCamera(cam.position);
    sh_->setHeadlights({0, 0, 0}, {0, 0, 1}, 0);
    // floor: a dark disc with a red ring
    DrawCylinder({0, -0.05f, 0}, 5.2f, 5.2f, 0.05f, 64, {26, 26, 32, 255});
    DrawCylinder({0, -0.04f, 0}, 5.25f, 5.25f, 0.03f, 64, {226, 30, 38, 255});
    DrawCylinder({0, -0.035f, 0}, 5.1f, 5.1f, 0.035f, 64, {22, 22, 28, 255});
    Matrix m = MatrixIdentity();  // model frame: +Z forward, +X left, +Y up, so the model's frame is the world frame
    sh_->setSpecular(0.5f);
    cars_->draw(s.car, m, 0.0f, 0.0f, *sh_);
    sh_->setSpecular(0.0f);
    EndMode3D();
}

bool Menu::frame(UI& ui, Settings& s, float dt) {
    if (shownCar_ != s.car) {
        cars_->trim(s.car);
        shownCar_ = s.car;
    }
    BeginDrawing();
    drawScene(ui, s, dt);
    ui.begin2D();
    const float W = ui.W(), H = ui.H();
    const Palette& P = ui.pal();
    // title block
    DrawRectangle(0, 0, 14, 150, P.red);
    ui.text("RAYLIB RACERS", 44, 34, 46, P.white);
    ui.text("PRACTICE", 48, 92, 30, P.grey);
    drawTabs(ui, s);
    const Rectangle content = {470, 40, 880, H - 80};
    switch (tab) {
        case 0: tabDrive(ui, s, content); break;
        case 1: tabCar(ui, s, content); break;
        case 2: tabConditions(ui, s, content); break;
        case 3: tabControls(ui, s, content); break;
        default: tabAssists(ui, s, content); break;
    }
    // swipe on the car to change it
    const Rectangle showArea = {1380, 120, W - 1380, H - 360};
    for (const Pointer& p : ui.pointers())
        if (p.released && CheckCollisionPointRec(p.start, showArea) && std::fabs(p.pos.x - p.start.x) > 120 && std::fabs(p.pos.y - p.start.y) < 160) {
            s.car = (s.car + (p.pos.x < p.start.x ? 1 : 10)) % 11;
        }
    bool start = false;
    const Rectangle bStart = {W - 560, H - 150, 520, 110};
    if (ui.button(bStart, "START", true, 56)) start = true;
    ui.text(carName(*cars_, s.car) + "  /  " + kColourNames[s.car], W - 300, H - 200, 32, P.grey, 1);
    ui.end2D();
    EndDrawing();
    return start || IsKeyPressed(KEY_ENTER);
}

void Menu::drawTabs(UI& ui, Settings& s) {
    (void)s;
    const Palette& P = ui.pal();
    for (int i = 0; i < 5; ++i) {
        const Rectangle r = {30, 220.0f + i * 112, 410, 98};
        const bool sel = tab == i;
        ui.panel(r, sel ? P.red : P.panel, 0.12f);
        if (!sel) ui.outline(r, P.line, 2, 0.12f);
        ui.text(kTabs[i], r.x + 34, r.y + 26, 44, P.white);
        if (ui.tapped(r)) tab = i;
    }
}

static void card(UI& ui, Rectangle r, const char* title, const std::string& value, bool* tap) {
    const Palette& P = ui.pal();
    ui.panel(r, P.panel);
    ui.outline(r, P.line, 2);
    ui.text(title, r.x + 28, r.y + 14, 28, P.grey);
    ui.text(value, r.x + 28, r.y + 50, 46, P.white);
    *tap = ui.tapped(r);
}

void Menu::tabDrive(UI& ui, Settings& s, Rectangle r) {
    const Palette& P = ui.pal();
    ui.text("PRACTICE", r.x, r.y, 56, P.white);
    ui.text("Free driving, no race. Pick a car, the weather and your aids.", r.x, r.y + 70, 28, P.grey);
    bool t;
    float y = r.y + 140;
    ui.panel({r.x, y, r.width, 170}, P.panel);
    ui.outline({r.x, y, r.width, 170}, P.line, 2);
    DrawRectangle((int)r.x, (int)y + 18, 10, 134, P.red);
    ui.text("ARDENNES RING", r.x + 40, y + 22, 54, P.white);
    ui.text("6.9 km  -  fast, hilly, forest circuit", r.x + 40, y + 96, 30, P.grey);
    y += 190;
    char b[96];
    card(ui, {r.x, y, 430, 130}, "CAR", carName(*cars_, s.car), &t); if (t) tab = 1;
    std::snprintf(b, sizeof b, "%s, %s", weatherName(s.weather), timeName(s.tod));
    card(ui, {r.x + 450, y, 430, 130}, "CONDITIONS", b, &t); if (t) tab = 2;
    y += 150;
    card(ui, {r.x, y, 430, 130}, "CONTROLS", s.control == 0 ? "Steering wheel" : "Buttons", &t); if (t) tab = 3;
    card(ui, {r.x + 450, y, 430, 130}, "ASSISTS", presetName(s.preset), &t); if (t) tab = 4;
    y += 150;
    static const char* tn[3] = {"Soft", "Medium", "Hard"};
    card(ui, {r.x, y, 430, 130}, "TYRES", std::string(tn[s.tyre - 1]) + (s.tyreWear ? ", wear on" : ""), &t); if (t) tab = 2;
    static const char* pw[3] = {"60%", "80%", "100%"};
    card(ui, {r.x + 450, y, 430, 130}, "ENGINE POWER", pw[s.power], &t); if (t) tab = 1;
}

void Menu::tabCar(UI& ui, Settings& s, Rectangle r) {
    const Palette& P = ui.pal();
    ui.text("SELECT CAR", r.x, r.y, 56, P.white);
    ui.text("Swipe the car, or tap a colour.", r.x, r.y + 70, 28, P.grey);
    // big arrows
    if (ui.button({r.x, r.y + 140, 200, 120}, "<", false, 70)) s.car = (s.car + 10) % 11;
    if (ui.button({r.x + 680, r.y + 140, 200, 120}, ">", false, 70)) s.car = (s.car + 1) % 11;
    ui.text(carName(*cars_, s.car), r.x + 440, r.y + 150, 64, P.white, 1);
    ui.text(std::to_string(s.car + 1) + " / 11", r.x + 440, r.y + 224, 30, P.grey, 1);
    // swatches
    for (int i = 0; i < 11; ++i) {
        const Rectangle sw = {r.x + (i % 6) * 146.0f, r.y + 300 + (i / 6) * 120.0f, 130, 100};
        ui.panel(sw, cars_->info(i).colour, 0.15f);
        if (s.car == i) ui.outline(sw, P.white, 6, 0.15f);
        else ui.outline(sw, {0, 0, 0, 160}, 2, 0.15f);
        if (ui.tapped(sw)) s.car = i;
    }
    ui.text("ENGINE POWER", r.x, r.y + 570, 30, P.grey);
    static const char* pw[3] = {"60%", "80%", "100%"};
    for (int i = 0; i < 3; ++i)
        if (ui.chip({r.x + i * 292.0f, r.y + 610, 280, 90}, pw[i], s.power == i)) s.power = i;
    ui.text("Lower power is easier to drive.", r.x, r.y + 716, 26, P.grey);
}

void Menu::tabConditions(UI& ui, Settings& s, Rectangle r) {
    const Palette& P = ui.pal();
    ui.text("CONDITIONS", r.x, r.y, 56, P.white);
    float y = r.y + 90;
    ui.text("WEATHER", r.x, y, 28, P.grey);
    y += 40;
    for (int i = 0; i < 4; ++i) if (ui.chip({r.x + i * 222.0f, y, 210, 84}, weatherName(i), s.weather == i, 30)) s.weather = i;
    y += 120;
    ui.text("TIME OF DAY", r.x, y, 28, P.grey);
    y += 40;
    for (int i = 0; i < 4; ++i) if (ui.chip({r.x + i * 222.0f, y, 210, 84}, timeName(i), s.tod == i, 30)) s.tod = i;
    y += 120;
    ui.text("TYRES", r.x, y, 28, P.grey);
    y += 40;
    static const char* tn[3] = {"Soft", "Medium", "Hard"};
    for (int i = 0; i < 3; ++i) if (ui.chip({r.x + i * 296.0f, y, 284, 84}, tn[i], s.tyre == i + 1, 30)) s.tyre = i + 1;
    y += 104;
    ui.toggle({r.x, y, r.width, 76}, "Tyre wear", &s.tyreWear);
    y += 100;
    ui.text("GRAPHICS", r.x, y, 28, P.grey);
    y += 40;
    static const char* qn[3] = {"Low", "Medium", "High"};
    for (int i = 0; i < 3; ++i) if (ui.chip({r.x + i * 296.0f, y, 284, 84}, qn[i], s.quality == i, 30)) s.quality = i;
}

void Menu::tabControls(UI& ui, Settings& s, Rectangle r) {
    const Palette& P = ui.pal();
    ui.text("CONTROLS", r.x, r.y, 56, P.white);
    float y = r.y + 90;
    if (ui.chip({r.x, y, 430, 100}, "Steering wheel", s.control == 0, 34)) s.control = 0;
    if (ui.chip({r.x + 450, y, 430, 100}, "Buttons", s.control == 1, 34)) s.control = 1;
    y += 130;
    char b[32];
    if (s.control == 0) {
        std::snprintf(b, sizeof b, "%d deg", (int)(90 + 180 * s.wheelLock));
        ui.slider({r.x, y, r.width, 110}, "Wheel turn to full lock", &s.wheelLock, b);
        y += 130;
        std::snprintf(b, sizeof b, "%d%%", (int)(s.wheelReturn * 100));
        ui.slider({r.x, y, r.width, 110}, "Wheel return speed", &s.wheelReturn, b);
        y += 130;
        ui.toggle({r.x, y, r.width, 80}, "Wheel appears under thumb", &s.floatingWheel);
        y += 100;
    } else {
        std::snprintf(b, sizeof b, "%d%%", (int)(s.buttonSpeed * 100));
        ui.slider({r.x, y, r.width, 110}, "Steering speed", &s.buttonSpeed, b);
        y += 130;
    }
    ui.toggle({r.x, y, r.width, 80}, "Left-handed layout", &s.leftHanded);
    y += 110;
    ui.text(s.control == 0 ? "Slide your thumb round the wheel. Let go and it returns to centre." : "Hold a button to steer. Let go and the car straightens.", r.x, y, 26, P.grey);
}

void Menu::tabAssists(UI& ui, Settings& s, Rectangle r) {
    const Palette& P = ui.pal();
    ui.text("DRIVER AIDS", r.x, r.y, 56, P.white);
    float y = r.y + 84;
    for (int i = 0; i < 4; ++i)
        if (ui.chip({r.x + i * 222.0f, y, 210, 80}, presetName(i), s.preset == i, 30)) applyPreset(s, i);
    y += 100;
    AssistSettings& a = s.assists;
    const std::vector<std::string> lv = {"OFF", "LOW", "MED", "HIGH"};
    bool ch = false;
    auto row = [&](const char* name, const char* about, int* v) {
        ui.text(name, r.x, y + 2, 32, P.white);
        ui.text(about, r.x, y + 38, 22, P.grey);
        ch |= ui.segmented({r.x + 330, y, 550, 68}, lv, v);
        y += 84;
    };
    row("ABS", "Stops the wheels locking", &a.abs);
    row("Traction control", "Stops wheelspin", &a.tc);
    row("Stability control", "Catches slides", &a.stability);
    row("Steering help", "Less lock at speed", &a.steering);
    row("Corner braking", "Brakes for corners", &a.autoBrake);
    ch |= ui.toggle({r.x, y, 430, 70}, "Auto gas", &a.autoThrottle);
    ch |= ui.toggle({r.x + 450, y, 430, 70}, "Racing line", &a.line);
    if (ch) s.preset = 4;
}
