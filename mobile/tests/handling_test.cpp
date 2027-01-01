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
#include "tyre_sound.hpp"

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
        sim.conditions(track, set), sim.newSession(), sim.tyres.warm(), sim.place(0, v);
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
Laps laps(Rig& r, Settings s, int n, bool print = false, float dt = 1 / 240.0f, const std::function<void(float)>& each = {}) {
    CarSim& sim = r.sim;
    sim.conditions(r.track, s), sim.newSession(), sim.place(r.track.length() - 14);
    Laps o{};
    DriverInput in;
    float stuck = 0, sum = 0, slid = 0;
    int seen = 0;
    for (long i = 0; i < (long)(200 * (n + 1) / dt) && sim.laps <= n; ++i) {
        sim.pilot(&in);
        const int w0 = sim.wallHits; const float o0 = sim.offTime;
        sim.step(in, dt);
        if (std::getenv("WHERE") && (sim.wallHits > w0 || (sim.offTime > o0 && std::fmod(o0, 0.3f) < dt))) std::printf("    %s at s %.0f lap %d, %.0f km/h, lateral %.1f\n", sim.wallHits > w0 ? "wall" : "off", sim.loc.s, sim.laps, sim.car.vx * 3.6f, sim.loc.lateral);
        slid = std::max(slid, std::fabs(beta(sim)) * kDeg), o.top = std::max(o.top, sim.car.vx * 3.6f);
        stuck = sim.car.vx < 2 && i * dt > 3 ? stuck + dt : 0;
        if (stuck > 2.5f) { ++o.walls, sim.place(sim.loc.s), stuck = 0; }
        if (sim.laps > seen) {
            seen = sim.laps;
            if (seen > 1) {
                sum += sim.lastLap, ++o.n;
                if (each) each(sim.lastLap);
                if (print) std::printf("    lap %d  %.2f  wear %.0f%% %.0f%%  temps %.0f %.0f %.0f %.0f\n", seen - 1, sim.lastLap, 100 * std::max(sim.tyres.wear[0], sim.tyres.wear[1]), 100 * std::max(sim.tyres.wear[2], sim.tyres.wear[3]), sim.tyres.temp[0], sim.tyres.temp[1], sim.tyres.temp[2], sim.tyres.temp[3]);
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
    if (argc > 5) {  // REPOSITORY PRESET TYRE PACE LAPS [WEATHER TIME EFFECT]: one stint, lap by lap
        Settings s;
        applyPreset(s, std::atoi(argv[2])), s.tyre = std::atoi(argv[3]), r.sim.pace = (float)std::atof(argv[4]);
        s.weather = argc > 6 ? std::atoi(argv[6]) : 1, s.tod = argc > 7 ? std::atoi(argv[7]) : 0, s.tyreEffect = argc > 8 ? std::atoi(argv[8]) : 2;
        const Laps l = laps(r, s, std::atoi(argv[5]), true);
        std::printf("best %.2f, off %.1f s, %d walls or stops, top %.0f, most slide %.0f\n", l.best, l.off, l.walls, l.top, l.most);
        return 0;
    }
    bool ok[8] = {true, true, true, true, true, true, true, true};
    const char* name[4] = {"rookie", "amateur", "pro", "expert"};
    std::printf("STEER: half a turn at once\n");
    for (int p : {1, 3})
        for (float v : {80.0f, 160.0f, 260.0f}) {
            const Step s = steerStep(r, v, p, 0.5f);
            std::printf("  %-8s %3.0f km/h  70%% after %3.0f ms, overshoot %3.0f%%, straight %3.0f ms after letting go (%.2f rad/s)\n", name[p], v, s.rise, 100 * s.over, s.after, s.yaw);
            ok[0] = ok[0] && s.rise < 100 && s.after < 120 && s.over < 0.7f;
        }
    check(ok[0], "it turns in within a tenth of a second and stops turning as fast");

    std::printf("CORNERING, g\n");
    for (int p : {1, 3}) {
        float g[5];
        const float v[5] = {70, 120, 180, 250, 300};
        std::printf("  %-8s", name[p]);
        for (int i = 0; i < 5; ++i) g[i] = cornerG(r, v[i], p), std::printf("  %3.0f km/h %.2f", v[i], g[i]);
        std::printf("\n");
        check(g[4] > 2.9f * g[0] && g[4] < 6, "fast corners hold about three times what slow ones do");
    }

    std::printf("SLIDES, a corner upset by lifting, by full throttle and by half the brakes; caught by a driver who is a quarter of a second late\n");
    for (int p : {0, 1, 2, 3})
        for (float v : {90.0f, 170.0f, 240.0f}) {
            const Slide a = slide(r, v, p, 0.8f, {0, 0, 0}, true), b = slide(r, v, p, 0.8f, {0, 1, 0}, true), c = slide(r, v, p, 0.8f, {0, 0, 0.5f}, true);
            const Slide d = slide(r, v, p, 0.8f, {0, 1, 0}, false);
            auto say = [](const char* n, const Slide& s) { std::printf("  %s %4.1f deg, %3.0f deg/s%s", n, s.most, s.rate, s.spun ? ", SPUN" : s.back >= 0 ? ", caught" : ""); if (s.back >= 0) std::printf(" %.1f s", s.back); };
            std::printf("  %-8s %3.0f km/h", name[p], v);
            say("lift", a), say("| throttle", b), say("| brake", c), say("| throttle held, not caught", d);
            std::printf("\n");
            ok[1] = ok[1] && !a.spun && !b.spun && !c.spun && a.most < 20 && b.most < 20 && c.most < 20;
            ok[2] = ok[2] && a.rate < 50 && b.rate < 50 && c.rate < 50;
            ok[3] = ok[3] && (p == 3 || !d.spun);
        }
    check(ok[1], "every slide can be caught");
    check(ok[2], "none grows faster than 50 degrees a second");
    check(ok[3], "with the stability aid on the throttle alone does not spin it");

    std::printf("BRAKES, 300 to 60 km/h\n");
    for (int p : {1, 2, 3}) {
        float t0, t1;
        const float a = brakeFrom(r, 300, p, 0, &t0), b = brakeFrom(r, 300, p, 0.15f, &t1);
        std::printf("  %-8s %.1f m, straight to %.1f degrees; with a little steering %.1f m, turned %.0f degrees\n", name[p], a, t0, b, t1);
        ok[4] = ok[4] && a < 100 && std::fabs(t0) < 2 && (p == 3 || t1 > 3);
    }
    check(ok[4], "short, straight, and it still steers");
    for (int p : {1, 3}) {
        float yaw[3];
        const float brake[3] = {0, 0.2f, 0.7f};
        for (int k = 0; k < 3; ++k) {
            r.at(160 / 3.6f, p), r.drive({0.35f, 0.2f, 0}, 0.6f);
            const float y0 = r.sim.car.yaw;
            r.drive({0.35f, 0, brake[k]}, 0.6f);
            yaw[k] = (r.sim.car.yaw - y0) * kDeg;
        }
        std::printf("  %-8s the same steering for 0.6 s from 160 km/h: %.1f degrees off the pedals, %.1f with a light foot on the brake, %.1f with a heavy one\n", name[p], yaw[0], yaw[1], yaw[2]);
        ok[5] = ok[5] && yaw[1] > 1.04f * yaw[0];
    }
    check(ok[5], "light braking turns it in");

    std::printf("TYRES\n");
    {
        Settings s;
        s.weather = 1;
        Tyres t;
        const CarFeel& f = carFeel(2013);
        t.setup(f.tyres, 2, 1, 0, 2), t.fresh();
        const float cold = 1 - t.grip(0), load[4] = {2500, 2500, 2800, 2800};
        t.warm();
        const float warm = t.grip(0), easy[2] = {0.4f, 0.55f}, hard[2] = {0.8f, 1.7f};
        float hot = 0, back = 0;
        while (1 - t.grip(2) < 0.10f && hot < 20) t.step(hard, load, 50, 0, true, 0.01f), hot += 0.01f;
        for (float u = hot; u < 15; u += 0.01f) t.step(hard, load, 50, 0, true, 0.01f);
        const float most = 1 - t.grip(2) - t.wornLoss(t.wear[2]);
        while (t.heat(2) > 0.1f && back < 60) t.step(easy, load, 50, 0, true, 0.01f), back += 0.01f;
        std::printf("  grip lost: cold %.0f%%; sliding: 10%% after %.1f s, %.0f%% at the most, back after %.0f s of clean driving\n", 100 * cold, hot, 100 * most, back);
        check(std::fabs(cold - 0.15f) < 0.01f && warm > 0.999f && hot > 1 && hot < 6 && std::fabs(most - 0.15f) < 0.02f && back > 6 && back < 20, "heat: 15% either way, in seconds, and back in 10 to 15");
        const float w[4] = {t.wornLoss(0.6f), t.wornLoss(1), t.wornLoss(1.25f), t.wornLoss(3)};
        float step = 0;
        for (float x = 0; x < 1.5f; x += 0.01f) step = std::max(step, t.wornLoss(x + 0.01f) - t.wornLoss(x));
        std::printf("  grip lost to wear: %.0f%% at 60%% of its life, %.0f%% at the end, %.0f%% then; never more than %.2f%% for a hundredth of it\n", 100 * w[0], 100 * w[1], 100 * w[2], 100 * step);
        check(w[2] > 0.199f && w[3] < 0.201f && step < 0.004f, "wear: 20% at the most, and no cliff");
    }
    for (int effect : {2, 0}) {
        for (int tyre : {1, 2, 3}) {
            Settings s;
            s.weather = 1, s.tyre = tyre, s.tyreEffect = effect, r.sim.pace = 1.2f;
            applyPreset(s, 1);
            float gone = 0, first = 0, end = 0;
            std::vector<float> time;
            const float want[4] = {0, 5, 8, 12};
            laps(r, s, effect ? 14 : 3, false, 1 / 240.0f, [&](float t) { time.push_back(t); if (!gone && r.sim.tyres.worn() >= 1) gone = (float)time.size(), end = t; });
            first = time[1];
            std::printf("  tyre %d%s: new %.2f", tyre, effect ? "" : " without tyre effects", first);
            if (effect) std::printf(", at the end of its life on lap %.0f %.2f, and worst %.2f", gone, end, time.back());
            std::printf("\n");
            if (effect) check(std::fabs(gone - want[tyre]) <= 1, "it lasts as many laps as planned");
        }
    }
    for (int weather : {0, 1, 3, 4, 5})
        for (int tod : {0, 2}) {
            std::printf("  weather %d%s, temperature against its window (-1 cold .. 1 hot), front and rear:", weather, tod ? " at night" : "");
            for (int tyre = 1; tyre <= 5; ++tyre) {
                Settings s;
                applyPreset(s, 1), s.weather = weather, s.tod = tod, s.tyre = tyre, r.sim.pace = 1.1f;
                laps(r, s, 1);
                std::printf("  %c %+.1f %+.1f", " SMHIW"[tyre], r.sim.tyres.heat(0), r.sim.tyres.heat(2));
            }
            std::printf("\n");
        }

    std::printf("LAPS, medium tyres, clear\n");
    for (int p : {0, 1, 2, 3}) {
        Settings s;
        s.weather = 0;
        applyPreset(s, p), r.sim.pace = 1;
        const Laps l = laps(r, s, 2);
        std::printf("  %-8s best %.2f, %.1f s off the road, %d walls, top %.0f km/h, most slide %.0f degrees\n", name[p], l.best, l.off, l.walls, l.top, l.most);
        check(l.off < 0.5f && l.walls == 0, "it stays on the road");
    }
    {
        Settings s;
        applyPreset(s, 1);
        const float a = laps(r, s, 1).best, b = laps(r, s, 1, false, 1 / 480.0f).best;
        std::printf("  steps of 1/240 s %.2f, of 1/480 s %.2f\n", a, b);
        check(std::fabs(a - b) < 0.4f, "the size of the steps hardly matters");
    }
    {   // the arrows, at three frame rates
        float at[3][2];
        const float fps[3] = {30, 60, 120};
        for (int k = 0; k < 3; ++k) {
            float x = 0;
            for (int i = 0; i < (int)(0.1f * fps[k]); ++i) x = arrowSteer(x, 1, 3.2f, 50, 1 / fps[k]);
            at[k][0] = x;
            for (int i = 0; i < (int)(0.2f * fps[k]); ++i) x = arrowSteer(x, 1, 3.2f, 50, 1 / fps[k]);
            at[k][1] = x;
        }
        std::printf("ARROWS at 180 km/h: held for 0.1 s %.2f %.2f %.2f, for 0.3 s %.2f %.2f %.2f (30, 60, 120 frames a second)\n", at[0][0], at[1][0], at[2][0], at[0][1], at[1][1], at[2][1]);
        check(std::fabs(at[0][0] - at[2][0]) < 0.02f && std::fabs(at[0][1] - at[2][1]) < 0.02f, "the same at every frame rate");
    }
    {   // what is heard and felt in half a minute of clean driving, and in a slide
        Settings s;
        applyPreset(s, 1), s.weather = 1, r.sim.pace = 1.2f;
        r.sim.conditions(r.track, s), r.sim.newSession(), r.sim.tyres.warm(), r.sim.place(600, 55);
        DriverInput in;
        Haptics h;
        float scrub = 0, squeal = 0, most = 0;
        int pulses = 0;
        const int n = 60 * 110;
        for (int i = 0; i < n; ++i) {
            for (int k = 0; k < 4; ++k) r.sim.pilot(&in), r.sim.step(in, 1 / 240.0f);
            const TyreVoice v = tyreVoice(r.sim);
            scrub += v.scrub > 0.1f, squeal += v.squeal > 0.1f, most = std::max(most, v.lock);
            pulses += h.next(r.sim, 1 / 60.0f).ms > 0;
        }
        std::printf("SOUND on a clean lap: scrub %.0f%% of the time, squeal %.0f%%, the phone's motor %.1f times a second\n", 100 * scrub / n, 100 * squeal / n, pulses / (n / 60.0f));
        check(scrub > 0.01f * n && squeal < 0.15f * n && pulses < 4 * n / 60, "heard near the limit, not all the time");
        TyreSound snd;
        std::vector<float> out(2 * 441), all;
        float peak = 0, tail = 0;
        for (int i = 0; i < 400; ++i) {  // 4 s: nothing, scrub, squeal, a locked wheel, then nobody tells it anything more
            TyreVoice v;
            v.speed = 50, v.scrub = i >= 50 ? 1 : 0, v.squeal = i >= 120 && i < 200 ? 1 : 0, v.lock = i >= 200 && i < 280 ? 1 : 0;
            if (i < 300) snd.update(v, 0.4f);
            snd.render(out.data(), 441);
            for (float x : out) peak = std::max(peak, std::fabs(x)), tail = i > 370 ? std::max(tail, std::fabs(x)) : 0;
            all.insert(all.end(), out.begin(), out.end());
        }
        check(peak > 0.05f && peak < 0.8f && tail < 1e-3f, "it sounds, does not clip, and falls silent when the game stops talking to it");
        if (const char* to = std::getenv("SOUND_TO")) if (FILE* f = std::fopen(to, "wb")) std::fwrite(all.data(), 4, all.size(), f), std::fclose(f);
    }
    {   // a fault goes by itself
        r.at(50, 1);
        r.sim.faults.set(CarFaults::POWER, 1, 2);
        auto gain = [&] { r.sim.car.vx = 50; const float v = r.sim.car.vx; r.drive({0, 1, 0}, 1); return r.sim.car.vx - v; };
        const float ill = gain();
        r.drive({0, 0, 0}, 1.2f);
        const float well = gain();
        std::printf("FAULTS: in a second at 180 km/h %.1f m/s with an ill engine, %.1f once it is well\n", ill, well);
        check(ill < 0.85f * well, "a fault weakens the car and passes");
    }
    std::printf(failed ? "%d FAILED\n" : "all as wanted\n", failed);
    return failed != 0;
}
