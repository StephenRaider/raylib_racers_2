// Franz Hermann: John F Wan K's line, speed model and strategy, with racecraft of his own: planned
// overtakes (run on exit, slipstream, inside line into the braking zone), a smooth lateral path,
// no weaving to defend, KERS deployed where it buys the most lap time, DRS prepared and used, and
// yellow flags / VSC obeyed smoothly. LOCAL ONLY: not committed.
#define JFW_LOOSE(in) ((in)->surface == RR_SURF_GRASS || (in)->surface == RR_SURF_GRAVEL || (in)->surface == RR_SURF_DIRT)
#define RL_NAME "franzhermann"
#define RL_DEFAULTS "margin=-0.25,grip=0.95,push=1.1"
// racingline: a planning robot. At create() it computes a minimum-curvature
// racing line inside the track limits and a grip-limited speed profile, then
// drives it with pure pursuit and a speed controller.
//
// On top of that it races:
//   - the speed profile is re-planned every lap for the current fuel load and
//     tyre grip;
//   - strategy (strategist.hpp): it measures its own fuel use, tyre wear, lap
//     time and pit loss, and re-plans every lap how many stops to make, when,
//     on which compounds and with how much fuel. Within the planned window it
//     reads the timing screen: it pits early to undercut the car ahead or to
//     cover a rival behind that has just stopped, stays out to overcut a car
//     ahead that has just pitted, and waits a lap when it would rejoin right
//     behind another car;
//   - overtaking: picks the side with more room around the car ahead and does
//     not run into the back of it;
//   - defending: when a car close behind is closing, covers the inside of the
//     next corner, one move, then holds it;
//   - awareness: never moves across a car alongside or one closing from
//     behind, and brakes in time for the car ahead;
//   - blue flags: moves aside and lifts for a car that is lapping it;
//   - the limit: learns, per 20 m of track, how much grip there really is.
//   - the weekend: practice learns the limit faster and probes a little past
//     it, and runs a stint on each compound (medium, soft, hard, medium again)
//     to measure each one's wear, fuel use and pace (a fit that separates the
//     compounds from the track getting quicker as it learns); the grip per
//     20 m, pace, fuel use, wear per compound and pit loss are kept in the
//     weekend memory: qualifying runs the fastest compound, the race plans
//     with the measured numbers.
//   - brakes and tyres: cold or faded discs move the braking points, hot
//     discs bring lift and coast, and the hottest single tyre sets how much
//     to back off.
//     Sliding (front or rear past its grip) lowers that stretch's speed and the
//     braking zone before it; clean laps well inside the limit raise it. On top
//     of that a driver-aid layer (rr_awareness.h) catches oversteer and manages
//     wheelspin.
//
// params:
//   grip=<0.8>     share of the tyre friction the speed profile may use
//   brake=<0.7>    share of the braking capacity the profile assumes
//   margin=<1.3>   distance kept from the tarmac edge, m
//   look=<1.0>     pure-pursuit lookahead scale
//   pass=<1>       0 disables overtaking moves
//   defend=<1>     0 disables defending
//   wear=<0.7>     tyre wear at which to stop for new tyres
//   fuel=<auto>    litres at the start (default: what the planned first stint needs)
//   tires=<auto>   starting compound: 1 soft, 2 medium, 3 hard (default: the strategist picks;
//                  a team choice in the menu or --tires overrides both)
//   pit=<1>        0 never stops
//   push=<1.2>     how far above `grip` the learnt limit may go (1 = never)
//   learn=<1>      0 disables learning the limit
//   attack=<1>     racecraft aggression: > 1 follows closer and looks for gaps sooner
//   heat=<5>       how far (C) past the top of the tyres' window it keeps pushing before
//                  backing off to cool them
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../common/rr_awareness.h"
#include "../common/rr_params.h"
#include "../common/rr_recovery.h"
#include "../common/rr_safety.h"
#include "rr/robot_api.h"
#include "strategist.hpp"

// Other robots are this one with their own defaults: bots/dave/dave.cpp sets
// RL_NAME and RL_DEFAULTS and includes this file. Params given at race time
// still win over RL_DEFAULTS.
#ifndef RL_NAME
#define RL_NAME "racingline"
#endif
#ifndef RL_DEFAULTS
#define RL_DEFAULTS ""
#endif

namespace {
static const bool FZ_CONV = getenv("FZ_CONV") != nullptr;

float param(const char* params, const char* key, float def) {
    return rr_param(params, key, rr_param(RL_DEFAULTS, key, def));
}

constexpr float kCoastDist = 250.0f;  // m of lift and coast before a braking zone at full fuel saving

struct P2 { float x, y; };

enum Mode { RACE, PIT_IN, PIT_OUT };

float smooth01(float u) { u = std::clamp(u, 0.0f, 1.0f); return u * u * (3 - 2 * u); }

struct RacingLine {
    // settings
    float grip, brakeScale, margin, look, wearLimit;
    float lenW = 0;  // (unused now)
    std::vector<float> limit;  // per sample: how far from the centreline the line may go (John F Wan): the
                               // white line (margin) in the corners, well inside it on the straights
    float guard = 0;           // m the target is pulled inwards while the inner wheels near the white line
    bool pass, defend, usePit;
    RRCarSpec car;
    RRPitInfo pit;
    float ds, L;
    // track copy and plan (indexed like the track samples)
    std::vector<RRTrackPoint> tp;
    std::vector<RRTrackPoint3> tp3;  // heights, banking, crests (all 0 on a flat track)
    std::vector<float> offset;   // lateral offset of the line, + = left
    std::vector<P2> line;
    std::vector<float> kappa;    // curvature of the line, 1/m
    std::vector<float> kappaSigned;  // the same, + = turning left
    float yawGain = 0.06f;
    std::vector<float> speed;    // target speed
    float plannedMass = 0, plannedGrip = 0;
    float damage = 0;            // 0..1, as the speed profile last assumed
    float attack = 1.0f;         // racecraft: > 1 follows closer and goes for gaps sooner
    float heat = 5.0f;           // C past the tyre window tolerated before backing off
    float fuelSave = 0;          // 0..1: lift and coast before braking zones (save= forces it)
    float fuelSaveParam = 0;
    float tyreNow = 1.0f;        // speed factor for the tyres' temperature right now (smoothed)
    float startLat = 0, startDist = 0;  // grid slot: hold that lane off the line, then ease onto the racing line
    float sideLo = -1e9f, sideHi = 1e9f;  // lateral room left by cars alongside (absolute, m)
    int plannedLap = -1;
    // brakes: the discs bite less cold and fade hot, so brake earlier for them
    float brakeNow = 1.0f;       // disc grip now, smoothed (1 inside the window)
    float brakePlanned = 1.0f;   // the disc grip the speed profile assumes
    double brakeReplanAt = 0;
    bool brakesHot = false;      // lift and coast to cool them
    // the weekend
    int session = RR_SESSION_RACE;
    unsigned char* memory = nullptr;
    int memorySize = 0;
    bool haveNotes = false;
    float noteLapRef = 0, noteFuel = 0, noteWear = 0, notePitLoss = 0, noteSpan = 0;
    // Each compound as measured on clean laps: lap time taken to an empty tank, tyre
    // wear (worse axle, growth taken out) and fuel per lap. Practice runs every
    // compound for this; the notes carry it to qualifying and the race.
    struct CompoundRun { int laps = 0; float time = 0, wear = 0, fuel = 0; };  // sums over laps
    CompoundRun runs[4];
    CompoundRun noteRuns[4];         // from the notes (earlier sessions)
    float lapStartFuel = 0, lapStartWear = 0;
    struct LapRecord { int lap, compound; float time; };
    std::vector<LapRecord> lapLog;   // clean laps this session, for the compound pace fit
    float notePace[4] = {};          // lap time against the medium (fraction), fitted in practice
    bool notePaceSet = false;
    // The practice programme: stints on each compound, the stop at the end of each.
    int progTires[4] = {}, progEnd[4] = {}, progStints = 0, progAt = 0;

    // learning the limit: grip multiplier per 20 m bin
    static constexpr float kBin = 20.0f;
    std::vector<float> adj;
    float push = 1.2f;
    bool learn = true, adjDirty = false;
    int bin = -1;
    float binUse = 0;          // worst grip use seen in the current bin
    bool binClean = true;      // no traffic or racecraft moves in this bin
    bool binLost = false;      // spun, ran off or needed recovery
    float lastAccel = 0;       // throttle we asked for last time
    int binOf(int i) const { return std::min((int)adj.size() - 1, (int)(tp[wrap(i)].s / kBin)); }

    // racecraft
    float passOffset = 0;        // current shift from the line, m
    float latV = 0;              // its rate of change, m/s
    double atkSince = 0, atkCooldown = 0;
    float atkLat = 0;            // smoothed lateral target while passing
    int atkCar = -1;             // car being passed
    float atkSide = 0;
    float followRho = 0.93f;     // how fast a car ahead takes the bends, against our profile
    // KERS plan: where a joule of deployment buys the most lap time (s per J, per chunk of the lap)
    static constexpr int kChunk = 25;           // samples per chunk
    std::vector<float> kValue, kEnergy;         // per chunk: time saved per J, and the J it takes to deploy over it
    bool kJobOn = false;                        // a plan is being worked out, a few chunks per drive()
    int kJobAt = 0;
    float kJobMass = 0;
    std::vector<float> kJobBase, kJobValue, kJobEnergy;
    float kThr = 0;                             // deploy where the value is at least this (s per J)
    float kBudget = 2.2e6f;                     // J of deployment per lap the harvest can pay for
    float kStoreMin = 4e6f;                     // lowest the store got this lap
    float kLatMax = 0.6f;                       // no KERS while the bend asks more than this share of the grip
    bool kAdapt = true;                         // re-plan the spending each lap from how the store fared
    int kMode = 1;                              // 0: deploy on every full throttle (the old way), 1: planned, 2: never
    bool vscStopDone = false;                   // took the stop under this VSC already
    float brakeFloor = 0.5f;     // the pedal is never limited below this by the friction circle (an understeering car needs to shed speed)
    float brakeCircle = 1.0f;    // 0 off; >0: scale on the friction-circle limit of the brake pedal
    float airK = 0.6f;           // share of dirty air's downforce loss taken off the corner speed
    float useF = 0;              // grip use, smoothed (fast up, slow down)
    float govAt = 1.08f;         // grip use above which the closed-loop speed limit acts
    float edgeKeep = 0.35f;                     // m the path keeps inside the white line while racing a rival
    bool dbgStrike = false;
    double dbgLast = 0;
    bool pushBtn = false;        // racecraft asks for the overtake button (KERS)
    int passCar = -1;            // car we are passing
    float passSide = 0;          // side we pass on
    float defendSide = 0;        // side we are covering, 0 = not defending
    float blueSide = 0;          // side we keep to while being lapped
    double defendUntil = 0, defendCooldown = 0;
    float tc = 1;                // traction-control throttle limit
    RRRecovery recovery{};

    // strategy
    Mode mode = RACE;
    bool decidedThisLap = false;
    strat::Model model;
    strat::Plan planNow;
    int planLap = 0;                      // lap the plan was made on
    float lapRefN = 0;                    // clean laps averaged into model.lapRef
    double entryTime = -1;                // when we last passed the pit entry
    bool entryPitting = false;
    float spanNormal = 0;                 // s from pit entry to pit exit when not stopping
    float lastService = 0;                // s, the service of the stop under way
    int prevStops[RR_MAX_CARS] = {};      // rivals' stop counts at our last decision
    bool cleanLap = true;                 // no pit, recovery or start on this lap
    float fuelRef = 0, fuelDistRef = 0;   // since the last refuel
    float wearRef = 0, wearDistRef = 0;   // since the last tyre change
    int stopsSeen = 0;
    int index = 0;                        // our car index
    RRControl order{};                    // what we ask the crew for
    char plan[48] = "";

