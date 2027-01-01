// The trackside kit: everything a circuit has round its road that is not the road. Grandstands and their crowds,
// advertising hoardings, catch fences, tyre and block barriers, gantries, bridges, the pit building, marshal posts,
// screens, towers, service roads, parked cars... Asked for by "feature" lines in the track file or, without touching
// the track file, in assets/venues/<slug>.venue (docs/visual_overhaul/VENUES.md lists the kinds and their arguments).
//
// All of it is merged by 300 m stretch of track into seven meshes a stretch (one per material), so what is out of view
// is culled and a full view costs a few dozen draw calls. Signs, people and windows share one atlas
// (tools/make_venue_atlas.py). Nothing here touches the simulation.
#include "track_scene.hpp"
#include "buildings.hpp"
#include "venue_a.hpp"

#ifdef _MSC_VER
#pragma warning(disable : 4996)  // sscanf
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "raymath.h"

using gfx::Vertex;
using rr::Vec2;
using Feature = rr::Track::Feature;

namespace {

uint32_t hash3(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float rnd(int x, int y, int seed) { return (hash3(x, y, seed) & 0xffffff) / 16777215.0f; }
// smooth noise 0..1 along one axis (the crowd's gaps and the patches of one colour)
float wave(float x, int seed) {
    const int i = (int)std::floor(x);
    float f = x - i;
    f = f * f * (3 - 2 * f);
    return rnd(i, 3, seed) * (1 - f) + rnd(i + 1, 3, seed) * f;
}

Vector3 up(float h) { return {0, h, 0}; }

struct Col { float r, g, b; };  // linear albedo
// Plausible albedos: white paint reflects three quarters of the light, concrete not half.
constexpr Col kWhite{0.72f, 0.72f, 0.70f}, kPanel{0.55f, 0.56f, 0.56f}, kConcrete{0.40f, 0.39f, 0.36f}, kOldConcrete{0.27f, 0.26f, 0.235f},
    kSteel{0.30f, 0.31f, 0.32f}, kDarkSteel{0.09f, 0.095f, 0.10f}, kBlack{0.022f, 0.022f, 0.024f}, kTarmac{0.115f, 0.112f, 0.108f},
    kOrange{0.68f, 0.17f, 0.03f}, kRed{0.47f, 0.022f, 0.025f}, kBlue{0.025f, 0.075f, 0.30f}, kGreen{0.03f, 0.135f, 0.05f},
    kYellow{0.72f, 0.45f, 0.02f}, kWood{0.20f, 0.13f, 0.075f};
Col mul(Col c, float k) { return {c.r * k, c.g * k, c.b * k}; }

// The advertising boards of the atlas, by the name the venue files use.
const char* const kBrands[] = {"veloce_y", "veloce_k", "nordwind_g", "nordwind_w", "apex_b", "apex_w", "rr2_r", "rr2_k", "solaria_w",
                               "aurelia_n", "kestrel_t", "orbis_o", "fontana_g", "voltara_v", "meridio_w"};
const char* const kBrandRegions[] = {"ad_veloce_y", "ad_veloce_k", "ad_nordwind_g", "ad_nordwind_w", "ad_apex_b", "ad_apex_w", "ad_rr2_r", "ad_rr2_k",
                                     "ad_solaria_w", "ad_banca_n", "ad_kestrel_t", "ad_orbis_o", "ad_fontana_g", "ad_voltara_v", "ad_meridio_w"};
constexpr int kNumBrands = 15;
// Colours by name, for the arguments that take one.
struct NamedCol { const char* name; Col c; };
const NamedCol kColours[] = {{"white", kWhite}, {"red", kRed}, {"blue", kBlue}, {"green", kGreen}, {"yellow", kYellow}, {"grey", kConcrete},
                             {"black", kBlack}, {"orange", kOrange}, {"lightblue", {0.12f, 0.33f, 0.58f}},
                             {"tarmac", {0.135f, 0.132f, 0.128f}}, {"sand", {0.52f, 0.40f, 0.22f}}};  // paved and sandy run-off, for "paint"
constexpr int kNumColours = 11;
Col colourOf(float i) { return kColours[std::clamp((int)i, 0, kNumColours - 1)].c; }

// How the weathered pit building is dressed: "style buildings 2 LOOK". No two circuits share one.
struct PitLook {
    Col skin, render, dark, slab, trim;  // cladding of the back and the solid panels, pillars, the front behind the glass, floor bands, the roof's edge
    int cover;                           // what the skin is: 0 smooth sheets, 1 boards, 2 brick, 3 ribbed metal, 4 render, 5 stone
    int shade;                           // before the glass: 0 nothing, 1 upright fins, 2 lying louvres
    float pane;                          // how wide the panes are, times the usual
};
const PitLook kPits[] = {
    {{0.55f, 0.55f, 0.53f}, {0.52f, 0.515f, 0.495f}, {0.075f, 0.078f, 0.082f}, {0.56f, 0.56f, 0.545f}, {0.30f, 0.026f, 0.024f}, 0, 0, 1.0f},     // 0 plain sheets, red edge
    {{0.165f, 0.105f, 0.066f}, {0.30f, 0.295f, 0.275f}, {0.055f, 0.050f, 0.045f}, {0.36f, 0.355f, 0.335f}, {0.060f, 0.062f, 0.066f}, 1, 1, 1.0f},  // 1 dark boards, fins
    {{0.58f, 0.585f, 0.58f}, {0.36f, 0.365f, 0.365f}, {0.045f, 0.047f, 0.050f}, {0.60f, 0.605f, 0.60f}, {0.035f, 0.055f, 0.13f}, 0, 0, 1.45f},      // 2 white, wide glass
    {{0.50f, 0.415f, 0.275f}, {0.47f, 0.40f, 0.285f}, {0.14f, 0.115f, 0.085f}, {0.53f, 0.485f, 0.39f}, {0.205f, 0.080f, 0.048f}, 4, 0, 0.85f},       // 3 warm render
    {{0.46f, 0.445f, 0.40f}, {0.42f, 0.41f, 0.375f}, {0.065f, 0.085f, 0.072f}, {0.50f, 0.49f, 0.455f}, {0.030f, 0.105f, 0.050f}, 4, 2, 1.0f},        // 4 pale render, louvres
    {{0.225f, 0.105f, 0.066f}, {0.46f, 0.45f, 0.42f}, {0.070f, 0.070f, 0.072f}, {0.50f, 0.49f, 0.46f}, {0.030f, 0.085f, 0.045f}, 2, 0, 0.9f},         // 5 brick
    {{0.245f, 0.235f, 0.205f}, {0.40f, 0.39f, 0.355f}, {0.060f, 0.064f, 0.068f}, {0.44f, 0.43f, 0.40f}, {0.035f, 0.065f, 0.15f}, 5, 1, 1.0f},          // 6 stone, fins
    {{0.56f, 0.555f, 0.52f}, {0.50f, 0.495f, 0.46f}, {0.050f, 0.070f, 0.066f}, {0.57f, 0.565f, 0.53f}, {0.035f, 0.14f, 0.085f}, 0, 2, 1.2f},            // 7 white, louvres
    {{0.27f, 0.275f, 0.275f}, {0.33f, 0.33f, 0.32f}, {0.040f, 0.040f, 0.042f}, {0.40f, 0.40f, 0.385f}, {0.50f, 0.32f, 0.025f}, 3, 0, 1.1f},               // 8 ribbed metal, yellow edge
    {{0.36f, 0.375f, 0.39f}, {0.47f, 0.475f, 0.47f}, {0.050f, 0.058f, 0.075f}, {0.52f, 0.525f, 0.52f}, {0.028f, 0.070f, 0.23f}, 0, 1, 1.3f},             // 9 grey-blue sheets, fins
};
constexpr int kNumPits = (int)(sizeof(kPits) / sizeof(kPits[0]));

const char* const kKinds[] = {"grandstand", "hoarding", "billboard", "fence", "tyrewall", "tecpro", "marshal", "crowd", "bridge", "gantry", "poles",
                              "screen", "tvtower", "timingtower", "serviceroad", "parking", "trucks", "tents", "containers", "cones", "crane", "flags",
                              "brakeboards", "paint", "banking", "paddock", "building", "skyline", "forest", "clearing", "bank", "concrete", "nodefaults",
                              "palms", "vines", "village", "offices", "leafroof", "floodlight", "flagstand", "drain"};  // (venue_b.cpp)

// The shirts a crowd wears: strips of the atlas, sit_NAME and stand_NAME, and how much of the crowd each makes up.
enum CrowdColour { CC_RED, CC_WHITE, CC_MIX, CC_ORANGE, CC_BLUE, CC_COUNT };
const char* const kCrowd[CC_COUNT] = {"red", "white", "mix", "orange", "blue"};

struct Region { float x = 0, y = 0, w = 1, h = 1; };  // of the atlas, 0..1
using Atlas = std::map<std::string, Region>;

// thin: posts, tubes and rails, which nobody misses far away; crowd: the single people, likewise (their rows stay in sign)
// brick .. lit: the weathered buildings (buildings.hpp)
struct Cell { gfx::MeshBuilder solid, thin, sign, crowd, glass, fence, paint, turf, brick, plaster, tiles, stone, ribbed, clad, panel, pane, lit; };  // turf: sand, matt

// An object's own axes: x along the track, y up, z away from it.
struct Frame {
    Vector3 o, x, z;
    Vector3 at(float px, float py, float pz) const { return o + x * px + up(py) + z * pz; }
    // the same place turned about the vertical
    Frame turned(float a) const {
        const float c = std::cos(a), s = std::sin(a);
        return {o, x * c + z * s, z * c - x * s};
    }
};

class Kit {
public:
    Kit(const rr::Track& t, const Atlas& a, std::function<float(Vec2)> ground, std::function<bool(Vec2, float)> clear)
        : tr(t), atlas(a), ground_(std::move(ground)), clear_(std::move(clear)), L(t.length()) {}

    const rr::Track& tr;
    const Atlas& atlas;
    std::map<int, Cell> cells;
    std::vector<Vector3> lampHeads;  // of the lamp posts, for the night presets
    std::vector<std::array<Vector3, 2>> strips;  // light strips on the buildings, from end to end: also for the night
    std::function<bool(Vector3)> built;  // whether something else has taken this spot

    void build(const Feature& f, const std::vector<Feature>& all);
    void extras(const Feature& f, int side);  // the kinds of venue_a.cpp
    void pitBuilding(float s0, float s1);
    bool weathered = false;  // "style buildings 2"
    int pits = 0;            // which of kPits
    void hall(const Feature& f, int side);
    void village(const Feature& f, int side);
    void offices(const Feature& f, int side);
    buildings::Sink sink() { return {&c_->brick, &c_->plaster, &c_->tiles, &c_->stone, &c_->ribbed, &c_->clad, &c_->panel, &c_->pane, &c_->lit, &c_->thin}; }

private:
    std::function<float(Vec2)> ground_;
    std::function<bool(Vec2, float)> clear_;
    float L;
    Cell* c_ = nullptr;
    std::vector<Vector4> taken_;  // (venue_a::Ctx::taken)
    std::vector<std::array<Vector2, 4>> stands_;  // the ground every section of a grandstand covers
    const std::vector<Feature>* all_ = nullptr;

    float wrapS(float s) const { s = std::fmod(s, L); return s < 0 ? s + L : s; }
    void at(float s) { c_ = &cells[(int)(wrapS(s) / 300.0f)]; }
    float span(const Feature& f) const {
        if (f.s1 - f.s0 >= L - 1.0f) return L;
        float d = std::fmod(f.s1 - f.s0, L);
        return d < 0 ? d + L : d;
    }
    static float arg(const Feature& f, size_t i, float d) { return i < f.args.size() ? f.args[i] : d; }

    // ---- places
    float hw(float s) const { return tr.at(tr.indexAt(s)).halfWidth; }
    float barrier(float s, int side) const { return tr.barrierOffset(s, side, hw(s)); }
    Vector3 T(float s, float lat, float h) const { const Vec2 p = tr.pointAt(s, lat); return {p.x, h, -p.y}; }
    float G(float s, float lat) const { return ground_(tr.pointAt(s, lat)); }
    // height of the road's own plane out to the barrier, as the barriers stand on it
    float E(float s, float lat) const {
        const auto& a = tr.at(tr.indexAt(s));
        const float l = std::clamp(lat, -a.halfWidth, a.halfWidth), over = std::max(0.0f, std::fabs(lat) - a.halfWidth);
        return tr.heightAt(s, l) - over * 0.025f;
    }
    Frame frame(float s, int side, float lat) const {
        const Vec2 d = tr.dirAt(s);
        const Vector3 x = {d.x, 0, -d.y}, n = {-d.y, 0, -d.x};  // n: to the left of the track
        return {T(s, side * lat, G(s, side * lat)), x, n * (float)side};
    }
    bool clear(float s, int side, float lat, float margin) const { return clear_(tr.pointAt(s, side * lat), margin); }
    // The object footprint x0..x1 by z0..z1 (m) round a frame, tested against every stretch of the track. The frame is
    // then set on the lowest ground under it, and `drop` says how much higher the ground gets.
    bool settle(Frame& f, float x0, float x1, float z0, float z1, float margin, float* drop = nullptr) const {
        float lo = 1e9f, hi = -1e9f;
        const int nx = std::max(1, (int)std::ceil((x1 - x0) / 8.0f)), nz = std::max(1, (int)std::ceil((z1 - z0) / 8.0f));
        for (int i = 0; i <= nx; ++i)
            for (int k = 0; k <= nz; ++k) {
                const Vector3 p = f.at(x0 + (x1 - x0) * i / nx, 0, z0 + (z1 - z0) * k / nz);
                const Vec2 q{p.x, -p.z};
                if (!clear_(q, margin)) return false;
                const float g = ground_(q);
                lo = std::min(lo, g);
                hi = std::max(hi, g);
            }
        f.o.y = lo;
        if (drop) *drop = hi - lo;
        return true;
    }

    // ---- shapes
    static Vertex vtx(Vector3 p, Vector3 n, Vector2 uv, Col c, float ao = 1.0f) {
        Vertex v{};
        v.p = p;
        v.n = n;
        v.uv = uv;
        const auto b = [](float x) { return (unsigned char)std::clamp(x * 255.0f + 0.5f, 0.0f, 255.0f); };
        v.c[0] = b(c.r);
        v.c[1] = b(c.g);
        v.c[2] = b(c.b);
        v.c[3] = b(ao);
        return v;
    }
    // A flat quad (corners in order round it) facing `out`; aoA for the a-b edge, aoC for the c-d edge.
    static void face(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 out, Col col, float aoA = 1, float aoC = 1) {
        Vector3 n = Vector3CrossProduct(b - a, c - a);
        if (Vector3LengthSqr(n) < 1e-10f) n = Vector3CrossProduct(c - a, d - a);
        n = Vector3Normalize(n);
        mb.reserve(4);
        const float u = Vector3Distance(a, b), v = Vector3Distance(a, d), u0 = std::fmod(std::fabs(a.x + a.z), 3.0f), v0 = std::fmod(std::fabs(a.y), 3.0f);
        const bool flip = Vector3DotProduct(n, out) < 0;
        if (flip) n = n * -1.0f;
        const int i = mb.add(vtx(a, n, {u0, v0}, col, aoA));
        mb.add(vtx(b, n, {u0 + u, v0}, col, aoA));
        mb.add(vtx(c, n, {u0 + u, v0 + v}, col, aoC));
        mb.add(vtx(d, n, {u0, v0 + v}, col, aoC));
        if (flip) { mb.tri(i, i + 2, i + 1); mb.tri(i, i + 3, i + 2); }
        else { mb.tri(i, i + 1, i + 2); mb.tri(i, i + 2, i + 3); }
    }
    // Eight corners, bottom four then top four. `bottom` for overhangs.
    static void hexa(gfx::MeshBuilder& mb, const Vector3 c[8], Col col, bool bottom, float ao) {
        Vector3 mid{};
        for (int k = 0; k < 8; ++k) mid = mid + c[k] * 0.125f;
        for (int k = 0; k < 4; ++k) {
            const int j = (k + 1) % 4;
            face(mb, c[k], c[j], c[j + 4], c[k + 4], (c[k] + c[j] + c[j + 4] + c[k + 4]) * 0.25f - mid, col, ao, 1);
        }
        face(mb, c[4], c[5], c[6], c[7], (c[4] + c[6]) * 0.5f - mid, col);
        if (bottom) face(mb, c[0], c[1], c[2], c[3], (c[0] + c[2]) * 0.5f - mid, col, ao * 0.8f, ao * 0.8f);
    }
    void blockT(float s0, float s1, float l0, float l1, float h0, float h1, Col col, bool bottom = false, float ao = 0.75f) {
        const Vector3 c[8] = {T(s0, l0, h0), T(s1, l0, h0), T(s1, l1, h0), T(s0, l1, h0), T(s0, l0, h1), T(s1, l0, h1), T(s1, l1, h1), T(s0, l1, h1)};
        hexa(c_->solid, c, col, bottom, ao);
    }
    static void blockIn(gfx::MeshBuilder& mb, const Frame& f, float x0, float x1, float y0, float y1, float z0, float z1, Col col, bool bottom = false, float ao = 0.8f) {
        const Vector3 c[8] = {f.at(x0, y0, z0), f.at(x1, y0, z0), f.at(x1, y0, z1), f.at(x0, y0, z1), f.at(x0, y1, z0), f.at(x1, y1, z0), f.at(x1, y1, z1), f.at(x0, y1, z1)};
        hexa(mb, c, col, bottom, ao);
    }
    void block(const Frame& f, float x0, float x1, float y0, float y1, float z0, float z1, Col col, bool bottom = false, float ao = 0.8f) {
        blockIn(c_->solid, f, x0, x1, y0, y1, z0, z1, col, bottom, ao);
    }
    // A square tube between two points.
    void beam(Vector3 a, Vector3 b, float w, Col col) {
        const Vector3 d = Vector3Normalize(b - a);
        const Vector3 s = Vector3Normalize(Vector3CrossProduct(d, std::fabs(d.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0})) * (w * 0.5f);
        const Vector3 t = Vector3Normalize(Vector3CrossProduct(d, s)) * (w * 0.5f);
        const Vector3 o[4] = {s + t, t - s, s * -1.0f - t, s - t};
        for (int k = 0; k < 4; ++k) {
            const Vector3 p = o[k], q = o[(k + 1) % 4];
            face(c_->thin, a + p, a + q, b + q, b + p, p + q, col);
        }
    }
    // A round post: n-sided, no caps.
    void tube(Vector3 a, float h, float r, Col col, int n = 6) {
        for (int k = 0; k < n; ++k) {
            const float t0 = 2 * PI * k / n, t1 = 2 * PI * (k + 1) / n;
            const Vector3 p{std::cos(t0) * r, 0, std::sin(t0) * r}, q{std::cos(t1) * r, 0, std::sin(t1) * r};
            face(c_->thin, a + p, a + q, a + q + up(h), a + p + up(h), p + q, col, 0.7f, 1);
        }
    }
    Region region(const std::string& n) const {
        const auto it = atlas.find(n);
        return it == atlas.end() ? Region{} : it->second;
    }
    // A picture from the atlas: a bottom left, b bottom right, c top right, d top left as its reader sees it.
    // u0..u1 of its width.
    void picture(Vector3 a, Vector3 b, Vector3 c, Vector3 d, const Region& r, Col tint = {1, 1, 1}, float u0 = 0, float u1 = 1) {
        const Vector3 n = Vector3Normalize(Vector3CrossProduct(b - a, d - a));
        pictureN(a, b, c, d, n, r, tint, u0, u1);
    }
    void pictureN(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 n, const Region& r, Col tint, float u0 = 0, float u1 = 1, float aoLow = 1, bool single = false) {
        gfx::MeshBuilder& mb = single ? c_->crowd : c_->sign;
        mb.reserve(4);
        const int i = mb.add(vtx(a, n, {r.x + r.w * u0, r.y + r.h}, tint, aoLow));
        mb.add(vtx(b, n, {r.x + r.w * u1, r.y + r.h}, tint, aoLow));
        mb.add(vtx(c, n, {r.x + r.w * u1, r.y}, tint));
        mb.add(vtx(d, n, {r.x + r.w * u0, r.y}, tint));
        mb.tri(i, i + 1, i + 2);
        mb.tri(i, i + 2, i + 3);
    }
    // The same on an object: facing the track (front) or away from it.
    void sign(const Frame& f, float x0, float x1, float y0, float y1, float z, const Region& r, int side, bool front = true, Col tint = {1, 1, 1}) {
        const float dir = (side > 0) == front ? 1.0f : -1.0f;
        if (dir < 0) std::swap(x0, x1);
        picture(f.at(x0, y0, z), f.at(x1, y0, z), f.at(x1, y1, z), f.at(x0, y1, z), r, tint);
    }
    // People turn to the camera in the vertex shader (kPbrVS), and show their backs to one behind them. Their corners are
    // given as an upright card's, with the way from the foot (across, up) and the way to their backs in the picture in the
    // tangent; how: 2 one person, 3 part of a row, which only leans.
    void peopleCard(Vector3 foot, Vector3 look, float x0, float x1, float h, const Region& r, Col tint, float u0, float u1, float how, bool single) {
        gfx::MeshBuilder& mb = single ? c_->crowd : c_->sign;
        look = Vector3Normalize({look.x, 0, look.z});
        const Vector3 side = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, look));
        mb.reserve(4);
        int at = 0;
        for (int k = 0; k < 4; ++k) {
            const float x = k == 1 || k == 2 ? x1 : x0, y = k > 1 ? h : 0.0f;
            Vertex v = vtx(foot + side * x + up(y), look, {r.x + r.w * (k == 1 || k == 2 ? u1 : u0), k > 1 ? r.y : r.y + r.h}, tint, k > 1 ? 1.0f : 0.6f);
            v.t = {x, y, r.h + 16.0f / 2048.0f, how};
            const int i = mb.add(v);
            if (!k) at = i;
        }
        mb.tri(at, at + 1, at + 2);
        mb.tri(at, at + 2, at + 3);
    }
    // One person of a strip of them, feet or seat at p, looking towards `look`.
    void person(Vector3 p, Vector3 look, const Region& r, float h, int seed, float = 0.0f, Col tint = {1, 1, 1}) {
        const float aspect = r.h > 0 ? 40.0f / (r.h * 2048.0f) : 0.5f;
        const int n = std::max(1, (int)std::lround((r.w * 2048.0f + 4.0f) / 44.0f));
        const int k = (int)(hash3(seed, 11, 3) % (unsigned)n);
        float u0 = k * 44.0f / (n * 44.0f - 4.0f), u1 = u0 + 40.0f / (n * 44.0f - 4.0f);
        if (hash3(seed, 12, 3) & 1) std::swap(u0, u1);
        h *= 0.93f + 0.14f * rnd(seed, 13, 3);
        const float t = 0.55f + 0.33f * rnd(seed, 14, 3), w = h * aspect * 0.5f;
        peopleCard(p, look, -w, w, h, r, {t * tint.r, t * 0.985f * tint.g, t * 0.96f * tint.b}, u0, u1, 2.0f, true);
    }
    // Who comes to this circuit, in one stand or on one bank (seed): the shares of the shirt colours, the rest is mixed.
    struct Following { float share[CC_COUNT]; int team; };
    Following following(int seed) const {
        const std::string& n = tr.name();
        if (n == "Dunes of Zandhoek") return {{0.02f, 0.07f, 0.13f, 0.72f, 0.06f}, CC_ORANGE};
        if (n == "Autodromo Monzetta") return {{0.62f, 0.14f, 0.15f, 0.01f, 0.08f}, CC_RED};
        // elsewhere every stand has the followers of one team in blocks, among everybody else
        const int teams[] = {CC_BLUE, CC_ORANGE, CC_WHITE, CC_RED, CC_BLUE, CC_MIX, CC_ORANGE};
        Following f{{0.09f, 0.20f, 0.42f, 0.09f, 0.20f}, teams[hash3(seed, 31, 9) % 7]};
        return f;
    }
    // The shirt of somebody: u 0..1, `block` 0..1 how deep in a block of the team's followers.
    static int shirt(const Following& f, float u, float block) {
        const float own = 0.75f * std::clamp((block - 0.56f) / 0.08f, 0.0f, 1.0f);
        if (u < own) return f.team;
        u = (u - own) / (1 - own);
        for (int k = 0; k < CC_COUNT; ++k)
            if ((u -= f.share[k]) < 0) return k;
        return CC_MIX;
    }
    void flag(Vector3 pole, Vector3 along, const char* name, float w) {
        const Region r = region(name);
        // cloth in the wind: waves running out from the pole, growing on the way, the free end sagging
        const Vector3 out = Vector3Normalize(Vector3CrossProduct(along, up(1)));
        const float ph = 6.28f * rnd((int)(pole.x * 10), (int)(pole.z * 10), 77);
        const int n = 7;
        auto P = [&](int i, bool top) {
            const float t = (float)i / n, a = ph + t * 8.5f + (top ? 0.0f : 0.7f);
            return pole + along * (w * t * (0.93f - 0.05f * t)) + out * (w * 0.13f * std::sqrt(t) * std::sin(a))
                   + up(w * ((top ? 0.0f : -0.62f - 0.03f * std::sin(ph + t * 5)) - 0.20f * t * t + 0.05f * t * std::cos(a * 0.8f)));
        };
        for (int i = 0; i < n; ++i) {
            const Vector3 a = P(i, false), b = P(i + 1, false), c = P(i + 1, true), d = P(i, true);
            const float lean = Vector3DotProduct(Vector3Normalize(b - a), out);  // (a fold turned from the light)
            const float t = 0.86f + 0.55f * lean;
            picture(a, b, c, d, r, {t, t, t}, (float)i / n, (float)(i + 1) / n);
        }
    }

