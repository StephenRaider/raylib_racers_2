// Raylib Racers GO: practice mode on one track, with all the 2013 cars, for phones.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "cars.hpp"
#include "drive.hpp"
#include "menu.hpp"
#include "platform.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "world.hpp"

namespace {

#if defined(RR_ANDROID)
const std::string kRoot = "";  // the APK's asset folder
// The track and spec readers use std::ifstream, which cannot see inside the APK: copy them out first.
std::string readable(const std::string& rel) {
    const std::string dst = std::string(rrDataDir()) + "/" + rel.substr(rel.find_last_of('/') + 1);
    int n = 0;
    unsigned char* d = LoadFileData(rel.c_str(), &n);
    if (!d) return rel;
    if (FILE* f = std::fopen(dst.c_str(), "wb")) { std::fwrite(d, 1, n, f); std::fclose(f); }
    UnloadFileData(d);
    return dst;
}
#else
const std::string kRoot = RR_ROOT_DIR;
std::string readable(const std::string& rel) { return kRoot + "/" + rel; }
#endif

struct Args {
    std::string shot;         // save a screenshot to this file and quit
    std::string screen = "menu";
    int tab = 0, frames = 40;
    int w = 2400, h = 1080;
    int cam = -1, weather = -1, tod = -1, car = -1, quality = -1, control = -1, preset = -1, tyre = -1;
    bool autopilot = false, headless = false, fixed = false;
    float seconds = 0;        // run the sim this long (with --autopilot) before the screenshot / report
    int laps = 0;             // run until this many laps are done
    bool noSave = false;
    bool pause = false, trace = false;
    float startS = -1;
};

Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        auto is = [&](const char* k) { return !std::strcmp(argv[i], k); };
        auto next = [&]() { return i + 1 < argc ? argv[++i] : ""; };
        if (is("--shot")) a.shot = next();
        else if (is("--screen")) a.screen = next();
        else if (is("--tab")) a.tab = std::atoi(next());
        else if (is("--frames")) a.frames = std::atoi(next());
        else if (is("--size")) { std::sscanf(next(), "%dx%d", &a.w, &a.h); }
        else if (is("--cam")) a.cam = std::atoi(next());
        else if (is("--weather")) a.weather = std::atoi(next());
        else if (is("--time")) a.tod = std::atoi(next());
        else if (is("--car")) a.car = std::atoi(next());
        else if (is("--quality")) a.quality = std::atoi(next());
        else if (is("--control")) a.control = std::atoi(next());
        else if (is("--preset")) a.preset = std::atoi(next());
        else if (is("--tyre")) a.tyre = std::atoi(next());
        else if (is("--autopilot")) a.autopilot = true;
        else if (is("--headless")) a.headless = true;
        else if (is("--fixed")) a.fixed = true;
        else if (is("--seconds")) a.seconds = (float)std::atof(next());
        else if (is("--laps")) a.laps = std::atoi(next());
        else if (is("--nosave")) a.noSave = true;
        else if (is("--pause")) a.pause = true;
        else if (is("--trace")) a.trace = true;
        else if (is("--start-s")) a.startS = (float)std::atof(next());
    }
    return a;
}

}  // namespace

int main(int argc, char** argv) {
    Args args;
#if !defined(RR_ANDROID)
    args = parse(argc, argv);
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(args.w, args.h, "Raylib Racers GO");
    SetTargetFPS(args.shot.empty() && !args.fixed ? 60 : 0);
#else
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(0, 0, "Raylib Racers GO");
    SetTargetFPS(60);
#endif
    SetExitKey(KEY_NULL);
    InitAudioDevice();

    const std::string assets = kRoot.empty() ? "assets" : kRoot + "/assets";
    UI ui;
    ui.init(assets + "/fonts/DejaVuSans-Bold.ttf");
    LitShader sh;
    if (!sh.load()) { std::fprintf(stderr, "shader failed\n"); return 1; }
    CarLibrary cars;
    cars.init(assets);
    World world;
    std::string err;
    if (!world.load(readable("tracks/spa.trk"), &err)) { std::fprintf(stderr, "track: %s\n", err.c_str()); return 1; }
    Drive drive;
    if (!drive.init(readable("specs/f1_2013.json"), &world, &cars, &sh, &err)) { std::fprintf(stderr, "spec: %s\n", err.c_str()); return 1; }
    Menu menu;
    menu.init(&sh, &cars);

    Settings settings;
    if (!args.noSave) loadSettings(settings);
    if (args.cam >= 0) settings.camera = args.cam;
    if (args.weather >= 0) settings.weather = args.weather;
    if (args.tod >= 0) settings.tod = args.tod;
    if (args.car >= 0) settings.car = args.car;
    if (args.quality >= 0) settings.quality = args.quality;
    if (args.control >= 0) settings.control = args.control;
    if (args.preset >= 0) applyPreset(settings, args.preset);
    if (args.tyre >= 0) settings.tyre = args.tyre;
    menu.tab = args.tab;

    bool inDrive = args.screen == "drive";
    if (inDrive) {
        drive.start(&settings);
        drive.setAutopilot(args.autopilot);
        drive.setHeadless(args.headless);
        if (args.pause) drive.setPaused(true);
    }
    int frame = 0;
    float simTime = 0;
    const char* last = "";
    (void)last;
    while (!WindowShouldClose()) {
        ui.beginFrame();
        const float dt = args.fixed ? 1.0f / 60.0f : GetFrameTime();
        if (inDrive) {
            const bool exitToMenu = drive.frame(ui, dt);
            simTime += dt;
            if (args.trace && (frame % 30) == 0) std::printf("t=%.0f s=%.0f v=%.0f lat=%.1f lap=%d off=%.1f wall=%d vt=%.0f br=%.2f th=%.2f\n", simTime, drive.sOnTrack(), drive.speedKmh(), drive.lateral(), drive.laps(), drive.offTrackTime(), drive.wallHits(), drive.targetKmh(), drive.inBrake(), drive.inThr());
            if (exitToMenu) {
                inDrive = false;
                if (!args.noSave) saveSettings(settings);
                cars.trim(settings.car);
            }
            if (args.laps > 0 && drive.laps() >= args.laps + 1) break;
            if (args.seconds > 0 && simTime >= args.seconds) {
                if (args.shot.empty()) break;
            }
        } else {
            if (menu.frame(ui, settings, dt)) {
                if (!args.noSave) saveSettings(settings);
                inDrive = true;
                drive.start(&settings);
                drive.setAutopilot(args.autopilot);
                drive.setHeadless(args.headless);
            }
        }
        ++frame;
        if (!args.shot.empty() && frame >= args.frames && (args.seconds <= 0 || simTime >= args.seconds)) {
            Image img = LoadImageFromScreen();
            ExportImage(img, args.shot.c_str());
            UnloadImage(img);
            break;
        }
    }
    if (args.autopilot || args.laps > 0) {
        std::printf("sim %.1fs laps %d best %.3f off %.1fs wall %d resets %d speed %.0f km/h s %.0f lat %.1f\n", simTime, drive.laps(), drive.bestLap(),
                    drive.offTrackTime(), drive.wallHits(), drive.resets(), drive.speedKmh(), drive.sOnTrack(), drive.lateral());
    }
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