    int n() const { return (int)tp.size(); }
    int wrap(int i) const { int m = n(); i %= m; return i < 0 ? i + m : i; }
    P2 pointAt(int i, float off) const {
        const auto& p = tp[wrap(i)];
        return {p.x - p.dir_y * off, p.y + p.dir_x * off};
    }
    float fwd(float from, float to) const { float d = std::fmod(to - from, L); return d < 0 ? d + L : d; }
    float signedDs(float from, float to) const { float d = fwd(from, to); return d > L * 0.5f ? d - L : d; }
    bool inSpan(float s, float a, float b) const { return fwd(a, s) <= fwd(a, b); }
};

// Minimise the summed squared curvature of the line (squared second
// differences of the points) by projected gradient descent on the lateral
// offsets. Coarse-to-fine so long corners converge quickly.
void planLine(RacingLine& r) {
    const int n = r.n();
    std::vector<float> full(n, 0.0f);
    for (float spacing : {24.0f, 12.0f, 6.0f, 3.0f}) {
        const int stride = std::max(1, (int)std::lround(spacing / r.ds));
        const int m = n / stride;
        if (m < 8) continue;
        std::vector<float> e(m), lim(m);
        std::vector<P2> c(m), nr(m), pos(m), d2(m);
        for (int k = 0; k < m; ++k) {
            const auto& p = r.tp[k * stride];
            c[k] = {p.x, p.y};
            nr[k] = {-p.dir_y, p.dir_x};
            lim[k] = r.limit[k * stride];
            e[k] = full[k * stride];
        }
        for (int it = 0; it < 3000; ++it) {
            for (int k = 0; k < m; ++k) pos[k] = {c[k].x + nr[k].x * e[k], c[k].y + nr[k].y * e[k]};
            for (int k = 0; k < m; ++k) {
                const P2& a = pos[(k - 1 + m) % m];
                const P2& b = pos[k];
                const P2& d = pos[(k + 1) % m];
                d2[k] = {a.x - 2 * b.x + d.x, a.y - 2 * b.y + d.y};
            }
            for (int k = 0; k < m; ++k) {
                const P2& a = d2[(k - 1 + m) % m];
                const P2& b = d2[k];
                const P2& d = d2[(k + 1) % m];
                float gx = a.x - 2 * b.x + d.x, gy = a.y - 2 * b.y + d.y;
                float g = gx * nr[k].x + gy * nr[k].y;
                if (r.lenW > 0) {
                    // the path length too: the shorter way round, up to the weight
                    const P2& pa = pos[(k - 1 + m) % m];
                    const P2& pb = pos[k];
                    const P2& pc = pos[(k + 1) % m];
                    float ux = pb.x - pa.x, uy = pb.y - pa.y, vx = pc.x - pb.x, vy = pc.y - pb.y;
                    float lu = std::max(1e-3f, std::sqrt(ux * ux + uy * uy)), lv = std::max(1e-3f, std::sqrt(vx * vx + vy * vy));
                    g += r.lenW * spacing * ((ux / lu - vx / lv) * nr[k].x + (uy / lu - vy / lv) * nr[k].y);
                }
                e[k] = std::clamp(e[k] - 0.05f * g, -lim[k], lim[k]);
            }
        }
        // Back to full resolution (the last coarse interval may be longer than stride).
        for (int i = 0; i < n; ++i) {
            int k0 = std::min(i / stride, m - 1), k1 = (k0 + 1) % m;
            int i0 = k0 * stride, i1 = k1 == 0 ? n : k1 * stride;
            float f = (float)(i - i0) / (float)(i1 - i0);
            full[i] = e[k0] * (1 - f) + e[k1] * f;
        }
    }
    r.offset.resize(n);
    for (int i = 0; i < n; ++i) {
        float lim = r.limit[i];
        r.offset[i] = std::clamp(full[i], -lim, lim);
    }
    r.line.resize(n);
    for (int i = 0; i < n; ++i) r.line[i] = r.pointAt(i, r.offset[i]);

    r.kappa.resize(n);
    r.kappaSigned.resize(n);
    const int h = 4;  // circle through points i-h, i, i+h
    for (int i = 0; i < n; ++i) {
        P2 a = r.line[r.wrap(i - h)], b = r.line[i], c = r.line[r.wrap(i + h)];
        float abx = b.x - a.x, aby = b.y - a.y, bcx = c.x - b.x, bcy = c.y - b.y, acx = c.x - a.x, acy = c.y - a.y;
        float cr = abx * bcy - aby * bcx;
        float la = std::sqrt(abx * abx + aby * aby), lb = std::sqrt(bcx * bcx + bcy * bcy),
              lc = std::sqrt(acx * acx + acy * acy);
        r.kappaSigned[i] = (la * lb * lc > 1e-6f) ? 2 * cr / (la * lb * lc) : 0.0f;
        r.kappa[i] = std::fabs(r.kappaSigned[i]);
    }
}

// The fastest speed through a point of curvature k (signed, + = left) with
// friction mu and downforce D (per unit v^2) on a car of mass m, on a road
// that may be banked, cresting or compressing (p3): the tyres must supply
// v^2 k plus the pull of the bank, from a load of g plus the compression's
// v^2 kv plus the cornering force pressed into the bank.
// Friction falls as the tyre is loaded harder (the sim: muLoadDrop 0.08 per extra static load), and at speed the
// downforce loads each tyre to several times its static load. The usable friction at a given total load:
static const float kLoadK = getenv("FZ_LOADK") ? (float)atof(getenv("FZ_LOADK")) : 0.075f;
float loadMu(float mu, float load, float mass) {
    return mu * std::max(0.6f, 1.0f - kLoadK * (load / (mass * 9.81f) - 1.0f));
}

float cornerSpeed(float k, float mu, float D, float m, const RRTrackPoint3& p3, float vCap) {
    const float g = 9.81f;
    if (p3.bank == 0 && p3.vert_curvature == 0) {
        // m v^2 k = mu(load) (m g + D v^2), mu falling with the load: a quadratic in u = v^2
        const float kk = kLoadK;
        const float beta = D / (m * g), kab = std::fabs(k);
        if (beta < 1e-6f) return kab > 1e-6f ? std::min(vCap, std::sqrt(mu * g / kab)) : vCap;
        const float qa = mu * g * kk * beta * beta, qb = kab - mu * g * beta * (1.0f - kk), qc = -mu * g;
        float u = (-qb + std::sqrt(std::max(0.0f, qb * qb - 4 * qa * qc))) / (2 * qa);
        const float uf = (0.4f / kk) / beta;  // where the 0.6 floor on the friction starts
        if (u > uf) {
            const float den = kab - 0.6f * mu * g * beta;
            u = den > 1e-9f ? std::max(uf, 0.6f * mu * g / den) : 1e12f;
        }
        return std::min(vCap, std::sqrt(u));
    }
    const float tb = std::tan(p3.bank), sb = std::sin(p3.bank);
    auto ok = [&](float v) {
        float v2 = v * v;
        float need = std::fabs(v2 * k + g * tb);
        float load = g * std::cos(std::atan(std::hypot(p3.grade, tb))) + v2 * p3.vert_curvature - v2 * k * sb + D * v2 / m;
        return load > 0 && need <= loadMu(mu, load * m, m) * load;
    };
    if (ok(vCap)) return vCap;
    float lo = 0, hi = vCap;
    for (int it = 0; it < 24; ++it) {
        float mid = 0.5f * (lo + hi);
        (ok(mid) ? lo : hi) = mid;
    }
    return lo;
}

// Grip-limited speed for a given mass and tyre grip: lateral limit from
// curvature, then a backward pass for braking.
void planSpeed(RacingLine& r, float mass, float tyreGrip) {
    const int n = r.n();
    const float g = 9.81f, m = mass;
    // Damage costs downforce and mechanical grip (see RRSensors.damage).
    const float mu0 = r.car.tire_mu * r.grip * tyreGrip * (1 - 0.08f * r.damage);
    const float D = r.car.downforce_coeff * (1 - 0.35f * r.damage), drag = r.car.drag_coeff * (1 + 0.1f * r.damage);
    const float vCap = 95.0f;
    const auto& kappa = r.kappa;
    r.speed.assign(n, vCap);
    for (int i = 0; i < n; ++i) {
        const float mu = mu0 * r.adj[r.binOf(i)];
        r.speed[i] = cornerSpeed(r.kappaSigned[i], mu, D, m, r.tp3[i], vCap);
    }
    // Backward pass: v_i^2 <= v_{i+1}^2 + 2 a ds, a from the friction left over after cornering.
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = n - 1; i >= 0; --i) {
            int j = r.wrap(i + 1);
            const float mu = mu0 * r.adj[r.binOf(j)];
            float v = r.speed[j];
            const RRTrackPoint3& p3 = r.tp3[j];
            float normal = m * g + D * v * v, lat = m * v * v * kappa[j];
            if (p3.bank != 0 || p3.vert_curvature != 0) {
                // the road's shape moves the load and the pull of the bank (see cornerSpeed)
                normal = std::max(0.0f, m * (g + v * v * p3.vert_curvature - v * v * r.kappaSigned[j] * std::sin(p3.bank)) + D * v * v);
                lat = m * std::fabs(v * v * r.kappaSigned[j] + g * std::tan(p3.bank));
            }
            const float muL = loadMu(mu, normal, m);
            float fLong = std::sqrt(std::max(0.0f, muL * muL * normal * normal - lat * lat));
            fLong = std::min(fLong, r.car.max_brake_force * r.brakePlanned);  // cold or faded discs give less
            // braking uphill gravity helps, downhill it fights the brakes
            float a = (fLong * r.brakeScale + drag * v * v) / m + g * p3.grade;
            float vMax = std::sqrt(v * v + 2 * a * r.ds);
            r.speed[i] = std::min(r.speed[i], vMax);
        }
    }
    r.plannedMass = mass;
    r.plannedGrip = tyreGrip;
}

// John F Wan: improve the planned line against lap time itself. The minimum-curvature line is a good
// start but not the quickest. Offsets at nodes every ~8 m (a Catmull-Rom curve through them) are moved
// one at a time, by shrinking steps, to wherever the planned time (path length / cornering-and-braking
// speed, the same model as planSpeed) is lowest, within the line limits. Only the stretch a move can
// affect is recomputed: the line and curvature around the node, and the braking zone before it.
void refineLine(RacingLine& r, float mass) {
    const int n = r.n();
    const float g = 9.81f, vCap = 95.0f;
    const float mu = r.car.tire_mu * r.grip, D = r.car.downforce_coeff, drag = r.car.drag_coeff;
    const float nodeSpacing = getenv("JFW_NODE") ? (float)atof(getenv("JFW_NODE")) : 35.0f;
    const float reg = getenv("JFW_REG") ? (float)atof(getenv("JFW_REG")) : 0.003f;
    const int stride = std::max(2, (int)std::lround(nodeSpacing / r.ds));
    const int m = n / stride;
    if (m < 12) return;
    const int back = (int)(520.0f / r.ds);

    std::vector<float> e(m), lim(n);
    for (int i = 0; i < n; ++i) lim[i] = r.limit[i];
    const std::vector<float> base = r.offset;  // the planLine offsets; e[k] are bumps added to them, 0 to start
    for (int k = 0; k < m; ++k) e[k] = 0.0f;
    std::vector<float> corner(n), speed(n);
    std::vector<float> seg(n);

    auto offsetAt = [&](int i) {  // the base line plus the node bumps, blended smoothly
        i = r.wrap(i);
        int k = i / stride;
        if (k >= m) k = m - 1;
        const int i0 = k * stride, i1 = (k + 1 == m) ? n : (k + 1) * stride;
        const float t = (float)(i - i0) / (float)(i1 - i0);
        const float sm = t * t * (3 - 2 * t);
        const float v = base[i] + e[k] * (1 - sm) + e[(k + 1) % m] * sm;
        return std::clamp(v, -lim[i], lim[i]);
    };
    std::vector<P2> pts(n);
    std::vector<float> ks(n);
    auto kappaOf = [&](int i) {
        const int h = 4;
        P2 a = pts[r.wrap(i - h)], b = pts[i], c = pts[r.wrap(i + h)];
        float abx = b.x - a.x, aby = b.y - a.y, bcx = c.x - b.x, bcy = c.y - b.y, acx = c.x - a.x, acy = c.y - a.y;
        float cr = abx * bcy - aby * bcx;
        float la = std::sqrt(abx * abx + aby * aby), lb = std::sqrt(bcx * bcx + bcy * bcy), lc = std::sqrt(acx * acx + acy * acy);
        return (la * lb * lc > 1e-6f) ? 2 * cr / (la * lb * lc) : 0.0f;
    };
    auto cornerOf = [&](int i) { return cornerSpeed(ks[i], mu, D, mass, r.tp3[i], vCap); };
    auto brake = [&](int i, float vNext, int j) {  // speed at i that still lets us brake to vNext at j = i+1
        const RRTrackPoint3& p3 = r.tp3[j];
        const float kj = ks[j];
        float normal = mass * g + D * vNext * vNext, lat = mass * vNext * vNext * std::fabs(kj);
        if (p3.bank != 0 || p3.vert_curvature != 0) {
            normal = std::max(0.0f, mass * (g + vNext * vNext * p3.vert_curvature - vNext * vNext * kj * std::sin(p3.bank)) + D * vNext * vNext);
            lat = mass * std::fabs(vNext * vNext * kj + g * std::tan(p3.bank));
        }
        const float muL = loadMu(mu, normal, mass);
        float fLong = std::sqrt(std::max(0.0f, muL * muL * normal * normal - lat * lat));
        fLong = std::min(fLong, r.car.max_brake_force * r.brakePlanned);
        const float a = (fLong * r.brakeScale + drag * vNext * vNext) / mass + g * p3.grade;
        return std::sqrt(vNext * vNext + 2 * a * r.ds);
    };
    auto rebuildLine = [&](int lo, int hi) {  // points lo..hi (wrapped indices)
        for (int i = lo; i <= hi; ++i) pts[r.wrap(i)] = r.pointAt(r.wrap(i), offsetAt(i));
        for (int i = lo; i <= hi; ++i) {
            const int w = r.wrap(i);
            const P2 a = pts[w], b = pts[r.wrap(w + 1)];
            seg[w] = std::hypot(b.x - a.x, b.y - a.y);
        }
        const int s = r.wrap(lo - 1);
        {
            const P2 a = pts[s], b = pts[r.wrap(s + 1)];
            seg[s] = std::hypot(b.x - a.x, b.y - a.y);
        }
    };
    for (int i = 0; i < n; ++i) pts[i] = r.pointAt(i, offsetAt(i));
    for (int i = 0; i < n; ++i) {
        const P2 a = pts[i], b = pts[r.wrap(i + 1)];
        seg[i] = std::hypot(b.x - a.x, b.y - a.y);
    }
    for (int i = 0; i < n; ++i) { ks[i] = kappaOf(i); corner[i] = cornerOf(i); }
    speed = corner;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = n - 1; i >= 0; --i) speed[i] = std::min(corner[i], brake(i, speed[r.wrap(i + 1)], r.wrap(i + 1)));

    // The time of the stretch lo-back .. hi with the offsets as they are now (speeds recomputed on it).
    std::vector<float> sp(back + 2 * stride * 4 + 8);
    auto stretchTime = [&](int node, bool commit) {
        const int lo = node * stride - 2 * stride, hi = node * stride + 2 * stride;  // points whose line may change
        rebuildLine(lo, hi);
        const int kl = lo - 4, kh = hi + 4;                                         // whose curvature may change
        std::vector<float> oldK, oldC;
        if (!commit) {
            for (int i = kl; i <= kh; ++i) { oldK.push_back(ks[r.wrap(i)]); oldC.push_back(corner[r.wrap(i)]); }
        }
        for (int i = kl; i <= kh; ++i) { ks[r.wrap(i)] = kappaOf(r.wrap(i)); corner[r.wrap(i)] = cornerOf(r.wrap(i)); }
        // backward pass from kh+1 (speed there unchanged) to kl - back
        const int from = kl - back;
        const int len = kh + 1 - from;
        if ((int)sp.size() < len + 1) sp.resize(len + 1);
        sp[len] = speed[r.wrap(kh + 1)];
        for (int j = len - 1; j >= 0; --j) {
            const int i = r.wrap(from + j);
            sp[j] = std::min(corner[i], brake(i, sp[j + 1], r.wrap(i + 1)));
        }
        double t = 0;
        for (int j = 0; j < len; ++j) t += seg[r.wrap(from + j)] / std::max(1.0f, sp[j]);
        for (int q = node - 2; q <= node + 2; ++q) {  // keep the offsets smooth: a wiggle is hard to drive
            const float d2 = e[((q - 1) % m + m) % m] - 2 * e[((q % m) + m) % m] + e[((q + 1) % m + m) % m];
            t += reg * d2 * d2;
        }
        if (commit) {
            for (int j = 0; j < len; ++j) speed[r.wrap(from + j)] = sp[j];
        } else {
            int q = 0;
            for (int i = kl; i <= kh; ++i, ++q) { ks[r.wrap(i)] = oldK[q]; corner[r.wrap(i)] = oldC[q]; }
        }
        return t;
    };

    for (float step : {1.2f, 0.6f, 0.3f, 0.15f}) {
        if (getenv("JFW_NOOPT")) break;
        for (int pass = 0; pass < 2; ++pass) {
            for (int k = 0; k < m; ++k) {
                const int pi = k * stride;
                const float cur = e[k];
                // the current stretch time first (line as is), then each trial
                const double t0 = stretchTime(k, false);
                float bestE = cur;
                double bestT = t0;
                for (float d : {step, -step}) {
                    const float cand = std::clamp(cur + d, -lim[pi], lim[pi]);
                    if (cand == cur) continue;
                    e[k] = cand;
                    const double t = stretchTime(k, false);
                    if (t < bestT - 1e-6) { bestT = t; bestE = cand; }
                }
                e[k] = bestE;
                stretchTime(k, true);  // leave the line, curvature and speeds consistent with the choice
            }
        }
    }
    for (int i = 0; i < n; ++i) {
        r.offset[i] = offsetAt(i);
        r.line[i] = r.pointAt(i, r.offset[i]);
        r.kappaSigned[i] = ks[i];
        r.kappa[i] = std::fabs(ks[i]);
    }
}


// ---------------------------------------------------------------- KERS plan
// A point-mass model of a lap on the speed profile, with the engine's power, the tyres' traction, drag and slope:
// how fast the car can accelerate at speed v, with `pk` W more at the crank.
float accelModel(const RacingLine& r, float v, int i, float mass, float pk) {
    const float g = 9.81f, D = r.car.downforce_coeff;
    const float vv = std::max(v, 4.0f), eta = 0.92f;
    const float load = mass * g + D * v * v;
    const float mu = loadMu(r.car.tire_mu * 0.95f, load, mass);
    const float rear = r.car.cg_to_front / std::max(1.0f, r.car.wheelbase);
    const float fTrac = mu * (mass * g * rear + D * v * v * (1.0f - r.car.downforce_front));
    const float fPow = (r.car.max_power + pk) * eta / vv;
    const float f = std::min(fPow, 1.05f * fTrac);
    const float resist = r.car.drag_coeff * v * v + 0.015f * mass * g + mass * g * r.tp3[i].grade;
    return (f - resist) / mass;
}