    // ---- the pieces
    void grandstand(const Feature& f, int side);
    void hoarding(const Feature& f, int side);
    void backs(Vector3 A, Vector3 B, Vector3 away, float h, Vector3 o);
    void fence(const Feature& f, int side);
    void tyrewall(const Feature& f, int side);
    void tecpro(const Feature& f, int side);
    void marshal(const Feature& f, int side);
    void crowd(const Feature& f, int side);
    void overhead(const Feature& f, bool gantry);
    void poles(const Feature& f, int side);
    void screen(const Feature& f, int side);
    void tvtower(const Feature& f, int side);
    void timingtower(const Feature& f, int side);
    void serviceroad(const Feature& f, int side);
    void parking(const Feature& f, int side);
    void yard(const Feature& f, int side);  // trucks, tents, containers, cones, flags in a row
    void crane(const Feature& f, int side);
    void brakeboards(const Feature& f, int side);
    void paint(const Feature& f, int side);
    void banking(const Feature& f, int side);
    void paddock(const Feature& f, int side);
    void car(const Frame& f, int seed);
    void truck(const Frame& f, int side, int seed);
    void tent(const Frame& f, float w, float d, Col c, bool people, int seed);
    void canopy(const Frame& f, float w, float d, float h, Col c);

    Region brand(float index, int run, const Feature& f, size_t poolFrom) const {
        int b = (int)index;
        if (b < 0) {
            const int pool = f.args.size() > poolFrom ? (int)(f.args.size() - poolFrom) : 0;
            // a run's brand: never the same twice running
            const int n = pool ? pool : kNumBrands;
            int k = (int)(hash3(run, side_, 17 + (int)f.s0) % (unsigned)n);
            if (n > 1 && run > 0 && k == (int)(hash3(run - 1, side_, 17 + (int)f.s0) % (unsigned)n)) k = (k + 1) % n;
            b = pool ? (int)f.args[poolFrom + k] : k;
        }
        return region(kBrandRegions[std::clamp(b, 0, kNumBrands - 1)]);
    }
    int side_ = 1;
    // whether a line of this kind covers s on that side
    bool covered(const char* kind, float s, int side) const {
        for (const Feature& f : *all_)
            if (f.kind == kind && (f.side == 0 || f.side == side) && tr.inSpan(s, f.s0, f.s1)) return true;
        return false;
    }
    bool pitSide(float s, int side) const { return tr.hasPit() && side == tr.pit().side && tr.inPitArea(s); }
};

// ---------------------------------------------------------------- stands and people

// Whether two convex quads on the ground overlap by more than `deep` metres.
static bool quadsMeet(const std::array<Vector2, 4>& a, const std::array<Vector2, 4>& b, float deep) {
    for (int w = 0; w < 2; ++w)
        for (int k = 0; k < 4; ++k) {
            const auto& q = w ? b : a;
            const Vector2 u = q[k], v = q[(k + 1) % 4];
            float x = v.y - u.y, y = u.x - v.x;
            const float l = std::sqrt(x * x + y * y);
            if (l < 1e-3f) continue;
            x /= l, y /= l;
            float a0 = 1e9f, a1 = -1e9f, b0 = 1e9f, b1 = -1e9f;
            for (int j = 0; j < 4; ++j) {
                const float p = a[j].x * x + a[j].y * y, r = b[j].x * x + b[j].y * y;
                a0 = std::min(a0, p), a1 = std::max(a1, p), b0 = std::min(b0, r), b1 = std::max(b1, r);
            }
            if (a1 < b0 + deep || b1 < a0 + deep) return false;
        }
    return true;
}

// grandstand SIDE s0 s1 rows setback style fill (unused) brand
void Kit::grandstand(const Feature& f, int side) {
    const int rows = std::clamp((int)arg(f, 0, 8), 3, 40);
    const float setback = arg(f, 1, 6.0f);
    const int style = (int)arg(f, 2, rows >= 6 ? 1.0f : 0.0f);  // 0 open, 1 roofed, 2 scaffold
    const float fill = std::clamp(arg(f, 3, 0.93f), 0.0f, 1.0f);  // (argument 4, once the share of red, is not used)
    const float len = span(f), D = 0.82f, R = 0.43f, base = 1.9f, walk = 1.3f;
    const int seed = (int)f.s0 * 7 + side;
    const Following who = following(seed);
    const Col seatCols[] = {{0.05f, 0.08f, 0.16f}, {0.20f, 0.21f, 0.22f}, {0.045f, 0.10f, 0.06f}, {0.07f, 0.13f, 0.22f}, {0.18f, 0.035f, 0.03f}};
    const Col seat = seatCols[hash3(seed, 1, 9) % (who.team == CC_RED && who.share[CC_RED] > 0.5f ? 5 : 4)];
    const int n = std::max(1, (int)std::lround(len / 5.0f));
    const float sec = len / n, depth = walk + rows * D;
    Region sit[CC_COUNT], stand[CC_COUNT];
    for (int k = 0; k < CC_COUNT; ++k) sit[k] = region(std::string("sit_") + kCrowd[k]), stand[k] = region(std::string("stand_") + kCrowd[k]);
    // the blocks where the followers of one team sit together: x along the stand, y rows
    auto block = [&](float x, float y) { return 0.6f * wave(x / 13.0f + 0.12f * y, seed + 1) + 0.4f * wave(y / 6.0f + 0.03f * x, seed + 2); };
    auto lat0 = [&](float s) { return barrier(s, side) + setback; };
    auto gnd = [&](float s) { return std::min(G(s, side * lat0(s)), G(s, side * (lat0(s) + depth))); };
    auto fits = [&](float a, float e) {
        for (float z : {0.0f, 0.5f, 1.0f})
            for (float s : {a, 0.5f * (a + e), e})
                if (!clear(s, side, lat0(s) + z * (depth + 0.6f), setback > 1.0f ? 1.0f : 0.4f)) return false;
        const Vector3 p = T(a, side * (lat0(a) + depth), 0), q = T(e, side * (lat0(e) + depth), 0);
        return Vector3Distance(p, q) > 0.5f * (e - a);  // (the inside of a tight bend folds a deep stand up)
    };
    const Col wall = style == 2 ? kSteel : kConcrete;
    // no section into another one: neither of another stand, nor of this one folded round a bend
    std::vector<char> room(n);
    const size_t before = stands_.size();
    for (int i = 0; i < n; ++i) {
        const float a = f.s0 + i * sec, e = a + sec;
        if (!fits(a, e)) continue;
        std::array<Vector2, 4> q;
        for (int k = 0; k < 4; ++k) {
            const float s = k == 1 || k == 2 ? e : a;
            const Vector3 p = T(s, side * (lat0(s) + (k > 1 ? depth + 0.3f : 0.0f)), 0);
            q[k] = {p.x, p.z};
        }
        bool hit = false;
        for (size_t k = 0; k < stands_.size() && !hit; ++k)
            hit = !(k + 1 == stands_.size() && k >= before && i > 0 && room[i - 1]) && quadsMeet(q, stands_[k], 0.15f);
        if (hit) continue;
        room[i] = 1;
        stands_.push_back(q);
    }
    for (int i = 0, j; i < n; i = j + 1) {  // a scrap of one or two sections is no stand
        for (j = i; j < n && room[j]; ++j) {}
        if (j - i < 3 && n > 2) std::fill(room.begin() + i, room.begin() + j, 0);
    }
    int skipped = 0;
    bool prevFit = false;
    for (int i = 0; i < n; ++i) {
        const float a = f.s0 + i * sec, e = a + sec;
        const bool fit = room[i], nextFit = i + 1 < n && room[i + 1];
        if (!fit) { ++skipped; prevFit = false; continue; }
        at(a);
        const float ga = gnd(a), ge = gnd(e);
        auto P = [&](bool end, float z, float h) { const float s = end ? e : a; return T(s, side * (lat0(s) + z), (end ? ge : ga) + h); };
        const Vector3 look = Vector3Normalize(P(false, 0, 0) - P(false, 1, 0));
        const Vector3 upv{0, 1, 0};
        gfx::MeshBuilder& mb = c_->solid;
        // the front wall with its boards, the walkway behind it
        face(mb, P(0, 0, -1), P(1, 0, -1), P(1, 0, base + 1.0f), P(0, 0, base + 1.0f), look, wall, 0.6f, 1);
        face(mb, P(0, 0, base + 1.0f), P(1, 0, base + 1.0f), P(1, 0.15f, base + 1.0f), P(0, 0.15f, base + 1.0f), upv, wall);
        face(mb, P(0, 0.15f, base), P(1, 0.15f, base), P(1, 0.15f, base + 1.0f), P(0, 0.15f, base + 1.0f), look * -1.0f, wall);
        face(mb, P(0, 0.15f, base), P(1, 0.15f, base), P(1, walk, base), P(0, walk, base), upv, wall, 0.8f, 0.8f);
        {
            const Region b = brand(arg(f, 5, -1), i / 8, f, 6);
            const bool l = side < 0;  // which end is on the reader's left
            picture(P(l, -0.03f, base - 0.02f), P(!l, -0.03f, base - 0.02f), P(!l, -0.03f, base + 0.98f), P(l, -0.03f, base + 0.98f), b);
        }
        const bool aisle = i % 3 == 1;
        for (int r = 0; r < rows; ++r) {
            const float z = walk + r * D, h = base + (r + 1) * R;
            const Col step = mul(wall, r % 2 ? 0.92f : 1.0f);
            face(mb, P(0, z, h - R), P(1, z, h - R), P(1, z, h), P(0, z, h), look, mul(step, 0.8f), 0.6f, 0.9f);
            face(mb, P(0, z, h), P(1, z, h), P(1, z + D, h), P(0, z + D, h), upv, mul(step, 0.4f), 0.7f, 0.4f);
            // the row of seat backs, seen where nobody sits
            face(mb, P(0, z + 0.62f, h), P(1, z + 0.62f, h), P(1, z + 0.70f, h + 0.36f), P(0, z + 0.70f, h + 0.36f), look, seat, 0.7f, 1);
            // the people: as many as the row has room for, which round a hairpin is far more than the road's length says
            const float room = Vector3Distance(P(0, z + 0.5f, h), P(1, z + 0.5f, h));
            const int seats = std::max(1, (int)(room / 0.52f)), parts = 2 * std::max(1, (int)std::lround(room / 5.0f));
            // a second layer behind them: stretches of a row of people, which is all there is far off
            for (int part = 0; part < parts; ++part) {
                const int id = (int)hash3(i * 16 + part, r, seed + 5);
                if (rnd(id, 6, 5) > fill * 1.1f) continue;
                const bool second = part >= parts / 2;  // half of the section
                const float gap = aisle ? 0.62f / room : 0.0f, w = (0.5f - gap) / (parts / 2);
                const float t0 = second ? 0.5f + gap + (part - parts / 2) * w : part * w, x = (i + t0 + 0.5f * w) * sec;
                const Region& g = sit[shirt(who, rnd(id, 1, 5), block(x, (float)r))];
                const int n0 = (int)std::lround(g.w * 2048.0f / 44.0f);  // people in the strip
                const float share = std::min(1.0f, w * room / 0.5f / n0), off = (float)(hash3(id, 3, 5) % (unsigned)n0) / n0 * (1 - share);
                const Vector3 foot = Vector3Lerp(P(0, z + 0.42f, h), P(1, z + 0.42f, h), t0 + 0.5f * w);
                const float tint = 0.42f + 0.30f * rnd(id, 4, 5), wide = 0.5f * w * room;
                const bool turn = rnd(id, 5, 5) < 0.5f;  // (mirrored)
                peopleCard(foot, look, -wide, wide, 0.98f, g, {tint, tint, tint}, turn ? off + share : off, turn ? off : off + share, 3.0f, false);
            }
            const Vector3 p0 = P(0, z + 0.50f, h + 0.02f), p1 = P(1, z + 0.50f, h + 0.02f);
            for (int q = 0; q < seats; ++q) {
                const int id = (int)hash3(i * 256 + q, r, seed);
                const float t = (q + 0.5f + 0.35f * (rnd(id, 1, 5) - 0.5f)) / seats;
                if (aisle && std::fabs(t - 0.5f) * room < 0.62f) continue;
                const float x = (i + t) * sec;
                const float full = fill + 0.25f * (wave(x / 7.0f + r * 0.35f, seed) - 0.55f) * (r < 2 || r >= rows - 2 ? 1.6f : 1.0f);
                if (rnd(id, 2, 5) > full) continue;
                const int cc = shirt(who, rnd(id, 3, 5), block(x, (float)r));
                Vector3 p = Vector3Lerp(p0, p1, t);
                const bool onFeet = rnd(id, 4, 5) < 0.05f;
                if (onFeet) person(p, look, stand[cc], 1.74f, id);
                else {
                    // (heads turned up and down the track)
                    const Vector3 lk = Vector3Normalize(look + (p1 - p0) * ((rnd(id, 5, 5) - 0.5f) * 1.7f / room));
                    person(p - up(0.06f) + look * 0.10f, lk, sit[cc], 1.12f, id);
                }
                if (rnd(id, 6, 5) < 0.004f) {  // somebody with a flag
                    const char* own = who.team == CC_ORANGE ? "flag_orange" : who.team == CC_RED ? "flag_red" : "flag_wb";
                    const char* fl[] = {own, own, "flag_iwr", "flag_yellow", "flag_wb"};
                    const Vector3 tip = p + up(2.3f) - look * 0.2f;
                    beam(tip - up(1.4f), tip + up(0.05f), 0.03f, kWhite);
                    flag(tip, Vector3Normalize(p1 - p0), fl[hash3(id, 7, 5) % 5], 1.5f);
                }
            }
        }
        // the aisle: lighter treads up the middle of the section
        if (aisle)
            for (int r = 0; r < rows; ++r) {
                const float z = walk + r * D, h = base + (r + 1) * R + 0.02f, w = 0.55f / Vector3Distance(P(0, z, h), P(1, z, h));
                auto Q = [&](float t, float zz) { return Vector3Lerp(P(0, zz, h), P(1, zz, h), t); };
                face(mb, Q(0.5f - w, z), Q(0.5f + w, z), Q(0.5f + w, z + D * 0.98f), Q(0.5f - w, z + D * 0.98f), upv, mul(kConcrete, 1.15f));
            }
        const float topH = base + rows * R, zb = walk + rows * D;
        const Vector3 back = look * -1.0f;
        // the back
        if (style == 2) {
            for (float z : {0.6f, 0.5f * zb, zb}) {
                const float h = z < walk ? base : base + (z - walk) / D * R;
                beam(P(0, z, -0.5f), P(0, z, h + (z == zb ? 1.2f : 0.0f)), 0.09f, kSteel);
            }
            beam(P(0, zb, 0.1f), P(1, zb, topH), 0.06f, kSteel);
            beam(P(0, 0.5f * zb, 0.1f), P(0, zb, topH * 0.7f), 0.06f, kSteel);
            for (float h : {topH + 0.55f, topH + 1.15f, topH * 0.5f}) beam(P(0, zb, h), P(1, zb, h), 0.06f, kSteel);
        } else {
            face(mb, P(0, zb, -1), P(1, zb, -1), P(1, zb, topH + 1.1f), P(0, zb, topH + 1.1f), back, kPanel, 0.6f, 1);
            face(mb, P(0, zb - 0.06f, topH), P(1, zb - 0.06f, topH), P(1, zb - 0.06f, topH + 1.1f), P(0, zb - 0.06f, topH + 1.1f), look, kPanel, 0.7f, 1);
            for (float h : {2.8f, 5.6f, 8.4f})
                if (h < topH) blockT(a, e, side * (lat0(a) + zb), side * (lat0(a) + zb + 0.12f), ga + h, ga + h + 0.25f, kDarkSteel);
        }
        // the ends, stepped with the rows
        for (int end = 0; end < 2; ++end) {
            if (end ? nextFit : prevFit) continue;
            const Vector3 out = end ? P(1, 0, 0) - P(0, 0, 0) : P(0, 0, 0) - P(1, 0, 0);
            const bool en = end == 1;
            if (style != 2)
                for (int r = 0; r < rows; ++r) {
                    const float z = walk + r * D, h = base + (r + 1) * R;
                    face(mb, P(en, z, -1), P(en, z + D, -1), P(en, z + D, h + 1.0f), P(en, z, h + 1.0f - R), out, wall, 0.6f, 1);
                }
            else
                beam(P(en, walk, base + R + 1.0f), P(en, zb, topH + 1.15f), 0.07f, kSteel);
            face(mb, P(en, 0, -1), P(en, walk, -1), P(en, walk, base + 1.0f), P(en, 0, base + 1.0f), out, wall, 0.6f, 1);
        }
        // the roof: a sheet on tapering trusses, carried by columns at the back, with a branded fascia
        if (style == 1) {
            const float hb = topH + 3.6f, hf = topH + 4.9f, zf = 0.6f;
            const Vector3 c[8] = {P(0, zb + 0.6f, hb), P(1, zb + 0.6f, hb), P(1, zf, hf), P(0, zf, hf),
                                  P(0, zb + 0.6f, hb + 0.18f), P(1, zb + 0.6f, hb + 0.18f), P(1, zf, hf + 0.18f), P(0, zf, hf + 0.18f)};
            hexa(mb, c, kPanel, true, 0.85f);
            const Vector3 fa[4] = {P(0, zf - 0.05f, hf - 0.75f), P(1, zf - 0.05f, hf - 0.75f), P(1, zf - 0.05f, hf + 0.35f), P(0, zf - 0.05f, hf + 0.35f)};
            face(mb, fa[0], fa[1], fa[2], fa[3], look, kWhite);
            strips.push_back({P(0.0f, zf + 0.25f, hf - 0.30f), P(1, zf + 0.25f, hf - 0.30f)});
            face(mb, P(0, zf, hf - 0.75f), P(1, zf, hf - 0.75f), P(1, zf, hf + 0.35f), P(0, zf, hf + 0.35f), look * -1.0f, kPanel);
            if (i % 6 == 2 || i % 6 == 3) {
                const Region b = brand(arg(f, 5, -1), i / 6, f, 6);
                const bool l = side < 0;
                picture(P(l, zf - 0.09f, hf - 0.70f), P(!l, zf - 0.09f, hf - 0.70f), P(!l, zf - 0.09f, hf + 0.30f), P(l, zf - 0.09f, hf + 0.30f), b);
            }
            beam(P(0, zb + 0.2f, -0.5f), P(0, zb + 0.2f, hb), 0.28f, kWhite);
            beam(P(0, zb + 0.2f, topH + 1.6f), P(0, zf + 0.5f, hf - 0.25f), 0.12f, kWhite);
            for (float t = 0.15f; t < 0.95f; t += 0.2f) {
                const float z = zb + 0.2f + (zf + 0.5f - zb - 0.2f) * t;
                beam(P(0, z, topH + 1.6f + (hf - 0.25f - topH - 1.6f) * t), P(0, z - 0.9f, hb + (hf - hb) * std::min(1.0f, t + 0.08f)), 0.08f, kWhite);
            }
            if (i % 8 == 4) {
                const Vector3 b = P(0, zf + 0.4f, hf);
                tube(b, 4.2f, 0.04f, kWhite, 4);
                const char* fl[] = {"flag_iwr", "flag_red", "flag_yellow", "flag_wb"};
                flag(b + up(4.1f), Vector3Normalize(P(1, 0, 0) - P(0, 0, 0)), fl[(i / 8) % 4], 2.0f);
            }
        }
        prevFit = true;
    }
    if (skipped == n) std::fprintf(stderr, "venue: the grandstand at %.0f..%.0f has no room there\n", f.s0, f.s1);
}

