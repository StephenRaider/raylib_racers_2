// Raylib Racers GO: practice on one track with all the 2013 cars, for phones.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "benchmark.hpp"
#include "check_hidden.hpp"
#include "drive.hpp"
#include "effects.hpp"
#include "endurance.hpp"
#include "gfx.hpp"
#include "lab.hpp"
#include "loading.hpp"
#include "menu.hpp"
#include "pacer.hpp"
#include "parallel.hpp"
#include "platform.hpp"
#include "settings.hpp"
#include "track_scene.hpp"
#include "ui.hpp"
#include "view.hpp"
#include "rlgl.h"
#if defined(RR_ANDROID)
#include <sys/system_properties.h>
#endif
extern "C" void rrKeepSound(float dt) __attribute__((weak));  // (patch_raudio.cmake)
#if !defined(RR_ANDROID)
extern "C" void* glfwGetProcAddress(const char* name);
#endif

namespace {

// For tests on a computer; see mobile/README.md.
struct Args {
    bool shots = false;
    float benchmark = 0;
    float compare = 0;
    float endurance = 0;
    int pace = -1, hint = -1, size = -1, level = -1;
    std::string shot, touch, bake, lab;
    bool profiler = false;
    std::vector<std::pair<std::string, float>> set;
    int screen = -1;          // a Menu::Screen, or 100: straight to the track
    int frames = 3, w = 1200, h = 540;
    int cam = -1, weather = -1, tod = -1, car = -1, quality = -1, control = -1, preset = -1, tyre = -1, item = -1, phaseMs = 0, loading = -1;
    bool autopilot = false, headless = false, intro = false, trace = false, pause = false, clean = false, prof = false, bench = false, noTrees = false;
    float seconds = 0, startS = -1, speed = 0;
    int laps = 0, checkHidden = 0, cars = 1;
};

Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        auto is = [&](const char* k) { return !std::strcmp(argv[i], k); };
        auto next = [&]() { return i + 1 < argc ? argv[++i] : ""; };
        struct { const char* k; int* v; } ints[] = {{"--screen", &a.screen}, {"--frames", &a.frames}, {"--cam", &a.cam}, {"--weather", &a.weather},
            {"--time", &a.tod}, {"--car", &a.car}, {"--quality", &a.quality}, {"--control", &a.control}, {"--preset", &a.preset}, {"--tyre", &a.tyre}, {"--laps", &a.laps}, {"--item", &a.item}, {"--phase-ms", &a.phaseMs}, {"--loading", &a.loading},
            {"--pace", &a.pace}, {"--hint", &a.hint}, {"--picture", &a.size}, {"--level", &a.level}, {"--cars", &a.cars}};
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
        else if (is("--prof")) a.prof = true;
        else if (is("--bench")) a.bench = true;
        else if (is("--compare")) a.compare = (float)std::atof(next());  // (seconds a turn)
        else if (is("--lab")) a.lab = next(), gfx::gLab = true;         // a list of tests (lab.hpp)
        else if (is("--profiler")) a.profiler = true;  // the LAB button on the track
        else if (is("--shots")) a.shots = true;  // with --benchmark: a picture of each scene
        else if (is("--benchmark")) a.benchmark = (float)std::atof(next());  // the menu's benchmark, with so many seconds a scene
        else if (is("--endurance")) a.endurance = (float)std::atof(next());  // minutes
        else if (is("--set")) {  // name=value of the graphics level (tuneTier)
            const std::string kv = next();
            const size_t eq = kv.find('=');
            if (eq != std::string::npos) a.set.push_back({kv.substr(0, eq), (float)std::atof(kv.c_str() + eq + 1)});
        }
        else if (is("--bake-hidden")) a.bake = next();  // writes what the land hides (mobile/README.md) and stops
        else if (is("--check-hidden")) a.checkHidden = std::atoi(next()), a.screen = 100, a.clean = true;
        else if (is("--no-trees")) a.noTrees = true;  // (for --check-hidden)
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
    Effects::thinDust = true;
#if defined(RR_ANDROID)
    (void)argc, (void)argv;
    {   // flags over USB, for measuring: adb shell setprop debug.rrgo "--bench --drive --autopilot"
        char prop[PROP_VALUE_MAX] = "";
        __system_property_get("debug.rrgo", prop);
        std::vector<std::string> words = {"rrgo"};
        for (char* w = std::strtok(prop, " "); w; w = std::strtok(nullptr, " ")) words.push_back(w);
        std::vector<char*> ptr;
        for (std::string& w : words) ptr.push_back(w.data());
        args = parse((int)ptr.size(), ptr.data());
        args.shot.clear();
    }
    // (the window is not multisampled: the scene has its own, and the flat shapes soften their edges, see shapes.hpp)
    InitWindow(0, 0, "Raylib Racers GO");
#else
    args = parse(argc, argv);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(args.w, args.h, "Raylib Racers GO");
#endif
    const bool test = !args.shot.empty() || args.headless || args.trace || args.seconds > 0 || args.bench || args.compare > 0 || !args.lab.empty();
    const bool oldLimiter = args.pace == 3;  // (raylib's, to compare with)
    pace::setRate(test ? 0 : oldLimiter ? -1 : 60);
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
    if (args.pace >= 0 && args.pace <= 2) settings.pace = args.pace;
    if (args.hint >= 0) settings.perfHint = args.hint > 0;
    if (args.size >= 0) settings.size = std::min(args.size, 3);
    pace::setHint(settings.perfHint && !test);
    for (const auto& [k, v] : args.set) tuneTier(settings.quality, k, v);