// The lap on the profile with `pk` (per sample, W) extra power; v[i] is the speed at sample i.
void simLap(const RacingLine& r, float mass, const float* pk, std::vector<float>& v) {
    const int n = r.n();
    v.assign(n, 0.0f);
    float cur = r.speed[0] * 0.9f;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < n; ++i) {
            const int j = r.wrap(i + 1);
            cur = std::min(cur, r.speed[i]);
            const float a = accelModel(r, cur, i, mass, pk ? pk[i] : 0.0f);
            cur = std::min(std::sqrt(std::max(1.0f, cur * cur + 2.0f * a * r.ds)), r.speed[j]);
            v[j] = cur;
        }
}

// Value of a joule at each stretch of the lap: switch the motor on over one chunk alone and see how much lap time it saves
// (the car carries the extra speed down the road until the next bend takes it back), against the energy it took.
// One chunk at a time so that drive() never spends more than a fraction of a millisecond on it.
void kersChunk(const RacingLine& r, float mass, const std::vector<float>& base, int c, float* value, float* energy) {
    const int C = RacingLine::kChunk;
    const int s0 = c * C, s1 = s0 + C;
    float cur = base[r.wrap(s0)];
    double dT = 0, E = 0;
    for (int k = s0; k < s0 + (int)(1500.0f / r.ds); ++k) {
        const int i = r.wrap(k), j = r.wrap(k + 1);
        cur = std::min(cur, r.speed[i]);
        const float a = accelModel(r, cur, i, mass, k < s1 ? r.car.kers_power : 0.0f);
        const float vn = std::min(std::sqrt(std::max(1.0f, cur * cur + 2.0f * a * r.ds)), r.speed[j]);
        const double t0 = r.ds / std::max(1.0f, 0.5f * (base[i] + base[j])), t1 = r.ds / std::max(1.0f, 0.5f * (cur + vn));
        dT += t0 - t1;
        if (k < s1) E += r.car.kers_power * t1;
        cur = vn;
        if (k >= s1 && std::fabs(cur - base[j]) < 0.02f) break;
    }
    *energy = (float)std::max(1.0, E);
    *value = (float)(dT / std::max(1.0, E));
}

void setKersThreshold(RacingLine& r);

// Start a new plan (the profile or the mass changed); kersStep() works through it.
void kersStart(RacingLine& r, float mass) {
    if (r.car.kers_power <= 0 || r.kMode != 1 || r.n() / RacingLine::kChunk < 8) return;
    simLap(r, mass, nullptr, r.kJobBase);
    r.kJobMass = mass;
    r.kJobAt = 0;
    r.kJobValue.assign(r.n() / RacingLine::kChunk, 0.0f);
    r.kJobEnergy.assign(r.n() / RacingLine::kChunk, 1.0f);
    r.kJobOn = true;
}

void kersStep(RacingLine& r, int chunks) {
    for (int q = 0; q < chunks && r.kJobOn; ++q) {
        const int c = r.kJobAt++;
        kersChunk(r, r.kJobMass, r.kJobBase, c, &r.kJobValue[c], &r.kJobEnergy[c]);
        if (r.kJobAt >= (int)r.kJobValue.size()) {
            r.kValue = r.kJobValue;
            r.kEnergy = r.kJobEnergy;
            r.kJobOn = false;
            setKersThreshold(r);
        }
    }
}

void planKers(RacingLine& r, float mass) {  // all at once (create())
    kersStart(r, mass);
    kersStep(r, 1 << 20);
}

// The value threshold that spends `budget` J: chunks from the most valuable down.
void setKersThreshold(RacingLine& r) {
    if (r.kValue.empty()) return;
    std::vector<std::pair<float, float>> byValue;
    for (size_t c = 0; c < r.kValue.size(); ++c) byValue.push_back({r.kValue[c], r.kEnergy[c]});
    std::sort(byValue.begin(), byValue.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    float used = 0;
    r.kThr = 0;
    for (const auto& p : byValue) {
        if (p.first <= 0) { r.kThr = 1e9f; break; }
        used += p.second;
        r.kThr = p.first;
        if (used >= r.kBudget) break;
    }
}

void initStrategy(RacingLine& r, const char* params, RRRobotConfig* cfg);

// ---------------------------------------------------------------- weekend notes
// What practice and qualifying teach us, kept in the weekend memory the host
// carries from session to session: the grip learnt per 20 m of track and the
// strategy model's measured pace, fuel use, tyre wear and pit loss.
struct Notes {
    unsigned magic;        // kNotesMagic
    int bins;
    float trackLen;
    int sessions;          // sessions that wrote these notes
    float lapRef, fuelPerLap, wearPerLapMed, pitLoss, spanNormal;
    int runLaps[4];        // per compound (RR_TIRE_*): clean laps measured
    float runTime[4], runWear[4], runFuel[4];  // per compound: sums over those laps
    int paceSet;           // pace below fitted in practice
    float pace[4];         // per compound: lap time against the medium (fraction)
    float adj[1];          // bins entries
};
constexpr unsigned kNotesMagic = 0x524c4e32;  // "RLN2"

size_t notesSize(int bins) { return sizeof(Notes) + sizeof(float) * (size_t)std::max(0, bins - 1); }

void loadNotes(RacingLine& r) {
    const int bins = (int)r.adj.size();
    if (!r.memory || (size_t)r.memorySize < notesSize(bins)) return;
    Notes n;
    std::memcpy(&n, r.memory, sizeof n);
    if (n.magic != kNotesMagic || n.bins != bins || std::fabs(n.trackLen - r.L) > 1.0f) return;
    const float* adj = reinterpret_cast<const float*>(r.memory + offsetof(Notes, adj));
    for (int b = 0; b < bins; ++b) {
        float a;
        std::memcpy(&a, adj + b, sizeof a);
        if (std::isfinite(a)) r.adj[b] = std::clamp(a, 0.8f, r.push);
    }
    r.haveNotes = true;
    r.noteLapRef = n.lapRef;
    r.noteFuel = n.fuelPerLap;
    r.noteWear = n.wearPerLapMed;
    r.notePitLoss = n.pitLoss;
    r.noteSpan = n.spanNormal;
    for (int c = 0; c < 4; ++c)
        if (n.runLaps[c] > 0 && std::isfinite(n.runTime[c] + n.runWear[c] + n.runFuel[c]))
            r.noteRuns[c] = {n.runLaps[c], n.runTime[c], n.runWear[c], n.runFuel[c]};
    r.notePaceSet = n.paceSet != 0;
    for (int c = 0; c < 4; ++c) r.notePace[c] = std::isfinite(n.pace[c]) ? std::clamp(n.pace[c], -0.08f, 0.08f) : 0.0f;
}

// The compounds' pace from the practice laps: lap time = base + trend x lap +
// compound offset (the medium's is 0), least squares. The trend soaks up the
// track getting quicker as the limits are learnt. Needs every compound and at
// least six laps; false otherwise.
bool fitPace(const RacingLine& r, float pace[4]) {
    int count[4] = {};
    for (const auto& l : r.lapLog) ++count[l.compound];
    if (r.lapLog.size() < 6 || count[RR_TIRE_SOFT] < 1 || count[RR_TIRE_MEDIUM] < 2 || count[RR_TIRE_HARD] < 1)
        return false;
    // unknowns: base, trend, soft, hard
    double A[4][5] = {};
    for (const auto& l : r.lapLog) {
        const double x[4] = {1.0, (double)l.lap, l.compound == RR_TIRE_SOFT ? 1.0 : 0.0, l.compound == RR_TIRE_HARD ? 1.0 : 0.0};
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) A[i][j] += x[i] * x[j];
            A[i][4] += x[i] * l.time;
        }
    }
    for (int i = 0; i < 4; ++i) {  // Gaussian elimination with partial pivoting
        int p = i;
        for (int k = i + 1; k < 4; ++k)
            if (std::fabs(A[k][i]) > std::fabs(A[p][i])) p = k;
        if (std::fabs(A[p][i]) < 1e-9) return false;
        for (int j = 0; j < 5; ++j) std::swap(A[i][j], A[p][j]);
        for (int k = 0; k < 4; ++k) {
            if (k == i) continue;
            const double f = A[k][i] / A[i][i];
            for (int j = i; j < 5; ++j) A[k][j] -= f * A[i][j];
        }
    }
    const double base = A[0][4] / A[0][0], trend = A[1][4] / A[1][1];
    const double ref = base + trend * r.lapLog.back().lap;  // a medium lap as the session ended
    if (ref <= 1) return false;
    pace[RR_TIRE_MEDIUM] = 0;
    pace[RR_TIRE_SOFT] = (float)(A[2][4] / A[2][2] / ref);
    pace[RR_TIRE_HARD] = (float)(A[3][4] / A[3][3] / ref);
    return std::isfinite(pace[RR_TIRE_SOFT]) && std::isfinite(pace[RR_TIRE_HARD]);
}

// What we know of a compound: this session's laps, else the notes'.
const RacingLine::CompoundRun& knownRun(const RacingLine& r, int c) {
    return r.runs[c].laps >= 2 || r.runs[c].laps > r.noteRuns[c].laps ? r.runs[c] : r.noteRuns[c];
}

void saveNotes(const RacingLine& r) {
    const int bins = (int)r.adj.size();
    if (!r.memory || (size_t)r.memorySize < notesSize(bins)) return;
    Notes n{};
    std::memcpy(&n, r.memory, sizeof n);
    const int sessions = n.magic == kNotesMagic ? n.sessions + 1 : 1;
    n = Notes{};
    n.magic = kNotesMagic;
    n.bins = bins;
    n.trackLen = r.L;
    n.sessions = sessions;
    n.lapRef = r.model.lapRef;
    n.fuelPerLap = r.model.fuelPerLap;
    n.wearPerLapMed = r.model.wearPerLapMed;
    n.pitLoss = r.model.pitLoss;
    n.spanNormal = r.spanNormal;
    for (int c = 0; c < 4; ++c) {
        const RacingLine::CompoundRun& k = knownRun(r, c);
        n.runLaps[c] = k.laps;
        n.runTime[c] = k.time;
        n.runWear[c] = k.wear;
        n.runFuel[c] = k.fuel;
    }
    float pace[4] = {};
    if (fitPace(r, pace)) {
        n.paceSet = 1;
        for (int c = 0; c < 4; ++c) n.pace[c] = pace[c];
    } else {
        n.paceSet = r.notePaceSet;
        for (int c = 0; c < 4; ++c) n.pace[c] = r.notePace[c];
    }
    std::memcpy(r.memory, &n, offsetof(Notes, adj));
    std::memcpy(r.memory + offsetof(Notes, adj), r.adj.data(), sizeof(float) * (size_t)bins);
}

void sessionEnd(void* self, const RRSessionSummary* summary) {
    auto* r = static_cast<RacingLine*>(self);
    if (std::getenv("RL_DEBUG"))
        std::fprintf(stderr, "car %d session %d over: %d laps, best %.3f; notes saved\n", r->index, summary->session,
                     summary->laps_done, summary->best_lap);
    saveNotes(*r);
    float pace[4] = {};
    if (std::getenv("RL_DEBUG") && fitPace(*r, pace))
        std::fprintf(stderr, "  pace fit: soft %+.2f%%, hard %+.2f%% against the medium\n", pace[1] * 100, pace[3] * 100);
    if (std::getenv("RL_DEBUG"))
        for (int c = RR_TIRE_SOFT; c <= RR_TIRE_HARD; ++c) {
            const RacingLine::CompoundRun& k = knownRun(*r, c);
            if (k.laps)
                std::fprintf(stderr, "  compound %d: %d laps, %.3f s (empty tank), wear %.4f/lap, fuel %.2f l/lap\n", c,
                             k.laps, k.time / k.laps, k.wear / k.laps, k.fuel / k.laps);
        }
}