// crowd SIDE s0 s1 from to density: people standing on the grass, `from`..`to` metres beyond the barrier (60 m deep at most)
void Kit::crowd(const Feature& f, int side) {
    const float from = arg(f, 0, 6), to = std::clamp(arg(f, 1, 16), from + 1.0f, from + 60.0f), dens = std::clamp(arg(f, 2, 0.5f), 0.01f, 2.0f);
    const float len = span(f), step = 0.95f;
    const int seed = (int)f.s0 * 5 + side;
    const Following who = following(seed);
    for (float z = from; z < to; z += step)
        for (float d = 0; d < len; d += step) {
            const int i = (int)(d / step), k = (int)(z / step), id = (int)hash3(i, k, seed);
            const float clump = wave(d / 9.0f + k * 0.21f, seed) * 0.6f + wave(k / 2.5f + d * 0.03f, seed + 1) * 0.4f;
            if (rnd(id, 1, 7) > dens * step * step * (0.35f + 1.5f * clump * clump) * 1.4f) continue;
            const float s = f.s0 + d + (rnd(id, 2, 7) - 0.5f) * step;
            const float lat = barrier(s, side) + z + (rnd(id, 3, 7) - 0.5f) * step;
            if (!clear(s, side, lat, 1.5f)) continue;
            at(s);
            const Frame fr = frame(s, side, lat);
            const Vector3 look = Vector3Normalize(fr.z * -1.0f + fr.x * (0.9f * (rnd(id, 4, 7) - 0.5f)));
            const float u = rnd(id, 5, 7);
            const std::string cc = kCrowd[shirt(who, rnd(id, 6, 7), wave(d / 8.0f + k * 0.1f, seed + 2))];
            // (groups sit on the grass together, more of them at the front)
            if (u < (wave(d / 5.0f + k * 0.4f, seed + 3) > 0.52f ? 0.75f : 0.12f)) person(fr.o - up(0.32f), look, region("sit_" + cc), 1.12f, id);
            else person(fr.o - up(0.03f), look, region("stand_" + cc), 1.74f, id);
            if (u > 0.994f) {  // an umbrella
                const Col cs[] = {kRed, kWhite, kBlue, kYellow, kGreen};
                const Col c = cs[hash3(id, 8, 7) % 5];
                const Vector3 top = fr.o + up(2.55f);
                tube(fr.o, 2.4f, 0.02f, kWhite, 3);
                for (int q = 0; q < 6; ++q) {
                    const float t0 = q * PI / 3, t1 = (q + 1) * PI / 3;
                    const Vector3 a = top + Vector3{std::cos(t0) * 1.1f, -0.42f, std::sin(t0) * 1.1f}, b = top + Vector3{std::cos(t1) * 1.1f, -0.42f, std::sin(t1) * 1.1f};
                    face(c_->solid, a, b, top, top, up(1), q % 2 ? c : kWhite);
                }
            }
        }
}

// ---------------------------------------------------------------- along the barrier

// A board's back between A and B, h high: the sheet and an upright batten at both ends and in the middle, o proud of it.
void Kit::backs(Vector3 A, Vector3 B, Vector3 away, float h, Vector3 o) {
    const Col sheet = mul(kPanel, 0.50f), wood = mul(kPanel, 0.27f);
    face(c_->turf, A, B, B + up(h), A + up(h), away, sheet);
    const float w = 0.045f / std::max(0.2f, Vector3Distance(A, B));
    for (float t : {0.05f, 0.5f, 0.95f}) {
        const Vector3 p = Vector3Lerp(A, B, t - w) + o, q = Vector3Lerp(A, B, t + w) + o;
        face(c_->turf, p, q, q + up(h), p + up(h), away, wood);
    }
}

// hoarding SIDE s0 s1 brand mount height [pool of brands...]
// mount 0: hung on the face of the barrier; 1: standing behind it, above it
void Kit::hoarding(const Feature& f, int side) {
    const float len = span(f), h = std::clamp(arg(f, 2, 1.0f), 0.4f, 4.0f);
    const int mount = (int)arg(f, 1, 0);
    const int n = std::max(1, (int)std::lround(len / (5.0f * h)));
    const float bl = len / n;
    side_ = side;
    int run = 0, left = 0;
    for (int i = 0; i < n; ++i) {
        const float a = f.s0 + i * bl;
        if (left == 0) {
            left = 8 + (int)(hash3(run, i, 23) % 9);
            if (i) ++run;
        }
        --left;
        const float mid = a + 0.5f * bl;
        if (pitSide(a, side) || pitSide(a + bl, side)) continue;
        if (mount == 0 && (covered("tyrewall", mid, side) || covered("tecpro", mid, side))) continue;
        if (std::fabs(barrier(a, side) - barrier(a + bl, side)) > 1.2f) continue;  // the barrier steps sideways
        const float lat = mount ? 0.8f : -0.045f;
        if (!clear(mid, side, barrier(mid, side) + lat, mount ? 0.3f : -0.1f)) continue;
        at(a);
        const Region r = brand(arg(f, 0, -1), run, f, 3);
        const float curv = std::fabs(tr.at(tr.indexAt(mid)).curvature);
        const int sub = std::clamp((int)std::ceil(bl * std::sqrt(curv / 0.08f)), 1, 8);
        for (int q = 0; q < sub; ++q) {
            const float s0 = a + bl * q / sub, s1 = a + bl * (q + 1) / sub;
            const float l0 = side * (barrier(s0, side) + lat), l1 = side * (barrier(s1, side) + lat);
            const float y0 = E(s0, l0) + (mount ? 1.0f : 0.02f), y1 = E(s1, l1) + (mount ? 1.0f : 0.02f);
            float u0 = (float)q / sub, u1 = (float)(q + 1) / sub;
            Vector3 A = T(s0, l0, y0), B = T(s1, l1, y1);
            if (side < 0) { std::swap(A, B); std::swap(u0, u1); u0 = 1 - u0; u1 = 1 - u1; }
            picture(A, B, B + up(h), A + up(h), r, {1, 1, 1}, u0, u1);
            // the board's thickness: its top edge, and the back of a free-standing one
            const float t = side * 0.07f;
            const Vector3 A2 = T(s0, l0 + t, y0), B2 = T(s1, l1 + t, y1), A1 = T(s0, l0, y0), B1 = T(s1, l1, y1);
            face(c_->solid, A1 + up(h), B1 + up(h), B2 + up(h), A2 + up(h), up(1), kPanel);
            // from behind: a grey sheet with battens, never the advertisement in a mirror
            const float in = mount ? t : side * 0.022f;
            const Vector3 A3 = T(s0, l0 + in, y0), B3 = T(s1, l1 + in, y1), away = A2 - A1, o = Vector3Normalize(away) * 0.012f;
            backs(A3, B3, away, h, o);
        }
        if (mount)
            for (float t : {0.15f, 0.85f}) {
                const float s = a + bl * t, l = side * (barrier(s, side) + lat + 0.1f);
                beam(T(s, l, G(s, l) - 0.3f), T(s, l, E(s, l) + 1.0f + h), 0.07f, kSteel);
            }
    }
}

// fence SIDE s0 s1 height: posts every 4 m, the top leaning over the track, wire mesh and cables
void Kit::fence(const Feature& f, int side) {
    const float len = span(f), H = std::clamp(arg(f, 0, 4.0f), 2.0f, 6.0f), lean = 0.38f, hb = H - 0.9f;
    const int n = std::max(1, (int)std::lround(len / 4.0f));
    auto off = [&](float s) { return barrier(s, side) + (covered("tyrewall", s, side) || covered("tecpro", s, side) ? 1.35f : 0.29f); };
    for (int i = 0; i < n; ++i) {
        const float a = f.s0 + len * i / n, e = f.s0 + len * (i + 1) / n;
        if (pitSide(a, side) || pitSide(e, side)) continue;
        const float la = off(a), le = off(e);
        if (std::fabs(la - le) > 2.0f || !clear(a, side, la, 0.1f)) continue;
        at(a);
        const float ga = E(a, side * la), ge = E(e, side * le);
        const Vector3 A = T(a, side * la, ga), B = T(e, side * le, ge), At = T(a, side * (la - lean), ga + H), Bt = T(e, side * (le - lean), ge + H);
        beam(A - up(0.4f), A + up(hb), 0.11f, kSteel);
        beam(A + up(hb), At, 0.09f, kSteel);
        // two leaves of mesh: upright, then leaning in
        auto leaf = [&](Vector3 p, Vector3 q, Vector3 q2, Vector3 p2, float v0, float v1) {
            gfx::MeshBuilder& mb = c_->fence;
            mb.reserve(4);
            const Vector3 nrm = Vector3Normalize(T(a, 0, ga) - T(a, (float)side, ga));
            const float u0 = 0, u1 = 4.0f;
            const int k = mb.add(vtx(p, nrm, {u0, v0}, {1, 1, 1}));
            mb.add(vtx(q, nrm, {u1, v0}, {1, 1, 1}));
            mb.add(vtx(q2, nrm, {u1, v1}, {1, 1, 1}));
            mb.add(vtx(p2, nrm, {u0, v1}, {1, 1, 1}));
            if (side > 0) { mb.tri(k, k + 1, k + 2); mb.tri(k, k + 2, k + 3); }
            else { mb.tri(k, k + 2, k + 1); mb.tri(k, k + 3, k + 2); }
        };
        leaf(A + up(0.5f), B + up(0.5f), B + up(hb), A + up(hb), 0.5f, hb);
        leaf(A + up(hb), B + up(hb), Bt, At, hb, hb + 1.05f);
    }
}

// tyrewall SIDE s0 s1 rows height colour: stacked tyres behind a painted conveyor belt, in the barrier's place
void Kit::tyrewall(const Feature& f, int side) {
    const float len = span(f), h = std::clamp(arg(f, 1, 1.05f), 0.6f, 2.0f);
    const int rows = std::clamp((int)arg(f, 0, 2), 1, 5), scheme = (int)arg(f, 2, 0);
    const Region tyre = region("tyretop");
    const float W0 = -0.07f, bl = 0.62f;
    const int n = std::max(1, (int)std::lround(len / bl));
    for (int i = 0; i < n; ++i) {
        const float a = f.s0 + len * i / n, e = f.s0 + len * (i + 1) / n;
        if (pitSide(a, side) || pitSide(e, side)) continue;
        at(a);
        const float la = barrier(a, side) + W0, le = barrier(e, side) + W0, D = rows * 0.6f;
        if (!clear(a, side, la + D, 0) || !clear(e, side, le + D, 0)) continue;
        const float ga = E(a, side * la), ge = E(e, side * le);
        auto P = [&](bool end, float z, float y) { return end ? T(e, side * (le + z), ge + y) : T(a, side * (la + z), ga + y); };
        const Vector3 look = P(0, 0, 0) - P(0, 1, 0);
        const int g = i / 5;
        const Col stripe[3][2] = {{kWhite, kRed}, {kWhite, kBlue}, {{0.05f, 0.05f, 0.052f}, {0.05f, 0.05f, 0.052f}}};
        const Col c = stripe[std::clamp(scheme, 0, 2)][g % 2];
        // the belt bulges a little over each column of tyres
        const Vector3 m0 = (P(0, -0.05f, 0) + P(1, -0.05f, 0)) * 0.5f;
        face(c_->solid, P(0, 0, -0.05f), m0 - up(0.05f), m0 + up(h - 0.08f), P(0, 0, h - 0.08f), look, c, 0.45f, 1);
        face(c_->solid, m0 - up(0.05f), P(1, 0, -0.05f), P(1, 0, h - 0.08f), m0 + up(h - 0.08f), look, c, 0.45f, 1);
        face(c_->solid, P(0, 0.02f, h - 0.1f), P(1, 0.02f, h - 0.1f), P(1, 0.02f, h), P(0, 0.02f, h), look, kBlack);
        for (int r = 0; r < rows; ++r)
            pictureN(P(0, r * 0.6f, h), P(1, r * 0.6f, h), P(1, (r + 1) * 0.6f, h), P(0, (r + 1) * 0.6f, h), up(1), tyre, {1, 1, 1});
        face(c_->solid, P(0, D, -0.3f), P(1, D, -0.3f), P(1, D, h), P(0, D, h), look * -1.0f, kBlack, 0.6f, 1);
        if (i == 0) face(c_->solid, P(0, 0, -0.3f), P(0, D, -0.3f), P(0, D, h), P(0, 0, h), P(0, 0, 0) - P(1, 0, 0), kBlack);
        if (i == n - 1) face(c_->solid, P(1, 0, -0.3f), P(1, D, -0.3f), P(1, D, h), P(1, 0, h), P(1, 0, 0) - P(0, 0, 0), kBlack);
    }
}

// tecpro SIDE s0 s1 scheme: plastic blocks strapped together, in the barrier's place
void Kit::tecpro(const Feature& f, int side) {
    const float len = span(f), bl = 1.55f;
    const int n = std::max(1, (int)(len / bl)), scheme = (int)arg(f, 0, 0);
    for (int i = 0; i < n; ++i) {
        const float a = f.s0 + i * bl, e = a + bl - 0.05f, la = barrier(a, side) - 0.07f, le = barrier(e, side) - 0.07f;
        if (pitSide(a, side) || pitSide(e, side) || !clear(a, side, la + 1.1f, 0) || !clear(e, side, le + 1.1f, 0)) continue;
        at(a);
        const float ga = E(a, side * la), ge = E(e, side * le), D = 1.1f, h = 1.15f;
        const Col cols[2][4] = {{kRed, kRed, kWhite, kWhite}, {kBlue, kBlue, kWhite, kRed}};
        const Col c = cols[std::clamp(scheme, 0, 1)][(i / 2) % 4];
        auto P = [&](bool end, float z, float y) { return end ? T(e, side * (le + z), ge + y) : T(a, side * (la + z), ga + y); };
        const Vector3 k[8] = {P(0, 0, -0.1f), P(1, 0, -0.1f), P(1, D, -0.1f), P(0, D, -0.1f), P(0, 0.08f, h), P(1, 0.08f, h), P(1, D, h), P(0, D, h)};
        hexa(c_->solid, k, c, false, 0.55f);
        for (float y : {0.33f, 0.80f}) {  // the straps
            const float z = 0.08f * (y + 0.1f) / (h + 0.1f) - 0.02f;
            face(c_->solid, P(0, z, y), P(1, z, y), P(1, z + 0.005f, y + 0.07f), P(0, z + 0.005f, y + 0.07f), P(0, 0, 0) - P(0, 1, 0), kBlack);
        }
    }
}

// brakeboards SIDE s0 s1: 150, 100 and 50 m boards on the barrier before the slower corners
void Kit::brakeboards(const Feature& f, int side) {
    for (const RRTurn& turn : tr.turns()) {
        if (turn.min_radius > 110.0f || !tr.inSpan(turn.start_s, f.s0, f.s1)) continue;
        for (int k = 0; k < 3; ++k) {
            const float s = turn.start_s - 150.0f + 50.0f * k, lat = side * (barrier(s, side) + 0.52f);
            if (pitSide(s, side)) continue;
            at(s);
            const float g = E(s, lat);
            const Vec2 d = tr.dirAt(s);
            const Vector3 x = {d.x, 0, -d.y}, right = Vector3{d.y, 0, d.x} * 0.6f, o = T(s, lat, g + 1.05f);  // reads for a driver coming
            const Region r = region(k == 0 ? "dist_150" : k == 1 ? "dist_100" : "dist_50");
            picture(o - right - x * 0.03f, o + right - x * 0.03f, o + right - x * 0.03f + up(0.95f), o - right - x * 0.03f + up(0.95f), r);
            face(c_->solid, o - right, o + right, o + right + up(0.95f), o - right + up(0.95f), x, kPanel);
            beam(o - up(1.3f), o + up(0.9f), 0.08f, kSteel);
        }
    }
}

// paint SIDE s0 s1 from to colour: a painted band on the ground, from..to metres beyond the tarmac edge
void Kit::paint(const Feature& f, int side) {
    const float len = span(f), from = std::max(0.0f, arg(f, 0, 1.3f)), to = arg(f, 1, 2.8f);
    const Col c = colourOf(arg(f, 2, 3));
    const int n = std::max(1, (int)std::lround(len / 2.0f));
    auto grow = [&](float s2) { return std::clamp(std::min(s2 - f.s0, f.s0 + len - s2) / 12.0f, 0.02f, 1.0f); };  // the ends taper in
    int prev = -1, chunk = -1;
    Cell* cell = nullptr;
    for (int i = 0; i <= n; ++i) {
        const float s = f.s0 + len * i / n, w = hw(s), lo = w + (tr.kerbAt(tr.indexAt(s)) ? std::max(from, 1.27f) : from);
        const float hi = std::min(lo + (w + to - lo) * grow(s), barrier(s, side) - 0.3f);
        at(s);
        gfx::MeshBuilder& mb = c_->paint;
        auto ring = [&](float ss, float l0, float l1) {
            int first = -1;
            for (float l : {l0, l1}) {
                const float t = 0.78f + 0.20f * wave(ss * 0.14f, l > l0 ? 31 : 32);  // worn unevenly
                Vertex v = vtx(T(ss, side * l, E(ss, side * l) + 0.035f), {0, 1, 0}, {l, ss}, c, t);
                const int id = mb.add(v);
                if (first < 0) first = id;
            }
            return first;
        };
        mb.reserve(8);
        if (cell != c_ || mb.chunk() != chunk) {
            prev = -1;
            if (i > 0) {
                const float sp = f.s0 + len * (i - 1) / n, wp = hw(sp);
                const float lp = wp + (tr.kerbAt(tr.indexAt(sp)) ? std::max(from, 1.27f) : from);
                prev = ring(sp, lp, std::min(lp + (wp + to - lp) * grow(sp), barrier(sp, side) - 0.3f));
            }
            cell = c_;
            chunk = mb.chunk();
        }
        const int cur = ring(s, lo, std::max(lo + 0.01f, hi));
        if (prev >= 0) {
            if (side > 0) { mb.tri(prev, cur, cur + 1); mb.tri(prev, cur + 1, prev + 1); }
            else { mb.tri(prev, cur + 1, cur); mb.tri(prev, prev + 1, cur + 1); }
        }
        prev = cur;
    }
}

