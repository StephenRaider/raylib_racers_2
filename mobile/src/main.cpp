// Raylib Racers GO: practice on one track with all the 2013 cars, for phones.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

#include "drive.hpp"
#include "gfx.hpp"
#include "loading.hpp"
#include "menu.hpp"
#include "parallel.hpp"
#include "platform.hpp"
#include "settings.hpp"
#include "ui.hpp"
#include "view.hpp"
#include "rlgl.h"

namespace {

// For tests on a computer; see mobile/README.md.
struct Args {
    std::string shot, touch;
    int screen = -1;          // a Menu::Screen, or 100: straight to the track
    int frames = 3, w = 1200, h = 540;
    int cam = -1, weather = -1, tod = -1, car = -1, quality = -1, control = -1, preset = -1, tyre = -1, item = -1, phaseMs = 0, loading = -1;
    bool autopilot = false, headless = false, intro = false, trace = false, pause = false, clean = false;
    float seconds = 0, startS = -1, speed = 0;
    int laps = 0;
};

Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        auto is = [&](const char* k) { return !std::strcmp(argv[i], k); };
        auto next = [&]() { return i + 1 < argc ? argv[++i] : ""; };
        struct { const char* k; int* v; } ints[] = {{"--screen", &a.screen}, {"--frames", &a.frames}, {"--cam", &a.cam}, {"--weather", &a.weather},
            {"--time", &a.tod}, {"--car", &a.car}, {"--quality", &a.quality}, {"--control", &a.control}, {"--preset", &a.preset}, {"--tyre", &a.tyre}, {"--laps", &a.laps}, {"--item", &a.item}, {"--phase-ms", &a.phaseMs}, {"--loading", &a.loading}};
        bool done = false;
        for (auto& k : ints)
            if (is(k.k)) *k.v = std::atoi(next()), done = true;
        if (done) continue;
        if (is("--shot")) a.shot = next();
        else if (is("--touch")) a.touch = next();
        else if (is("--drive")) a.screen = 100;
        else if (is("--size")) std::sscanf(next(), "%dx%d", &a.w, &a.h);
        else if (is("--autopilot")) a.autopilot = true;
        else if (is("--headless")) a.headless = true;
        else if (is("--intro")) a.intro = true;
        else if (is("--trace")) a.trace = true;
        else if (is("--clean")) a.clean = true;
        else if (is("--pause")) a.pause = true;
        else if (is("--seconds")) a.seconds = (float)std::atof(next());
        else if (is("--start-s")) a.startS = (float)std::atof(next());
        else if (is("--speed")) a.speed = (float)std::atof(next());
    }
    return a;
}