void* create(const RRTrackInfo* track, const RRCarSpec* car, int index, const char* params, RRRobotConfig* cfg) {
    auto* r = new RacingLine();
    r->index = index;
    r->grip = param(params, "grip", 0.8f);
    r->brakeScale = param(params, "brake", 0.7f);
    r->margin = param(params, "margin", 1.3f);
    r->look = param(params, "look", 1.0f);
    r->yawGain = param(params, "yawgain", 0.06f);
    r->pass = param(params, "pass", 1.0f) != 0.0f;
    r->defend = param(params, "defend", 1.0f) != 0.0f;
    r->wearLimit = param(params, "wear", 0.7f);
    r->usePit = param(params, "pit", 1.0f) != 0.0f && track->pit.has_pit && !cfg->pits_closed;
    r->push = std::max(1.0f, param(params, "push", 1.2f));
    r->learn = param(params, "learn", 1.0f) != 0.0f;
    r->attack = std::clamp(param(params, "attack", 1.0f), 0.5f, 2.0f);
    r->heat = param(params, "heat", 5.0f);
    r->govAt = param(params, "gov", 99.0f);
    r->airK = param(params, "air", 0.6f);
    r->dbgStrike = getenv("FZ_STRIKE") != nullptr;
    r->edgeKeep = param(params, "edge", 0.35f);
    r->brakeCircle = param(params, "circle", 1.0f);
    r->brakeFloor = param(params, "cfloor", 0.8f);
    r->followRho = param(params, "rho", 0.93f);
    r->fuelSaveParam = r->fuelSave = std::clamp(param(params, "save", 0.0f), 0.0f, 1.0f);
    r->car = *car;
    r->pit = track->pit;
    r->tp.assign(track->points, track->points + track->num_points);
    if (track->points3) r->tp3.assign(track->points3, track->points3 + track->num_points);
    else r->tp3.assign(track->num_points, RRTrackPoint3{});
    r->L = track->length;
    r->ds = track->length / track->num_points;
    // John F Wan starts a little under the limit (the line is aimed at the limit, so an unlearnt lap would overshoot);
    // the grip learning raises each stretch again as it proves clean.
    r->adj.assign((size_t)std::ceil(r->L / RacingLine::kBin), getenv("JFW_ADJ") ? (float)atof(getenv("JFW_ADJ")) : 1.0f);
    r->session = cfg->session;
    r->memory = cfg->memory;
    r->memorySize = cfg->memory_size;
    loadNotes(*r);
    {
        // Out to the white line only where there is something to gain: in and near the corners. On a
        // straight, and within ~120 m of one, keep the usual 1.3 m from the edge: a wheel over the
        // line there buys nothing and a small steering error would cost a strike.
        const int nn = r->n(), w = std::max(1, (int)(120.0f / r->ds));
        r->limit.assign(nn, 0.0f);
        for (int i = 0; i < nn; ++i) {
            float k = 0;
            for (int j = -w; j <= w; j += 4) k = std::max(k, std::fabs(r->tp[r->wrap(i + j)].curvature));
            const float straight = std::clamp((1.0f / 350.0f - k) / (1.0f / 350.0f - 1.0f / 700.0f), 0.0f, 1.0f);
            const float m = r->margin * (1 - straight) + std::max(r->margin, getenv("JFW_ST") ? (float)atof(getenv("JFW_ST")) : 1.3f) * straight;
            r->limit[i] = std::max(0.0f, r->tp[i].half_width - m);
        }
    }
    planLine(*r);
    {
        // Fast sections: keep further inside the line. At speed a slide or a late correction costs more
        // than the metres gained, and the wheels end up over the line (planned with the first line's speeds).
        planSpeed(*r, car->mass + 0.5f * car->fuel_capacity * car->fuel_density, 1.0f);
        const float vLo = getenv("JFW_VLO") ? (float)atof(getenv("JFW_VLO")) : 60.0f, extra = getenv("JFW_VX") ? (float)atof(getenv("JFW_VX")) : 1.0f;
        for (int i = 0; i < r->n(); ++i) {
            float vmax = 0;  // the fastest the plan goes within 60 m
            for (int jw = getenv("JFW_W") ? atoi(getenv("JFW_W")) : 18, j = -jw; j <= jw; j += 6) vmax = std::max(vmax, r->speed[r->wrap(i + j)]);
            const float f = std::clamp((vmax - vLo) / 15.0f, 0.0f, 1.0f);
            r->limit[i] = std::max(0.0f, r->limit[i] - extra * f);
        }
        planLine(*r);
    }
    if (!getenv("JFW_NOREFINE")) refineLine(*r, car->mass + 0.5f * car->fuel_capacity * car->fuel_density);
    planSpeed(*r, car->mass + 0.5f * car->fuel_capacity * car->fuel_density, 1.0f);
    if (!r->haveNotes) {
        // Nothing learnt yet: the fast stretches start a little under the model's limit (there a miss
        // means a long slide before anything is learnt). Each bin earns it back as it proves clean.
        const float vFast = getenv("JFW_VFAST") ? (float)atof(getenv("JFW_VFAST")) : 62.0f, cut = getenv("JFW_CUT") ? (float)atof(getenv("JFW_CUT")) : 0.95f;
        std::vector<float> vmax(r->adj.size(), 0.0f);
        for (int i = 0; i < r->n(); ++i) { const int b = r->binOf(i); vmax[b] = std::max(vmax[b], r->speed[i]); }
        for (size_t b = 0; b < r->adj.size(); ++b)
            if (vmax[b] > vFast) r->adj[b] = cut;
        planSpeed(*r, car->mass + 0.5f * car->fuel_capacity * car->fuel_density, 1.0f);
    }
    initStrategy(*r, params, cfg);
    planSpeed(*r, car->mass + cfg->initial_fuel * car->fuel_density, 1.0f);
    r->kMode = (int)param(params, "kers", 1.0f);
    r->kBudget = param(params, "kb", 2.0f) * 1e6f;
    r->kAdapt = param(params, "kadapt", 1.0f) != 0.0f;
    r->kLatMax = param(params, "klat", 0.6f);
    planKers(*r, car->mass + cfg->initial_fuel * car->fuel_density);
    if (getenv("JFW_DBG")) { double t = 0, len = 0; float mk = 0; for (int i = 0; i < r->n(); ++i) { t += r->ds / r->speed[i]; mk = std::max(mk, r->kappa[i]); } for (int i = 0; i < r->n(); ++i) len += std::hypot(r->line[r->wrap(i+1)].x - r->line[i].x, r->line[r->wrap(i+1)].y - r->line[i].y); std::fprintf(stderr, "JFW margin=%.2f predicted lap %.1f s len %.0f maxkappa %.4f\n", r->margin, t, len, mk); }
    return r;
}

// ---------------------------------------------------------------- strategy

// Time along the planned line from track distance a to b, s.
float lineTime(const RacingLine& r, float a, float b) {
    float t = 0;
    const int n0 = (int)(a / r.ds), steps = (int)(r.fwd(a, b) / r.ds);
    for (int k = 0; k < steps; ++k) t += r.ds / std::max(5.0f, r.speed[r.wrap(n0 + k)]);
    return t;
}

// Priors before the car has measured itself, the starting tyres and the
// starting fuel (enough for the planned first stint).
// Practice: a stint on each compound to measure its wear and pace, then back
// to the first to compare it on the track as learnt by then. Fuel for each
// stint goes in at the stop before it.
void planPractice(RacingLine& r, RRRobotConfig* cfg, int laps) {
    strat::Model& m = r.model;
    const int first = cfg->starting_compound_set ? strat::okCompound(cfg->tire_compound) : RR_TIRE_MEDIUM;
    int order[4] = {first, 0, 0, first};
    int k = 1;
    for (int c : {RR_TIRE_SOFT, RR_TIRE_MEDIUM, RR_TIRE_HARD})
        if (c != first) order[k++] = c;
    // Later stints are 4 laps (out lap, two timed laps, in lap); the first gets the rest.
    // With 15 laps or more the first compound comes back at the end, so the fit can
    // tell the track getting quicker under us (learning it) from the compounds.
    r.progStints = laps >= 15 ? 4 : 3;
    for (int i = 0; i < r.progStints; ++i) {
        r.progTires[i] = order[i];
        r.progEnd[i] = laps - 4 * (r.progStints - 1 - i);  // the lap each stint stops at the end of
    }
    r.progAt = 0;
    cfg->tire_compound = first;
    if (!cfg->starting_fuel_set)
        cfg->initial_fuel = std::min(r.car.fuel_capacity, (r.progEnd[0] + 1.5f) * m.fuelPerLap * 1.05f);
}

// Practice: box at the end of each stint for the next compound and its fuel.
void practiceStops(RacingLine& r, const RRSensors* in) {
    if (r.mode != RACE || r.progAt >= r.progStints - 1 || in->lap < r.progEnd[r.progAt]) return;
    const float toEntry = r.fwd(in->dist_from_start, r.pit.entry_s);
    if (toEntry > 400.0f || toEntry < 30.0f) return;
    strat::Model& m = r.model;
    ++r.progAt;
    const int stintLaps = r.progEnd[r.progAt] - in->lap;
    RRControl o{};
    o.pit_request = 1;
    o.pit_tires = r.progTires[r.progAt];
    o.pit_fuel = std::max(0.0f, (stintLaps + 1.5f) * m.fuelPerLap * 1.05f - in->fuel);
    o.pit_repair = in->damage > 500;
    r.order = o;
    r.mode = PIT_IN;
    r.lastService = m.serviceTime(o.pit_fuel, true);
    static const char* names[] = {"", "soft", "medium", "hard"};
    std::snprintf(r.plan, sizeof r.plan, "practice: %s run", names[strat::okCompound(o.pit_tires)]);
}

void initStrategy(RacingLine& r, const char* params, RRRobotConfig* cfg) {
    strat::Model& m = r.model;
    const float wearRate = cfg->wear_rate > 0 ? cfg->wear_rate : 1.0f;
    const float fuelRate = cfg->fuel_rate > 0 ? cfg->fuel_rate : 1.0f;
    m.lapRef = lineTime(r, 0, r.L - r.ds) * 1.03f;
    m.fuelPerLap = 0.72e-3f * r.L * r.car.fuel_use_scale * fuelRate;  // ~0.72 l per km
    m.tyres = strat::Compounds::forHeat(r.heat);
    m.wearPerLapMed = 0.019f * r.car.tire_wear_scale * wearRate * (1 + 0.025f * std::max(0.0f, r.heat - 5));
    m.wearLimit = r.wearLimit;
    m.serviceScale = r.car.pit_service_scale > 0 ? r.car.pit_service_scale : 1.0f;
    m.fuelCap = r.car.fuel_capacity;
    m.fuelDensity = r.car.fuel_density;
    // Pit loss: the lane at the limit and the slower entry and exit, against
    // the line, plus stopping in and leaving the box.
    if (r.usePit) {
        const RRPitInfo& p = r.pit;
        float pitT = r.fwd(p.lane_start_s, p.lane_end_s) / p.speed_limit;
        pitT += (r.fwd(p.entry_s, p.lane_start_s) + r.fwd(p.lane_end_s, p.exit_s)) / (1.6f * p.speed_limit);
        r.spanNormal = lineTime(r, p.entry_s, p.exit_s);
        m.pitLoss = std::max(5.0f, pitT - r.spanNormal) + 4.0f;
    }
    // What practice measured beats the priors.
    if (r.haveNotes) {
        if (r.noteLapRef > 10) { m.lapRef = r.noteLapRef; r.lapRefN = 2; }
        if (r.noteFuel > 0.05f) m.fuelPerLap = r.noteFuel;
        if (r.noteWear > 0.001f) m.wearPerLapMed = r.noteWear;
        if (r.usePit && r.notePitLoss > 3) m.pitLoss = r.notePitLoss;
        if (r.usePit && r.noteSpan > 1) r.spanNormal = r.noteSpan;
        // Each compound's wear and pace against the medium, as practice measured them.
        const RacingLine::CompoundRun& med = r.noteRuns[RR_TIRE_MEDIUM];
        if (med.laps >= 2 && med.wear > 0) {
            m.wearPerLapMed = med.wear / med.laps;
            for (int c : {RR_TIRE_SOFT, RR_TIRE_HARD}) {
                const RacingLine::CompoundRun& k = r.noteRuns[c];
                if (k.laps < 2 || k.wear <= 0) continue;
                m.tyres.wear[c] = std::clamp(k.wear / k.laps / m.wearPerLapMed, 0.25f, 5.0f);
                if (!r.notePaceSet)
                    m.tyres.pace[c] = 0.5f * (m.tyres.pace[c] + std::clamp((k.time / k.laps) / (med.time / med.laps) - 1.0f, -0.08f, 0.08f));
            }
        }
        // Measured on fresh tyres over two laps; a race stint runs them hotter and longer,
        // so the measurement only moves the prior half way.
        if (r.notePaceSet)
            for (int c : {RR_TIRE_SOFT, RR_TIRE_HARD}) m.tyres.pace[c] = 0.5f * (m.tyres.pace[c] + r.notePace[c]);
    }
    const int laps = cfg->race_laps > 0 ? cfg->race_laps : 10;
    if (r.session == RR_SESSION_PRACTICE && r.usePit && laps >= 10) {
        planPractice(r, cfg, laps);
        return;
    }
    const int tires = (int)param(params, "tires", 0.0f);
    int start = tires >= RR_TIRE_SOFT && tires <= RR_TIRE_HARD ? tires : 0;
    if (cfg->starting_compound_set) start = cfg->tire_compound;  // the team's choice: plan around it
    strat::Plan best;
    for (int c = RR_TIRE_SOFT; c <= RR_TIRE_HARD; ++c) {
        if (start && c != start) continue;
        strat::Plan pl = r.usePit ? strat::plan(m, laps - 1, c, 0, m.fuelCap, 1.0f, 1 << c, cfg->two_compound_rule)
                                  : strat::Plan{};
        if (!r.usePit) { pl.valid = true; pl.cost = 0; pl.firstStint = laps - 1; }
        if (pl.valid && (!best.valid || pl.cost < best.cost)) { best = pl; cfg->tire_compound = c; }
    }
    if (start) cfg->tire_compound = start;
    // Qualifying: the compound practice found fastest over a lap.
    if (r.session == RR_SESSION_QUALIFYING && !cfg->starting_compound_set && !start) {
        int fastest = cfg->tire_compound;
        for (int c = RR_TIRE_SOFT; c <= RR_TIRE_HARD; ++c)
            if (m.compoundPace(c) < m.compoundPace(fastest) - 1e-4f) fastest = c;
        cfg->tire_compound = fastest;
    }
    // Fuel: the first stint (the start lap plus firstStint laps) and a lap spare.
    const float need = (best.valid ? best.firstStint + 2.0f : (float)laps + 1.0f) * m.fuelPerLap * 1.04f;
    if (cfg->starting_fuel_set) return;  // the team chose it
    cfg->initial_fuel = std::min(r.car.fuel_capacity, param(params, "fuel", need));
    if (!r.usePit) cfg->initial_fuel = param(params, "fuel", r.car.fuel_capacity);
}

// What the timing screen says about the cars around us, in seconds.
struct Traffic {
    float ahead = 1e9f, behind = -1e9f;  // gap to the nearest car ahead / behind (behind is negative)
    int aheadIdx = -1, behindIdx = -1;
    bool aheadPitted = false;            // ...and whether it stopped since our last look
    bool behindPitted = false;
};

Traffic readTiming(const RacingLine& r, const RRSensors* in) {
    Traffic t;
    for (int k = 0; k < in->num_timing; ++k) {
        const RRTimingEntry& e = in->timing[k];
        if (e.dnf || e.finished || e.gap == 0.0f) continue;
        const bool stopped = e.car_index < RR_MAX_CARS && e.pit_stops > r.prevStops[e.car_index];
        if (e.gap > 0 && e.gap < t.ahead) { t.ahead = e.gap; t.aheadIdx = e.car_index; t.aheadPitted = stopped || e.pit_state != RR_PIT_NONE; }
        if (e.gap < 0 && e.gap > t.behind) { t.behind = e.gap; t.behindIdx = e.car_index; t.behindPitted = stopped || e.pit_state != RR_PIT_NONE; }
    }
    return t;
}

// Would we come out of a stop costing `loss` seconds right behind someone?
bool rejoinBlocked(const RRSensors* in, float loss) {
    for (int k = 0; k < in->num_timing; ++k) {
        const RRTimingEntry& e = in->timing[k];
        if (e.dnf || e.finished || e.gap == 0.0f || e.pit_state != RR_PIT_NONE) continue;
        const float after = e.gap + loss;  // their gap to us once we have stopped
        if (after > 0.0f && after < 1.5f) return true;
    }
    return false;
}

