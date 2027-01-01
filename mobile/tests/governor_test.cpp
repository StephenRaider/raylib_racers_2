// Made-up phones for the governor and the even steps: cmake --build build-mobile --target governor_test && build-mobile/governor_test
#include "../src/governor.hpp"

#include <cstdio>
#include <functional>
#include <random>
#include <vector>

namespace {
int failed = 0;
void check(bool ok, const char* what) { std::printf("%-6s %s\n", ok ? "ok" : "FAILED", what), failed += !ok; }

// A frame costs `fixed` ms and `pixels` ms at the full picture size; near detail is worth a tenth of the fixed part.
struct Phone {
    float fixed = 8, pixels = 8, noise = 0.04f, hz = 60;
    std::mt19937 rng{7};
    double owed = 0;
    float work(const Governor& g) {
        const Governor::Look l = g.look();
        return (fixed * (0.67f + 0.33f * l.reach) + pixels * l.scale * l.scale) * (1 + noise * std::normal_distribution<float>()(rng));
    }
    // uneven: a frame waits for the 60 cap only; even: for a whole number of steps
    float frame(const Governor& g, bool even) {
        const float w = work(g), step = 1000.0f / g.rate();
        return 0.001f * (even ? step * std::max(1.0f, std::ceil(w / step - 0.02f)) : std::max(w, step));
    }
};
struct Result { float fps = 0; int changes = 0, highest = 0, rateChanges = 0; float slow = 0; };
Result run(Governor& g, Phone& p, float seconds, bool even, const std::function<void(float)>& each = {}) {
    Result r;
    float t = 0, nextHeat = 0;
    int n = 0, rate = g.rate();
    while (t < seconds) {
        if (each && t >= nextHeat) each(t), nextHeat += 10;
        const float dt = p.frame(g, even);
        const int before = g.level();
        g.frame(dt);
        r.changes += g.level() != before, r.highest = std::max(r.highest, g.level());
        r.rateChanges += g.rate() != rate, rate = g.rate();
        t += dt, ++n, r.slow += dt > 0.0334f;
    }
    r.fps = n / t;
    return r;
}
}  // namespace

