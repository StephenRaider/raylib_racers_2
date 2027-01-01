#pragma once
#include <functional>
// A practice session: the start sequence, the car, the physics step, the controls and the driving screen.
#include <string>
#include <vector>

#include "assist.hpp"
#include "settings.hpp"
#include "tyre_sound.hpp"
#include "sim.hpp"
#include "ui.hpp"
#include "view.hpp"

class Drive {
public:
    bool init(const std::string& specPath, std::string* err);
    const rr::CarParams& params() const { return params_; }
    void setView(View* v) { view_ = v; tyreSound_.init(); }
    ~Drive() { tyreSound_.shutdown(); }
    void setMap(const rr::Track& tr);  // the outline
    void start(Settings* settings, bool intro = true, const std::function<void(float, const char*)>& step = {});  // the car on the grid, in the chosen conditions
    void applySettings();                               // after a change in the pause menu
    enum Out { STAY, PAUSE };
    Out frame(UI& ui, float dt);     // moves, draws the track and the driving screen
    void frozen(UI& ui, bool display);  // nothing moves; for measuring (lab.hpp)
    std::function<void()> others;       // called once the car's state is out: puts more cars on the road (the same)
    void still(UI& ui);              // the picture as it is, for the pause menu
    void resetToTrack();
    void setAutopilot(bool on) { autopilot_ = on; }
    void setHeadless(bool h) { headless_ = h; }
    void drawMap(UI& ui, Rectangle r, bool car, float thick, Color c);
    void skipIntro();
    bool clean = false;  // for the loading pictures: without the driving display
    void skipTime(float t) { phaseT_ += t; }  // for tests
    enum Phase { SHOTS, GRID, RUN };
    Phase phase() const { return phase_; }

    // for tests: what the car is doing
    const rr::CarState& car() const { return cs_; }
    float lapTime() const { return lapTimer_; }
    float bestLap() const { return bestLap_; }
    int laps() const { return laps_; }
    float offTrackTime() const { return offTime_; }
    int wallHits() const { return wallHits_; }
    int resets() const { return resets_; }
    float speedKmh() const { return std::hypot(cs_.vx, cs_.vy) * 3.6f; }
    float sOnTrack() const { return loc_.s; }
    float lateral() const { return loc_.lateral; }
    float steerCmd() const { return steerCmd_; }
    const DriverInput& input() const { return lastInput_; }
    void placeAt(float s, float speed = 0);

private:
    struct Touch;  // where the controls are on this screen
    const rr::Track& track() const { return view_->race.track(); }
    void readControls(UI& ui, float dt, DriverInput* in);
    Touch layout(const UI& ui) const;
    void shakeCamera(float dt);  // the nose dips under braking, the kerbs are felt
    void publish(float ahead);  // the car's state for the renderer and the sound
    void drawLine();
    void introShot(float t);
    void drawHud(UI& ui, float hints);
    void drawFigures(UI& ui, float left, float right);  // beside the car; left, right: how far the controls reach in
    void drawIntro(UI& ui, float t);

    View* view_ = nullptr;
    Settings* settings_ = nullptr;
    CarSim sim_;  // the car on the road; the names below are its parts
    rr::CarParams& params_ = sim_.params;
    rr::CarState& cs_ = sim_.car;
    const AssistReport& report_ = sim_.report;
    const RacingLine& line_ = sim_.line;
    const rr::TrackLoc& loc_ = sim_.loc;
    const float &grip_ = sim_.grip, &lapTimer_ = sim_.lapTimer, &lastLap_ = sim_.lastLap, &bestLap_ = sim_.bestLap, &offTime_ = sim_.offTime;
    const int &laps_ = sim_.laps, &wallHits_ = sim_.wallHits, &wheelsOff_ = sim_.wheelsOff;
    const int (&wheelType_)[4] = sim_.wheelType;
    const float (&wheelLat_)[4] = sim_.wheelLat;
    const bool &timing_ = sim_.timing, &reverse_ = sim_.reverse;
    float lineV_ = 0;            // the speed that colours the line, smoothed

    // session
    Phase phase_ = RUN;
    float phaseT_ = 0;
    double time_ = 0;
    float simAcc_ = 0;
    int resets_ = 0;
    bool autopilot_ = false, headless_ = false;
    float stuck_ = 0;

    // controls; steering: + = left, as in the simulation. The wheel's angle: clockwise, rad.
    float wheelAngle_ = 0, steerCmd_ = 0, throttleCmd_ = 0, brakeCmd_ = 0;
    int wheelPtr_ = -1000;
    Vector2 wheelLast_{}, wheelAt_{};
    bool wheelMoved_ = false;
    DriverInput lastInput_;
    bool arrowL_ = false, arrowR_ = false, boostHeld_ = false, drsHeld_ = false;
    TyreSound tyreSound_;
    Haptics haptics_;
    float dive_ = 0, kerb_ = 0, shakeT_ = 0;
    float camNote_ = 0;
    std::vector<Vector2> map_;  // the track's outline, 0..1
    float mapAspect_ = 1;
    std::vector<float> fps_;
    struct Figures { float x = 0, y = 0, half = 0, rpm = 0, g = 0; int camera = -1; } figures_;

    friend class Menu;
};
std::string fmtTime(float t);