// Once a lap, shortly before the pit entry: update what the car knows about
// itself, re-plan the race and decide whether to stop now.
void strategy(RacingLine& r, const RRSensors* in) {
    if (!r.usePit || r.mode != RACE) return;
    const float s = in->dist_from_start;
    const float toEntry = r.fwd(s, r.pit.entry_s);
    if (toEntry > 400.0f || toEntry < 30.0f) {
        if (toEntry > 400.0f) r.decidedThisLap = false;
        return;
    }
    if (r.decidedThisLap) return;
    r.decidedThisLap = true;
    strat::Model& m = r.model;

    // Measured rates since the last refuel / tyre change replace the priors
    // once there is most of a lap of data.
    const float fuelDist = in->dist_raced - r.fuelDistRef, wearDist = in->dist_raced - r.wearDistRef;
    const float wearNow = std::max(in->tire_wear[0], in->tire_wear[1]);
    if (fuelDist > r.L * 0.8f) m.fuelPerLap = std::max(0.1f, r.fuelRef - in->fuel) / fuelDist * r.L;
    if (wearDist > r.L * 0.8f)
        m.wearPerLapMed = std::max(0.002f, wearNow - r.wearRef) / wearDist * r.L / m.compoundWear(in->tire_compound) /
                          (1 + m.wearGrowth * 0.5f * (wearNow + r.wearRef));
    const float fuelPerM = m.fuelPerLap / r.L, wearPerM = m.wearRate(in->tire_compound, wearNow) / r.L;

    // Distance from the pit entry to the flag.
    const float atEntry = in->dist_raced + toEntry;
    const float toGo = in->race_laps * r.L - atEntry;
    const int lapsLeft = in->race_laps - in->lap;  // complete laps after this one
    const float fuelAtEntry = in->fuel - fuelPerM * toEntry;
    const float wearAtEntry = wearNow + wearPerM * toEntry;
    const float lapFrac = std::clamp(toEntry / r.L, 0.0f, 1.0f);

    // Things that force a stop whatever the plan says.
    const float reserve = 0.1f * m.fuelPerLap;  // litres at the flag, as the plan assumes
    const bool fuelShort = fuelAtEntry - fuelPerM * toGo < reserve &&                    // won't make the flag
                           fuelAtEntry - fuelPerM * r.L < reserve + fuelPerM * 400.0f;  // nor the next pit entry
    const bool tyresGone = wearAtEntry + wearPerM * r.L > m.wearLimit + strat::kWearMargin && wearPerM * toGo > 0.05f;
    // Damage: worth a stop of its own only when the time it costs to the flag
    // beats the stop (the next planned stop repairs it anyway). At full damage
    // (lost downforce, power and grip) a car is roughly 8% slower.
    const float dmgLevel = std::min(1.0f, in->damage / 8000.0f);  // the stock car loses the most at 8000
    const float dmgLossPerLap = 0.08f * m.lapRef * dmgLevel;
    const float repairStop = m.pitLoss + m.serviceScale * (RR_PIT_SERVICE_BASE + RR_PIT_REPAIR_PER_1000 * in->damage / 1000.0f);
    const bool broken = dmgLossPerLap * toGo / r.L > repairStop * 1.3f;
    const bool must = toGo > 0.3f * r.L && (fuelShort || tyresGone || broken);

    // The plan.
    strat::Plan pl = lapsLeft > 0 ? strat::plan(m, lapsLeft, in->tire_compound, wearAtEntry, fuelAtEntry, lapFrac,
                                                in->compounds_used, in->two_compound_rule != 0)
                                  : strat::Plan{};
    r.planNow = pl;
    r.planLap = in->lap;
    if (std::getenv("RL_DEBUG")) {
        float w = wearAtEntry, f = fuelAtEntry - lapFrac * m.fuelPerLap;
        const float t = m.stint(lapsLeft, in->tire_compound, w, f);
        std::fprintf(stderr, "  no-stop: t %.1f end wear %.3f end fuel %.2f (limit %.2f) wearAtEntry %.3f\n", t, w, f, m.wearLimit + strat::kWearMargin, wearAtEntry);
    }
    if (std::getenv("RL_DEBUG"))
        std::fprintf(stderr, "car %d t=%.0f lap %d left %d: ref %.2f fuel/lap %.2f wear/lap(med) %.4f loss %.1f | stops %d first +%d [%d..%d] %d/%d/%d laps %d/%d/%d fuel %.1f cost %.1f\n",
                     r.index, in->time, in->lap, lapsLeft, m.lapRef, m.fuelPerLap, m.wearPerLapMed, m.pitLoss, pl.stops, pl.firstStint,
                     pl.windowLo, pl.windowHi, pl.compounds[0], pl.compounds[1], pl.compounds[2], pl.stintLaps[0],
                     pl.stintLaps[1], pl.stintLaps[2], pl.nextFuel, pl.cost);

    // Racecraft around the plan, inside its window.
    const Traffic tr = readTiming(r, in);
    const float stopLoss = m.pitLoss + m.serviceTime(pl.valid ? pl.nextFuel : 10.0f, true);
    const bool planned = pl.valid && pl.stops > 0 && pl.firstStint == 0;
    bool now = must || planned;
    const char* why = planned ? "plan" : fuelShort ? "fuel" : tyresGone ? "tyres" : "damage";
    if (!must && pl.valid && pl.stops > 0 && pl.windowLo == 0 && pl.firstStint <= 3) {  // racecraft moves a stop by a few laps at most
        const bool canWait = pl.windowHi > 0;
        if (tr.behindPitted && tr.behind > -3.0f) { now = true; why = "cover"; }               // they undercut us: answer now
        else if (tr.aheadPitted && tr.ahead < 2.5f && canWait && wearNow < 0.5f) { now = false; why = "overcut"; }
        else if (tr.ahead < 1.5f && !tr.aheadPitted) { now = true; why = "undercut"; }         // fresh tyres beat the car ahead
        if (now && canWait && rejoinBlocked(in, stopLoss) && std::strcmp(why, "cover") != 0) { now = false; why = "traffic"; }
    }
    // Under the virtual safety car a stop costs the field's pace, which is slow: take the stop that is due within a few laps now.
    if (!now && in->vsc_state == RR_VSC_ACTIVE && pl.valid && pl.stops > 0 && pl.firstStint <= 5 && lapsLeft > 2 && !r.vscStopDone) {
        now = true;
        why = "VSC";
    }
    for (int k = 0; k < in->num_timing; ++k)
        if (in->timing[k].car_index < RR_MAX_CARS) r.prevStops[in->timing[k].car_index] = in->timing[k].pit_stops;

    // A stop for a splash of fuel costs ~20 s; lifting and coasting saves ~10%
    // of the fuel for ~0.2 s a lap. When fuel is all that is missing to the
    // flag (the tyres last, the tyre rule is met, no damage to repair), save it.
    r.fuelSave = r.fuelSaveParam;
    {
        const float need = fuelPerM * toGo + reserve;
        const float shortBy = need - fuelAtEntry;
        float w = wearAtEntry, f = fuelAtEntry;
        m.stint(lapsLeft, in->tire_compound, w, f);
        const bool tyresLast = w <= m.wearLimit + strat::kWearMargin;
        const bool ruleMet = !in->two_compound_rule || strat::popcount(in->compounds_used) >= 2;
        if (shortBy > 0 && shortBy < 0.13f * need && tyresLast && ruleMet && !broken) {
            r.fuelSave = std::max(r.fuelSaveParam, std::clamp(shortBy / need / 0.33f, 0.1f, 0.4f));
            if (now) {
                now = false;
                why = "save";
                if (std::getenv("RL_DEBUG"))
                    std::fprintf(stderr, "car %d lap %d: saving fuel instead of stopping (%.1f l short, save %.2f)\n",
                                 r.index, in->lap, shortBy, r.fuelSave);
            }
        }
    }
    if (!now) return;

    // Stopping earlier than planned: what to fit and how much fuel for a stop now.
    if (pl.valid && pl.firstStint != 0)
        pl = strat::plan(m, lapsLeft, in->tire_compound, wearAtEntry, fuelAtEntry, lapFrac, in->compounds_used,
                         in->two_compound_rule != 0, true);
    RRControl o{};
    o.pit_request = 1;
    if (pl.valid && pl.stops > 0) {
        o.pit_fuel = pl.nextFuel;
        o.pit_tires = pl.compounds[0];
    } else {
        // Out of plans (a forced stop on the last laps): fuel to the flag, the softest tyres that last.
        o.pit_fuel = std::max(0.0f, fuelPerM * toGo * 1.08f + reserve + 1.0f - fuelAtEntry);
        // The softest tyres that last, a different compound if the rule still wants one.
        const bool needOther = in->two_compound_rule && strat::popcount(in->compounds_used) < 2;
        o.pit_tires = 0;
        for (int c : {RR_TIRE_SOFT, RR_TIRE_MEDIUM, RR_TIRE_HARD}) {
            if (needOther && (in->compounds_used & (1 << c))) continue;
            if (m.wearRate(c, 0) * toGo / r.L < r.wearLimit || c == RR_TIRE_HARD) { o.pit_tires = c; break; }
        }
        if (!o.pit_tires) o.pit_tires = RR_TIRE_MEDIUM;
    }
    // A repair adds only RR_PIT_REPAIR_PER_1000 s per 1000 damage to a stop that is
    // happening anyway: fix whatever would cost more than that by the flag, so the
    // car does not have to come back in a few laps later just for repairs.
    const float repairExtra = m.serviceScale * RR_PIT_REPAIR_PER_1000 * in->damage / 1000.0f;
    o.pit_repair = in->damage > 0 && dmgLossPerLap * toGo / r.L > repairExtra;
    r.order = o;
    r.mode = PIT_IN;
    r.lastService = m.serviceTime(o.pit_fuel, o.pit_tires != 0);
    if (std::getenv("RL_DEBUG")) std::fprintf(stderr, "car %d BOX lap %d: %s\n", r.index, in->lap, why);
    std::snprintf(r.plan, sizeof r.plan, "box (%s): %.0f l%s%s", why, o.pit_fuel,
                  o.pit_tires == RR_TIRE_SOFT     ? " +soft"
                  : o.pit_tires == RR_TIRE_MEDIUM ? " +medium"
                  : o.pit_tires == RR_TIRE_HARD   ? " +hard"
                                                  : "",
                  o.pit_repair ? " +repair" : "");
}

// Learns the reference lap and the real pit loss from the timing of each lap.
void learnTiming(RacingLine& r, const RRSensors* in, bool newLap) {
    if (!r.usePit) return;
    strat::Model& m = r.model;
    const RRPitInfo& p = r.pit;
    const float s = in->dist_from_start;
    // Crossing the pit entry and exit: time the span with and without a stop.
    if (r.entryTime < 0 && r.fwd(p.entry_s, s) < 20.0f && in->dist_raced > 0) {
        r.entryTime = in->time;
        r.entryPitting = r.mode == PIT_IN;
    } else if (r.entryTime >= 0 && r.fwd(p.exit_s, s) < 20.0f) {
        const float span = (float)(in->time - r.entryTime);
        if (!r.entryPitting && span < r.spanNormal * 1.15f) r.spanNormal += (span - r.spanNormal) * 0.3f;
        else if (r.entryPitting && in->pit_stops > 0) {
            const float loss = span - r.spanNormal - r.lastService;
            if (loss > 3.0f && loss < 60.0f) m.pitLoss += (loss - m.pitLoss) * 0.5f;
        }
        r.entryTime = -1;
    } else if (r.entryTime >= 0 && in->time - r.entryTime > 200.0) {
        r.entryTime = -1;
    }
    if (newLap) {
        // A clean lap: what it says about the compound it was on.
        const float wearNow = std::max(in->tire_wear[0], in->tire_wear[1]);
        if (r.cleanLap && in->lap > 2 && in->last_lap_time > 0 && r.lapStartFuel > in->fuel) {
            auto& k = r.runs[strat::okCompound(in->tire_compound)];
            const float fuelMid = 0.5f * (r.lapStartFuel + in->fuel);
            k.laps += 1;
            k.time += in->last_lap_time - m.fuelSecPerKg * r.car.fuel_density * fuelMid;
            k.wear += std::max(0.0f, wearNow - r.lapStartWear) / (1 + m.wearGrowth * 0.5f * (wearNow + r.lapStartWear));
            k.fuel += r.lapStartFuel - in->fuel;
            r.lapLog.push_back({in->lap - 1, strat::okCompound(in->tire_compound),
                                in->last_lap_time - m.fuelSecPerKg * r.car.fuel_density * fuelMid});
        }
        r.lapStartFuel = in->fuel;
        r.lapStartWear = wearNow;
        // A clean racing lap updates the reference (taken back to mediums).
        if (r.cleanLap && in->lap > 2 && in->last_lap_time > 0 && in->last_lap_time < in->best_lap_time * 1.04f) {
            const float ref = in->last_lap_time / (1 + m.compoundPace(in->tire_compound));
            r.lapRefN += 1;
            m.lapRef += (ref - m.lapRef) / std::min(r.lapRefN, 5.0f);
        }
        r.cleanLap = true;
    }
    if (r.mode != RACE || in->pit_state != RR_PIT_NONE) r.cleanLap = false;
}

// Lateral offset (from the centreline) of the pit path at track sample i.
float pitOffset(const RacingLine& r, int i, float boxS, bool serviced) {
    const RRPitInfo& p = r.pit;
    const float s = r.tp[r.wrap(i)].s;
    const float line = r.offset[r.wrap(i)];
    const float lane = p.lane_offset, box = p.box_offset;
    const float blend = 12.0f;  // metres to move between the fast lane and the box
    if (r.inSpan(s, p.entry_s, p.lane_start_s)) {
        float len = std::max(10.0f, r.fwd(p.entry_s, p.lane_start_s) - 10.0f);
        float u = smooth01(r.fwd(p.entry_s, s) / len);
        return line + (lane - line) * u;
    }
    if (r.inSpan(s, p.lane_start_s, p.lane_end_s)) {
        float d = r.signedDs(boxS, s);  // + = past the box
        if (!serviced) {
            if (d >= 0) return box;
            if (d > -blend) return lane + (box - lane) * smooth01((d + blend) / blend);
            return lane;
        }
        if (d >= 0 && d < blend) return box + (lane - box) * smooth01(d / blend);
        if (d < 0 && d > -blend) return box;
        return lane;
    }
    if (r.inSpan(s, p.lane_end_s, p.exit_s)) {
        // Stay clear of the end of the pit wall, edge up to the white line, and cross it only in the last
        // metres before the exit (RR_PIT_EXIT_MARGIN: crossing earlier is a penalty).
        const float start = 5.0f, finalBlend = 0.8f * RR_PIT_EXIT_MARGIN;
        const float d = r.fwd(p.lane_end_s, s), road = r.fwd(p.lane_end_s, p.exit_s);
        const float edge = lane + (lane > 0 ? 1 : -1) * (r.tp[r.wrap(i)].half_width + 1.5f - std::fabs(lane));
        if (road - d > finalBlend) {
            float u = smooth01((d - start) / std::max(10.0f, road - finalBlend - start));
            return lane + (edge - lane) * u;
        }
        return edge + (line - edge) * smooth01(1.0f - (road - d) / finalBlend);
    }
    return line;
}

// ---------------------------------------------------------------- racecraft

constexpr float kCarLen = 5.2f;

// A cap for the speed now so that holding the lateral position `lat` (m from the centreline) through the next
// bends is possible: each bend's speed on the profile, scaled by how much tighter (or wider) the path at `lat`
// is than the racing line, then what can still be braked for. (Not the absolute speed of that path: the profile
// already holds what practice learnt about the grip, which the ratio keeps.)
float offLineCap(const RacingLine& r, int idx, float lat, float mass, float tyreGrip, float decel) {
    const float mu = r.car.tire_mu * r.grip * tyreGrip, D = r.car.downforce_coeff;
    float best = 1e9f;
    const int steps = (int)(240.0f / r.ds);
    for (int k = 0; k < steps; k += 3) {
        const int i = r.wrap(idx + k);
        const float c = r.tp[i].curvature;
        const float kOff = c / std::max(0.2f, 1.0f - c * lat);
        const float kLine = c / std::max(0.2f, 1.0f - c * r.offset[i]);
        const RRTrackPoint3& p3 = r.tp3[i];
        const float vOff = cornerSpeed(kOff, mu, D, mass, p3, 95.0f), vLine = cornerSpeed(kLine, mu, D, mass, p3, 95.0f);
        const float ratio = std::min(1.0f, vOff / std::max(1.0f, vLine));
        if (ratio > 0.995f) continue;
        const float vk = r.speed[i] * ratio;
        best = std::min(best, std::sqrt(vk * vk + 2 * decel * k * r.ds));
    }
    return best;
}

// The next braking zone on the profile and the corner behind it: how far to its start, to the apex, and which
// side (+1 left, -1 right) is the inside. Not valid if the profile has no bend within `range`.
struct CornerAhead { bool valid = false; float dBrake = 0, dApex = 0, inside = 0; };