    rr::Track track;
    if (!track.load("tracks/spa.trk", &err)) return fail("track: " + err);
    auto drive = std::make_unique<Drive>();
    if (!drive->init("specs/f1_2013.json", &err)) return fail("car: " + err);
    auto view = std::make_unique<View>();
    drive->setMap(track);
    loading.map = [&](UI& u, Rectangle r) { drive->drawMap(u, r, false, 5, WHITE); };
    gfx::loadTick = [&](const char* step) { loading.step(step); };
    parallelIdleThread = std::this_thread::get_id(), parallelIdle = [&] { loading.again(); };
    TrackScene::bakeHiddenTo = args.bake;
    if (settings.safe) gfx::gSafe = true;
    if (!view->init(track, drive->params(), "assets", own, settings.quality, &err)) return fail("graphics: " + err);
    if (!args.bake.empty()) return 0;
    drive->setView(view.get());
    gfx::loadTick = nullptr, parallelIdle = nullptr;
    loading.set(1, "Ready");
    if (args.loading < 0) loading.close();
    TraceLog(LOG_INFO, "RRGO: track ready at %.1f s", since());
    Menu menu;
    menu.init(view.get(), drive.get(), &settings);
    menu.open(args.screen >= 0 && args.screen < Menu::SCREENS ? (Menu::Screen)args.screen : Menu::MAIN);
    if (args.item >= 0) menu.focus(args.item);