// ---------------------------------------------------------------- posts, towers, bridges

void Kit::canopy(const Frame& f, float w, float d, float h, Col c) {
    for (float x : {-w, w})
        for (float z : {-d, d}) beam(f.at(x, -0.3f, z), f.at(x, h, z), 0.06f, kPanel);
    const Vector3 top = f.at(0, h + 0.55f, 0);
    const Vector3 e[4] = {f.at(-w - 0.15f, h - 0.05f, -d - 0.15f), f.at(w + 0.15f, h - 0.05f, -d - 0.15f), f.at(w + 0.15f, h - 0.05f, d + 0.15f), f.at(-w - 0.15f, h - 0.05f, d + 0.15f)};
    for (int k = 0; k < 4; ++k) {
        const Vector3 a = e[k], b = e[(k + 1) % 4];
        face(c_->solid, a, b, top, top, up(1), c);
        face(c_->solid, a, b, b - up(0.22f), a - up(0.22f), (a + b) * 0.5f - f.at(0, h - 0.05f, 0), c, 1, 0.9f);
        face(c_->solid, a + up(-0.02f), b + up(-0.02f), top - up(0.04f), top - up(0.04f), up(-1), mul(c, 0.8f), 0.6f, 0.6f);
    }
}

// marshal SIDE s0 s1 spacing: an awning behind the barrier, two or three marshals, a light panel, extinguishers
void Kit::marshal(const Feature& f, int side) {
    const float len = span(f), spacing = std::max(20.0f, arg(f, 0, 250.0f));
    const Region ms = region("marshal");
    for (float d = std::min(len * 0.5f, (side > 0 ? 0.3f : 0.8f) * spacing); d <= len; d += spacing) {
        const float s = f.s0 + d;
        const int seed = (int)wrapS(s) + side;
        if (pitSide(s, side)) continue;
        const float extra = covered("tyrewall", s, side) || covered("tecpro", s, side) ? 1.2f : 0.0f;
        Frame fr = frame(s, side, barrier(s, side) + 2.3f + extra);
        if (!settle(fr, -2.6f, 2.6f, -1.2f, 1.4f, 0.5f)) continue;
        at(s);
        block(fr, -2.4f, 2.4f, -0.6f, 0.35f, -1.3f, 1.4f, kConcrete);  // a low platform, to see over the rail
        Frame pf = fr;
        pf.o = fr.o + up(0.35f);
        canopy(pf, 1.5f, 1.2f, 2.35f, seed % 3 ? kWhite : Col{0.55f, 0.56f, 0.52f});
        block(pf, -1.35f, 1.35f, 0, 1.0f, 1.1f, 1.18f, kOrange);  // the back sheet
        block(pf, 0.4f, 1.2f, 0, 0.75f, 0.4f, 0.95f, kDarkSteel);
        const int men = 2 + seed % 3;
        for (int k = 0; k < men; ++k)
            person(pf.at(-2.0f + 4.0f * (k + 0.35f * rnd(seed, k, 3)) / men, 0, -0.75f + 0.5f * rnd(seed, k, 4)),
                   Vector3Normalize(pf.z * -1.0f + pf.x * (rnd(seed, k, 5) - 0.5f)), ms, 1.78f, seed * 7 + k);
        for (float x : {-1.3f, -1.05f, -0.8f}) tube(pf.at(x, 0, 0.9f), 0.62f, 0.09f, kRed, 6);
        // the light panel on a pole, turned to the cars coming
        const Vector3 pole = fr.at(2.9f, 0, -1.6f);
        tube(pole - up(0.4f), 3.3f, 0.05f, kSteel, 5);
        Frame lp = fr;
        lp.o = pole + up(2.4f);
        block(lp, 0.05f, 0.15f, 0, 0.9f, -0.55f, 0.55f, kBlack, true);
        block(lp, 0.0f, 0.05f, 0.08f, 0.82f, -0.47f, 0.47f, {0.05f, 0.055f, 0.05f}, true);
        // the post's number
        const Region num = region("box_" + std::to_string(1 + (seed / 37) % 10));
        sign(pf, -2.35f, -1.65f, 0.05f, 0.75f, -1.36f, num, side);
    }
}

// poles SIDE s0 s1 spacing setback height kind: 0 lamp posts, 1 loudspeaker poles
void Kit::poles(const Feature& f, int side) {
    const float len = span(f), spacing = std::max(8.0f, arg(f, 0, 45)), back = arg(f, 1, 3.0f), h = arg(f, 2, 9);
    const int kind = (int)arg(f, 3, 0);
    for (float d = spacing * 0.5f; d < len; d += spacing) {
        const float s = f.s0 + d;
        Frame fr = frame(s, side, barrier(s, side) + back);
        if (pitSide(s, side) || !settle(fr, -0.2f, 0.2f, -0.2f, 0.2f, 0.5f)) continue;
        at(s);
        tube(fr.o - up(0.5f), h + 0.5f, 0.085f, kSteel, 6);
        if (kind == 0) {
            beam(fr.at(0, h, 0), fr.at(0, h + 0.3f, -1.5f), 0.07f, kSteel);
            block(fr, -0.16f, 0.16f, h + 0.24f, h + 0.36f, -2.1f, -1.4f, kDarkSteel, true);
            lampHeads.push_back(fr.at(0, h + 0.22f, -1.75f));
        } else {
            for (int k = 0; k < 2; ++k) {
                const Frame t = fr.turned(k ? 0.8f : -0.8f);
                const Vector3 c[8] = {t.at(-0.12f, h - 0.95f, 0.1f), t.at(0.12f, h - 0.95f, 0.1f), t.at(0.32f, h - 1.15f, -0.45f), t.at(-0.32f, h - 1.15f, -0.45f),
                                      t.at(-0.12f, h - 0.75f, 0.1f), t.at(0.12f, h - 0.75f, 0.1f), t.at(0.32f, h - 0.65f, -0.45f), t.at(-0.32f, h - 0.65f, -0.45f)};
                hexa(c_->solid, c, kPanel, true, 1);
            }
            block(fr, -0.2f, 0.2f, 1.0f, 1.6f, 0.08f, 0.3f, kPanel, true);
        }
    }
}

// bridge both s s brand height / gantry both s s brand height
void Kit::overhead(const Feature& f, bool gantry) {
    const float s = f.s0;
    at(s);
    side_ = 1;
    // where the legs stand: behind each barrier, or on the pit wall on the pit side
    float legs[2];
    for (int k = 0; k < 2; ++k) {
        const int sd = k ? -1 : 1;
        if (tr.hasPit() && sd == tr.pit().side && tr.inPitLane(s)) legs[k] = sd * (hw(s) + 0.5f * (rr::Track::kDividerIn + rr::Track::kDividerOut));
        else {
            legs[k] = sd * (barrier(s, sd) + (gantry ? 1.6f : 2.6f));
            if (!clear(s, sd, std::fabs(legs[k]), 0.3f)) {
                std::fprintf(stderr, "venue: no room for the %s at %.0f\n", gantry ? "gantry" : "bridge", s);
                return;
            }
        }
    }
    const Vec2 d = tr.dirAt(s);
    const Frame fr = {T(s, 0, tr.heightAt(s, 0)), {d.x, 0, -d.y}, {-d.y, 0, -d.x}};  // z to the left
    const float l0 = legs[1], l1 = legs[0], W = l1 - l0, h = arg(f, 1, gantry ? 6.6f : 6.4f);
    const Region b = brand(arg(f, 0, 6), 0, f, 99);
    // boards along both faces, each 5:1, reading left to right for whoever looks at it
    auto boards = [&](float x, float y0, float bh, bool toDriver) {
        const int n = std::max(1, (int)std::lround(W / (5.0f * bh)));
        for (int i = 0; i < n; ++i) {
            const float z0 = l0 + W * i / n, z1 = l0 + W * (i + 1) / n;
            // a driver coming along +x has the left (+z) on their left
            if (toDriver) picture(fr.at(x, y0, z1), fr.at(x, y0, z0), fr.at(x, y0 + bh, z0), fr.at(x, y0 + bh, z1), b);
            else picture(fr.at(x, y0, z0), fr.at(x, y0, z1), fr.at(x, y0 + bh, z1), fr.at(x, y0 + bh, z0), b);
        }
    };
    if (gantry) {
        const float hx = 0.45f, y1 = h + 1.5f;
        for (float z : legs) {
            const float g = std::min(ground_({fr.at(0, 0, z).x, -fr.at(0, 0, z).z}), fr.o.y) - fr.o.y - 0.4f;
            const float hz = z == legs[0] ? 0.45f : -0.45f, inner = std::fabs(z) < hw(s) + 4.0f ? 0.25f : 1.0f;
            for (float x : {-hx, hx})
                for (float q : {-hz * inner, hz * inner}) beam(fr.at(x, g, z + q), fr.at(x, y1, z + q), 0.12f, kPanel);
            for (float y = 0.4f; y < h; y += 1.1f) {
                const float t = std::fmod(y, 2.2f) < 1.1f ? 1.0f : -1.0f;
                beam(fr.at(-hx * t, y, z - hz * inner), fr.at(hx * t, y + 1.1f, z - hz * inner), 0.06f, kPanel);
                beam(fr.at(-hx, y, z - hz * inner * t), fr.at(-hx, y + 1.1f, z + hz * inner * t), 0.06f, kPanel);
            }
        }
        for (float x : {-hx, hx})
            for (float y : {h, y1}) beam(fr.at(x, y, l0), fr.at(x, y, l1), 0.12f, kPanel);
        const int n = (int)(W / 1.5f);
        for (int i = 0; i < n; ++i) {
            const float z0 = l0 + W * i / n, z1 = l0 + W * (i + 1) / n;
            for (float x : {-hx, hx}) beam(fr.at(x, i % 2 ? h : y1, z0), fr.at(x, i % 2 ? y1 : h, z1), 0.06f, kPanel);
        }
        block(fr, -hx - 0.02f, hx + 0.02f, h - 0.02f, y1 + 0.05f, l0, l1, kDarkSteel, true);
        boards(-hx - 0.06f, h, 1.5f, true);
        boards(hx + 0.06f, h, 1.5f, false);
        // the start lights hang under the middle, facing the grid
        const float lw = 2.3f, zc = 0;
        block(fr, -0.35f, 0.1f, h - 1.55f, h - 0.05f, zc - lw, zc + lw, kBlack, true);
        picture(fr.at(-0.37f, h - 1.52f, zc + lw), fr.at(-0.37f, h - 1.52f, zc - lw), fr.at(-0.37f, h - 0.08f, zc - lw), fr.at(-0.37f, h - 0.08f, zc + lw), region("lights"));
    } else {
        const float hx = 1.6f, bh = 2.1f;
        for (float z : legs)
            for (float x : {-hx + 0.3f, hx - 0.3f}) {
                const Vector3 p = fr.at(x, 0, z);
                const float g = ground_({p.x, -p.z}) - fr.o.y - 0.5f;
                block(fr, x - 0.25f, x + 0.25f, g, h, z - 0.35f, z + 0.35f, kConcrete);
            }
        block(fr, -hx, hx, h, h + 0.4f, l0 - 1.0f, l1 + 1.0f, kConcrete, true);
        for (float x : {-hx, hx - 0.1f}) block(fr, x, x + 0.1f, h + 0.2f, h + 0.4f + bh, l0 - 1.0f, l1 + 1.0f, kPanel, true);
        boards(-hx - 0.04f, h + 0.3f, bh, true);
        boards(hx + 0.04f, h + 0.3f, bh, false);
        block(fr, -hx - 0.2f, hx + 0.2f, h + 0.4f + bh, h + 0.55f + bh, l0 - 1.2f, l1 + 1.2f, kPanel, true);
        // stairs down at both ends
        for (int k = 0; k < 2; ++k) {
            const float z = legs[k] + (k ? -1.6f : 1.6f);
            const Vector3 foot = fr.at(9.5f, 0, z);
            if (!clear_({foot.x, -foot.z}, 0.5f)) continue;
            const float g = ground_({foot.x, -foot.z}) - fr.o.y;
            const Vector3 c[8] = {fr.at(hx - 0.2f, h - 0.1f, z - 0.8f), fr.at(9.5f, g - 0.2f, z - 0.8f), fr.at(9.5f, g - 0.2f, z + 0.8f), fr.at(hx - 0.2f, h - 0.1f, z + 0.8f),
                                  fr.at(hx - 0.2f, h + 0.35f, z - 0.8f), fr.at(9.9f, g + 0.1f, z - 0.8f), fr.at(9.9f, g + 0.1f, z + 0.8f), fr.at(hx - 0.2f, h + 0.35f, z + 0.8f)};
            hexa(c_->solid, c, kConcrete, true, 0.9f);
            for (float q : {-0.8f, 0.8f}) beam(fr.at(hx, h + 1.4f, z + q), fr.at(9.7f, g + 1.1f, z + q), 0.06f, kSteel);
            block(fr, 5.3f, 5.7f, g - 0.3f, 0.5f * h + 0.3f, z - 0.3f, z + 0.3f, kConcrete);
        }
    }
}

// screen SIDE s s setback turn: a big screen on a truss, `turn` degrees towards the cars coming
void Kit::screen(const Feature& f, int side) {
    const float s = f.s0;
    Frame fr = frame(s, side, barrier(s, side) + arg(f, 0, 14)).turned(side * -arg(f, 1, 0) * DEG2RAD);
    if (!settle(fr, -6, 6, -1.6f, 1.6f, 1.0f)) { std::fprintf(stderr, "venue: no room for the screen at %.0f\n", s); return; }
    at(s);
    const float y0 = 4.2f, w = 5.0f, h = 5.6f;
    for (float x : {-4.4f, 4.4f}) {
        for (float z : {-0.2f, 1.2f}) beam(fr.at(x, -0.5f, z), fr.at(x, y0 + h + 0.5f, z), 0.16f, kDarkSteel);
        for (float y = 0; y < y0 + h; y += 1.6f) beam(fr.at(x, y, std::fmod(y, 3.2f) < 1.6f ? -0.2f : 1.2f), fr.at(x, y + 1.6f, std::fmod(y, 3.2f) < 1.6f ? 1.2f : -0.2f), 0.08f, kDarkSteel);
        block(fr, x - 1.0f, x + 1.0f, -0.5f, 0.9f, -0.9f, 1.8f, kConcrete);  // ballast
    }
    block(fr, -w - 0.2f, w + 0.2f, y0 - 0.2f, y0 + h + 0.2f, -0.6f, 0.0f, kBlack, true);
    sign(fr, -w, w, y0, y0 + h, -0.63f, region("screen"), side);
    sign(fr, -2.5f * 1.1f, 2.5f * 1.1f, y0 + h + 0.25f, y0 + h + 1.35f, -0.4f, region("ad_rr2_r"), side);
    block(fr, -2.75f, 2.75f, y0 + h + 0.2f, y0 + h + 1.35f, -0.37f, -0.3f, kDarkSteel);
}

// tvtower SIDE s s setback height: a scaffold tower with a camera on top
void Kit::tvtower(const Feature& f, int side) {
    const float len = span(f), spacing = arg(f, 2, 0);
    for (float d = 0; d <= len; d += spacing > 1 ? spacing : 1e9f) {
        const float s = f.s0 + d, h = std::clamp(arg(f, 1, 6), 2.0f, 20.0f);
        Frame fr = frame(s, side, barrier(s, side) + arg(f, 0, 3.5f));
        if (pitSide(s, side) || !settle(fr, -1.3f, 1.3f, -1.3f, 1.3f, 0.4f)) continue;
        at(s);
        const float w = 1.15f;
        for (float x : {-w, w})
            for (float z : {-w, w}) beam(fr.at(x, -0.5f, z), fr.at(x, h + 1.1f, z), 0.07f, kSteel);
        for (float y = 0.2f; y < h - 0.5f; y += 2.0f) {
            const float t = std::min(y + 2.0f, h);
            beam(fr.at(-w, y, -w), fr.at(w, t, -w), 0.05f, kSteel);
            beam(fr.at(w, y, w), fr.at(-w, t, w), 0.05f, kSteel);
            beam(fr.at(-w, y, w), fr.at(-w, t, -w), 0.05f, kSteel);
            beam(fr.at(w, y, -w), fr.at(w, t, w), 0.05f, kSteel);
            for (float z : {-w, w}) beam(fr.at(-w, t, z), fr.at(w, t, z), 0.05f, kSteel);
        }
        block(fr, -w - 0.1f, w + 0.1f, h - 0.1f, h, -w - 0.1f, w + 0.1f, kWood, true);
        // the banner round the platform, the operator and the camera on its head
        for (float z : {-w - 0.03f}) block(fr, -w, w, h + 0.1f, h + 1.0f, z, z + 0.03f, kDarkSteel);
        block(fr, -w - 0.03f, -w, h + 0.1f, h + 1.0f, -w, w, kDarkSteel);
        block(fr, w, w + 0.03f, h + 0.1f, h + 1.0f, -w, w, kDarkSteel);
        tube(fr.at(0, h, -0.5f), 1.3f, 0.06f, kBlack, 5);
        Frame cam = fr.turned(0.5f * (rnd((int)s, 2, 41) - 0.5f));
        cam.o = fr.at(0, 0, 0);
        block(cam, -0.17f, 0.17f, h + 1.3f, h + 1.68f, -0.95f, -0.05f, kPanel, true);
        block(cam, -0.13f, 0.13f, h + 1.35f, h + 1.62f, -1.35f, -0.95f, kBlack, true);
        person(fr.at(0.15f, h, 0.35f), fr.z * -1.0f, region("staff"), 1.78f, (int)s);
    }
}

// timingtower SIDE s s setback height: a tall pylon with the running order
void Kit::timingtower(const Feature& f, int side) {
    const float s = f.s0, h = std::clamp(arg(f, 1, 22), 8.0f, 50.0f);
    Frame fr = frame(s, side, barrier(s, side) + arg(f, 0, 6));
    if (!settle(fr, -2, 2, -2, 2, 0.8f)) { std::fprintf(stderr, "venue: no room for the timing tower at %.0f\n", s); return; }
    at(s);
    const float w = 1.45f, ph = std::min(h - 4.0f, w * 8.0f), y0 = h - ph - 0.8f;
    if (weathered) {
        const buildings::Frame bf{fr.o, fr.x, fr.z};
        buildings::box(c_->clad, bf, -w * 0.6f, w * 0.6f, -0.5f, y0, -w * 0.6f, w * 0.6f, {0.27f, 0.27f, 0.26f}, 0.6f);
        for (float x : {-1.0f, 1.0f})
            for (float z : {-1.0f, 1.0f}) buildings::beam(c_->plaster, bf.at(x * w * 0.6f, -0.5f, z * w * 0.6f), bf.at(x * w * 0.6f, y0, z * w * 0.6f), 0.16f, {0.11f, 0.11f, 0.11f});
        buildings::box(c_->plaster, bf, -w, w, -0.6f, 0.35f, -w, w, {0.24f, 0.235f, 0.22f}, 0.6f);
    } else block(fr, -w * 0.6f, w * 0.6f, -0.5f, y0, -w * 0.6f, w * 0.6f, kWhite);
    block(fr, -w, w, y0, h, -w, w, kDarkSteel, true);
    const Region t = region("tower");
    sign(fr, -w + 0.05f, w - 0.05f, y0 + 0.2f, y0 + 0.2f + ph, -w - 0.03f, t, side);
    // and on the two faces along the track
    for (float d : {-1.0f, 1.0f}) {
        const float z = 1.0f * (d * side > 0 ? -1.0f : 1.0f);
        const float x = d * (w + 0.03f), a = z * (w - 0.05f);
        picture(fr.at(x, y0 + 0.2f, a), fr.at(x, y0 + 0.2f, -a), fr.at(x, y0 + 0.2f + ph, -a), fr.at(x, y0 + 0.2f + ph, a), t);
    }
    block(fr, -w * 1.15f, w * 1.15f, h, h + 0.35f, -w * 1.15f, w * 1.15f, kRed, true);
}

// ---------------------------------------------------------------- behind the scenes