CornerAhead scanCorner(const RacingLine& r, int idx, float range) {
    CornerAhead c;
    const int n = (int)(range / r.ds), look = std::max(2, (int)(8.0f / r.ds));
    int kb = -1;
    for (int k = 0; k < n; ++k) {
        const int i = r.wrap(idx + k);
        if (r.speed[i] > 12.0f && r.speed[r.wrap(i + look)] < r.speed[i] - 1.0f) { kb = k; break; }
    }
    if (kb < 0) return c;
    int ka = kb;
    float vmin = r.speed[r.wrap(idx + kb)];
    for (int k = kb; k < kb + (int)(500.0f / r.ds); ++k) {
        const float vk = r.speed[r.wrap(idx + k)];
        if (vk < vmin) { vmin = vk; ka = k; }
        else if (vk > vmin + 3.0f) break;
    }
    float ks = 0;
    for (int k = ka - 6; k <= ka + 6; ++k) ks += r.kappaSigned[r.wrap(idx + k)];
    c.valid = true;
    c.dBrake = kb * r.ds;
    c.dApex = ka * r.ds;
    c.inside = ks > 0 ? 1.0f : -1.0f;
    return c;
}

// Smooth lateral move of the pass offset: a speed limit, a stopping profile and a limit on how fast the sideways
// speed itself may change, so the wheel is turned gently and the car is not thrown across the track.
void moveOffset(RacingLine& r, float want, float dt) {
    const float vMax = 2.6f, aMax = 4.0f;
    const float err = want - r.passOffset;
    float vWant = std::clamp(std::copysign(std::sqrt(2.0f * aMax * std::fabs(err)), err), -vMax, vMax);
    if (std::fabs(err) < 0.02f) vWant = 0;
    const float dv = std::clamp(vWant - r.latV, -aMax * dt, aMax * dt);
    r.latV += dv;
    r.passOffset += r.latV * dt;
}

// The lateral range we can move into without hitting a car alongside or about to be (rr_side_limits, with the car's
// own sideways drift taken into account: a car that is crabbing towards a neighbour needs more room than its path
// target shows, and a car just ahead or behind that will be alongside within half a second counts too).
int sideLimitsF(const RacingLine& r, const RRSensors* in, float myLat, float v, float* lo, float* hi, float* loDs, float* loSpeed, float* hiDs, float* hiSpeed) {
    const float vlat = v * std::sin(in->angle) + in->speed_y;  // + = drifting left
    int n = 0;
    for (int k = 0; k < in->num_nearby; ++k) {
        const RROpponent* o = &in->nearby[k];
        if (o->pit_state != RR_PIT_NONE && in->pit_state == RR_PIT_NONE) continue;
        const float closing = o->speed - v;  // + = they are faster
        const float back = 5.5f + (closing > 0 ? closing * 1.2f : 0.0f);
        const float dsPred = o->ds - closing * 0.5f;
        if ((o->ds > 5.8f && dsPred > 5.8f) || o->ds < -back) continue;
        const float d = o->lateral - myLat;
        if (std::fabs(d) < 1.0f) continue;  // nose to tail: that is a following problem, not a side one
        const float toward = d > 0 ? std::max(0.0f, vlat) : std::max(0.0f, -vlat);
        const float gap = RR_CAR_GAP + 0.35f * toward;
        if (d > 0) {
            const float lim = o->lateral - gap;
            if (lim < *hi) { *hi = lim; *hiDs = o->ds; *hiSpeed = o->speed; ++n; }
        } else {
            const float lim = o->lateral + gap;
            if (lim > *lo) { *lo = lim; *loDs = o->ds; *loSpeed = o->speed; ++n; }
        }
    }
    if (*lo > *hi) { const float m = 0.5f * (*lo + *hi); *lo = *hi = m; }
    return n;
}

// Contact in the next 0.7 s if nothing changes (our rectangle against theirs, both moving as they are)? Returns the
// speed along the track to match so the closing speed stays under what the stewards count as a collision.
float contactSpeed(const RRSensors* in, float v) {
    float cap = 1e9f;
    for (int k = 0; k < in->num_nearby; ++k) {
        const RROpponent& o = in->nearby[k];
        if (o.rel_x < 0.5f || o.rel_x > 40.0f || std::fabs(o.rel_y) > 9.0f) continue;
        if (o.pit_state != RR_PIT_NONE && in->pit_state == RR_PIT_NONE) continue;
        const float ovx = o.speed * std::cos(o.rel_yaw) - v, ovy = o.speed * std::sin(o.rel_yaw) - in->speed_y;
        for (float t = 0.05f; t <= 0.7f; t += 0.05f) {
            const float px = o.rel_x + ovx * t, py = o.rel_y + ovy * t;
            if (px < 5.3f && px > -5.3f && std::fabs(py) < 2.05f) {
                cap = std::min(cap, std::max(0.0f, o.speed * std::cos(o.rel_yaw) - 1.0f));
                break;
            }
        }
    }
    return cap;
}

// The fastest we may go now behind a car that is `gap` m ahead (nose to tail) at speed `vo0`. Where the next bend is
// near the car ahead it is assumed to brake hard for it from up to 70 m before where our own plan does, down to
// 85% of our speed at the apex (it is usually slower than we are in the bends, and its braking point is its own);
// we start braking after `tau` at `aUs`. The gap must never fall under `clear`.
float followSim(const RacingLine& r, int idx, float ds, float gap, float vo0, float aUs, float clear) {
    const float dt = 0.05f, tau = 0.2f, aLead = 30.0f;
    // the bend ahead of the leader, on our profile
    const int li = r.wrap(idx + (int)(ds / r.ds));
    const CornerAhead ca = scanCorner(r, li, 650.0f);
    float onset = 1e9f, vFloor = vo0;
    if (ca.valid) {
        onset = std::max(0.0f, ca.dBrake - 70.0f);
        float vm = 1e9f;
        for (float d = ca.dBrake; d <= ca.dApex + 5.0f; d += 4.0f) vm = std::min(vm, r.speed[r.wrap(li + (int)(d / r.ds))]);
        vFloor = std::clamp(0.85f * vm, 8.0f, vo0);
    }
    auto safe = [&](float v0) {
        float g = gap, vo = vo0, v = v0, run = 0;  // run: how far the leader has gone
        for (float t = 0; t < 4.0f; t += dt) {
            if (run >= onset) vo = std::max(vFloor, vo - aLead * dt);
            const float vb = t < tau ? v0 : v0 - aUs * (t - tau);
            v = std::max(vo - 1.0f, vb);
            g += (vo - v) * dt;
            run += vo * dt;
            if (g < clear) return false;
            if (t > tau && v <= vo && vo <= vFloor + 0.01f) break;
        }
        return true;
    };
    if (!safe(vo0)) return std::max(0.0f, vo0 - 0.6f * (clear - gap));
    float lo = vo0, hi = vo0 + 45.0f;
    for (int i = 0; i < 9; ++i) {
        const float mid = 0.5f * (lo + hi);
        (safe(mid) ? lo : hi) = mid;
    }
    return lo;
}

// Target lateral shift from the racing line (m) for the cars around us; may also lower the target speed
// and ask for the overtake button (*push: KERS and a close tow).
float racecraft(RacingLine& r, const RRSensors* in, int idx, float v, float* speedCap, bool* push) {
    const float hwP = std::max(1.5f, r.tp[idx].half_width - 0.2f);   // racing a rival: the centre stays inside the white line
    const float line = r.offset[idx];
    const float myLat = in->track_pos * r.tp[idx].half_width;
    const float mass = r.car.mass + in->fuel * r.car.fuel_density;
    const bool flagged = in->speed_cap > 0.0f || in->vsc_state != RR_VSC_NONE || in->flag_state != RR_FLAG_GREEN;
    const float stopFactor = rr_stopping_factor(in);
    const float decelOff = 24.0f * stopFactor;
    auto pathLat = [&](float ds) { return r.offset[r.wrap(idx + (int)(ds / r.ds))] + r.passOffset; };
    *push = false;

    // ---- the car in front (in our path), the gap we keep to it and how fast we may go
    const CornerAhead brakeCa = scanCorner(r, idx, 300.0f);
    const bool brakeNear = brakeCa.valid && brakeCa.dBrake < 250.0f;
    for (int k = 0; k < in->num_nearby; ++k) {
        const RROpponent& o = in->nearby[k];
        if (o.ds <= 0 || o.ds > 20.0f + 1.2f * v || o.pit_state != RR_PIT_NONE) continue;
        if (o.speed < 5.0f) continue;  // a stopped or crawling car is a hazard to pass (rr_hazard_speed), not a car to queue behind
        // in our path now, or about to be: a car ahead drives towards the racing line (as we do), so where it will be
        // in a second counts as well (two cars on different lanes of a straight converge in the braking zone)
        const float aheadS = o.ds + 0.8f * o.speed;
        const float leadLine = r.offset[r.wrap(idx + (int)(aheadS / r.ds))];
        const bool converging = o.car_index != r.atkCar && std::fabs(0.5f * (o.lateral + leadLine) - pathLat(aheadS)) < 2.2f;
        // near a braking zone the cars ahead and beside converge on the line: a wider lane counts, if we are closing
        const float lane = (brakeNear && v - o.speed > 3.0f) ? 4.2f : 2.2f;
        const bool inPath = std::fabs(o.lateral - pathLat(o.ds)) < lane || (o.ds < 12.0f && std::fabs(o.lateral - myLat) < 2.2f) || (converging && FZ_CONV);
        if (!inPath) continue;
        const float gap = o.ds - kCarLen;
        const float clear = 1.8f + 0.03f * v;
        float cap = followSim(r, idx, o.ds, gap, o.speed, 22.0f * stopFactor, clear);
        // and never closer than the plain rule: match its speed, closing gently on a gap that grows with speed
        const float want = 1.0f + 0.04f * v;
        float plain = o.speed + 0.6f * (gap - want);
        if (gap > want) plain = std::min(plain, std::sqrt(o.speed * o.speed + 2.0f * 14.0f * (gap - want)) + 3.0f);
        cap = std::min(cap, std::max(0.0f, plain));
        if (std::getenv("FZ_DBG") && in->time > std::atof(std::getenv("FZ_DBG")) && in->time < std::atof(std::getenv("FZ_DBG")) + 2.0 && r.index == std::atoi(std::getenv("FZ_CAR")))
            std::fprintf(stderr, "t=%.2f v=%.1f lead ds=%.1f gap=%.1f vo=%.1f simcap=%.1f plain=%.1f\n", in->time, v, o.ds, gap, o.speed, followSim(r, idx, o.ds, gap, o.speed, 22.0f * stopFactor, clear), plain);
        *speedCap = std::min(*speedCap, cap);
    }

    float target = line;  // absolute lateral we want
    bool busy = false;

    // ---- overtaking
    // The plan: close up in the tow (the car ahead takes the air), pull out to the inside of the next corner early enough to
    // be alongside by the braking point, complete the pass on the straight, and only return to the line once the
    // rear of the car is level with the front of ours. No passing under a flag, no dives that need the other car
    // to give way, and a pass that cannot be finished before the braking zone is not started (we stay in the tow
    // and try again on the next straight, with the run from a good exit).
    const RROpponent* T = nullptr;
    if (r.pass && !in->blue_flag && !flagged) {
        float bestKey = 1e9f;
        for (int k = 0; k < in->num_nearby; ++k) {
            const RROpponent& o = in->nearby[k];
            if (o.pit_state != RR_PIT_NONE || o.ds > 160.0f || o.ds < -12.0f || o.speed < 8.0f) continue;
            if (std::fabs(std::sin(o.rel_yaw)) > 0.4f) continue;  // spun or crossing: a hazard, not a rival
            const bool mine = o.car_index == r.atkCar;
            const float key = mine ? -1e6f : (o.ds < 0 ? o.ds + 200.0f : o.ds);
            if (key < bestKey) { bestKey = key; T = &o; }
        }
    }
    if (!T || (r.atkCar >= 0 && T->car_index != r.atkCar)) {
        r.atkCar = -1;
        r.atkSide = 0;
    }
    if (T) {
        const float gap = T->ds - kCarLen;
        const float cr = v - T->speed;
        const CornerAhead ca = scanCorner(r, idx, 700.0f);
        const float tBrake = ca.valid ? ca.dBrake / std::max(20.0f, v) : 99.0f;
        const bool abreast = T->ds < kCarLen + 0.5f && T->ds > -kCarLen - 0.5f;
        const bool passed = T->ds <= -kCarLen - 0.3f;
        // are we faster than it, i.e. is the pass worth it? Our profile over the next stretch against its speed.
        float potential = 0;
        {
            const int nS = 12;
            for (int q = 0; q < nS; ++q) potential += r.speed[r.wrap(idx + (int)(q * 15.0f / r.ds))];
            potential = potential / nS * std::sqrt(r.tyreNow);
        }
        const bool faster = potential > T->speed + 0.3f || gap < 12.0f;
        const bool drsGo = in->drs_state == RR_DRS_AVAILABLE || in->drs_state == RR_DRS_OPEN;
        const float crExpected = std::max(cr, 0.0f) + (gap < 30.0f && v > 45.0f ? 3.5f : 0.0f) + (drsGo ? 4.0f : 0.0f);
        const float tMeet = gap > 0 ? gap / std::max(1.0f, crExpected) : 0.0f;  // when we would be level with it
        // a pass must be finished (alongside) before the braking zone, plus a margin to settle
        const bool canFinish = !ca.valid || tMeet + 1.0f < tBrake || abreast || passed;
        if (r.atkCar < 0 && in->time >= r.atkCooldown) {
            // start: in the tow, a straight to use, closing, and room to finish
            const bool inTow = gap < 28.0f + 0.25f * v && T->ds > 0;
            if (inTow && faster && canFinish && tBrake > 1.4f && (crExpected > 0.5f || gap < 14.0f)) {
                float bestScore = -1e9f, bestSide = 0;
                for (float side : {1.0f, -1.0f}) {
                    float tl = std::clamp(T->lateral + side * 3.0f, -hwP, hwP);
                    if (std::fabs(tl - T->lateral) < 2.5f) continue;
                    bool taken = false;
                    for (int k = 0; k < in->num_nearby; ++k) {
                        const RROpponent& o = in->nearby[k];
                        if (&o == T || o.pit_state != RR_PIT_NONE) continue;
                        if (o.ds > -9.0f && o.ds < T->ds + 12.0f && std::fabs(o.lateral - tl) < 2.7f) taken = true;
                    }
                    if (taken) continue;
                    float score = (side > 0 ? hwP - T->lateral : hwP + T->lateral);  // room beside it
                    if (ca.valid && ca.dBrake < 500.0f && side == ca.inside) score += 40.0f;  // inside line into the braking zone
                    score += 0.1f * offLineCap(r, idx, tl, mass, in->tire_grip, decelOff);
                    if (score > bestScore) { bestScore = score; bestSide = side; }
                }
                if (bestSide != 0) { r.atkCar = T->car_index; r.atkSide = bestSide; r.atkSince = in->time; r.atkLat = myLat; }
            }
        }
        if (r.atkCar == T->car_index) {
            // on: stay out beside it, finish the pass; give up if it can no longer be finished
            const float tl = std::clamp(T->lateral + r.atkSide * 3.0f, -hwP, hwP);
            const bool room = std::fabs(tl - T->lateral) >= 2.4f;
            const bool lateToFinish = T->ds > 0 && !abreast && ca.valid && tBrake < 0.9f;
            const bool timeout = in->time - r.atkSince > 14.0;
            if (passed && T->ds < -kCarLen - 3.5f) {
                r.atkCar = -1; r.atkSide = 0;           // clear of it: back to the line
            } else if (!room || timeout || (lateToFinish && gap > 2.5f)) {
                r.atkCar = -1; r.atkSide = 0;           // abort: tuck back in behind (the follow cap holds us)
                r.atkCooldown = in->time + 2.5;
            } else {
                // the inside of the next corner decides how far over we go: the line itself if it is further in
                float want = tl;
                if (ca.valid && r.atkSide == ca.inside && ca.dApex < 220.0f)
                    want = r.atkSide > 0 ? std::max(tl, line) : std::min(tl, line);
                r.atkLat += (want - r.atkLat) * 0.15f;
                target = std::clamp(r.atkLat, -hwP, hwP);
                busy = true;
                *push = true;
            }
        }
    }

    // ---- blue flag: a car is lapping us. Keep to one side and lift a little.
    if (in->blue_flag) {
        float aside = target;
        rr_blue_flag_side(in, myLat, hwP, &r.blueSide, &aside);
        float vMin = 1e9f;
        for (int k = 0; k < (int)(150.0f / r.ds); k += 5) vMin = std::min(vMin, r.speed[r.wrap(idx + k)]);
        if (-in->blue_flag_ds < 30.0f && vMin > 45.0f) *speedCap = std::min(*speedCap, std::max(30.0f, v - 6.0f));
        r.atkCar = -1;
        r.atkSide = 0;
        target = aside;
        busy = false;
    } else {
        r.blueSide = 0;
    }

    // ---- never squeeze a car that is alongside, or move across one closing from behind
    float lo = -(hwP + 0.3f), hi = hwP + 0.3f;
    float loDs = -99, hiDs = -99, loSp = 0, hiSp = 0;
    sideLimitsF(r, in, myLat, v, &lo, &hi, &loDs, &loSp, &hiDs, &hiSp);
    r.sideLo = lo;
    r.sideHi = hi;
    const float wanted = target;
    target = std::clamp(target, lo, hi);
    // The space we want is taken by a car alongside that is level with us or ahead (typically the inside of a bend):
    // it has the line. Back off and let it by rather than run wide or force it.
    if (!busy && std::fabs(target - wanted) > 0.8f) {
        const bool lowSide = wanted < target;  // pushed up from the low side: the car that set lo
        const float bDs = lowSide ? loDs : hiDs, bSp = lowSide ? loSp : hiSp;
        if (bDs > -1.5f && bDs < 7.0f) *speedCap = std::min(*speedCap, std::max(8.0f, bSp - 2.0f));
    }
    // squeezed out of a pass (another car is where we wanted to go): back out and tuck in behind
    if (busy && std::fabs(target - wanted) > 0.8f && r.atkCar >= 0) {
        for (int k = 0; k < in->num_nearby; ++k) {
            const RROpponent& o = in->nearby[k];
            if (o.car_index == r.atkCar && o.ds > -2.0f && o.ds < 10.0f)
                *speedCap = std::min(*speedCap, std::max(8.0f, o.speed - 1.0f));  // never to a halt
        }
        r.atkCar = -1;
        r.atkSide = 0;
        r.atkCooldown = in->time + 2.5;
    }
    // ---- off the line the bends are tighter (or wider): carry what the path allows, no more
    const float myPath = std::clamp(line + r.passOffset, lo, hi);
    if (std::fabs(target - line) > 0.5f || std::fabs(myPath - line) > 0.5f) {
        float lat = std::fabs(target - line) > std::fabs(myPath - line) ? target : myPath;
        *speedCap = std::min(*speedCap, 0.99f * offLineCap(r, idx, lat, mass, in->tire_grip, decelOff));
    }
    // being hunted down: spend the KERS to stay ahead
    for (int k = 0; k < in->num_nearby && !*push; ++k) {
        const RROpponent& o = in->nearby[k];
        if (o.ds < -2.0f && o.ds > -30.0f && o.laps_ahead == 0 && o.pit_state == RR_PIT_NONE && o.speed > v - 3.0f) *push = true;
    }
    return target - line;
}

