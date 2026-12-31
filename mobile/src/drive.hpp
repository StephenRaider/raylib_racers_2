#pragma once
// A practice session: the car, the physics step, the controls, the cameras and the HUD.
#include <cmath>
#include <vector>

#include "assist.hpp"
#include "cars.hpp"
#include "env.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "world.hpp"

class Drive {
public:
    // The world, car library and shader belong to the app. specPath: specs/f1_2013.json
    bool init(const std::string& specPath, World* world, CarLibrary* cars, LitShader* sh, std::string* err);
    void start(Settings* settings);  // puts the car on the grid with the chosen conditions
    // One frame. Returns true when the player leaves to the menu.
    bool frame(UI& ui, float dt);
    void setAutopilot(bool on) { autopilot_ = on; }
    void setCameraOverride(int cam) { settings_->camera = cam; }
    // for tests: what the car is doing
    const rr::CarState& car() const { return cs_; }
    float lapTime() const { return lapTimer_; }
    float bestLap() const { return bestLap_; }
    int laps() const { return laps_; }
    float offTrackTime() const { return offTime_; }
    int wallHits() const { return wallHits_; }
    int resets() const { return resets_; }
    void resetToTrack();
    void setPaused(bool p) { paused_ = p; }
    void setHeadless(bool h) { headless_ = h; }
    float speedKmh() const { return std::fabs(cs_.vx) * 3.6f; }
    float sOnTrack() const { return loc_.s; }
    float lateral() const { return loc_.lateral; }
    bool paused() const { return paused_; }
    float targetKmh() const { return line_.speedAt(loc_.s) * 3.6f; }
    float inBrake() const { return lastInput_.brake; }
    float inThr() const { return lastInput_.throttle; }
    float yawRateDbg() const { return cs_.yawRate; }

private:
    struct Wheel { rr::Vec2 pos; float h = 0; int type = 0; };
    void applyEnv();
    void readControls(UI& ui, float dt, DriverInput* in);
    void autopilotInput(DriverInput* in);
    void physicsStep(const DriverInput& in, float dt);
    void updatePose();
    void updateCamera(float dt);
    void render(UI& ui);
    void drawHud(UI& ui);
    void drawControls(UI& ui);
    void drawPause(UI& ui);
    void drawRain(float dt);
    void drawLine();
    Vector3 worldPos(rr::Vec2 p, float lat, float s) const;

    World* world_ = nullptr;
    CarLibrary* cars_ = nullptr;
    LitShader* sh_ = nullptr;
    Settings* settings_ = nullptr;
    rr::CarParams params_;
    rr::CarState cs_;
    rr::WearRates rates_;
    Assist assist_;
    AssistReport report_;
    RacingLine line_;
    EnvLook env_;
    bool inited_ = false;

    // session
    float simAcc_ = 0, time_ = 0;
    int hint_ = 0;
    rr::TrackLoc loc_;
    float lapTimer_ = 0, lastLap_ = 0, bestLap_ = 0, prevS_ = 0;
    int laps_ = 0;
    float offTime_ = 0;
    int wallHits_ = 0;
    int wheelsOff_ = 0;
    bool paused_ = false, autopilot_ = false;
    bool reverse_ = false;
    float reverseTimer_ = 0;
    Wheel wheels_[4];

    // controls
    float wheelAngle_ = 0, steerCmd_ = 0, throttleCmd_ = 0, brakeCmd_ = 0;
    int wheelPtr_ = -1000, gasPtr_ = -1000, brakePtr_ = -1000, leftPtr_ = -1000, rightPtr_ = -1000;
    float lastAng_ = 0;
    Vector2 floatCentre_{};
    bool floating_ = false;
    DriverInput lastInput_;
    Rectangle wheelRect_{}, gasRect_{}, brakeRect_{}, leftRect_{}, rightRect_{};

    // pose and camera
    Vector3 carPos_{}, fwd_{1, 0, 0}, left_{0, 0, -1}, up_{0, 1, 0};
    Camera3D cam_{};
    float camYaw_ = 0;
    bool camInit_ = false;
    Vector3 camPos_{};
    std::vector<Vector3> rain_;
    float hudFlash_ = 0;
    float shotTimer_ = 0;
    int pauseTab_ = 0;
    bool exit_ = false, headless_ = false;
    float stuck_ = 0;
    int resets_ = 0;
    float rainDt_ = 0;
};