    Benchmark benchmark;
    Compare compare;
    Endurance endurance;
    Lab lab;
    Profiler profiler;
#if defined(RR_PROFILE)
    args.profiler = true;
#endif
    enum { IN_MENU, IN_DRIVE, IN_PAUSE, IN_BENCHMARK, IN_COMPARE, IN_ENDURANCE, IN_LAB } state = IN_MENU;
    if (args.benchmark > 0) state = IN_BENCHMARK, benchmark.seconds = args.benchmark, benchmark.cars = std::clamp(args.cars, 1, 22), benchmark.shots = args.shots, benchmark.start(settings, view.get(), drive.get());
    view->setPicture(settings.size, settings.motionBlur), view->setPace(settings.pace), view->setEdges(settings.edges);
    if (args.level >= 0) view->setLevel(args.level);
    if (args.endurance > 0) state = IN_ENDURANCE, endurance.start(view.get(), drive.get(), settings, args.endurance);
    if (args.compare > 0) state = IN_COMPARE, compare.seconds = args.compare, compare.start(view.get(), drive.get(), settings);
    if (!args.lab.empty() && lab.start(view.get(), drive.get(), settings, args.lab)) state = IN_LAB;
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
    if (args.checkHidden > 0) return checkHidden(*view, *drive, args.checkHidden, args.noTrees);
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
    if (args.prof) gfx::prof::enable();
    double profAt = GetTime();
    std::vector<float> benchMs;
    double benchCpu = 0, benchAt = GetTime(), frameAt = benchAt;
    int frame = 0;
    float t = 0;
    [[maybe_unused]] float unfocused = 0;
    while (!WindowShouldClose()) {
        // The benchmark and the measuring flags run free; the menus at 60; the track at what the governor aims at.
        const bool driving = state == IN_DRIVE || state == IN_ENDURANCE;
        pace::setRate(test || profiler.on || state == IN_BENCHMARK || state == IN_COMPARE ? 0 : oldLimiter ? -1 : driving ? view->rate() : 60);
        const float steps = pace::frameTime();
        if (rrKeepSound) rrKeepSound(GetFrameTime());
        const float dt = args.bench ? std::min(GetFrameTime(), 0.05f) : test ? 1.0f / 60.0f : steps;
        frameAt = GetTime();
        if (!args.touch.empty()) ui->setFake(fingers(args.touch, t));
        if (args.prof) gfx::prof::frame();
        ui->beginFrame();
        if (state == IN_DRIVE) {
            if (!args.headless) BeginDrawing();
#if !defined(RR_ANDROID)
            // (what a phone's window may hold when a frame begins: another picture's colours, and a depth in front of everything)
            static const auto clearDepth = std::getenv("RR_DIRTY_WINDOW") ? (void (*)(float))glfwGetProcAddress("glClearDepthf") : nullptr;
            if (clearDepth) clearDepth(0), ClearBackground(MAGENTA), clearDepth(1);
#endif
            if (args.profiler) profiler.before(view.get());
            const Drive::Out out = drive->frame(*ui, dt);
            if (args.profiler) profiler.draw(*ui, view.get());
            if (args.trace && frame % 15 == 0)
                std::printf("t %.2f s %.0f v %.0f km/h lat %.1f steer %+.2f thr %.2f brk %.2f slip %.3f %.3f yaw %+.2f lap %d\n", t, drive->sOnTrack(), drive->speedKmh(), drive->lateral(),
                            drive->input().steer, drive->input().throttle, drive->input().brake, drive->car().slipAngle[0], drive->car().slipAngle[1], drive->car().yawRate, drive->laps());
            if (!test && drive->phase() == Drive::RUN) view->adapt(GetFrameTime());
#if defined(RR_ANDROID)
            // (the notification shade, a call: another window has the player's attention)
            // Only when it lasts: a notification or a volume bar takes the focus for a moment.
            unfocused = IsWindowState(FLAG_WINDOW_UNFOCUSED) ? unfocused + dt : 0;
            if (unfocused > 0.8f && drive->phase() == Drive::RUN && drive->speedKmh() > 5 && t > 10) {
                TraceLog(LOG_INFO, "RRGO: paused, another window has the focus");
                state = IN_PAUSE, unfocused = 0, menu.open(Menu::PAUSED);
            }
#endif
            if (out == Drive::PAUSE) TraceLog(LOG_INFO, "RRGO: paused by the button");
            if (out == Drive::PAUSE || (args.pause && frame == args.frames / 2)) {
                state = IN_PAUSE;
                menu.open(Menu::PAUSED);
            }
            if (args.laps > 0 && drive->laps() > args.laps) break;
            if (args.headless && args.seconds > 0 && t >= args.seconds) break;
        } else if (state == IN_LAB) {
            if (!lab.frame(*ui)) state = IN_MENU, menu.open(Menu::MAIN);
        } else if (state == IN_COMPARE) {
            if (!compare.frame(*ui, std::max(GetFrameTime(), 1e-4f))) {
                BeginDrawing();
                view->setQuality(settings.quality);
                state = IN_MENU, menu.open(Menu::MAIN);
            }
        } else if (state == IN_ENDURANCE) {
            if (!endurance.frame(*ui, dt, GetFrameTime())) state = IN_MENU, menu.open(Menu::MAIN);
        } else if (state == IN_BENCHMARK) {
            if (!benchmark.frame(*ui, args.benchmark > 0 ? dt : GetFrameTime())) {
                state = IN_MENU, menu.open(Menu::MAIN);
                view->fullPicture();
            }
        } else {
            const Menu::Out out = menu.frame(*ui, dt);
            if ((menu.changed() || out != Menu::STAY) && !test) saveSettings(settings);
            if (out == Menu::RELAUNCH) {
                TraceLog(LOG_INFO, "RRGO: restart from the menu");
                if (IsAudioDeviceReady()) SetMasterVolume(0);
                if (!restartApp()) TraceLog(LOG_WARNING, "RRGO: could not restart");
            }
            if (out == Menu::GO) {
                EndDrawing();
                toTrack();
                state = IN_DRIVE;
                TraceLog(LOG_INFO, "RRGO: on the track at %.1f s", since());
                continue;
            }
            if (out == Menu::BENCHMARK) state = IN_BENCHMARK, benchmark.start(settings, view.get(), drive.get());
            if (out == Menu::RESTART) drive->start(&settings, false), state = IN_DRIVE;
            if (out == Menu::CONTINUE) drive->applySettings(), state = IN_DRIVE;
            if (out == Menu::EXIT) {
                TraceLog(LOG_INFO, "RRGO: exit from the menu");
#if defined(RR_ANDROID)
                // Android closes the activity and the process ends with it (APP_CMD_DESTROY in patch_raylib.cmake): nothing to tidy up.
                if (IsAudioDeviceReady()) SetMasterVolume(0);
                (void)view.release(), (void)ui.release(), (void)drive.release();
                return 0;
#else
                break;
#endif
            }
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
        benchCpu += GetTime() - frameAt;
        if (args.prof) gfx::prof::mark("swap");
        if (!(args.headless && state == IN_DRIVE)) EndDrawing();
        if (args.prof && GetTime() - profAt >= 8) {
            profAt = GetTime();
            gfx::prof::report();
            gfx::prof::reset();
        }
        if (args.bench) {  // every 5 s: the mean and the slow frames, the processor's share, and where on the lap
            benchMs.push_back((float)(1000 * (GetTime() - frameAt)));
            if (GetTime() - benchAt >= 5) {
                std::sort(benchMs.begin(), benchMs.end());
                float sum = 0;
                for (float ms : benchMs) sum += ms;
                const float n = (float)benchMs.size();
                TraceLog(LOG_INFO, "RRGO bench: s %.0f, %.1f fps, mean %.2f ms, p95 %.2f, worst %.1f, cpu %.2f ms, picture %.0f%%", drive->sOnTrack(), 1000 * n / sum, sum / n,
                         benchMs[(size_t)(0.95f * (n - 1))], benchMs.back(), 1000 * benchCpu / n, 100 * view->scale());
                benchMs.clear(), benchCpu = 0, benchAt = GetTime();
            }
        }
    }
    if (args.autopilot || args.trace)
        std::printf("sim %.1f s, laps %d, best %.3f, off %.1f s, wall hits %d, resets %d, %.0f km/h, s %.0f, lat %.1f\n", t, drive->laps(), drive->bestLap(),
                    drive->offTrackTime(), drive->wallHits(), drive->resets(), drive->speedKmh(), drive->sOnTrack(), drive->lateral());
    if (args.prof) gfx::prof::report();
    view->shutdown();
    ui->shutdown();
    CloseWindow();
    return 0;
}