// ---------------------------------------------------------------- the limit

// Learns how much grip each 20 m of track really has. Only laps in clean air
// count: traffic and racecraft moves put the car off its line.
void learnLimit(RacingLine& r, const RRSensors* in, int idx, bool busy) {
    if (!r.learn) return;
    const int b = r.binOf(idx), nb = (int)r.adj.size();
    if (b != r.bin) {
        if (r.bin >= 0 && r.binClean) {
            if (r.binLost || r.binUse > 1.12f) {
                // Over the limit: slower here, and brake earlier for it.
                const float cut = r.binLost ? 0.05f : 0.025f;
                for (int k = 0; k < 3; ++k) {
                    float& a = r.adj[(r.bin - k + nb) % nb];
                    a = std::max(0.8f, a - cut * (1.0f - 0.3f * k));
                }
                r.adjDirty = true;
            } else if (r.binUse > 0.4f && r.binUse < 0.9f) {
                // Working the tyres but well inside their grip: a little faster next time.
                // Practice is for finding the limit: bigger steps, a little further.
                const bool practice = r.session == RR_SESSION_PRACTICE;
                float& a = r.adj[r.bin];
                const float na = std::min(r.push + (practice ? 0.05f : 0.0f), a + (practice ? 0.02f : 0.01f));
                if (na != a) { a = na; r.adjDirty = true; }
            }
        }
        r.bin = b;
        r.binUse = 0;
        r.binClean = true;
        r.binLost = false;
    }
    // The rear under power is traction control's business, not the corner speed's.
    float use = in->grip_use[0];
    if (r.lastAccel < 0.15f) use = std::max(use, in->grip_use[1]);
    r.binUse = std::max(r.binUse, use);
    if (JFW_LOOSE(in) || std::fabs(in->angle) > 0.5f) r.binLost = true;
    bool traffic = false;
    for (int k = 0; k < in->num_nearby; ++k)
        if (in->nearby[k].ds > -10.0f && in->nearby[k].ds < 40.0f) traffic = true;
    if (busy || traffic || in->pit_state != RR_PIT_NONE || in->speed_x < 15.0f || in->dist_raced < 0) r.binClean = false;
}

// ---------------------------------------------------------------- flags

// The speed to hold under a yellow flag, the VSC or after a rejoin: the host's cap (a little under it, so
// its limiter never steps in), and braked for in time before the flagged stretch begins so the car arrives
// at the cap instead of being clamped to it.
float flagSpeed(const RacingLine& r, const RRSensors* in, float v) {
    (void)v;
    float cap = in->speed_cap > 0.0f ? (in->speed_cap > 3.0f ? in->speed_cap - 0.7f : in->speed_cap) : 1e9f;
    if (in->incident_ds > 0.0f && in->incident_ds < 600.0f) {
        // On the racing surface (or not seen yet) it is a double yellow; a car beside the track is a single one.
        float vz = RR_DYELLOW_SPEED;
        for (int k = 0; k < in->num_nearby; ++k) {
            const RROpponent& o = in->nearby[k];
            if (o.ds > 0 && std::fabs(o.ds - in->incident_ds) < 15.0f && o.speed < 3.0f &&
                std::fabs(o.lateral) > r.tp[r.wrap(in->track_index + (int)(o.ds / r.ds))].half_width + 1.0f)
                vz = RR_YELLOW_SPEED;
        }
        const float toZone = std::max(0.0f, in->incident_ds - RR_YELLOW_BEHIND);
        cap = std::min(cap, std::sqrt((vz - 3.0f) * (vz - 3.0f) + 2.0f * 7.0f * toZone));
    }
    return cap;
}

// ---------------------------------------------------------------- driving

