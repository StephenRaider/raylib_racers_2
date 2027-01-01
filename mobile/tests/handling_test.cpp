// The car's handling in figures, without picture or sound: on an endless plain, and laps of the Ardennes Ring by the test driver.
//   cmake --build build-mobile --target handling_test && ./build-mobile/handling_test [REPOSITORY]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "sim.hpp"

namespace {
int failed = 0;
void check(bool ok, const char* what) {
    std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}
constexpr float kDeg = 57.29578f;
float beta(const CarSim& s) { return std::atan2(s.car.vy, std::max(s.car.vx, 1.0f)); }

void aidsOf(Settings& s, int preset) { applyPreset(s, preset); s.assists.autoBrake = 0; }

struct Rig {  // a car on an endless plain
    rr::Track track;
    Settings set;
    CarSim sim;
    std::string root;
    float dt = 1 / 240.0f;
    void init(const std::string& r) {
        root = r;
        std::string err;
        if (!track.load(root + "/tracks/spa.trk", &err) || !sim.load(root + "/specs/f1_2013.json", &err)) std::printf("%s\n", err.c_str()), std::exit(2);
    }
    void at(float v, int preset) {
        aidsOf(set, preset);
        sim.conditions(track, set), sim.newSession(), sim.place(0, v);
        sim.line.built = false;
        const rr::CarParams& p = sim.params;
        sim.car.gear = 1;
        while (sim.car.gear < p.numGears && v / p.wheelRadius * p.gearRatios[sim.car.gear - 1] * p.finalDrive * 9.5493f > 0.93f * p.maxRpm) ++sim.car.gear;
        drive({0, 0.3f, 0}, 0.3f, v);
    }
    // for so long; v > 0: the speed is held
    void drive(DriverInput in, float seconds, float v = 0, const std::function<void(float)>& each = {}) {
        rr::Surface surf;
        surf.perWheel = true;
        for (float& m : surf.wheelMu) m = sim.grip;
        for (int i = 0, n = (int)std::lround(seconds / dt); i < n; ++i) {
            sim.move(in, surf, dt);
            if (v > 0) sim.car.vx = v;
            if (each) each((i + 1) * dt);
        }
    }
};

struct Step { float yaw, rise, over, after; };
// Half a turn of the wheel at once: how long until the car turns at 70% of its steady rate (ms), and by how much it overshoots.
Step steerStep(Rig& r, float kmh, int preset, float steer) {
    const float v = kmh / 3.6f;
    r.at(v, preset);
    float peak = 0;
    std::vector<float> y;
    r.drive({steer, 0.3f, 0}, 2.0f, v, [&](float) { y.push_back(r.sim.car.yawRate), peak = std::max(peak, y.back()); });
    const float last = y.back();
    Step o{last, 0, peak / last - 1, 0};
    for (size_t i = 0; i < y.size(); ++i) if (y[i] >= 0.7f * last) { o.rise = 1000 * (i + 1) * r.dt; break; }
    // and let go: how long it goes on turning
    std::vector<float> z;
    r.drive({0, 0.3f, 0}, 1.0f, v, [&](float) { z.push_back(r.sim.car.yawRate); });
    for (size_t i = 0; i < z.size(); ++i) if (std::fabs(z[i]) < 0.3f * last) { o.after = 1000 * (i + 1) * r.dt; break; }
    return o;
}

// The most the car corners at this speed, g (the wheel turned slowly).
float cornerG(Rig& r, float kmh, int preset) {
    const float v = kmh / 3.6f;
    r.at(v, preset);
    float best = 0;
    for (float s = 0; s <= 1.0f; s += 0.02f) {
        r.drive({s, 0.3f, 0}, 0.15f, v);
        best = std::max(best, r.sim.car.yawRate * v / 9.81f);
    }
    return best;
}

struct Slide { float most, rate, back; bool spun; };
// In a corner at the limit something is done to upset the rear; after half a second of it a driver who is slow to
// react (0.25 s) turns into the slide and eases off. most: degrees of slide, back: s until it is straight again.
Slide slide(Rig& r, float kmh, int preset, float steer, DriverInput upset, bool caught) {
    const float v = kmh / 3.6f;
    r.at(v, preset);
    r.drive({steer, 0.35f, 0}, 1.0f, v);
    Slide o{0, 0, -1, false};
    const float b0 = beta(r.sim);
    float fastest = 0, prev = b0, t = 0, seen = -1;
    std::vector<float> hist;
    for (; t < 5; t += r.dt) {
        const float now = beta(r.sim);
        hist.push_back(now);
        o.most = std::max(o.most, std::fabs(now) * kDeg);
        if (t > 0.05f) fastest = std::max(fastest, (std::fabs(now) - std::fabs(prev)) / r.dt * kDeg);
        prev = now;
        if (std::fabs(now) > 1.2f) { o.spun = true; break; }
        if (r.sim.car.vx < 4) break;  // (stopped)
        if (seen < 0 && std::fabs(now) > 0.12f) seen = t;
        DriverInput in = upset;
        in.steer = steer;
        if (caught && seen >= 0 && t > seen + 0.25f) {
            const float late = hist[hist.size() - 1 - (size_t)(0.1f / r.dt)];  // what the eye saw a tenth ago
            in = {std::min(1.0f, std::max(-1.0f, late * 3.0f)), 0.25f, 0};
            if (std::fabs(now) < 0.04f && std::fabs(r.sim.car.yawRate) < 0.25f) { o.back = t - seen; break; }
        } else if (seen < 0 && t > 2.5f) break;
        r.drive(in, r.dt);
    }
    o.rate = fastest;
    return o;
}

float brakeFrom(Rig& r, float kmh, int preset, float steer, float* turned) {
    r.at(kmh / 3.6f, preset);
    const float x0 = r.sim.car.pos.x, y0 = r.sim.car.pos.y, yaw0 = r.sim.car.yaw;
    for (int i = 0; i < 240 * 20 && r.sim.car.vx > 60 / 3.6f; ++i) r.drive({steer, 0, 1}, r.dt);
    if (turned) *turned = (r.sim.car.yaw - yaw0) * kDeg;
    return std::hypot(r.sim.car.pos.x - x0, r.sim.car.pos.y - y0);
}

struct Laps { float best, last, mean, off; int walls, n; float wear[2], most, top; };
Laps laps(Rig& r, Settings s, int n, bool print = false, float dt = 1 / 240.0f) {
    CarSim& sim = r.sim;
    sim.conditions(r.track, s), sim.newSession(), sim.place(r.track.length() - 14);
    Laps o{};
    DriverInput in;
    float stuck = 0, sum = 0, slid = 0;
    int seen = 0;
    for (long i = 0; i < (long)(200 * (n + 1) / dt) && sim.laps <= n; ++i) {
        sim.pilot(&in);
        sim.step(in, dt);
        slid = std::max(slid, std::fabs(beta(sim)) * kDeg), o.top = std::max(o.top, sim.car.vx * 3.6f);
        stuck = sim.car.vx < 2 && i * dt > 3 ? stuck + dt : 0;
        if (stuck > 2.5f) { ++o.walls, sim.place(sim.loc.s), stuck = 0; }
        if (sim.laps > seen) {
            seen = sim.laps;
            if (seen > 1) {
                sum += sim.lastLap, ++o.n;
                if (print) std::printf("    lap %d  %.2f  wear %.0f%% %.0f%%  temps %.0f %.0f %.0f %.0f\n", seen - 1, sim.lastLap, 100 * sim.wearOf(0), 100 * sim.wearOf(1), sim.tempOf(0), sim.tempOf(1), sim.tempOf(2), sim.tempOf(3));
            }
        }
    }
    o.best = sim.bestLap, o.last = sim.lastLap, o.mean = o.n ? sum / o.n : 0, o.off = sim.offTime, o.walls += sim.wallHits, o.most = slid;
    return o;
}
}  // namespace