int main() {
    {
        Governor g; Phone p{6, 8};
        g.start(Governor::FAST, false, false, false);
        const Result r = run(g, p, 120, false);
        check(r.changes == 0 && r.fps > 59, "a phone that holds 60 keeps the full picture");
    }
    {
        Governor g; Phone p{8, 11};  // 19 ms: 52.6 FPS
        g.start(Governor::FAST, false, false, false);
        const Result r = run(g, p, 120, false);
        check(r.highest <= 2 && r.fps > 51, "52 FPS in the clear is left as it is: looks go before speed");
    }
    {
        Governor g; Phone p{22, 0};  // 45 FPS whatever the size: the processor
        g.start(Governor::FAST, false, false, false);
        int full = 0, n = 0;
        for (int k = 0; k < 300 * 45; ++k) g.frame(0.022f), ++n, full += g.level() == 0;
        std::printf("       22 ms whatever the size: the full picture %d%% of the time\n", 100 * full / n);
        check(full > 0.8f * n, "what a smaller picture does not speed up keeps its size");
    }
    {
        Governor g; Phone p{10, 14};  // 24 ms: 42 FPS
        g.start(Governor::FAST, false, false, false);
        run(g, p, 30, false);
        const int at = g.level();
        const Result r = run(g, p, 300, false);
        std::printf("       clear, 24 ms: level %d, %.1f FPS, %d changes in 5 minutes\n", at, r.fps, r.changes);
        check(at > 0 && r.fps > 50 && r.changes < 40, "too slow in the clear: smaller until 50, and then calm");
    }
    {
        Governor g; Phone p{10, 14};
        g.start(Governor::FAST, true, false, false);
        const Result r = run(g, p, 120, false);
        check(r.highest <= 1 && r.fps > 40, "the same frame in the rain is good enough");
    }
    {
        Governor g; Phone p{22, 13};  // 35 ms, 28 FPS
        g.start(Governor::FAST, true, false, false);
        run(g, p, 30, false);
        const Result r = run(g, p, 60, false);
        check(r.fps > 32 && g.level() <= Governor::kLast, "28 FPS in heavy rain goes above 32");
    }
    {
        Governor g; Phone p{6, 8};
        g.start(Governor::FAST, false, false, false);
        run(g, p, 20, false);
        for (int i = 0; i < 3; ++i) g.frame(0.12f), run(g, p, 5, false);
        check(g.level() == 0, "single hitches change nothing");
        g.frame(3.0f);
        check(g.level() == 0, "a load changes nothing");
        p.pixels = 18;
        run(g, p, 15, false);
        const int low = g.level();
        p.pixels = 8;
        run(g, p, 120, false);
        check(low >= 3 && g.level() == 0, "a heavy stretch makes it smaller, afterwards it comes back");
    }
    {
        Governor g; Phone p{12, 14};  // 26 ms
        g.start(Governor::EVEN, false, false, false);
        run(g, p, 60, true);
        const Result r = run(g, p, 300, true);
        std::printf("       even, 26 ms on 60 Hz: rate %d, level %d, %.1f FPS, %.0f frames over 33.4 ms, %d rate changes\n", g.rate(), g.level(), r.fps, r.slow, r.rateChanges);
        check(g.rate() == 30 && r.fps < 34 && r.rateChanges <= 12, "even: what cannot hold 60 goes to a steady 30");
        check(g.level() <= 2, "even 30: the full picture comes back");
    }
    {
        Governor g; Phone p{8, 14};  // 22 ms, 24 fits 40
        g.start(Governor::EVEN, true, true, false);
        check(g.rate() == 40, "even, heavy, 120 Hz: starts at 40");
        run(g, p, 15, true);
        check(g.rate() == 40 && g.level() == 0, "and holds it");
        g.cannot40();
        check(g.rate() == 30, "a screen that stays at 60 Hz gets 30");
    }
    {
        Governor g; Phone p{5, 7};  // 12 ms
        g.start(Governor::EVEN, true, false, false);
        run(g, p, 40, true);
        check(g.rate() == 60, "even: a light scene finds its way up to 60");
    }
    {
        Governor g; Phone p{5, 7};
        g.start(Governor::FAST, false, false, false);
        run(g, p, 60, false, [&](float) { g.heat(0.90f, 0); });
        check(g.level() == 1, "getting warm: 3% smaller");
        run(g, p, 60, false, [&](float) { g.heat(0.97f, 2); });
        check(g.level() == 3 && g.rate() == 60, "hot: 9% smaller");
        run(g, p, 60, false, [&](float) { g.heat(1.05f, 3); });
        check(g.level() == 5 && g.rate() == 30, "about to be throttled: an even 30");
        run(g, p, 300, false, [&](float) { g.heat(0.6f, 0); });
        check(g.level() == 0 && g.rate() == 60, "cool again: all of it back");
        g.heat(-1, -1), g.heat(-1, 0);
        run(g, p, 30, false);
        check(g.level() == 0, "a phone that tells nothing is left alone");
    }
    {
        Governor g; Phone p{5, 7};
        g.start(Governor::FAST, true, true, false);
        run(g, p, 60, true, [&](float) { g.heat(0.99f, 3); });
        check(g.rate() == 40, "about to be throttled on a 120 Hz screen: an even 40");
        run(g, p, 60, true, [&](float) { g.heat(1.2f, 4); });
        check(g.level() == 8 && g.rate() == 30, "hotter still: an even 30");
        g.full();
        int turns = 0, was = g.rate();  // a phone that is hot at 60 and cool enough at 40
        for (int k = 0; k < 120; ++k) {
            g.heat(g.rate() == 60 ? 1.01f : 0.93f, g.rate() == 60 ? 3 : 2);
            for (int i = 0; i < 10 * g.rate(); ++i) g.frame(1.0f / g.rate());
            turns += g.rate() != was, was = g.rate();
        }
        std::printf("       hot at 60 only: %d rate changes in 20 minutes\n", turns);
        check(turns <= 14, "it does not swing to and fro");
    }
    {
        Governor g; Phone p{27, 30};  // too slow for 40
        g.start(Governor::FAST, true, true, false);
        run(g, p, 120, true, [&](float) { g.heat(0.99f, 3); });
        check(g.rate() == 30, "hot and too slow for 40: an even 30");
    }
    {
        Governor g; Phone p{12, 20};
        g.start(Governor::FAST, false, false, true);
        run(g, p, 60, false);
        check(g.level() == 0, "a size the player chose stays");
        g.start(Governor::EVEN, false, false, true);
        run(g, p, 30, true);
        check(g.level() == 0 && g.rate() == 30, "and the rate still finds its place");
    }
    {   // the steps
        EvenSteps e;
        std::mt19937 rng(3);
        std::normal_distribution<float> jitter(0, 0.0015f);
        const float step = 1 / 60.0f;
        double real = 0, given = 0, clock = 0;
        int uneven = 0;
        float was = 0;
        for (int i = 0; i < 6000; ++i) {
            const float j = jitter(rng), dt = step * 1.0005f + j - was;  // (a screen of 59.97 Hz; the clock's error does not add up)
            was = j;
            const float out = e.next(dt, step);
            real += dt, given += out;
            if (i > 60) uneven += std::fabs(out - step) > 1e-5f;
        }
        (void)clock;
        std::printf("       %d of 6000 steps uneven, %.4f s of %.1f lost\n", uneven, real - given, real);
        check(uneven < 12, "a steady 60 gives even steps");
        check(std::fabs(real - given) < 0.02, "no time is lost");
        float sum = 0;
        EvenSteps f;
        for (int i = 0; i < 600; ++i) sum += f.next(i % 3 ? 0.0167f : 0.0333f, step);
        check(std::fabs(sum - (400 * 0.0167f + 200 * 0.0333f)) < 0.03f, "nor when it is uneven");
        check(f.next(2.0f, step) == 2.0f, "a pause passes through");
    }
    std::printf(failed ? "%d FAILED\n" : "all good\n", failed);
    return failed != 0;
}