static long gJfwSteps = 0, gJfwLoose = 0, gJfwLoose2 = 0;
void drive(void* self, const RRSensors* in, RRControl* out) {
    if (in->dist_raced > 0) { ++gJfwSteps; int lw = 0; for (int w = 0; w < 4; ++w) lw += in->wheel_surface[w] == RR_SURF_GRASS || in->wheel_surface[w] == RR_SURF_GRAVEL || in->wheel_surface[w] == RR_SURF_DIRT; gJfwLoose += lw > 0; gJfwLoose2 += lw >= 2; }
    auto* r = static_cast<RacingLine*>(self);
    const float v = std::max(0.0f, in->speed_x);
    const int idx = in->track_index;
    const float s = in->dist_from_start;

    if (in->time < 0.05) {
        r->startLat = in->track_pos * r->tp[idx].half_width;
        r->startDist = in->dist_raced;
        r->fuelRef = in->fuel;
        r->fuelDistRef = r->wearDistRef = std::max(0.0f, in->dist_raced);
    }
    // A finished service resets the strategy's references.
    if (in->pit_stops != r->stopsSeen) {
        r->stopsSeen = in->pit_stops;
        r->fuelRef = in->fuel;
        r->fuelDistRef = in->dist_raced;
        if (r->order.pit_tires) {
            r->wearRef = 0;
            r->wearDistRef = in->dist_raced;
        }
        r->mode = PIT_OUT;
    }

    out->pit_limiter = in->pit_zone;  // the limiter backs up the speed plan on the pit road (ABI 13)
    if (rr_held(in, out)) {  // held after an incident: the host ignores the controls, and it is not "stuck"
        std::snprintf(out->status, sizeof out->status, "held");
        return;
    }
    if (in->pit_state == RR_PIT_SERVICE) {
        out->brake = 1;
        std::snprintf(out->status, sizeof out->status, "in the box  %.1f s", in->service_time_left);
        return;
    }
    learnLimit(*r, in, idx, r->mode != RACE || r->atkCar >= 0 || std::fabs(r->passOffset) > 0.5f);
    // Stuck or turned round (outside the pit lane, also on the way in or out):
    // get going again; a stop we were heading for is given up and re-planned.
    if (in->pit_state != RR_PIT_SERVICE && rr_recover(&r->recovery, in, out, r->car.max_steer)) {
        r->binLost = true;
        // Spun in the pit lane: straighten up and carry on with the stop.
        // Outside it, give the stop up and plan again.
        if (r->mode != RACE && in->pit_state == RR_PIT_NONE) {
            if (std::getenv("RL_DEBUG")) std::fprintf(stderr, "car %d stop abandoned (recovering) lap %d\n", r->index, in->lap);
            r->mode = RACE;
            r->plan[0] = 0;
            r->decidedThisLap = false;
        }
        r->cleanLap = false;
        std::snprintf(out->status, sizeof out->status, "recovering");
        return;
    }

    // Re-plan the speed profile for the fuel load and tyres once a lap, and at
    // once after a hit that cost downforce.
    const float mass = r->car.mass + in->fuel * r->car.fuel_density;
    const float dmg = std::min(1.0f, in->damage / 8000.0f);
    if (std::fabs(dmg - r->damage) > 0.03f) {
        r->damage = dmg;
        planSpeed(*r, mass, in->tire_grip);
    }
    learnTiming(*r, in, in->lap != r->plannedLap);
    if (in->lap != r->plannedLap) {
        r->plannedLap = in->lap;
        if (r->kMode == 1 && r->car.kers_power > 0) {
            // the lap that just ended: did the store run dry, or end full with energy unused? Then re-plan the spending.
            if (!r->kAdapt) {}
            else if (r->kStoreMin < 0.25e6f) r->kBudget = std::max(0.8e6f, r->kBudget * 0.88f);
            else if (r->kStoreMin > 1.2e6f) r->kBudget = std::min(4.0e6f, r->kBudget * 1.15f);
            r->kStoreMin = 4e6f;
            kersStart(*r, mass);
        }
        if (r->adjDirty || std::fabs(mass - r->plannedMass) > 3.0f || std::fabs(in->tire_grip - r->plannedGrip) > 0.003f) {
            planSpeed(*r, mass, in->tire_grip);
            r->adjDirty = false;
        }
    }

    kersStep(*r, 3);
    if (r->progStints > 0) practiceStops(*r, in);
    else strategy(*r, in);
    if (r->mode == PIT_OUT && in->pit_state == RR_PIT_NONE && !r->inSpan(s, r->pit.entry_s, r->pit.exit_s)) {
        r->mode = RACE;
        r->plan[0] = 0;
    }
    // Overshot the box: give up on this stop.
    if (r->mode == PIT_IN && in->pit_state == RR_PIT_LANE && r->signedDs(in->pit_box_s, s) > 2.5f) {
        r->mode = PIT_OUT;
        std::snprintf(r->plan, sizeof r->plan, "missed the box");
    }
    const bool pitting = r->mode != RACE;
    const bool serviced = r->mode == PIT_OUT;

    float speedCap = 1e9f;
    float want = 0;
    if (!pitting) {
        want = racecraft(*r, in, idx, v, &speedCap, &r->pushBtn);
    } else {
        r->atkCar = -1;
        r->pushBtn = false;
    }
    if (!pitting) {
        // The offset has to be unwound before the line sweeps out towards the edge: it may never ask for more than the
        // room the track leaves beside the line over the next seconds.
        float roomPos = 1e9f, roomNeg = -1e9f;
        const int look = (int)((30.0f + 1.6f * v) / r->ds);
        for (int k = 0; k <= look; k += 4) {
            const int i = r->wrap(idx + k);
            const float hwI = r->tp[i].half_width - r->edgeKeep;
            roomPos = std::min(roomPos, hwI - r->offset[i]);
            roomNeg = std::max(roomNeg, -hwI - r->offset[i]);
        }
        want = std::clamp(want, std::min(0.0f, roomNeg), std::max(0.0f, roomPos));
    }
    moveOffset(*r, want, in->dt > 0 ? in->dt : 0.02f);
    if (r->dbgStrike && r->atkCar < 0 && std::fabs(r->passOffset) > 1.5f && in->time - r->dbgLast > 0.1 && in->dist_raced > 0 && in->time > 10.5 && in->time < 14.5) {
        r->dbgLast = in->time;
        std::fprintf(stderr, "PO t=%.1f s=%.0f want=%.2f pass=%.2f latV=%.2f line=%.2f lo=%.1f hi=%.1f v=%.1f\n", in->time, s, want, r->passOffset, r->latV, r->offset[idx], r->sideLo, r->sideHi, v);
    }

    // The path itself (not just the racecraft target) keeps clear of cars
    // alongside: the racing line moves across the track into corners.
    if (pitting) {
        r->sideLo = -1e9f;
        r->sideHi = 1e9f;
    }
    // Off the grid: keep to our side of the track and ease onto the line over
    // the first few hundred metres instead of diving across the field.
    const float launch = smooth01((in->dist_raced - r->startDist) / 400.0f);
    // Track limits: if the wheels on our side are close to (or over) the white line, pull the target
    // inwards, smoothly. The line keeps well inside on the straights anyway; this is for the case where
    // the car drifts wider than the line (a hit, a slide, the tracking lagging in a quick change of direction).
    {
        const float sgn = in->track_pos >= 0 ? 1.0f : -1.0f, hwHere = r->tp[idx].half_width;
        float inner = 1e9f;
        for (int w = 0; w < 4; ++w) inner = std::min(inner, sgn * in->wheel_track_pos[w]);
        const float room = hwHere - inner;  // how far the innermost wheel on that side is inside the line
        float want = 0;
        if (std::fabs(in->track_pos) > 0.5f && room < 0.6f) want = std::min(2.0f, (0.6f - room) * 2.5f) * sgn;
        const float dtg = in->dt > 0 ? in->dt : 0.02f;
        r->guard += (want - r->guard) * std::min(1.0f, dtg / (std::fabs(want) > std::fabs(r->guard) ? 0.08f : 0.4f));
    }
    auto targetOffset = [&](int i) {
        if (pitting) return pitOffset(*r, i, in->pit_box_s, serviced);
        float line = r->offset[r->wrap(i)] - r->guard;
        if (launch < 1.0f) line = r->startLat + (line - r->startLat) * launch;
        // a pass offset never carries the path outside the track (or past the racing line itself, which may ride the kerb)
        float pos = line + r->passOffset;
        const float capW = std::max(std::fabs(line), r->tp[r->wrap(i)].half_width - r->edgeKeep);
        pos = std::clamp(pos, -capW, capW);
        return std::clamp(pos, r->sideLo, r->sideHi);
    };

    // Pure pursuit on the path, plus a cross-track term (pure pursuit alone
    // drifts wide at speed because the car understeers).
    float ld = r->look * (6.0f + 0.22f * v);
    int ahead = (int)(ld / r->ds);
    int ti = r->wrap(idx + ahead);
    P2 tgt = r->pointAt(ti, targetOffset(ti));
    float dx = tgt.x - in->x, dy = tgt.y - in->y;
    float cy = std::cos(in->yaw), sy = std::sin(in->yaw);
    float lx = cy * dx + sy * dy, ly = -sy * dx + cy * dy;
    float alpha = std::atan2(ly, lx);
    float dist = std::sqrt(lx * lx + ly * ly);
    float delta = std::atan(2.0f * r->car.wheelbase * std::sin(alpha) / std::max(dist, 1.0f));
    float lateral = in->track_pos * r->tp[idx].half_width;
    float crossErr = targetOffset(idx) - lateral;  // + = path is to our left
    delta += std::atan(1.5f * crossErr / (v + 5.0f));
    // Yaw-rate feedback against the rate the line asks for: damps the weave
    // that pure pursuit plus the cross-track term can build up at speed.
    delta -= r->yawGain * (in->yaw_rate - v * r->kappaSigned[r->wrap(idx + 2)]);
    out->steer = std::clamp(delta / r->car.max_steer, -1.0f, 1.0f);

    // Tyre temperature: the profile assumes tyres in their window. Cold or
    // overheated ones have less grip (axle_grip against tire_grip), and past
    // our heat tolerance we back off on purpose to cool them.
    {
        float f = 1.0f;
        if (in->tire_temp_window[1] > 0) {  // ABI 4 host
            const float grip = std::max(0.5f, in->tire_grip);
            f = std::clamp(std::min(in->axle_grip[0], in->axle_grip[1]) / grip, 0.8f, 1.05f);
            // the hottest single tyre: one cooking tyre goes off before its axle's mean shows it
            float hottest = std::max(in->tire_temp[0], in->tire_temp[1]);
            if (in->tire_temp_wheel[0] > 0)
                for (int w = 0; w < 4; ++w) hottest = std::max(hottest, in->tire_temp_wheel[w] - 3.0f);
            const float over = hottest - (in->tire_temp_window[1] + r->heat);
            if (over > 0) f *= std::max(0.9f, 1.0f - 0.006f * over);
        }
        const float dt = in->dt > 0 ? in->dt : 0.02f;
        r->tyreNow += (f - r->tyreNow) * std::min(1.0f, dt / 1.5f);
    }
    // Brakes: cold discs bite less and hot ones fade (see brake_temp_window).
    // Re-plan the braking points for the grip they have, and lift and coast to
    // cool them when they get close to fading.
    if (in->brake_temp_window[1] > 0) {
        const float lo = in->brake_temp_window[0], hi = in->brake_temp_window[1];
        float coldest = 1e9f, hottest = -1e9f;
        for (int w = 0; w < 4; ++w) {
            coldest = std::min(coldest, in->brake_temp[w]);
            hottest = std::max(hottest, in->brake_temp[w]);
        }
        float f = 1.0f;
        if (coldest < lo) f = 0.75f + 0.25f * std::clamp((coldest - 50.0f) / (lo - 50.0f), 0.0f, 1.0f);
        if (hottest > hi) f = std::min(f, std::max(0.6f, 1.0f - 0.002f * (hottest - hi)));
        const float dt = in->dt > 0 ? in->dt : 0.02f;
        r->brakeNow += (f - r->brakeNow) * std::min(1.0f, dt / 1.0f);
        if (std::fabs(r->brakeNow - r->brakePlanned) > 0.03f && in->time >= r->brakeReplanAt) {
            r->brakePlanned = r->brakeNow;
            planSpeed(*r, mass, in->tire_grip);
            r->brakeReplanAt = in->time + 2.0;
        }
        r->brakesHot = hottest > hi - (r->brakesHot ? 60.0f : 30.0f);
    }
    // Speed control against the profile, looking a little ahead for actuator lag.
    int si = r->wrap(idx + (int)(v * 0.15f / r->ds) + 1);
    // Dirty air (a car close ahead) takes downforce, the front's most: corner speeds and braking points shift with it.
    const float airF = r->speed[si] < 72.0f ? 1.0f - r->airK * std::clamp(in->dirty_air, 0.0f, 0.12f) : 1.0f;
    float vTarget = std::min(r->speed[si] * std::sqrt(r->tyreNow) * airF, speedCap);
    // A crawling, stopped or rejoining car ahead: brake to pass it safely (rr_awareness.h).
    {
        const float hzLat = in->track_pos * r->tp[idx].half_width;
        vTarget = std::min(vTarget, rr_hazard_speed(in, hzLat, hzLat, v, 22.0f * rr_stopping_factor(in)));
    }

    vTarget = std::min(vTarget, flagSpeed(*r, in, v));
    if (!pitting) vTarget = std::min(vTarget, contactSpeed(in, v));
    // Closed-loop limit: whatever the plan says, if an axle is asked for more than it has, slow to what it can hold. The
    // cornering force asked goes with the square of the speed, so v / sqrt(use) is where it would be exactly at the limit.
    {
        float use = in->grip_use[0];
        if (r->lastAccel < 0.15f) use = std::max(use, in->grip_use[1]);
        const float dt = in->dt > 0 ? in->dt : 0.02f;
        r->useF += (use - r->useF) * std::min(1.0f, dt / (use > r->useF ? 0.06f : 0.5f));
        if (v > 20.0f && r->useF > r->govAt && in->pit_state == RR_PIT_NONE && !JFW_LOOSE(in))
            vTarget = std::min(vTarget, v / std::sqrt(r->useF / r->govAt) * 0.995f);
    }
    if (pitting) {
        const RRPitInfo& p = r->pit;
        const float vLim = p.speed_limit * 0.93f;
        if (r->mode == PIT_IN) {
            out->pit_request = 1;
            out->pit_fuel = r->order.pit_fuel;
            out->pit_tires = r->order.pit_tires;
            out->pit_repair = r->order.pit_repair;
            // Brake for the limit by the pit entry line, then for the box.
            float toLane = in->pit_zone || r->inSpan(s, p.entry_s, p.lane_end_s) ? 0.0f : r->fwd(s, p.entry_s);
            vTarget = std::min(vTarget, std::sqrt(vLim * vLim + 2 * 7.0f * toLane));
            float toBox = r->signedDs(s, in->pit_box_s);
            if (toBox > -3.0f) vTarget = std::min(vTarget, std::sqrt(2 * 3.0f * std::max(0.0f, toBox - 0.3f)));
            if (toBox < 0.6f && v < 3.0f) vTarget = 0;
        } else if (in->pit_zone || r->inSpan(s, p.lane_start_s, p.lane_end_s)) {
            vTarget = std::min(vTarget, vLim);
            // Pulling out of the box: let cars already in the lane go by.
            if (v < 3.0f)
                for (int k = 0; k < in->num_nearby; ++k) {
                    const RROpponent& o = in->nearby[k];
                    if (o.ds < 2.0f && o.ds > -30.0f && o.speed > 3.0f && o.pit_state != RR_PIT_NONE) vTarget = 0;
                }
        }
    }

    // Lift and coast to save fuel: off the throttle this far before a braking zone.
    bool coast = false;
    const float coastShare = std::max(r->fuelSave, r->brakesHot ? 0.5f : 0.0f);
    if (coastShare > 0 && !pitting && v > 40.0f) {
        const int ahead = (int)(coastShare * kCoastDist / r->ds);
        for (int k = 4; k <= ahead && !coast; k += 4) coast = r->speed[r->wrap(idx + k)] < v - 8.0f;
    }
    float err = vTarget - v;
    if (vTarget <= 0.01f) out->brake = 1;
    else if (coast && err > -2.0f) out->accel = 0;
    else if (err > 0) out->accel = std::clamp(0.5f + 0.5f * err, 0.0f, 1.0f);
    else {
        out->brake = std::clamp(-0.25f * err, 0.0f, 1.0f);
        // Braking and cornering share the tyres' grip: what the bend already asks of them leaves less for the brakes (a hard
        // brake mid-bend only pushes the front wide). The share left over, with a margin, caps the pedal.
        if (r->brakeCircle > 0 && v > 15.0f) {
            const float dl = r->car.downforce_coeff * v * v / mass;
            const float aMax = loadMu(r->car.tire_mu * in->tire_grip * r->tyreNow, mass * 9.81f + r->car.downforce_coeff * v * v, mass) * (9.81f + dl);
            const float f = std::min(1.0f, std::fabs(in->accel_y) / std::max(1.0f, aMax));
            const float left = std::sqrt(std::max(0.0f, 1.0f - f * f)) * aMax / std::max(1.0f, r->car.max_brake_force / mass);
            out->brake = std::min(out->brake, std::clamp(r->brakeCircle * left, r->brakeFloor, 1.0f));
        }
    }
    // Traction control: cut quickly when the rear is past its grip, restore slowly.
    // Traction, oversteer catches and understeer (see rr_awareness.h).
    rr_grip_guard(in, out, &r->tc, r->car.max_steer);
    r->lastAccel = out->accel;
    if (JFW_LOOSE(in) && !pitting) out->accel = std::min(out->accel, 0.5f);
    // 2013's KERS on a full throttle with the wheels gripping, and the DRS flap whenever it is ours
    // and we are not braking or about to (it closes on the brakes by itself).
    {
        r->kStoreMin = std::min(r->kStoreMin, in->kers_store);
        bool deploy = in->kers_deploy_left > 0 && out->accel > 0.9f && in->wheel_spin < 0.05f && !pitting && in->kers_store > 0;
        if (deploy) {
            // the motor adds torque at the rear: while the bend is using the tyres it only pushes the car wide
            const float aMax = loadMu(r->car.tire_mu * in->tire_grip * r->tyreNow, mass * 9.81f + r->car.downforce_coeff * v * v, mass) *
                               (9.81f + r->car.downforce_coeff * v * v / mass);
            if (std::fabs(in->accel_y) > r->kLatMax * aMax || in->grip_use[1] > 0.92f || in->grip_use[0] > 1.0f) deploy = false;
        }
        if (deploy && r->kMode == 2) deploy = false;
        if (deploy && r->kMode == 1 && !r->kValue.empty()) {
            const float val = r->kValue[std::min((int)r->kValue.size() - 1, idx / RacingLine::kChunk)];
            float thr = r->kThr;
            const float store = in->kers_store;
            if (store > 0.9f * r->car.kers_store) thr = 0;                  // a full store stops the recovery: use it
            else if (store < 0.3e6f) thr = std::max(thr * 1.6f, thr);        // nearly empty: only the best places
            if (r->pushBtn && store > 0.25e6f) thr = std::min(thr, 0.15f * r->kThr);  // overtaking or being overtaken: spend it
            deploy = val >= thr;
        }
        out->kers = deploy ? 1.0f : 0.0f;
    }
    out->drs = ((in->drs_state == RR_DRS_AVAILABLE || in->drs_state == RR_DRS_OPEN) && out->brake < 0.02f &&
                out->accel > 0.9f && !coast && in->grip_use[1] < 1.0f)
                   ? 1
                   : 0;

    const char* what = pitting              ? r->plan
                       : r->atkCar >= 0     ? "passing"
                                            : "line";
    if (pitting) std::snprintf(out->status, sizeof out->status, "%s", what);
    else std::snprintf(out->status, sizeof out->status, "%s  %.0f km/h", what, vTarget * 3.6f);
    // The plan, for the viewer: the window of the next stop and its tyres.
    if (r->planNow.valid && r->planNow.stops > 0 && !pitting) {
        out->pit_window[0] = r->planLap + r->planNow.windowLo;
        out->pit_window[1] = r->planLap + r->planNow.windowHi;
        out->pit_plan_tires = r->planNow.compounds[0];
    }
    if (in->wheels_outside >= 4 && r->dbgStrike && in->dist_raced > 0)
        std::fprintf(stderr, "STRIKE t=%.1f lap %d s=%.0f v=%.1f tp=%.2f vT=%.1f prof=%.1f cap=%.1f line=%.2f pass=%.2f atk=%d side=[%.1f,%.1f] guard=%.2f gu=%.2f/%.2f ang=%.2f air=%.3f tF=%.0f/%.0f axg=%.3f/%.3f kers=%d\n",
                     in->time, in->lap, s, v, in->track_pos, vTarget, r->speed[si], speedCap, r->offset[idx], r->passOffset, r->atkCar, r->sideLo, r->sideHi, r->guard,
                     in->grip_use[0], in->grip_use[1], in->angle, in->dirty_air, in->tire_temp[0], in->tire_temp[1], in->axle_grip[0], in->axle_grip[1], (int)(out->kers > 0));
    out->debug[0] = vTarget;
    out->debug[1] = r->offset[idx];
    out->debug[2] = r->passOffset;
    out->debug[3] = (float)r->mode;
    out->debug[4] = r->atkSide;
    out->debug[5] = std::max(-99.0f, r->sideLo);
    out->debug[6] = std::min(99.0f, r->sideHi);
    out->debug[7] = std::min(999.0f, speedCap);
}

void destroy(void* self) { if (getenv("JFW_DBG")) std::fprintf(stderr, "JFW loose %.2f%% (2+ wheels %.2f%%) of %ld steps" "%c", 100.0 * gJfwLoose / std::max(1L, gJfwSteps), 100.0 * gJfwLoose2 / std::max(1L, gJfwSteps), gJfwSteps, 10); delete static_cast<RacingLine*>(self); }

int debugPath(void* self, float* xy, int maxPoints) {
    auto* r = static_cast<RacingLine*>(self);
    int step = std::max(1, (int)std::lround(2.0f / r->ds));
    int count = 0;
    for (int i = 0; i <= r->n() && count < maxPoints; i += step, ++count) {
        const P2& p = r->line[r->wrap(i)];
        xy[2 * count] = p.x;
        xy[2 * count + 1] = p.y;
    }
    return count;
}

const RRRobotApi kApi = {RR_ABI_VERSION, RL_NAME, "Raylib Racers examples", create, drive, destroy, debugPath, sessionEnd};

}  // namespace

extern "C" RR_EXPORT const RRRobotApi* rr_robot_entry(void) { return &kApi; }