int main(int argc, char** argv) {
    auto rig = std::make_unique<Rig>();
    Rig& r = *rig;
    r.init(argc > 1 ? argv[1] : ".");
    const char* name[4] = {"rookie", "amateur", "pro", "expert"};
    std::printf("STEER: half a turn at once\n");
    for (int p : {1, 3})
        for (float v : {80.0f, 160.0f, 260.0f}) {
            const Step s = steerStep(r, v, p, 0.5f);
            std::printf("  %-8s %3.0f km/h  70%% after %3.0f ms, overshoot %3.0f%%, straight %3.0f ms after letting go (%.2f rad/s)\n", name[p], v, s.rise, 100 * s.over, s.after, s.yaw);
        }
    std::printf("CORNERING, g\n");
    for (int p : {1, 3}) {
        std::printf("  %-8s", name[p]);
        for (float v : {70.0f, 120.0f, 180.0f, 250.0f, 300.0f}) std::printf("  %3.0f km/h %.2f", v, cornerG(r, v, p));
        std::printf("\n");
    }
    std::printf("SLIDES\n");
    for (int p : {0, 1, 2, 3})
        for (float v : {90.0f, 170.0f, 240.0f}) {
            const Slide a = slide(r, v, p, 0.8f, {0, 0, 0}, true), b = slide(r, v, p, 0.8f, {0, 1, 0}, true), c = slide(r, v, p, 0.8f, {0, 0, 0.5f}, true);
            auto say = [](const char* n, const Slide& s) { std::printf("  %s %4.1f deg, %3.0f deg/s, %s", n, s.most, s.rate, s.spun ? "SPUN " : s.back >= 0 ? "caught" : "none  "); if (s.back >= 0) std::printf(" %.1f s", s.back); };
            std::printf("  %-8s %3.0f km/h", name[p], v);
            say("lift", a), say("| power", b), say("| brake", c);
            std::printf("\n");
        }
    std::printf("BRAKES, 300 to 60 km/h\n");
    for (int p : {1, 2, 3}) {
        float t0, t1;
        const float a = brakeFrom(r, 300, p, 0, &t0), b = brakeFrom(r, 300, p, 0.25f, &t1);
        std::printf("  %-8s %.1f m; with a little steering %.1f m, turned %.0f degrees\n", name[p], a, b, t1);
    }
    std::printf("LAPS, medium tyres, clear\n");
    for (int p : {0, 1, 2, 3}) {
        Settings s;
        s.weather = 0;
        applyPreset(s, p);
        const Laps l = laps(r, s, 2);
        std::printf("  %-8s best %.2f, %.1f s off the road, %d walls, top %.0f km/h, most slide %.0f degrees\n", name[p], l.best, l.off, l.walls, l.top, l.most);
    }
#include "handling_tyres.inc"
    std::printf(failed ? "%d FAILED\n" : "all as wanted\n", failed);
    return failed != 0;
}
