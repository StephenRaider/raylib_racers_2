#pragma once
// RR2's drop-in for the RR1 viewer's Renderer (apps/viewer/renderer.hpp includes this when built
// with RR2_RENDERER): the same few calls, but the picture comes from the PBR renderer, the 3D
// track and the 2013 cars. The menu, HUD, testing screens, director and sound are RR1's, unchanged.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "raylib.h"
#include "gfx.hpp"
#include "presets.hpp"
#include "race.hpp"

// Follow, cinematic, trackside TV, helicopter, top-down, free orbit, dynamic follow (dynamic_cam.hpp).
// CAM_DIRECTOR is the viewer's TV director picking cars and shots; the renderer only sees the shot it picked.
// (the director is the last mode, so the C key reaches it after all the others)
enum CamMode { CAM_CHASE = 0, CAM_CINEMATIC, CAM_TV, CAM_HELI, CAM_TOP, CAM_ORBIT, CAM_DYNAMIC, CAM_TCAM, CAM_NOSE, CAM_DIRECTOR, CAM_COUNT };
const char* camName(CamMode mode);

struct ViewOptions {
    bool showPaths = true;    // robots' debug_path polylines (not drawn by this renderer yet)
    bool showSensors = false; // focused car's range finders (not drawn yet)
    bool tvLook = false;      // as if watched on television (X)
    int quality = 2;          // 0 low .. 2 high: the MSAA level and shadow detail
};

Color teamColor(int carIndex);
Color teamAccent(int carIndex);

// The loaded exhaust impulse response for the V8's sound (empty if the file is missing).
std::vector<float> loadExhaustImpulse(const std::string& assetsDir);
// The car's height above the road's datum, for sound positioning on hills (set once a renderer exists).
float carHeightForSound(const rr::Car& car);

class Renderer {
public:
    // The cars come from assetsDir/cars/f1_2013_NN; the track, materials and sky from assetsDir.
    bool init(const rr::Track& track, unsigned seed, const std::string& assetsDir, std::string* err);
    void shutdown();

    void updateCamera(const rr::Race& race, int focus, CamMode mode, float dt);
    Rectangle carBox(int focus) const;  // where that car stands on the screen (empty behind the camera)
    // The cars in the picture, for labels: the point above each car's roof on the screen, how long the car looks there (px),
    // and whether it is in plain sight or behind something;
    // above: the camera looks down on it (at is then the middle of the car).
    struct CarMark { int car; Vector2 at; float size; bool seen, above; };
    std::vector<CarMark> carMarks() const;
    float angleHeld() const;  // s the trackside camera on air has been on
    void draw(const rr::Race& race, int focus, const ViewOptions& opt);
    // RR_CAM_STATS (cam_stats.hpp): after updateCamera, in place of draw; and the figures at the end.
    void sampleCamera(const rr::Race& race, int focus, CamMode mode, float dt);
    void reportCamera(const std::string& track) const;
    void stepEffects(const rr::Race& race, float dt);  // skid marks, tyre tracks, dust, the rubber on the line and lock-up tyre smoke
    // Sky and lighting, as in rr_trackview: the next sky (and its sun), a turn of the sky about the
    // vertical (radians) and a factor on the exposure.
    void adjustLighting(bool nextSky, float turn, float exposureFactor);
    // 0 partly cloudy, 1 mud road, 2 overcast, 3 sunny haze, 4 broadcast, then the presets of assets/presets
    void setLook(int look);
    // A weather and time-of-day preset by name (assets/presets/<name>.json); false if there is none. Picture only.
    bool setPreset(const std::string& name);
    std::string defaultPreset() const;  // what assets/presets/tracks.json names for this track, or ""

    // For phones (mobile/): what the picture may cost. init() reads msaa, detail and the shadow maps, the rest can change
    // at any time. As it stands, this is the desktop's.
    struct Budget {
        float nearReach = 1, farReach = 1;  // how far the full trees and fine ground reach, and the far trees
        float treeReach = 1;                              // phones: where trees get simpler: these distances times this
        float scale = 1;                                  // the 3D picture's size, a fraction of the screen's
        float room = 0;                                   // the largest `scale` to expect: the targets are made that large (phones)
        int msaa = 4, detail = 2;                         // detail: see gfx::Renderer::setBudget
        int nearMap = 4096, farMap = 2048, carMap = 2048;
        bool ao = true, motionBlur = true, hazeBlur = true;
        int edges = 0;                                    // phones: smooth the edges of the finished picture, 1 quickly, 2 finely; then msaa can be 1
        float upscale = 0;                                // see gfx::PostParams
        unsigned leaveOut = 0;                            // to find out what costs what: 1 trees, 2 scenery, 4 cars, 8 shadows, 16 sky and fences, 32 what lies over the picture, 64 the hidden sets, 128 the cars' shadow, 256 wet road and floodlights
        bool compact = false;                             // see gfx::Renderer::setTargets
        int lights = 24;                                  // floodlights and rear lights that shine in wet or worn road (24 at most)
        bool farWhole = false;                            // phones, read by init(): the far shadow map drawn once for the whole circuit
        int nearEvery = 2;                                // phones: the near shadow map is drawn every so many frames (gfx::Renderer::beginNearShadows)
        int keepCars = 0;                                 // with one car: how many earlier ones stay loaded
        bool tvCameras = true;                            // place the trackside cameras
    } budget;
    // A preset of one's own making (a wet night), and those in assets/presets to make it from.
    void setPreset(const Preset& p);
    const std::vector<Preset>& presets() const;
    // Car `focus` on its own in a dark room (sky: a file of its own), from `camera`; for menus.
    bool enterStudio(const std::string& skyDir, const std::string& sky);  // (setPreset() leaves it)
    void drawStudio(const rr::Race& race, int focus);
    Vector3 carOrigin(int focus) const;
    float groundHeight(float x, float z) const;

    std::function<void()> overlay3d;  // drawn in the scene with rlgl's own shader, depth tested (the racing line)

    Camera3D camera{};

    Renderer();
    ~Renderer();

    struct Impl;  // (public so the sound's car-height hook can see it)

private:
    void fitTargets();
    std::unique_ptr<Impl> p_;
};