// serviceroad SIDE s0 s1 setback width
void Kit::serviceroad(const Feature& f, int side) {
    const float len = span(f), back = arg(f, 0, 7), w = arg(f, 1, 4.2f);
    const int n = std::max(1, (int)std::lround(len / 3.0f));
    std::vector<int> left(n + 1, 0);  // how many pieces on to a dead end, either way
    for (int i = 0; i < n; ++i) {
        const float a = f.s0 + len * i / n, e = f.s0 + len * (i + 1) / n;
        if (pitSide(a, side) || pitSide(e, side)) continue;
        const float la = barrier(a, side) + back, le = barrier(e, side) + back;
        if (!clear(a, side, la, 1.0f) || !clear(a, side, la + w, 1.0f) || !clear(e, side, le + w, 1.0f)) continue;
        if (std::fabs(la - le) > 2.5f) continue;  // the barrier steps sideways
        left[i] = 99;
    }
    if (len < L - 1.0f) left[0] = std::min(left[0], 1);
    for (int i = 1; i < n; ++i) left[i] = std::min(left[i], left[i - 1] + 1);
    for (int i = n - 1; i >= 0; --i) left[i] = std::min(left[i], left[i + 1] + 1);
    for (int i = 0; i < n; ++i) {
        if (!left[i]) continue;
        const float a = f.s0 + len * i / n, e = f.s0 + len * (i + 1) / n;
        const float la = barrier(a, side) + back, le = barrier(e, side) + back;
        // tarmac gives way to a dirt track that thins out in the grass over some 25 m
        auto worn = [&](int k) { return std::clamp((float)std::min(k > 0 ? left[k - 1] : 0, left[k]) / 9.0f, 0.0f, 1.0f); };
        const float wa = worn(i), we = worn(i + 1);
        const Col dirt{0.150f, 0.122f, 0.075f};
        auto shade = [&](float t) { t = std::clamp(t * 1.7f - 0.5f, 0.0f, 1.0f); return Col{dirt.r + (kTarmac.r - dirt.r) * t, dirt.g + (kTarmac.g - dirt.g) * t, dirt.b + (kTarmac.b - dirt.b) * t}; };
        const Col ca = shade(wa), ce = shade(we);
        const float oa = std::min(1.0f, wa * 1.5f), oe = std::min(1.0f, we * 1.5f);
        at(a);
        for (int q = 0; q < 2; ++q) {
            const float z0 = w * q * 0.5f, z1 = w * (q + 1) * 0.5f;
            Vector3 p[4] = {T(a, side * (la + z0), 0), T(e, side * (le + z0), 0), T(e, side * (le + z1), 0), T(a, side * (la + z1), 0)};
            for (Vector3& v : p) v.y = ground_({v.x, -v.z}) + 0.05f;
            const Vector3 nn = {0, 1, 0};
            gfx::MeshBuilder& mb = c_->paint;
            mb.reserve(4);
            const float edge0 = q == 0 ? 0.75f : 0.97f, edge1 = q == 0 ? 0.97f : 0.75f;
            const int k = mb.add(vtx(p[0], nn, {a, z0}, ca, edge0 * oa));
            mb.add(vtx(p[1], nn, {e, z0}, ce, edge0 * oe));
            mb.add(vtx(p[2], nn, {e, z1}, ce, edge1 * oe));
            mb.add(vtx(p[3], nn, {a, z1}, ca, edge1 * oa));
            if (side > 0) { mb.tri(k, k + 1, k + 2); mb.tri(k, k + 2, k + 3); }
            else { mb.tri(k, k + 2, k + 1); mb.tri(k, k + 3, k + 2); }
        }
    }
}

// A parked car, x along it. Six body boxes would do for a model kit; from a camera two and a windscreen do.
void Kit::car(const Frame& f, int seed) {
    const Col paints[] = {{0.55f, 0.56f, 0.57f}, {0.62f, 0.62f, 0.61f}, {0.03f, 0.03f, 0.034f}, {0.16f, 0.17f, 0.18f}, {0.28f, 0.29f, 0.31f},
                          {0.05f, 0.09f, 0.20f}, {0.30f, 0.025f, 0.02f}, {0.60f, 0.60f, 0.58f}, {0.10f, 0.12f, 0.13f}, {0.32f, 0.27f, 0.18f}};
    const Col c = paints[hash3(seed, 1, 61) % 10];
    const bool van = hash3(seed, 2, 61) % 7 == 0;
    const float l = van ? 2.5f : 2.05f + 0.2f * rnd(seed, 3, 61), w = van ? 0.98f : 0.88f, h1 = van ? 1.05f : 0.82f, h2 = van ? 2.0f : 1.46f;
    block(f, -l + 0.1f, l - 0.1f, 0.02f, 0.4f, -w + 0.06f, w - 0.06f, kBlack);
    const Vector3 b[8] = {f.at(-l, 0.32f, -w), f.at(l, 0.32f, -w), f.at(l, 0.32f, w), f.at(-l, 0.32f, w),
                          f.at(-l + 0.05f, h1, -w + 0.04f), f.at(l - 0.12f, h1 - (van ? 0.0f : 0.12f), -w + 0.04f), f.at(l - 0.12f, h1 - (van ? 0.0f : 0.12f), w - 0.04f), f.at(-l + 0.05f, h1, w - 0.04f)};
    hexa(c_->solid, b, c, false, 0.6f);
    const float r0 = van ? -l + 0.06f : -l * 0.88f, r1 = van ? l * 0.72f : l * 0.45f;
    const Vector3 g[8] = {f.at(r0, h1 - 0.05f, -w + 0.06f), f.at(r1, h1 - 0.05f, -w + 0.06f), f.at(r1, h1 - 0.05f, w - 0.06f), f.at(r0, h1 - 0.05f, w - 0.06f),
                          f.at(r0 + (van ? 0.0f : 0.5f), h2, -w + 0.2f), f.at(r1 - (van ? 0.4f : 0.75f), h2, -w + 0.2f), f.at(r1 - (van ? 0.4f : 0.75f), h2, w - 0.2f), f.at(r0 + (van ? 0.0f : 0.5f), h2, w - 0.2f)};
    hexa(c_->glass, g, {1, 1, 1}, false, 1);
    block(f, r0 + (van ? 0.0f : 0.52f), r1 - (van ? 0.42f : 0.78f), h2 - 0.02f, h2 + 0.03f, -w + 0.2f, w - 0.2f, c);
    for (float x : {-l * 0.62f, l * 0.62f}) block(f, x - 0.32f, x + 0.32f, 0, 0.64f, -w - 0.01f, w + 0.01f, kBlack);
}

// parking SIDE s0 s1 setback rows fill: cars nose to the track, on worn grass
void Kit::parking(const Feature& f, int side) {
    const float len = span(f), back = arg(f, 0, 30), fill = arg(f, 2, 0.85f);
    const int rows = std::clamp((int)arg(f, 1, 2), 1, 10);
    for (int r = 0; r < rows; ++r)
        for (float d = 0; d < len; d += 2.7f) {
            const int seed = (int)(d * 10) + r * 7919 + (int)f.s0;
            if (rnd(seed, 1, 71) > fill) continue;
            const float s = f.s0 + d, z = barrier(s, side) + back + (r / 2) * 16.0f + (r % 2) * 5.4f;
            Frame fr = frame(s, side, z);
            float drop = 0;
            if (!settle(fr, -1, 1, -2.4f, 2.4f, 2.0f, &drop) || drop > 1.0f) continue;
            at(s);
            fr.o.y += drop * 0.5f;
            const Frame c = {fr.o, fr.z * (rnd(seed, 2, 71) < 0.7f ? -1.0f : 1.0f), fr.x};
            car(c.turned(0.06f * (rnd(seed, 3, 71) - 0.5f)), seed);
        }
}

// An articulated lorry, x along it, cab first.
void Kit::truck(const Frame& f, int side, int seed) {
    const Col liveries[] = {kWhite, kBlue, kRed, {0.05f, 0.05f, 0.055f}, {0.45f, 0.46f, 0.47f}, kGreen};
    const Col c = liveries[hash3(seed, 1, 81) % 6];
    block(f, -6.6f, 6.6f, 1.05f, 3.95f, -1.25f, 1.25f, c, true, 0.7f);
    block(f, -6.4f, 8.6f, 0.45f, 1.05f, -1.0f, 1.0f, kBlack);
    const Vector3 b[8] = {f.at(7.0f, 0.6f, -1.22f), f.at(9.2f, 0.6f, -1.22f), f.at(9.2f, 0.6f, 1.22f), f.at(7.0f, 0.6f, 1.22f),
                          f.at(7.0f, 3.7f, -1.15f), f.at(8.8f, 3.5f, -1.15f), f.at(8.8f, 3.5f, 1.15f), f.at(7.0f, 3.7f, 1.15f)};
    hexa(c_->solid, b, hash3(seed, 2, 81) % 2 ? c : kWhite, true, 0.7f);
    blockIn(c_->glass, f, 8.85f, 9.12f, 1.9f, 2.9f, -1.1f, 1.1f, {1, 1, 1});
    for (float x : {-5.6f, -4.3f, -3.0f, 6.6f, 8.3f}) block(f, x - 0.5f, x + 0.5f, 0, 1.0f, -1.24f, 1.24f, kBlack);
    const Region ad = region(kBrandRegions[hash3(seed, 3, 81) % kNumBrands]);
    for (int q = 0; q < 2; ++q) sign(f, -5.0f, 5.0f, 1.55f, 3.45f, q ? 1.28f : -1.28f, ad, side, q == 0);
}

void Kit::tent(const Frame& f, float w, float d, Col c, bool people, int seed) {
    canopy(f, w, d, 2.6f, c);
    block(f, -w, w, 0, 2.5f, d - 0.05f, d, mul(c, 0.9f));
    block(f, -w * 0.8f, w * 0.8f, 0, 1.0f, -d * 0.3f, d * 0.1f, kWood);
    if (people)
        for (int k = 0; k < 4; ++k)
            person(f.at(-w + 2 * w * rnd(seed, k, 5), 0, -d * (0.6f + 0.9f * rnd(seed, k, 6))), Vector3Normalize(f.z * (rnd(seed, k, 7) < 0.5f ? 1.0f : -1.0f) + f.x * (rnd(seed, k, 8) - 0.5f)),
                   region("stand_mix"), 1.74f, seed + k);
}

// trucks | tents | containers | cones | flags SIDE s0 s1 setback spacing
void Kit::yard(const Feature& f, int side) {
    const float len = span(f), back = arg(f, 0, 12);
    const float spacing = std::max(1.0f, arg(f, 1, f.kind == "trucks" ? 20.0f : f.kind == "tents" ? 9.0f : f.kind == "containers" ? 9.0f : f.kind == "cones" ? 4.0f : 8.0f));
    int k = 0;
    for (float d = 0; d <= len; d += spacing, ++k) {
        const float s = f.s0 + d;
        const int seed = (int)wrapS(s) * 3 + side;
        Frame fr = frame(s, side, barrier(s, side) + back);
        if (pitSide(s, side)) continue;
        at(s);
        float drop = 0;
        if (f.kind == "trucks") {
            if (settle(fr, -7, 9.5f, -1.5f, 1.5f, 1.0f, &drop) && drop < 2) { fr.o.y += drop * 0.5f; truck(fr, side, seed); }
        } else if (f.kind == "tents") {
            const Col cs[] = {kWhite, kWhite, kRed, kBlue, kWhite, kYellow};
            if (settle(fr, -2.5f, 2.5f, -2.5f, 2.5f, 0.6f)) tent(fr, 2.2f, 1.9f, cs[hash3(k, 1, 91) % 6], true, seed);
        } else if (f.kind == "containers") {
            const Col cs[] = {{0.42f, 0.43f, 0.44f}, {0.04f, 0.11f, 0.24f}, {0.27f, 0.055f, 0.03f}, kPanel};
            if (!settle(fr, -3.2f, 3.2f, -1.3f, 1.3f, 0.8f)) continue;
            const Col c = cs[hash3(k, 2, 91) % 4];
            block(fr, -3.03f, 3.03f, -0.3f, 2.6f, -1.22f, 1.22f, c);
            for (int q = 0; q < 2; ++q)
                for (int m = 0; m < 3; ++m) sign(fr, -3.0f + 2 * m, -1.0f + 2 * m, 0.1f, 2.5f, q ? 1.24f : -1.24f, region("corrugated"), side, q == 0, mul(c, 1.35f));
        } else if (f.kind == "cones") {
            if (!settle(fr, -0.2f, 0.2f, -0.2f, 0.2f, 0.2f)) continue;
            block(fr, -0.17f, 0.17f, 0, 0.04f, -0.17f, 0.17f, kOrange);
            const float h[4] = {0.04f, 0.26f, 0.42f, 0.62f}, r[4] = {0.13f, 0.09f, 0.062f, 0.03f};
            for (int m = 0; m < 3; ++m)
                for (int q = 0; q < 6; ++q) {
                    const float t0 = q * PI / 3, t1 = (q + 1) * PI / 3;
                    auto P = [&](float t, int j) { return fr.o + Vector3{std::cos(t) * r[j], h[j], std::sin(t) * r[j]}; };
                    face(c_->solid, P(t0, m), P(t1, m), P(t1, m + 1), P(t0, m + 1), {std::cos(t0 + 0.5f), 0.2f, std::sin(t0 + 0.5f)}, m == 1 ? kWhite : kOrange);
                }
        } else {  // flags on tall poles
            if (!settle(fr, -0.2f, 0.2f, -0.2f, 0.2f, 0.3f)) continue;
            tube(fr.o - up(0.4f), 7.4f, 0.045f, kWhite, 5);
            const char* fl[] = {"flag_iwr", "flag_yellow", "flag_red", "flag_wb"};
            flag(fr.o + up(6.9f), fr.x, fl[k % 4], 2.2f);
        }
    }
}

// crane SIDE s s setback: a telehandler with its boom half out, for lifting cars away
void Kit::crane(const Feature& f, int side) {
    const float s = f.s0;
    Frame fr = frame(s, side, barrier(s, side) + arg(f, 0, 6));
    if (!settle(fr, -3, 3, -2.0f, 2.0f, 0.6f)) return;
    at(s);
    fr = fr.turned(0.35f);
    const Col c = kYellow;
    block(fr, -2.4f, 2.0f, 0.65f, 1.35f, -0.75f, 0.75f, c, true);
    block(fr, -2.6f, -1.4f, 0.8f, 1.9f, -0.8f, 0.8f, c);
    blockIn(c_->glass, fr, -0.9f, 0.7f, 1.3f, 2.5f, -1.0f, -0.05f, {1, 1, 1});
    block(fr, -0.95f, 0.75f, 2.5f, 2.6f, -1.05f, 0.0f, c);
    for (float x : {-1.5f, 1.4f})
        for (float z : {-1.0f, 1.0f})
            for (int q = 0; q < 8; ++q) {
                const float t0 = q * PI / 4, t1 = (q + 1) * PI / 4, r = 0.62f;
                auto P = [&](float t, float zz) { return fr.at(x + std::cos(t) * r, 0.62f + std::sin(t) * r, zz); };
                face(c_->solid, P(t0, z - 0.2f), P(t1, z - 0.2f), P(t1, z + 0.2f), P(t0, z + 0.2f), P(t0 + 0.4f, z) - fr.at(x, 0.62f, z), kBlack);
                const float zf = z + (z > 0 ? 0.2f : -0.2f);
                face(c_->solid, fr.at(x, 0.62f, zf), P(t0, zf), P(t1, zf), P(t1, zf), fr.z * (z > 0 ? 1.0f : -1.0f), kDarkSteel);
            }
    beam(fr.at(-2.1f, 1.95f, 0.45f), fr.at(2.6f, 4.0f, 0.45f), 0.34f, c);
    beam(fr.at(1.8f, 3.65f, 0.45f), fr.at(5.2f, 5.1f, 0.45f), 0.24f, kPanel);
    beam(fr.at(5.2f, 5.1f, 0.45f), fr.at(5.2f, 3.2f, 0.45f), 0.05f, kDarkSteel);
    person(fr.at(0.4f, 0, -1.9f), fr.z * -1.0f, region("marshal"), 1.78f, (int)s);
    person(fr.at(-0.8f, 0, -2.2f), Vector3Normalize(fr.z * -1.0f + fr.x * 0.4f), region("marshal"), 1.78f, (int)s + 1);
}

// banking SIDE s0 s1 setback height: the back and lip of an old banked concrete track on its pillars
void Kit::banking(const Feature& f, int side) {
    const float len = span(f), back = arg(f, 0, 60), H = arg(f, 1, 8);
    const int n = std::max(1, (int)std::lround(len / 6.0f));
    for (int i = 0; i < n; ++i) {
        const float a = f.s0 + len * i / n, e = f.s0 + len * (i + 1) / n;
        const float la = barrier(a, side) + back, le = barrier(e, side) + back;
        bool ok = true;
        for (float z : {0.0f, 8.0f, 17.0f}) ok = ok && clear(a, side, la + z, 4.0f) && clear(e, side, le + z, 4.0f);
        if (!ok) continue;
        at(a);
        const float ga = G(a, side * la), ge = G(e, side * le);
        auto P = [&](bool end, float z, float y) { return end ? T(e, side * (le + z), ge + y) : T(a, side * (la + z), ga + y); };
        const Vector3 look = P(0, 0, 0) - P(0, 1, 0);
        const Col c = mul(kOldConcrete, 0.8f + 0.35f * rnd(i, 1, 101));
        // the track side of it: a parapet, the slab's edge, then open bays between pillars, dark behind
        face(c_->solid, P(0, 0, H - 1.1f), P(1, 0, H - 1.1f), P(1, 0, H + 0.7f), P(0, 0, H + 0.7f), look, c, 0.8f, 1);
        face(c_->solid, P(0, 0, H + 0.7f), P(1, 0, H + 0.7f), P(1, 0.4f, H + 0.7f), P(0, 0.4f, H + 0.7f), up(1), c);
        const float zs[4] = {0.4f, 4.0f, 9.0f, 16.0f}, ys[4] = {H - 0.1f, H * 0.52f, H * 0.18f, 0.0f};
        for (int q = 0; q < 3; ++q) face(c_->solid, P(0, zs[q], ys[q]), P(1, zs[q], ys[q]), P(1, zs[q + 1], ys[q + 1]), P(0, zs[q + 1], ys[q + 1]), up(1), mul(c, 0.9f));
        face(c_->solid, P(0, 2.2f, -0.5f), P(1, 2.2f, -0.5f), P(1, 2.2f, H - 1.0f), P(0, 2.2f, H - 1.0f), look, mul(c, 0.35f), 0.5f, 0.4f);
        face(c_->solid, P(0, 0, H - 1.1f), P(1, 0, H - 1.1f), P(1, 2.2f, H - 1.1f), P(0, 2.2f, H - 1.1f), up(-1), c, 0.5f, 0.3f);
        blockT(a, a + 0.6f, side * la, side * (la + 2.2f), ga - 0.6f, ga + H - 1.0f, c, false, 0.6f);
        beam(P(0, 0.2f, H + 0.7f), P(0, 0.2f, H + 1.6f), 0.07f, kSteel);
        beam(P(0, 0.2f, H + 1.55f), P(1, 0.2f, H + 1.55f), 0.06f, kSteel);
        if (i == 0 || i == n - 1) {
            const bool en = i == n - 1;
            face(c_->solid, P(en, 0, -0.5f), P(en, 4, -0.5f), P(en, 4, H * 0.52f), P(en, 0, H + 0.7f), en ? P(1, 0, 0) - P(0, 0, 0) : P(0, 0, 0) - P(1, 0, 0), c, 0.6f, 1);
            face(c_->solid, P(en, 4, -0.5f), P(en, 16, -0.5f), P(en, 9, H * 0.18f), P(en, 4, H * 0.52f), en ? P(1, 0, 0) - P(0, 0, 0) : P(0, 0, 0) - P(1, 0, 0), c, 0.6f, 1);
        }
    }
}

// ---------------------------------------------------------------- the pits