// "x0,y0,x1,y1,t0,t1;..." in shares of the screen: fingers that go down at t0, slide and lift at t1.
std::vector<std::pair<int, Vector2>> fingers(const std::string& script, float t) {
    std::vector<std::pair<int, Vector2>> out;
    int id = 0;
    for (size_t at = 0; at < script.size(); ++id) {
        float v[6] = {};
        std::sscanf(script.c_str() + at, "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
        if (t >= v[4] && t <= v[5]) {
            const float u = (t - v[4]) / std::max(v[5] - v[4], 1e-3f);
            out.push_back({id, {(v[0] + (v[2] - v[0]) * u) * GetScreenWidth(), (v[1] + (v[3] - v[1]) * u) * GetScreenHeight()}});
        }
        const size_t semi = script.find(';', at);
        if (semi == std::string::npos) break;
        at = semi + 1;
    }
    return out;
}

// The picture behind a loading screen: the weather and the hour to come.
std::string loadingPicture(const Settings& s, const std::string& own) {
    const char* n = s.tod == T_NIGHT ? "night" : s.weather >= W_RAIN ? "rain" : s.tod == T_DUSK ? "dusk" : "day";
    return own + "/loading/" + n + ".png";
}

int fail(const std::string& why) {
    TraceLog(LOG_ERROR, "RRGO: %s", why.c_str());
    const double until = GetTime() + 12;
    while (!WindowShouldClose() && GetTime() < until) {
        BeginDrawing();
        ClearBackground(BLACK);
        DrawText("Raylib Racers GO could not start:", 40, 40, GetScreenHeight() / 24, WHITE);
        DrawText(why.c_str(), 40, 40 + GetScreenHeight() / 14, GetScreenHeight() / 30, GRAY);
        EndDrawing();
#if !defined(RR_ANDROID)
        break;
#endif
    }
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    Args args;
#if defined(RR_ANDROID)
    (void)argc, (void)argv;
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(0, 0, "Raylib Racers GO");
#else
    args = parse(argc, argv);
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(args.w, args.h, "Raylib Racers GO");
#endif
    const bool test = !args.shot.empty() || args.headless || args.trace || args.seconds > 0;
    SetTargetFPS(test ? 0 : 60);
    SetExitKey(KEY_NULL);
    const auto t0 = std::chrono::steady_clock::now();
    auto since = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

    std::string err;
    auto ui = std::make_unique<UI>();
    Loading loading;
#if defined(RR_ANDROID)
    // (straight from the APK: nothing is unpacked yet)
    ui->init("assets");
    loading.open(ui.get(), "assets/loading/day.png", "RAYLIB RACERS GO", "Practice at the Ardennes Ring");
    bool unpacked = false;
    if (!prepareData([&](float f) { unpacked = true, loading.set(0.3f * f, "Unpacking the game, only this once"); }, &err)) return fail(err);
    const std::string own = "assets";
    loading.span(unpacked ? 0.3f : 0.0f, 1.0f);
#else
    if (!prepareData({}, &err)) return fail(err);
    const std::string own = FileExists("assets/sky/studio.json") ? "assets" : "mobile/assets";
    ui->init("assets");
    loading.open(ui.get(), own + "/loading/day.png", "RAYLIB RACERS GO", "Practice at the Ardennes Ring");
#endif
    TraceLog(LOG_INFO, "RRGO: data ready at %.1f s", since());
    Settings settings;
    if (!test) loadSettings(settings);
    if (args.cam >= 0) settings.camera = args.cam;
    if (args.weather >= 0) settings.weather = args.weather;
    if (args.tod >= 0) settings.tod = args.tod;
    if (args.car >= 0) settings.car = args.car;
    if (args.quality >= 0) settings.quality = args.quality;
    if (args.control >= 0) settings.control = args.control;
    if (args.preset >= 0) applyPreset(settings, args.preset);
    if (args.tyre >= 0) settings.tyre = args.tyre;

    rr::Track track;
    if (!track.load("tracks/spa.trk", &err)) return fail("track: " + err);
    auto drive = std::make_unique<Drive>();
    if (!drive->init("specs/f1_2013.json", &err)) return fail("car: " + err);
    auto view = std::make_unique<View>();
    drive->setMap(track);
    loading.map = [&](UI& u, Rectangle r) { drive->drawMap(u, r, false, 5, WHITE); };
    gfx::loadTick = [&](const char* step) { loading.step(step); };
    parallelIdleThread = std::this_thread::get_id(), parallelIdle = [&] { loading.again(); };
    if (!view->init(track, drive->params(), "assets", own, settings.quality, &err)) return fail("graphics: " + err);
    drive->setView(view.get());
    gfx::loadTick = nullptr, parallelIdle = nullptr;
    loading.set(1, "Ready");
    if (args.loading < 0) loading.close();
    TraceLog(LOG_INFO, "RRGO: track ready at %.1f s", since());
    Menu menu;
    menu.init(view.get(), drive.get(), &settings);
    menu.open(args.screen >= 0 && args.screen < Menu::SCREENS ? (Menu::Screen)args.screen : Menu::MAIN);
    if (args.item >= 0) menu.focus(args.item);

    enum { IN_MENU, IN_DRIVE, IN_PAUSE } state = IN_MENU;
    if (args.screen == 100) {
        state = IN_DRIVE;
        drive->start(&settings, args.intro);
        drive->setAutopilot(args.autopilot);
        drive->setHeadless(args.headless);
        drive->clean = args.clean;
        if (!args.intro) drive->skipIntro();
        drive->skipTime(args.phaseMs * 0.001f);
        if (args.startS >= 0) drive->placeAt(args.startS, args.speed);
    }
    // Between the menu and the track: the work is done under the screen, which then stays long enough to be read.
    auto toTrack = [&] {
        static const char* weather[W_COUNT] = {"Clear", "Partly cloudy", "Overcast", "Damp", "Rain", "Heavy rain"};
        static const char *tod[3] = {"Day", "Dusk", "Night"}, *tyre[6] = {"", "Soft", "Medium", "Hard", "Intermediate", "Wet"};
        char km[32];
        std::snprintf(km, sizeof km, "Practice, %.2f km", track.length() / 1000);
        loading.open(ui.get(), loadingPicture(settings, own), "ARDENNES RING", km,
                     {{"CAR", view->cars()[settings.car].team}, {"WEATHER", weather[settings.weather]}, {"TIME", tod[settings.tod]}, {"TYRES", tyre[settings.tyre]}, {"AIDS", aidsName(settings.preset)}});
        drive->start(&settings, true, [&](float f, const char* what) { loading.set(f, what); });
        for (int i = 0; i < 2; ++i) {  // the first pictures load the car and wake the graphics chip: behind the screen
            ui->beginFrame();
            BeginDrawing();
            view->r.updateCamera(view->race, 0, CAM_CHASE, 0);
            view->frame();
            loading.draw();
            EndDrawing();
            loading.set(0.85f + 0.1f * i, "Going to the grid");
        }
        do loading.set(1, "Ready");
        while (loading.shown() < 1.6f && !WindowShouldClose());
        TraceLog(LOG_INFO, "RRGO: session loaded in %.1f s", loading.shown());
        loading.close();
    };
    if (args.loading >= 0) {  // for tests: a picture of the loading screens
        if (args.loading == 1) {
            toTrack();
            loading.open(ui.get(), loadingPicture(settings, own), "ARDENNES RING", "Practice, 6.90 km",
                         {{"CAR", view->cars()[settings.car].team}, {"WEATHER", "Rain"}, {"TIME", "Day"}, {"TYRES", "Wet"}, {"AIDS", aidsName(settings.preset)}});
        }
        for (int i = 0; i < 12; ++i) loading.set(0.62f, args.loading == 1 ? "Setting the weather" : "Planting the forest"), WaitTime(0.05);
        BeginDrawing();
        loading.draw();
        rlDrawRenderBatchActive();
        Image img = LoadImageFromScreen();
        ExportImage(img, args.shot.c_str());
        return 0;
    }
    int frame = 0;
    float t = 0;
    while (!WindowShouldClose()) {
        const float dt = test ? 1.0f / 60.0f : GetFrameTime();
        if (!args.touch.empty()) ui->setFake(fingers(args.touch, t));
        ui->beginFrame();
        if (state == IN_DRIVE) {
            if (!args.headless) BeginDrawing();
            const Drive::Out out = drive->frame(*ui, dt);
            if (args.trace && frame % 15 == 0)
                std::printf("t %.2f s %.0f v %.0f km/h lat %.1f steer %+.2f thr %.2f brk %.2f slip %.3f %.3f yaw %+.2f lap %d\n", t, drive->sOnTrack(), drive->speedKmh(), drive->lateral(),
                            drive->input().steer, drive->input().throttle, drive->input().brake, drive->car().slipAngle[0], drive->car().slipAngle[1], drive->car().yawRate, drive->laps());
            if (!test && drive->phase() == Drive::RUN) view->adapt(GetFrameTime());
#if defined(RR_ANDROID)
            // (the notification shade, a call: another window has the player's attention)
            if (IsWindowState(FLAG_WINDOW_UNFOCUSED) && drive->phase() == Drive::RUN && drive->speedKmh() > 5 && t > 10) state = IN_PAUSE, menu.open(Menu::PAUSED);
#endif
            if (out == Drive::PAUSE || (args.pause && frame == args.frames / 2)) {
                state = IN_PAUSE;
                menu.open(Menu::PAUSED);
            }
            if (args.laps > 0 && drive->laps() > args.laps) break;
            if (args.headless && args.seconds > 0 && t >= args.seconds) break;
        } else {
            const Menu::Out out = menu.frame(*ui, dt);
            if (out != Menu::STAY && !test) saveSettings(settings);
            if (out == Menu::GO) {
                EndDrawing();
                toTrack();
                state = IN_DRIVE;
                TraceLog(LOG_INFO, "RRGO: on the track at %.1f s", since());
                continue;
            }
            if (out == Menu::RESTART) drive->start(&settings, false), state = IN_DRIVE;
            if (out == Menu::CONTINUE) drive->applySettings(), state = IN_DRIVE;
            if (out == Menu::QUIT) menu.open(Menu::MAIN), state = IN_MENU;
        }
        ++frame, t += dt;
        if (!args.shot.empty() && frame >= args.frames && t >= args.seconds) {
            rlDrawRenderBatchActive();
            Image img = LoadImageFromScreen();
            ExportImage(img, args.shot.c_str());
            UnloadImage(img);
            if (!args.headless) EndDrawing();
            break;
        }
        if (!(args.headless && state == IN_DRIVE)) EndDrawing();
    }
    if (args.autopilot || args.trace)
        std::printf("sim %.1f s, laps %d, best %.3f, off %.1f s, wall hits %d, resets %d, %.0f km/h, s %.0f, lat %.1f\n", t, drive->laps(), drive->bestLap(),
                    drive->offTrackTime(), drive->wallHits(), drive->resets(), drive->speedKmh(), drive->sOnTrack(), drive->lateral());
    view->shutdown();
    ui->shutdown();
    CloseWindow();
    return 0;
}