// paddock SIDE s0 s1: hospitality units and lorries on the slab behind the garages
void Kit::paddock(const Feature& f, int side) {
    if (!tr.hasPit() || side != tr.pit().side) return;
    const float len = span(f);
    int k = 0;
    for (float d = 8.0f; d + 12.0f < len; d += 19.0f, ++k)
        for (int row = 0; row < 2; ++row) {
            const float s = f.s0 + d;
            const float lat = hw(s) + rr::Track::kPitBarrier + 21.0f + row * 13.0f;
            Frame fr = frame(s, side, lat);
            float drop = 0;
            if (!settle(fr, -8, 10, -3, 3, 1.0f, &drop) || drop > 2.5f) continue;
            fr.o.y += drop * 0.5f;
            at(s);
            const int seed = k * 5 + row + (int)f.s0;
            if (rnd(seed, 2, 111) < 0.45f) truck(fr, side, seed);
            else if (weathered) {
                const buildings::Col cs[] = {{0.47f, 0.022f, 0.025f}, {0.025f, 0.075f, 0.30f}, {0.02f, 0.17f, 0.16f}, {0.62f, 0.60f, 0.56f}, {0.09f, 0.095f, 0.10f}, {0.60f, 0.16f, 0.03f}, {0.40f, 0.40f, 0.385f}};
                buildings::motorhome(sink(), {fr.o, fr.x, fr.z}, drop, cs[hash3(seed, 3, 111) % 7], seed);
                for (int q = 0; q < 5; ++q) person(fr.at(-6.0f + 12 * rnd(seed, q, 113), 0, -3.2f - 1.5f * rnd(seed, q, 114)), fr.x * (q % 2 ? 1.0f : -1.0f), region("staff"), 1.76f, seed * 9 + q);
            } else {  // a motorhome: two storeys of glass and panel, an awning, a team colour
                const Col cs[] = {kRed, kBlue, {0.02f, 0.17f, 0.16f}, kOrange, kDarkSteel, kGreen, kWhite};
                const Col c = cs[hash3(seed, 3, 111) % 7];
                block(fr, -7.5f, 7.5f, -drop - 0.3f, 3.0f, -1.8f, 2.8f, kPanel);
                block(fr, -7.5f, 7.5f, 3.0f, 6.2f, -2.4f, 2.8f, c, true);
                for (int q = 0; q < 2; ++q) {
                    sign(fr, -7.0f, 0.0f, 3.5f, 5.6f, q ? 2.83f : -2.43f, region("office"), side, q == 0);
                    sign(fr, 0.0f, 7.0f, 3.5f, 5.6f, q ? 2.83f : -2.43f, region("office"), side, q == 0);
                    sign(fr, -6.5f, 6.5f, 0.2f, 2.8f, q ? 2.84f : -1.83f, region("office"), side, q == 0);
                }
                block(fr, -7.7f, 7.7f, 6.2f, 6.4f, -2.6f, 3.0f, kWhite, true);
                for (int q = 0; q < 5; ++q) person(fr.at(-6.0f + 12 * rnd(seed, q, 113), 0, -3.2f - 1.5f * rnd(seed, q, 114)), fr.x * (q % 2 ? 1.0f : -1.0f), region("staff"), 1.76f, seed * 9 + q);
            }
        }
}

// building SIDE s0 s1 height setback depth, village and offices (see VENUES.md) in their weathered kind
void Kit::hall(const Feature& f, int side) {
    const float len = span(f), h = arg(f, 0, 12), back = arg(f, 1, 14), d = arg(f, 2, 16), mid = f.s0 + len * 0.5f, lat = barrier(mid, side) + back;
    const Vector3 a = T(f.s0, side * lat, 0), b = T(f.s0 + len, side * lat, 0);
    Frame fr = frame(mid, side, lat);
    fr.o = (a + b) * 0.5f;
    fr.x = Vector3Normalize(b - a);
    const Vector3 z{-fr.x.z, 0, fr.x.x};
    fr.z = Vector3DotProduct(z, fr.z) < 0 ? z * -1.0f : z;
    const float w = Vector3Distance(a, b);
    float g = 1e9f;
    for (float x : {-0.5f, 0.0f, 0.5f})
        for (float q : {0.0f, 1.0f}) {
            const Vector3 p = fr.at(x * w, 0, q * d);
            g = std::min(g, ground_({p.x, -p.z}));
        }
    fr.o.y = g + 0.02f;
    at(mid);
    buildings::hall(sink(), {fr.o, fr.x, fr.z}, w, d, h, (int)wrapS(f.s0));
}
void Kit::village(const Feature& f, int side) {
    const float len = span(f), back = arg(f, 0, 60), depth = arg(f, 1, 50), sp = std::max(8.0f, arg(f, 2, 16));
    const int seed = (int)f.s0 * 13 + side;
    int k = 0;
    for (float d = 0; d < len; d += sp, ++k)
        for (int row = 0; row * 22.0f < depth; ++row) {
            if (rnd(k, row, seed) < 0.28f) continue;
            const float s = f.s0 + d + 7.0f * (rnd(k, row, seed + 1) - 0.5f), lat = barrier(s, side) + back + row * 22.0f + 9.0f * rnd(k, row, seed + 2);
            if (!clear(s, side, lat, 12.0f)) continue;
            const Frame fr = frame(s, side, lat).turned(1.2f * (rnd(k, row, seed + 3) - 0.5f));
            at(s);
            if (row == 1 && k % 9 == 4) buildings::church(sink(), {fr.o, fr.x, fr.z}, 4, seed + k);
            else buildings::house(sink(), {fr.o, fr.x, fr.z}, 4, 7.6f + 5.0f * rnd(k, row, seed + 5), 6.0f + 2.4f * rnd(k, row, seed + 6), 3.4f + 3.4f * rnd(k, row, seed + 7), seed * 7 + k * 31 + row);
        }
}
void Kit::offices(const Feature& f, int side) {
    const float len = span(f), back = arg(f, 0, 70), depth = arg(f, 1, 40), sp = std::max(20.0f, arg(f, 2, 55));
    const int seed = (int)f.s0 * 13 + side;
    int k = 0;
    for (float d = sp * 0.5f; d < len; d += sp, ++k) {
        const float s = f.s0 + d, w = sp * (0.24f + 0.14f * rnd(k, 1, seed)), dp = 6.0f + 4.0f * rnd(k, 2, seed), lat = barrier(s, side) + back + dp + depth * rnd(k, 3, seed);
        bool ok = true;
        for (float x : {-w, 0.0f, w})
            for (float z : {-dp, dp}) ok = ok && clear(s + x, side, lat + z, 14.0f);
        if (!ok) continue;
        const Frame fr = frame(s, side, lat).turned(0.3f * (rnd(k, 4, seed) - 0.5f));
        at(s);
        buildings::office(sink(), {fr.o, fr.x, fr.z}, w, dp, 2 + (int)(rnd(k, 5, seed) * 4), seed + k * 17);
    }
}

// The pit building: garages with their number boards, a balcony of guests over them, glass-fronted suites, a roof
// terrace, and race control as a tower at the end of the pit lane.
void Kit::pitBuilding(float s0, float s1) {
    const int ps = tr.pit().side;
    const float F = hw(tr.pit().lane_start_s) + rr::Track::kPitBarrier + 0.3f, D = 14.0f;  // fronts (unsigned lateral), depth
    float len = std::fmod(s1 - s0 + L, L);
    const int bays = std::max(1, (int)(len / 8.0f));
    const float bay = len / bays;
    auto e0 = [&](float s, float l) { return E(s, ps * l); };
    // The pit straight slopes: each bay sits on its own ground, so the building steps down the hill.
    auto bayGround = [&](float a, float e) { return std::max({e0(a, F), e0(e, F), e0(a, F + D), e0(e, F + D)}) + 0.04f; };
    const Region garage = region("garage"), office = region("office"), staff = region("staff"), mix = region("stand_mix");
    const Col team[] = {kRed, {0.02f, 0.17f, 0.16f}, kOrange, kBlue, kGreen, {0.05f, 0.05f, 0.055f}, {0.45f, 0.46f, 0.47f}, {0.03f, 0.05f, 0.12f}, {0.30f, 0.02f, 0.05f}, kWhite};
    const int control = 3;  // the last bays carry race control
    for (int b = 0; b < bays; ++b) {
        const float a = s0 + b * bay, e = a + bay, g = bayGround(a, e);
        at(a);
        gfx::MeshBuilder& mb = c_->solid;
        auto B = [&](float x0, float x1, float z0, float z1, float y0, float y1, Col c, bool bottom = false, float ao = 0.8f) {
            blockT(a + x0, a + x1, ps * (F + z0), ps * (F + z1), g + y0, g + y1, c, bottom, ao);
        };
        auto pic = [&](float x0, float x1, float y0, float y1, float z, const Region& r, bool front = true, Col tint = {1, 1, 1}) {
            if ((ps < 0) == front) std::swap(x0, x1);
            const float l = ps * (F + z);
            picture(T(a + x0, l, g + y0), T(a + x1, l, g + y0), T(a + x1, l, g + y1), T(a + x0, l, g + y1), r, tint);
        };
        const Vector3 look = Vector3Normalize(T(a, 0, 0) - T(a, (float)ps, 0));
        const buildings::Sink bk = sink();
        // the front and the back as walls for buildings.hpp, x from 0 to `wide`
        const auto wallAt = [&](float z, bool front, float uo) {
            const Vector3 p = T(a, ps * (F + z), g), q = T(e, ps * (F + z), g);
            return buildings::Face{p, Vector3Normalize(q - p), front ? look : look * -1.0f, b * bay + uo, 0};
        };
        const buildings::Face fw = wallAt(0.45f, true, 0), bw = wallAt(D, false, 400.0f);
        const float wideF = Vector3Distance(T(a, ps * (F + 0.45f), g), T(e, ps * (F + 0.45f), g)), wideB = Vector3Distance(T(a, ps * (F + D), g), T(e, ps * (F + D), g));
        // a block of the weathered kind: into `to` instead of the plain solid
        auto W = [&](gfx::MeshBuilder& to, float x0, float x1, float z0, float z1, float y0, float y1, Col c, bool bottom = false, float ao = 0.8f) {
            const float l0 = ps * (F + z0), l1 = ps * (F + z1);
            const Vector3 c8[8] = {T(a + x0, l0, g + y0), T(a + x1, l0, g + y0), T(a + x1, l1, g + y0), T(a + x0, l1, g + y0), T(a + x0, l0, g + y1), T(a + x1, l0, g + y1), T(a + x1, l1, g + y1), T(a + x0, l1, g + y1)};
            hexa(to, c8, c, bottom, ao);
        };
        const PitLook& dress = kPits[pits];
        const Col render = dress.render, slabCol{0.29f, 0.285f, 0.265f}, skin = dress.skin, dark = dress.dark;
        gfx::MeshBuilder* const covers[] = {&c_->panel, &c_->clad, &c_->brick, &c_->ribbed, &c_->plaster, &c_->stone};
        gfx::MeshBuilder& cover = *covers[dress.cover];
        const int tm = (b / 2) % 10;
        // ground floor: pillars, the garage inside, the header with the team's colour and number
        if (weathered) {
            W(c_->panel, 0, 0.7f, 0, 3.0f, -4, 4.3f, render, false, 0.6f);
            W(c_->plaster, 0, bay, 3.0f, D - 0.02f, -4, 4.3f, skin, false, 0.5f);
        } else {
            B(0, 0.7f, 0, D, -4, 4.3f, kWhite, false, 0.6f);
            B(0, bay, 3.0f, D, -4, 4.3f, kPanel, false, 0.5f);
        }
        B(0, bay, 0, 3.0f, -4, 0.01f, kTarmac);
        const float dim = weathered ? 0.62f + 0.3f * rnd(b, 1, 141) : 0.85f;  // (some are lit better than others)
        const bool shut = weathered && rnd(b, 2, 141) < 0.16f;
        if (shut) {  // a roller door let down
            const buildings::Face dw = wallAt(0.55f, true, 0);
            buildings::rect(c_->clad, dw, 0.7f, wideF, 0.0f, 1.1f, 0, {0.25f, 0.255f, 0.26f}, 0.6f, 1);
            buildings::rect(c_->clad, dw, 0.7f, wideF, 1.1f, 3.35f, 0, {0.25f, 0.255f, 0.26f}, 1, 0.7f);
        }
        pic(0.7f, bay, 0.01f, 3.45f, 2.95f, garage, true, {dim, dim, dim});
        if (weathered) W(c_->panel, 0.7f, bay, -0.02f, 0.25f, 3.3f, 4.3f, {team[tm].r * 0.8f + 0.012f, team[tm].g * 0.8f + 0.012f, team[tm].b * 0.8f + 0.012f}, true, 0.9f);
        else B(0.7f, bay, -0.02f, 0.25f, 3.3f, 4.3f, team[tm], true);
        pic(bay * 0.5f - 0.1f, bay * 0.5f + 0.8f, 3.35f, 4.25f, -0.05f, region("box_" + std::to_string(tm + 1)));
        for (int q = 0; q < 3; ++q)
            if (!shut && rnd(b, q, 121) < 0.75f)
                person(T(a + 1.2f + (bay - 2.0f) * rnd(b, q, 122), ps * (F + 0.4f + 1.8f * rnd(b, q, 123)), g + 0.01f), Vector3Normalize(look + Vector3{rnd(b, q, 124) - 0.5f, 0, rnd(b, q, 125) - 0.5f}), staff, 1.76f, b * 11 + q);
        // the balcony along the pit lane, with its guests
        if (weathered) W(c_->panel, 0, bay, -1.7f, 0.4f, 4.3f, 4.55f, dress.slab, true, 0.9f);
        else B(0, bay, -1.7f, 0.4f, 4.3f, 4.55f, kWhite, true, 0.9f);
        {
            const float l = ps * (F - 1.62f);
            face(c_->glass, T(a, l, g + 4.6f), T(e, l, g + 4.6f), T(e, l, g + 5.5f), T(a, l, g + 5.5f), look, {1, 1, 1});
            blockT(a, e, ps * (F - 1.66f), ps * (F - 1.58f), g + 5.5f, g + 5.57f, kPanel);
        }
        for (int q = 0; q < 12; ++q)
            if (rnd(b, q, 126) < 0.35f + 0.5f * wave(b * 0.4f, 9))
                person(T(a + bay * (q + rnd(b, q, 127)) / 12, ps * (F - 1.35f + 0.9f * rnd(b, q, 128)), g + 4.56f), look, mix, 1.74f, b * 31 + q);
        // two floors of suites, set back behind the balcony
        if (weathered) {
            using namespace buildings;
            const buildings::Col sk{skin.r, skin.g, skin.b}, dk{dark.r, dark.g, dark.b}, alu{0.17f, 0.175f, 0.18f}, slabs{slabCol.r, slabCol.g, slabCol.b};
            const auto R = [&](int i) { return rnd(b, i, 142); };
            const auto mix2 = [](Col p, Col q) { return buildings::Col{0.5f * (p.r + q.r), 0.5f * (p.g + q.g), 0.5f * (p.b + q.b)}; };
            // the front: dark cladding, glass from slab to slab, but for a solid panel here and there; a door to the balcony
            rect(c_->panel, fw, 0, wideF, 4.3f, 10.6f, 0, dk);
            for (int fl = 0; fl < 2; ++fl) {
                const float y0 = fl ? 7.90f : 4.62f, y1 = fl ? 10.15f : 7.10f;
                const int kind = (int)(rnd(b, fl, 143) * 5);
                const float solid = kind == 0 ? 1.7f : kind == 1 ? 3.1f : 0.0f, x0 = kind == 1 ? 0.12f : 0.12f + solid, x1 = kind == 1 ? wideF - 0.12f - solid : wideF - 0.12f;
                glazing(bk, fw, x0, x1, y0, y1, 0.03f, (fl ? 1.25f : 1.55f) * dress.pane, alu, b * 7 + fl, 0.45f, fl ? 0.34f : 0.12f);
                if (solid > 0) slab(cover, fw, kind == 1 ? x1 + 0.05f : 0.1f, kind == 1 ? wideF - 0.1f : x0 - 0.05f, y0 - 0.05f, y1 + 0.05f, 0, 0.10f, sk);
                if (dress.shade == 1) for (float x = 0.0f; x < wideF; x += wideF / 6) slab(c_->panel, fw, x - 0.04f, x + 0.04f, y0 - 0.1f, y1 + 0.1f, 0.05f, 0.42f, mix2(dress.skin, dress.slab));
                if (dress.shade == 2) for (float y : {y1 - 0.12f, y1 - 0.50f, y1 - 0.88f}) slab(c_->panel, fw, 0, wideF, y, y + 0.05f, 0.22f, 0.50f, mix2(dress.slab, dress.slab));
                rect(c_->thin, fw, wideF - 0.06f, wideF + 0.06f, y0 - 0.2f, y1 + 0.2f, 0.12f, alu);
            }
            W(c_->panel, 0, bay, 0.1f, 0.5f, 7.2f, 7.75f, dress.slab, true, 0.9f);
            // the back: cladding in long panels, windows of the rooms behind it, doors and shutters, pipes and boxes
            const buildings::Col back = b % 9 < 5 ? sk : buildings::Col{skin.r * 0.78f, skin.g * 0.79f, skin.b * 0.80f};
            rect(cover, bw, 0, wideB, 0, 1.2f, 0, back, 0.55f, 1);
            rect(cover, bw, 0, wideB, 1.2f, 10.6f, 0, back);
            for (float x : {0.0f, 0.5f}) rect(c_->thin, bw, x * wideB - 0.012f, x * wideB + 0.012f, 0, 10.6f, 0.012f, dk);
            for (float y : {2.9f, 6.0f, 9.2f}) rect(c_->thin, bw, 0, wideB, y - 0.010f, y + 0.010f, 0.010f, dk);
            for (float y : {4.35f, 7.45f}) slab(c_->plaster, bw, 0, wideB, y, y + 0.22f, 0, 0.07f, slabs);
            const int use = (int)(R(1) * 4);  // of the ground floor behind
            if (use == 0) {
                rect(c_->clad, bw, 1.4f, 5.4f, 0.02f, 3.3f, 0.03f, {0.20f, 0.21f, 0.215f}, 0.6f, 0.8f);
                slab(c_->plaster, bw, 1.2f, 5.6f, 3.3f, 3.6f, 0, 0.35f, dk);
                window(bk, bw, 6.0f, 1.3f, 1.2f, 0.9f, 1, 1, alu, b * 17, 0.4f);
            } else if (use == 1) {
                door(bk, bw, 1.0f, 0.02f, 1.7f, 2.3f, {0.14f, 0.15f, 0.15f}, alu);
                slab(c_->plaster, bw, 0.6f, 3.1f, 2.7f, 2.85f, 0, 1.1f, slabs);
                for (int q = 0; q < 2; ++q) window(bk, bw, 3.8f + q * 2.0f, 1.2f, 1.4f, 1.2f, 1, 1, alu, b * 17 + q, 0.5f);
            } else if (use == 2) {
                glazing(bk, bw, 0.9f, wideB - 1.2f, 0.5f, 3.2f, 0.02f, 1.5f, alu, b * 11, 0.6f, 0.2f);
            } else {
                for (int q = 0; q < 3; ++q) window(bk, bw, 0.8f + q * 2.3f, 1.9f, 1.3f, 0.7f, 1, 1, alu, b * 17 + q, 0.4f);
                slab(c_->plaster, bw, 2.3f, 3.5f, 0.1f, 1.4f, 0, 0.55f, {0.26f, 0.26f, 0.25f}, 0.7f);
            }
            for (int fl = 0; fl < 2; ++fl) {
                const float y = 5.15f + fl * 3.15f;
                const int kind = (int)(rnd(b, fl, 144) * 4);
                if (kind == 0) glazing(bk, bw, 0.8f, wideB - 0.8f, y, y + 1.65f, 0.02f, 1.2f, alu, b * 19 + fl, 0.4f, 0.4f);
                else if (kind == 1) for (int q = 0; q < 2; ++q) window(bk, bw, 0.9f + q * wideB * 0.5f, y, 2.3f, 1.5f, 2, 1, alu, b * 23 + fl * 5 + q, 0.4f);
                else if (kind == 2) for (int q = 0; q < 3; ++q) window(bk, bw, 0.7f + q * wideB / 3, y, 1.25f, 1.5f, 1, 1, alu, b * 23 + fl * 5 + q, 0.4f);
                else {
                    window(bk, bw, 0.9f, y, 2.3f, 1.5f, 2, 1, alu, b * 23 + fl * 5, 0.4f);
                    slab(c_->panel, bw, 4.6f, 6.3f, y - 0.1f, y + 1.5f, 0, 0.08f, {0.13f, 0.135f, 0.14f});  // a louvre
                }
            }
            if (b % 2) buildings::beam(c_->thin, bw.at(0.35f, 0, 0.1f), bw.at(0.35f, 10.6f, 0.1f), 0.13f, {0.17f, 0.175f, 0.18f});
            if (b % 7 == 4) {  // an escape stair, zigzagging up
                for (int fl = 0; fl < 3; ++fl) {
                    const float y0 = fl * 3.3f, y1 = y0 + 3.3f, xa = fl % 2 ? wideB - 0.8f : 0.8f, xb = fl % 2 ? 0.8f : wideB - 0.8f;
                    for (float z : {0.6f, 1.6f}) {
                        buildings::beam(c_->plaster, bw.at(xa, y0, z), bw.at(xb, y1, z), 0.16f, dk);
                        buildings::beam(c_->thin, bw.at(xa, y0 + 1.0f, z), bw.at(xb, y1 + 1.0f, z), 0.05f, alu);
                    }
                    for (int q = 1; q < 14; ++q) slab(c_->thin, bw, xa + (xb - xa) * q / 14 - 0.14f, xa + (xb - xa) * q / 14 + 0.14f, y0 + 3.3f * q / 14 - 0.02f, y0 + 3.3f * q / 14 + 0.02f, 0.6f, 1.6f, alu);
                    slab(c_->plaster, bw, std::min(xb, xb + (fl % 2 ? -0.7f : 0.7f)), std::max(xb, xb + (fl % 2 ? -0.7f : 0.7f)), y1 - 0.08f, y1, 0, 1.7f, dk);
                }
                for (float x : {0.2f, wideB - 0.2f}) buildings::beam(c_->thin, bw.at(x, -1, 1.65f), bw.at(x, 10.9f, 1.65f), 0.12f, dk);
            }
        } else {
            B(0, bay, 0.45f, D, 4.3f, 10.6f, kWhite);
            pic(0.15f, bay - 0.15f, 4.65f, 7.15f, 0.41f, office);
            B(0, bay, 0.1f, 0.5f, 7.2f, 7.75f, kPanel, true);
            pic(0.15f, bay - 0.15f, 7.85f, 10.2f, 0.41f, office);
            for (int fl = 0; fl < 3; ++fl) pic(0.15f, bay - 0.15f, 0.9f + fl * 3.3f, 3.0f + fl * 3.3f, D + 0.04f, office, false);
        }
        // the roof, and a terrace on it
        if (weathered) {
            W(c_->plaster, 0, bay, -1.2f, D + 0.3f, 10.6f, 10.95f, {0.215f, 0.21f, 0.195f}, true, 0.85f);
            W(c_->plaster, 0, bay, -1.24f, -1.2f, 10.62f, 10.93f, dress.trim, false, 1.0f);
            // what stands on the roof behind the terrace: air handling, vents, a parapet
            W(c_->panel, 0, bay, D + 0.05f, D + 0.3f, 10.95f, 11.45f, skin, false, 1.0f);
            if (rnd(b, 1, 145) < 0.6f && b < bays - control) {
                const float x = 0.6f + 2.5f * rnd(b, 2, 145), w = 1.6f + 1.8f * rnd(b, 3, 145);
                W(c_->panel, x, x + w, D - 3.4f, D - 1.6f, 10.95f, 12.2f + 0.5f * rnd(b, 4, 145), {0.27f, 0.275f, 0.275f}, false, 0.8f);
                W(c_->plaster, x + w + 0.6f, x + w + 1.2f, D - 2.6f, D - 2.0f, 10.95f, 11.8f, {0.20f, 0.20f, 0.195f}, false, 0.8f);
            }
        } else {
            B(0, bay, -1.2f, D + 0.3f, 10.6f, 10.95f, mul(kConcrete, 0.9f), true, 0.9f);
            B(0, bay, -1.24f, -1.2f, 10.62f, 10.93f, kRed);
        }
        const bool tower = b >= bays - control;
        for (const auto& [z, y] : {std::pair{-1.72f, 4.42f}, std::pair{-1.26f, 10.55f}})
            strips.push_back({T(a, ps * (F + z), g + y), T(e, ps * (F + z), g + y)});
        if (!tower) {
            const Region ad = region(kBrandRegions[(b / 6) % 2 ? 6 : 4]);
            if (b % 6 < 1 && bay > 6) {
                pic(0.2f, bay - 0.2f, 11.0f, 12.5f, -1.0f, ad);
                B(0.2f, bay - 0.2f, -0.97f, -0.85f, 10.95f, 12.5f, kPanel);
            } else {
                beam(T(a, ps * (F - 0.9f), g + 11.95f), T(e, ps * (F - 0.9f), g + 11.95f), 0.05f, kSteel);
                beam(T(a, ps * (F - 0.9f), g + 11.5f), T(e, ps * (F - 0.9f), g + 11.5f), 0.04f, kSteel);
                for (float x : {0.0f, 0.5f}) beam(T(a + x * bay, ps * (F - 0.9f), g + 10.9f), T(a + x * bay, ps * (F - 0.9f), g + 11.97f), 0.05f, kSteel);
                for (int q = 0; q < 14; ++q)
                    if (rnd(b, q, 131) < 0.55f)
                        person(T(a + bay * (q + rnd(b, q, 132)) / 14, ps * (F - 0.5f + 1.6f * rnd(b, q, 133)), g + 10.96f), look, mix, 1.74f, b * 37 + q);
            }
            if (b % 5 == 3) {  // a sail roof over part of the terrace
                const Vector3 c[8] = {T(a, ps * (F + 1.0f), g + 13.6f), T(e, ps * (F + 1.0f), g + 13.6f), T(e, ps * (F + 9), g + 13.0f), T(a, ps * (F + 9), g + 13.0f),
                                      T(a, ps * (F + 1.0f), g + 13.75f), T(e, ps * (F + 1.0f), g + 13.75f), T(e, ps * (F + 9), g + 13.15f), T(a, ps * (F + 9), g + 13.15f)};
                hexa(weathered ? c_->plaster : mb, c, weathered ? Col{0.46f, 0.455f, 0.43f} : kWhite, true, 0.9f);
                for (float x : {0.1f, 0.9f})
                    for (float z : {1.4f, 8.6f}) beam(T(a + x * bay, ps * (F + z), g + 10.9f), T(a + x * bay, ps * (F + z), g + 13.3f), 0.1f, kPanel);
            }
        } else {
            for (int fl = 0; fl < 2; ++fl) {
                const float y = 10.95f + fl * 3.6f;
                if (weathered) {
                    const buildings::Face cw = wallAt(-0.6f + fl * 0.3f, true, 0);
                    W(c_->panel, 0, bay, -0.6f + fl * 0.3f, D * 0.6f, y, y + 3.3f, skin, false, 0.9f);
                    buildings::glazing(bk, cw, 0.05f, wideF - 0.05f, y + 0.7f, y + 2.9f, 0.03f, 1.6f, {0.05f, 0.052f, 0.055f}, b * 41 + fl, 0.8f, 0.08f);
                    buildings::glazing(bk, wallAt(D * 0.6f, false, 90), 0.8f, wideB - 0.8f, y + 1.0f, y + 2.5f, 0.02f, 1.3f, {0.17f, 0.175f, 0.18f}, b * 43 + fl, 0.6f, 0.3f);
                    W(c_->plaster, -0.2f, bay + 0.2f, -1.2f, D * 0.6f + 0.3f, y + 3.3f, y + 3.6f, slabCol, true, 0.85f);
                    continue;
                }
                B(0, bay, -0.6f + fl * 0.3f, D * 0.6f, y, y + 3.3f, kWhite);
                const float l = ps * (F - 0.66f + fl * 0.3f);
                face(c_->glass, T(a, l, g + y + 0.8f), T(e, l, g + y + 0.8f), T(e, l, g + y + 2.8f), T(a, l, g + y + 2.8f), look, {1, 1, 1});
                B(-0.2f, bay + 0.2f, -1.2f, D * 0.6f + 0.3f, y + 3.3f, y + 3.6f, kWhite, true);
            }
            if (b == bays - 2) {
                pic(-1.0f, bay + 1.0f, 18.3f, 18.3f + (bay + 2) / 5, -0.8f, region("ad_rr2_r"));
                B(-1.0f, bay + 1.0f, -0.76f, -0.6f, 18.15f, 18.3f + (bay + 2) / 5, kDarkSteel);
                tube(T(a + 2, ps * (F + 4), g + 18.1f), 9.0f, 0.08f, kPanel, 5);
            }
        }
        // the closed ends
        if (weathered && (b == 0 || b == bays - 1)) {
            using namespace buildings;
            const bool last = b != 0;
            const float x = last ? bay : -0.5f, top = 10.6f;
            W(c_->plaster, x, x + 0.5f, 0, D, -4, 4.3f, render, false, 0.55f);
            W(cover, x, x + 0.5f, 0, D, 4.3f, top, skin, false, 1.0f);
            if (last) W(c_->panel, x, x + 0.5f, 0, D * 0.6f, top, 18.1f, {0.27f, 0.275f, 0.275f}, false, 1.0f);
            const Vector3 p = T(last ? e + 0.5f : a - 0.5f, ps * F, g), q = T(last ? e + 0.5f : a - 0.5f, ps * (F + D), g), in = Vector3Normalize(T(e, ps * F, g) - T(a, ps * F, g));
            const buildings::Face ew{p, Vector3Normalize(q - p), last ? in : in * -1.0f, 700.0f, 0};
            const buildings::Col alu{0.17f, 0.175f, 0.18f}, dk{dark.r, dark.g, dark.b}, slabs{slabCol.r, slabCol.g, slabCol.b};
            for (float y : {4.25f, 7.45f}) slab(c_->plaster, ew, 0, D, y, y + 0.25f, 0, 0.07f, slabs);
            slab(c_->plaster, ew, -0.05f, D + 0.05f, 10.45f, 10.95f, 0, 0.12f, slabs);
            for (float z : {3.5f, 7.0f, 10.5f}) rect(c_->thin, ew, z - 0.015f, z + 0.015f, 4.5f, 10.45f, 0.012f, dk);
            glazing(bk, ew, 5.6f, 7.8f, 0.9f, 10.2f, 0.09f, 1.1f, alu, 900 + b, 0.5f, 0.05f);  // the staircase
            for (float y : {3.1f, 5.4f, 7.6f}) slab(c_->thin, ew, 5.6f, 7.8f, y - 0.04f, y + 0.04f, 0.09f, 0.16f, alu);
            door(bk, ew, 9.4f, 0.02f, 1.1f, 2.2f, {0.14f, 0.15f, 0.15f}, alu);
            slab(c_->plaster, ew, 9.0f, 10.9f, 2.5f, 2.62f, 0, 0.9f, slabs);
            for (float y : {5.1f, 8.2f}) {
                window(bk, ew, 1.3f, y, 1.9f, 1.4f, 2, 1, alu, 910 + (int)y, 0.4f);
                window(bk, ew, 10.6f, y, 1.9f, 1.4f, 2, 1, alu, 920 + (int)y, 0.4f);
            }
            buildings::beam(c_->thin, ew.at(D - 0.4f, 0, 0.1f), ew.at(D - 0.4f, 10.5f, 0.1f), 0.13f, alu);
        } else {
            if (b == 0) B(-0.5f, 0, 0, D, -4, 10.6f, kWhite);
            if (b == bays - 1) B(bay, bay + 0.5f, 0, D, -4, 18.1f, kWhite);
        }
    }
    // the teams' stands on the pit wall: a canopy, screens, three engineers
    if (tr.inPitLane(s0)) {
        const float len2 = std::fmod(s1 - s0 + L, L);
        for (float d = 8.0f; d + 8.0f < len2; d += std::max(16.0f, 2 * bay)) {
            const float s = s0 + d;
            if (std::fabs(std::remainder(s, L)) < 8.0f) continue;  // the start gantry's leg stands there
            at(s);
            const float lat = hw(s) + 0.5f * (rr::Track::kDividerIn + rr::Track::kDividerOut), g = E(s, ps * lat) + 1.1f;
            const int tm = (int)(d / 16.0f) % 10;
            blockT(s - 2.4f, s + 2.4f, ps * (lat - 0.25f), ps * (lat + 0.25f), g, g + 0.12f, kDarkSteel);
            for (float x : {-2.3f, 2.3f}) beam(T(s + x, ps * lat, g), T(s + x, ps * lat, g + 2.1f), 0.08f, kDarkSteel);
            blockT(s - 2.6f, s + 2.6f, ps * (lat - 0.7f), ps * (lat + 0.6f), g + 2.1f, g + 2.32f, team[tm], true);
            const Vector3 look = Vector3Normalize(T(s, 0, 0) - T(s, (float)ps, 0));
            for (int q = 0; q < 4; ++q) {
                blockT(s - 2.1f + q * 1.1f, s - 1.25f + q * 1.1f, ps * (lat - 0.24f), ps * (lat - 0.18f), g + 0.75f, g + 1.3f, kBlack, true);
                if (q < 3) person(T(s - 1.6f + q * 1.5f, ps * (lat + 0.18f), g + 0.1f), look, region("sit_mix"), 0.95f, (int)s + q);
            }
        }
    }
}

// ---------------------------------------------------------------- dispatch

void Kit::extras(const Feature& f, int side) {
    const venue_a::Ctx ctx{tr,
                           [this](float s) { at(s); return venue_a::Sink{&c_->solid, &c_->thin, &c_->glass, &c_->turf, &c_->paint, sink()}; },
                           ground_, clear_, built, &taken_,
                           [this](Vector3 p, Vector3 look, bool sitting, float r, float g, float b, int seed) {
                               const bool orange = g < 0.6f * r;  // (asked for by a tint, which would dye the faces too)
                               const Col c = orange ? Col{1, 1, 1} : Col{r, g, b};
                               if (sitting) person(p - up(0.12f), look, region(orange ? "sit_orange" : "sit_mix"), 1.16f, seed, 0.3f, c);
                               else person(p, look, region(orange ? "stand_orange" : "stand_mix"), 1.74f, seed, 0.0f, c);
                           }};
    venue_a::build(ctx, f, side, weathered);
}

void Kit::build(const Feature& f, const std::vector<Feature>& all) {
    all_ = &all;
    if (f.kind == "bridge" || f.kind == "gantry") { overhead(f, f.kind == "gantry"); return; }
    for (int side : {1, -1}) {
        if (f.side != 0 && f.side != side) continue;
        side_ = side;
        const std::string& k = f.kind;
        if (k == "grandstand") grandstand(f, side);
        else if (k == "crowd") crowd(f, side);
        else if (k == "hoarding") hoarding(f, side);
        else if (k == "billboard") {  // the older name: boards standing behind the barrier, length as the argument
            Feature h = f;
            h.args = {-1, 1, std::clamp(arg(f, 0, 6) / 5.0f, 0.8f, 1.4f)};
            hoarding(h, side);
        }
        else if (k == "fence") fence(f, side);
        else if (k == "tyrewall") tyrewall(f, side);
        else if (k == "tecpro") tecpro(f, side);
        else if (k == "marshal") marshal(f, side);
        else if (k == "poles") poles(f, side);
        else if (k == "screen") screen(f, side);
        else if (k == "tvtower") tvtower(f, side);
        else if (k == "timingtower") timingtower(f, side);
        else if (k == "serviceroad") serviceroad(f, side);
        else if (k == "parking") parking(f, side);
        else if (k == "trucks" || k == "tents" || k == "containers" || k == "cones" || k == "flags") yard(f, side);
        else if (k == "crane") crane(f, side);
        else if (k == "brakeboards") brakeboards(f, side);
        else if (k == "paint") paint(f, side);
        else if (k == "banking") banking(f, side);
        else if (k == "paddock") paddock(f, side);
        else if (weathered && k == "building") hall(f, side);
        else if (weathered && k == "village") village(f, side);
        else if (weathered && k == "offices") offices(f, side);
        else if (venue_a::isKind(k)) extras(f, side);
    }
}

// The track's name as a file name: lower case, runs of anything else than letters and digits as one '_'.
std::string slugOf(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (c < 128 && std::isalnum(c)) out += (char)std::tolower(c);
        else if (!out.empty() && out.back() != '_') out += '_';
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

}  // namespace

// ---------------------------------------------------------------- the feature lines

// kerbs COLOUR COLOUR [COLOUR...] | runoff COLOUR [COLOUR] | grass DRY FARMLAND LONG | turf R G B
bool TrackScene::parseStyle(const std::string& line) {
    std::istringstream ss(line);
    std::string key, tok;
    ss >> key;
    if (key == "kerbs" || key == "runoff") {
        std::vector<Vector3> tints;
        std::vector<int> cols;
        while (ss >> tok) {
            int k = 0;
            while (k < kNumColours && tok != kColours[k].name) ++k;
            if (k == kNumColours) return false;
            // (kerb paint is fresher and brighter than the paint on the ground)
            const Col c = kColours[k].c;
            tints.push_back(tok == "red" ? Vector3{0.95f, 0.08f, 0.06f} : tok == "white" ? Vector3{1.1f, 1.1f, 1.1f} : tok == "blue" ? Vector3{0.05f, 0.17f, 0.66f}
                            : tok == "green" ? Vector3{0.05f, 0.38f, 0.13f} : Vector3{c.r * 1.55f, c.g * 1.55f, c.b * 1.55f});
            cols.push_back(k);
        }
        if (key == "kerbs" ? cols.size() < 2 : cols.empty()) return false;
        if (key == "kerbs") style_.kerbs = tints;
        else style_.runoff = cols;
        return true;
    }
    if (key == "buildings") {
        int n = 0;
        if (!(ss >> n) || (n != 1 && n != 2)) return false;
        style_.buildings = n;
        if (int look = 0; ss >> look) style_.pits = std::clamp(look, 0, kNumPits - 1);
        return true;
    }
    std::vector<float> v;
    float x;
    while (ss >> x) v.push_back(x);
    if (v.size() != 3 || !std::all_of(v.begin(), v.end(), [](float q) { return std::isfinite(q); })) return false;
    if (key == "grass") style_.grass = v;
    else if (key == "turf") style_.turf = v;
    else return false;
    return true;
}

void TrackScene::loadVenue(const std::string& assetsDir) {
    const rr::Track& tr = *tr_;
    features_ = tr.features();
    treeLines_.clear();
    style_ = {};
    const std::string path = assetsDir + "/venues/" + slugOf(tr.name()) + ".venue";
    bool defaults = true;
    if (FileExists(path.c_str())) {
        char* text = LoadFileText(path.c_str());
        std::istringstream in(text ? text : "");
        UnloadFileText(text);
        std::string line;
        for (int no = 1; std::getline(in, line); ++no) {
            const auto warn = [&](const std::string& what) { std::fprintf(stderr, "%s:%d: %s (line ignored)\n", path.c_str(), no, what.c_str()); };
            const size_t hash = line.find('#');
            if (hash != std::string::npos) line.resize(hash);
            std::istringstream ss(line);
            std::string key, side, tok;
            if (!(ss >> key)) continue;
            if (key == "trees") {  // which species stand where: read by buildTrees()
                std::getline(ss, tok);
                treeLines_.push_back(tok);
                continue;
            }
            if (key == "style") {
                std::getline(ss, tok);
                if (!parseStyle(tok)) warn("expected 'style kerbs|runoff COLOURS' or 'style grass|turf N N N' or 'style buildings 1|2'");
                continue;
            }
            Feature f{};
            if (key != "feature" || !(ss >> f.kind >> side >> f.s0 >> f.s1) || (side != "left" && side != "right" && side != "both")) {
                warn("expected 'feature KIND left|right|both S0 S1 [arguments]'");
                continue;
            }
            if (!std::isfinite(f.s0) || !std::isfinite(f.s1) || std::fabs(f.s0) > 1e6f || std::fabs(f.s1) > 1e6f) { warn("bad distance"); continue; }
            if (std::find_if(std::begin(kKinds), std::end(kKinds), [&](const char* k) { return f.kind == k; }) == std::end(kKinds) && !venue_a::isKind(f.kind)) {
                warn("unknown kind '" + f.kind + "'");
                continue;
            }
            f.side = side == "left" ? 1 : side == "right" ? -1 : 0;
            bool ok = true;
            while (ok && ss >> tok) {
                char* end = nullptr;
                float v = std::strtof(tok.c_str(), &end);
                if (!end || *end || !std::isfinite(v)) {  // a brand, a colour or "mixed"
                    ok = false;
                    for (int k = 0; k < kNumBrands; ++k)
                        if (tok == kBrands[k]) v = (float)k, ok = true;
                    for (int k = 0; k < kNumColours; ++k)
                        if (tok == kColours[k].name) v = (float)k, ok = true;
                    if (tok == "mixed") v = -1, ok = true;
                }
                f.args.push_back(v);
            }
            if (!ok) { warn("'" + tok + "' is neither a number, a brand nor a colour"); continue; }
            if (f.kind == "nodefaults") defaults = false;
            else features_.push_back(f);
        }
    }
    // "style runoff": painted bands behind the kerbs on the outside of the corners, from the apex to where cars stop
    // running wide, unless a "paint" line has seen to the spot
    if (!style_.runoff.empty()) {
        const std::vector<Feature> own = features_;
        const float lap = tr.length();
        for (const RRTurn& t : tr.turns()) {
            const int out = -t.direction;
            const float a = t.apex_s, b = t.end_s + 45.0f;
            if (t.angle < 0.42f || (tr.hasPit() && out == tr.pit().side && (tr.inPitArea(a) || tr.inPitArea(b)))) continue;
            if (std::any_of(own.begin(), own.end(), [&](const Feature& f) {
                    return f.kind == "paint" && (f.side == 0 || f.side == out) && (tr.inSpan(a, f.s0, f.s1) || tr.inSpan(b, f.s0, f.s1) || tr.inSpan(f.s0, a, b));
                })) continue;
            float at = 1.3f;
            for (int c : style_.runoff) {
                features_.push_back({"paint", out, std::fmod(a, lap), std::fmod(b, lap), {at, at + 1.7f, (float)c}});
                at += 1.7f;
            }
        }
    }
    if (!defaults) return;
    // What every track gets when nobody has asked for anything of the kind: a stand and a gantry at the line, a
    // paddock, marshals at the corners, tyre walls at the slow ones.
    const float L = tr.length();
    auto has = [&](const char* kind) { return std::any_of(features_.begin(), features_.end(), [&](const Feature& f) { return f.kind == kind; }); };
    auto near = [&](const char* kind, float s, int side) {
        return std::any_of(features_.begin(), features_.end(), [&](const Feature& f) {
            return f.kind == kind && (f.side == 0 || f.side == side) && (tr.inSpan(s, f.s0 - 30, f.s1 + 30) || f.s1 - f.s0 >= L - 1);
        });
    };
    const bool stands = has("grandstand"), walls = has("tyrewall") || has("tecpro"), posts = has("marshal");
    if (tr.hasPit()) {
        const RRPitInfo& p = tr.pit();
        const int os = -p.side;
        if (!stands || !near("grandstand", p.lane_start_s + 110, os)) features_.push_back({"grandstand", os, p.lane_start_s + 40, p.lane_start_s + 190, {16, 2.5f, 1}});
        if (!has("gantry")) features_.push_back({"gantry", 0, 0, 0, {6}});
        if (!has("paddock")) features_.push_back({"paddock", p.side, p.lane_start_s + 10, p.lane_end_s - 10, {}});
        if (!near("fence", 0, os)) features_.push_back({"fence", os, p.entry_s, p.exit_s, {4}});
    }
    for (const RRTurn& t : tr.turns()) {
        const int out = -t.direction;
        if (!posts) features_.push_back({"marshal", out, t.apex_s - 1, t.apex_s + 1, {60}});
        if (!walls && t.min_radius < 45.0f) features_.push_back({"tyrewall", out, t.apex_s - 25, t.apex_s + 45, {2}});
    }
}

const Feature* TrackScene::featureAt(const char* kind, float s, int side) const {
    for (const Feature& f : features_)
        if (f.kind == kind && (f.side == 0 || f.side == side) && (tr_->inSpan(s, f.s0, f.s1) || f.s1 - f.s0 >= tr_->length() - 1.0f)) return &f;
    return nullptr;
}

float TrackScene::forestBias(float s, int side) const {
    float v = -1.0f;
    for (const Feature& f : features_) {
        if (f.kind != "forest" && f.kind != "clearing") continue;
        if ((f.side != 0 && f.side != side) || (!tr_->inSpan(s, f.s0, f.s1) && f.s1 - f.s0 < tr_->length() - 1.0f)) continue;
        v = f.kind == "clearing" ? 0.0f : (f.args.empty() ? 1.0f : f.args[0]);
    }
    return v;
}

void TrackScene::forestStyle(float s, int side, float* setback, float* park) const {
    *setback = -1.0f;
    *park = 0.0f;
    for (const Feature& f : features_) {
        if (f.kind != "forest" && f.kind != "clearing") continue;
        if ((f.side != 0 && f.side != side) || (!tr_->inSpan(s, f.s0, f.s1) && f.s1 - f.s0 < tr_->length() - 1.0f)) continue;
        *setback = f.kind == "forest" && f.args.size() > 1 ? f.args[1] : -1.0f;
        *park = f.kind == "forest" && f.args.size() > 2 ? std::clamp(f.args[2], 0.0f, 1.0f) : 0.0f;
    }
}

bool TrackScene::featureFootprint(const Feature& f, float* from, float* to) {
    auto arg = [&](size_t i, float d) { return i < f.args.size() ? f.args[i] : d; };
    auto band = [&](float a, float b) { *from = a; *to = b; return true; };
    if (f.kind == "grandstand") return band(arg(1, 6) - 2.0f, arg(1, 6) + 1.3f + std::clamp(arg(0, 8), 3.0f, 40.0f) * 0.82f + 2.0f);
    if (f.kind == "building") return band(arg(1, 14) - 2.0f, arg(1, 14) + arg(2, 16) + 2.0f);
    if (f.kind == "crowd") return band(arg(0, 6) - 1.0f, std::max(arg(0, 6) + 1, arg(1, 16)) + 1.0f);
    if (f.kind == "serviceroad") return band(arg(0, 7) - 1.0f, arg(0, 7) + arg(1, 4.2f) + 1.0f);
    if (f.kind == "parking") return band(arg(0, 30) - 4.0f, arg(0, 30) + std::ceil(arg(1, 2) / 2.0f) * 16.0f);
    if (f.kind == "banking") return band(arg(0, 60) - 5.0f, arg(0, 60) + 19.0f);
    if (f.kind == "trucks" || f.kind == "tents" || f.kind == "containers") return band(arg(0, 12) - 4.0f, arg(0, 12) + 4.0f);
    if (f.kind == "marshal") return band(0.0f, 4.0f);
    if (f.kind == "screen") return band(arg(0, 14) - 12.0f, arg(0, 14) + 5.0f);
    if (f.kind == "tvtower") return band(arg(0, 3.5f) - 3.0f, arg(0, 3.5f) + 3.0f);
    if (f.kind == "bridge" || f.kind == "gantry") return band(0.0f, 7.0f);
    if (f.kind == "timingtower") return band(arg(0, 6) - 4.0f, arg(0, 6) + 4.0f);
    if (f.kind == "village" || f.kind == "offices") return band(arg(0, 60) - 4.0f, arg(0, 60) + arg(1, 50) + 16.0f);
    if (f.kind == "vines" || f.kind == "palms") return band(arg(0, 16) - 3.0f, arg(0, 16) + arg(1, 30) + 3.0f);
    if (f.kind == "floodlight") return band(arg(0, 26) - 3.0f, arg(0, 26) + 3.0f);
    return venue_a::footprint(f, from, to);
}

bool TrackScene::builtUpon(float s, int side, float beyond, bool skipRepeated) const {
    for (const Feature& f : features_) {
        float from = 0, to = 0;
        // (camera towers and marshal posts strung out over a long stretch: small, and mostly not here)
        if (skipRepeated && (f.kind == "tvtower" || f.kind == "marshal") && (f.s1 - f.s0 > 100.0f || f.s1 < f.s0)) continue;
        if ((f.side != 0 && f.side != side) || !featureFootprint(f, &from, &to) || beyond < from || beyond > to) continue;
        const float pad = f.kind == "screen" || f.kind == "bridge" ? 12.0f : 4.0f;
        if (tr_->inSpan(s, f.s0 - pad, f.s1 + pad) || f.s1 - f.s0 >= tr_->length() - 2.0f * pad) return true;
    }
    return false;
}

bool TrackScene::clearOf(Vec2 p, float margin) const {
    const rr::Track& tr = *tr_;
    float dist = 0;
    const int i = nearest(p, 160.0f, &dist);
    if (i < 0) return true;
    const rr::TrackLoc loc = tr.locate(p, i, 4);
    const int side = loc.lateral > 0 ? 1 : -1;
    const float al = std::fabs(loc.lateral);
    if (al < tr.barrierOffset(loc.s, side, loc.halfWidth) + margin) return false;
    // nor in the pit building
    return !(tr.hasPit() && side == tr.pit().side && garagesAt(loc.s) && al < loc.halfWidth + rr::Track::kPitBarrier + 15.0f);
}

// ---------------------------------------------------------------- build

// The advertising boards are pictures anyone can replace: assets/branding/<slug>/NAME.png for one circuit, else
// assets/branding/NAME.png, is put over that board of the atlas (whose own picture shows when there is no
// file). A picture of another shape is fitted whole, on its own top left pixel's colour.
static void rebrand(Image& atlas, const std::string& region, Rectangle r, const std::string& dir, const std::string& slug) {
    const std::string board = region == "ad_banca_n" ? "aurelia_n" : region.substr(3);  // (as venue files call it)
    std::string file = dir + slug + "/" + board + ".png";
    if (!FileExists(file.c_str())) file = dir + board + ".png";
    if (!FileExists(file.c_str())) return;
    Image im = LoadImage(file.c_str());
    if (!im.data) return;
    ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    Color bg = GetImageColor(im, 0, 0);
    if (bg.a < 255) bg = WHITE;
    const float k = std::min(r.width / im.width, r.height / im.height);
    int w = std::max(1, (int)std::lround(im.width * k)), h = std::max(1, (int)std::lround(im.height * k));
    if (w > r.width * 0.98f) w = (int)r.width;  // (nearly the right shape: fill the board)
    if (h > r.height * 0.98f) h = (int)r.height;
    // halving first keeps large pictures smooth
    while (im.width > 2 * w && im.height > 2 * h) ImageResize(&im, im.width / 2, im.height / 2);
    ImageResize(&im, w, h);
    const int gutter = 8;  // the space between the atlas's pictures: mipmaps must not mix in the neighbours
    ImageDrawRectangle(&atlas, (int)r.x - gutter, (int)r.y - gutter, (int)r.width + 2 * gutter, (int)r.height + 2 * gutter, bg);
    ImageDraw(&atlas, im, {0, 0, (float)w, (float)h}, {r.x + (int)((r.width - w) / 2), r.y + (int)((r.height - h) / 2), (float)w, (float)h}, WHITE);
    UnloadImage(im);
}

void TrackScene::buildVenue(const std::string& assetsDir) {
    const rr::Track& tr = *tr_;
    const std::string dir = assetsDir + "/venues/kit/";
    // the atlas and where things are in it
    Atlas atlas;
    char* text = FileExists((dir + "atlas.txt").c_str()) ? LoadFileText((dir + "atlas.txt").c_str()) : nullptr;
    Image pic = FileExists((dir + "atlas.png").c_str()) ? LoadImage((dir + "atlas.png").c_str()) : Image{};
    Texture2D ft = FileExists((dir + "fence.png").c_str()) ? LoadTexture((dir + "fence.png").c_str()) : Texture2D{};
    if (!text || !pic.data || !ft.id) {
        std::fprintf(stderr, "venue: %s is incomplete, nothing built beside the track\n", dir.c_str());
        UnloadFileText(text);
        if (pic.data) UnloadImage(pic);
        if (ft.id) UnloadTexture(ft);
        return;
    }
    {
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            char name[64];
            float x, y, w, h;
            if (line[0] != '#' && std::sscanf(line.c_str(), "%63s %f %f %f %f", name, &x, &y, &w, &h) == 5) {
                atlas[name] = {x / pic.width, y / pic.height, w / pic.width, h / pic.height};
                if (std::strncmp(name, "ad_", 3) == 0) rebrand(pic, name, {x, y, w, h}, assetsDir + "/branding/", slugOf(tr.name()));
            }
        }
        UnloadFileText(text);
    }
    Texture2D at = LoadTextureFromImage(pic);
    UnloadImage(pic);
    for (Texture2D* t : {&at, &ft}) {
        GenTextureMipmaps(t);
        SetTextureFilter(*t, TEXTURE_FILTER_TRILINEAR);
        SetTextureFilter(*t, gfx::aniso(TEXTURE_FILTER_ANISOTROPIC_8X));  // boards are mostly seen along the straight
    }
    SetTextureWrap(at, TEXTURE_WRAP_CLAMP);
    SetTextureWrap(ft, TEXTURE_WRAP_REPEAT);
    venueAtlas_ = gfx::flatTextureSet(at, 0.62f);
    venueFence_ = gfx::flatTextureSet(ft, 0.55f);

    Kit kit(tr, atlas, [this](Vec2 p) { return groundHeight(p.x, -p.y); }, [this](Vec2 p, float m) { return clearOf(p, m); });
    kit.built = [this](Vector3 p) {
        const Vec2 q{p.x, -p.z};
        const int i = nearest(q, 160.0f, nullptr);
        if (i < 0) return false;
        const rr::TrackLoc loc = tr_->locate(q, i, 4);
        const int side = loc.lateral > 0 ? 1 : -1;
        const float beyond = std::fabs(loc.lateral) - tr_->barrierOffset(loc.s, side, loc.halfWidth);
        if (builtUpon(loc.s, side, beyond)) return true;
        float back = -1, park = 0;
        forestStyle(loc.s, side, &back, &park);
        return forestBias(loc.s, side) > 0.3f && beyond > std::max(back, 3.0f) + 1.0f;
    };
    if (style_.buildings == 2) {
        const std::string m = assetsDir + "/materials/";
        std::string err;
        kit.weathered = gfx::loadTextureSets({{m + "wall_brick", &wallBrick_}, {m + "wall_plaster", &wallPlaster_}, {m + "wall_clad", &wallClad_}, {m + "wall_stone", &wallStone_}, {m + "wall_ribbed", &wallRibbed_}, {m + "roof_tiles", &roofTiles_}}, &err);
        if (!kit.weathered) std::fprintf(stderr, "venue: %s, the plain buildings instead\n", err.c_str());
    }
    kit.pits = style_.pits;
    if (tr.hasPit()) kit.pitBuilding(tr.pit().lane_start_s + 10.0f, tr.pit().lane_end_s - 10.0f);
    for (const Feature& f : features_) kit.build(f, features_);
    lampHeads_ = kit.lampHeads;
    lightStrips_ = kit.strips;

    // RR_VENUE_STATS=1: the cost of each part, and anything low that stands inside a barrier (there should be nothing)
    const bool stats = std::getenv("RR_VENUE_STATS") != nullptr;
    long inside = 0;
    auto check = [&](const Mesh& m) {
        for (int k = 0; k < m.vertexCount; ++k) {
            const float* v = m.vertices + k * 3;
            const Vec2 q{v[0], -v[2]};
            float dist = 0;
            const int i = nearest(q, 60.0f, &dist);
            if (i < 0 || v[1] > tr.at(i).z + 4.0f || clearOf(q, -0.15f)) continue;
            const rr::TrackLoc loc = tr.locate(q, i, 4);
            const int side = loc.lateral > 0 ? 1 : -1;
            if (tr.hasPit() && side == tr.pit().side && (garagesAt(loc.s) || tr.inPitLane(loc.s))) continue;  // the pits' own
            if (inside++ % 100 == 0) std::printf("  inside the barrier: s %.0f lateral %.1f height %.1f\n", loc.s, loc.lateral, v[1] - tr.at(i).z);
        }
    };
    int meshes = 0;
    long tris = 0;
    auto part = [&](gfx::MeshBuilder Cell::*which, const gfx::Material& mat, bool shadows, bool late, float maxDist = 0) {
        long mine = 0;
        Part p;
        p.kind = kind_;
        p.mat = mat;
        p.shadows = shadows;
        p.late = late;
        p.maxDist = maxDist;
        for (auto& [key, cell] : kit.cells)
            for (Mesh& m : (cell.*which).build()) {
                tris += m.triangleCount;
                mine += m.triangleCount;
                if (stats && which != &Cell::paint) check(m);
                ++meshes;
                p.meshes.push_back(m);
            }
        if (stats) std::printf("  %zu meshes, %ld triangles\n", p.meshes.size(), mine);
        if (!p.meshes.empty()) parts_.push_back(std::move(p));
    };
    gfx::Material solid;  // everything painted, cast or welded: the concrete's grain over the vertex colour
    solid.layer[0] = &concrete_;
    solid.scale[0] = 5.0f;
    solid.tint = {1.62f, 1.60f, 2.02f};  // the texture's mean colour taken out
    solid.vertexTint = true;
    solid.normalStrength = 0.4f;
    solid.roughness = 0.85f;
    solid.doubleSided = true;
    kind_ = gfx::Lab::STRUCTURES;
    part(&Cell::solid, solid, true, false);
    kind_ = gfx::Lab::PROPS;
    part(&Cell::thin, solid, true, false, 420.0f);
    gfx::Material turf = solid;  // no sheen at grazing angles, which turns sand white against the sun
    turf.roughness = 1.6f;
    turf.normalStrength = 0.0f;
    turf.doubleSided = false;
    kind_ = gfx::Lab::GROUND;
    part(&Cell::turf, turf, true, false);
    gfx::Material sign;
    sign.layer[0] = &venueAtlas_;
    sign.scale[0] = 1.0f;
    sign.vertexTint = true;
    sign.alphaCut = 0.5f;
    sign.normalStrength = 0.0f;
    sign.doubleSided = true;
    // with the lamps on (night presets) boards are lit, and screens, garages and office windows shine
    sign.glow = 0.42f;
    const char* const lit[3] = {"screen", "garage", "office"};
    const float gain[3] = {2.2f, 1.3f, 1.1f};
    for (int k = 0; k < 3; ++k)
        if (const auto it = atlas.find(lit[k]); it != atlas.end()) {
            const Region& r = it->second;
            sign.glowRect[k] = {r.x, r.y, r.x + r.w, r.y + r.h};
            (&sign.glowGain.x)[k] = gain[k];
        }
    kind_ = gfx::Lab::SIGNS;
    part(&Cell::sign, sign, false, false);
    sign.glow = 0.0f;
    kind_ = gfx::Lab::CROWD;
    part(&Cell::crowd, sign, false, false, 260.0f);
    gfx::Material glass;
    glass.layer[0] = &metal_;
    glass.scale[0] = 6.0f;
    glass.tint = {0.10f, 0.13f, 0.15f};
    glass.roughness = 0.10f;
    glass.normalStrength = 0.0f;
    glass.metalness = 0.6f;
    glass.doubleSided = true;
    kind_ = gfx::Lab::GLASS;
    part(&Cell::glass, glass, true, false);
    kind_ = gfx::Lab::BUILDINGS;
    if (kit.weathered) {
        // the tints take out the textures' mean colours (printed by tools/import_buildings.py)
        const auto wallMaterial = [&](const gfx::TextureSet& set, float metres, Vector3 tint, float bumps, float rough, float weathering) {
            gfx::Material m;
            m.layer[0] = &set;
            m.scale[0] = metres;
            m.tint = tint;
            m.vertexTint = true;
            m.normalStrength = bumps;
            m.roughness = rough;
            m.weathering = weathering;
            m.doubleSided = true;
            return m;
        };
        part(&Cell::brick, wallMaterial(wallBrick_, 2.9f, {2.33f, 5.43f, 11.02f}, 0.8f, 1.1f, 0.85f), true, false);
        part(&Cell::plaster, wallMaterial(wallPlaster_, 3.7f, {2.41f, 2.68f, 2.79f}, 0.7f, 1.1f, 0.72f), true, false);
        part(&Cell::stone, wallMaterial(wallStone_, 3.4f, {3.76f, 4.59f, 7.23f}, 1.0f, 1.1f, 0.8f), true, false);
        part(&Cell::ribbed, wallMaterial(wallRibbed_, 3.0f, {10.16f, 10.35f, 12.36f}, 1.0f, 0.8f, 1.0f), true, false);
        part(&Cell::tiles, wallMaterial(roofTiles_, 4.6f, {3.27f, 12.20f, 45.75f}, 1.0f, 1.0f, 0.9f), true, false);
        part(&Cell::clad, wallMaterial(wallClad_, 3.9f, {2.35f, 2.54f, 3.00f}, 1.0f, 0.9f, 0.9f), true, false);
        part(&Cell::panel, wallMaterial(wallPlaster_, 5.3f, {2.41f, 2.68f, 2.79f}, 0.25f, 0.75f, 0.45f), true, false);
        gfx::Material pane;
        pane.layer[0] = &metal_;
        pane.scale[0] = 6.0f;
        pane.vertexTint = true;
        pane.tint = {1.6f, 1.6f, 1.6f};
        pane.roughness = 0.12f;
        pane.normalStrength = 0.0f;
        pane.metalness = 0.75f;
        pane.doubleSided = true;
        part(&Cell::pane, pane, false, false);
        pane.glow = 2.6f;
        part(&Cell::lit, pane, false, false);
    }
    gfx::Material paint;  // on the ground: blended, opacity in the vertex alpha
    paint.layer[0] = &asphaltWorn_;
    paint.scale[0] = 4.0f;
    paint.tint = {20.15f, 20.14f, 21.66f};  // (the mean colour taken out, as above)
    paint.vertexTint = true;
    paint.decal = true;
    paint.depthBias = 6.0f;
    paint.doubleSided = true;
    paint.normalStrength = 0.4f;
    kind_ = gfx::Lab::MARKS;
    part(&Cell::paint, paint, false, true);
    gfx::Material mesh;
    mesh.layer[0] = &venueFence_;
    mesh.scale[0] = 1.0f;
    mesh.tint = {0.5f, 0.51f, 0.53f};
    mesh.decal = true;
    mesh.doubleSided = true;
    mesh.normalStrength = 0.0f;
    const size_t fences = parts_.size();
    kind_ = gfx::Lab::BARRIERS;
    part(&Cell::fence, mesh, false, true, 600.0f);
    if (parts_.size() > fences) parts_.back().cutout = true;
    buildVenueB();
    std::printf("venue: %d features, %d meshes, %ld k triangles\n", (int)features_.size(), meshes, tris / 1000);
    if (stats) std::printf("venue: %ld vertices inside a barrier\n", inside);
}
