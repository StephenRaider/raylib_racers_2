// See venue_a.hpp. The arguments of each kind are listed beside it; setback is metres beyond the barrier.
#include "venue_a.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "raymath.h"

using gfx::Vertex;
using rr::Vec2;
using Feature = rr::Track::Feature;

namespace venue_a {
namespace {

struct Col { float r, g, b; };  // linear albedo
Col mul(Col c, float k) { return {c.r * k, c.g * k, c.b * k}; }
Col mix(Col a, Col b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

uint32_t hash3(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float rnd(int x, int y, int seed) { return (hash3(x, y, seed) & 0xffffff) / 16777215.0f; }
float arg(const Feature& f, size_t i, float d) { return i < f.args.size() ? f.args[i] : d; }

Vertex vtx(Vector3 p, Vector3 n, Vector2 uv, Col c, float ao) {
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

// A triangle facing `out`.
void tri(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 out, Col col, float aoA = 1, float aoC = 1) {
    Vector3 n = Vector3Normalize(Vector3CrossProduct(b - a, c - a));
    if (Vector3DotProduct(n, out) < 0) {
        std::swap(a, b);
        n = n * -1.0f;
    }
    mb.reserve(3);
    const int i = mb.add(vtx(a, n, {a.x * 0.3f, a.z * 0.3f}, col, aoA));
    mb.add(vtx(b, n, {b.x * 0.3f, b.z * 0.3f}, col, aoA));
    mb.add(vtx(c, n, {c.x * 0.3f, c.z * 0.3f}, col, aoC));
    mb.tri(i, i + 1, i + 2);
}
// A flat quad (corners in order round it) facing `out`; aoA for the a-b edge, aoC for the c-d edge.
void face(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 out, Col col, float aoA = 1, float aoC = 1) {
    Vector3 n = Vector3CrossProduct(b - a, c - a);
    if (Vector3LengthSqr(n) < 1e-10f) n = Vector3CrossProduct(c - a, d - a);
    n = Vector3Normalize(n);
    const bool flip = Vector3DotProduct(n, out) < 0;
    if (flip) n = n * -1.0f;
    const float u = Vector3Distance(a, b), v = Vector3Distance(a, d);
    mb.reserve(4);
    const int i = mb.add(vtx(a, n, {0, 0}, col, aoA));
    mb.add(vtx(b, n, {u, 0}, col, aoA));
    mb.add(vtx(c, n, {u, v}, col, aoC));
    mb.add(vtx(d, n, {0, v}, col, aoC));
    if (flip) { mb.tri(i, i + 2, i + 1); mb.tri(i, i + 3, i + 2); }
    else { mb.tri(i, i + 1, i + 2); mb.tri(i, i + 2, i + 3); }
}

// An object's own axes: x along the track, y up, z away from it.
struct Frame {
    Vector3 o, x, z;
    Vector3 at(float px, float py, float pz) const { return o + x * px + Vector3{0, py, 0} + z * pz; }
    Frame turned(float a) const {
        const float c = std::cos(a), s = std::sin(a);
        return {o, x * c + z * s, z * c - x * s};
    }
};

void box(gfx::MeshBuilder& mb, const Frame& f, float x0, float x1, float y0, float y1, float z0, float z1, Col c, float ao = 0.75f) {
    face(mb, f.at(x0, y0, z0), f.at(x1, y0, z0), f.at(x1, y1, z0), f.at(x0, y1, z0), f.z * -1.0f, c, ao, 1);
    face(mb, f.at(x0, y0, z1), f.at(x1, y0, z1), f.at(x1, y1, z1), f.at(x0, y1, z1), f.z, c, ao, 1);
    face(mb, f.at(x0, y0, z0), f.at(x0, y0, z1), f.at(x0, y1, z1), f.at(x0, y1, z0), f.x * -1.0f, c, ao, 1);
    face(mb, f.at(x1, y0, z0), f.at(x1, y0, z1), f.at(x1, y1, z1), f.at(x1, y1, z0), f.x, c, ao, 1);
    face(mb, f.at(x0, y1, z0), f.at(x1, y1, z0), f.at(x1, y1, z1), f.at(x0, y1, z1), {0, 1, 0}, c);
}
// A square tube between two points.
void beam(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, float w, Col col) {
    const Vector3 d = Vector3Normalize(b - a);
    const Vector3 s = Vector3Normalize(Vector3CrossProduct(d, std::fabs(d.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0})) * (w * 0.5f);
    const Vector3 t = Vector3Normalize(Vector3CrossProduct(d, s)) * (w * 0.5f);
    const Vector3 o[4] = {s + t, t - s, s * -1.0f - t, s - t};
    for (int k = 0; k < 4; ++k) {
        const Vector3 p = o[k], q = o[(k + 1) % 4];
        face(mb, a + p, a + q, b + q, b + p, p + q, col);
    }
}

struct Builder {
    const Ctx& ctx;
    const Feature& f;
    int side;
    float L, len;

    float wrapS(float s) const { s = std::fmod(s, L); return s < 0 ? s + L : s; }
    float barrier(float s) const { return ctx.track.barrierOffset(s, side, ctx.track.at(ctx.track.indexAt(s)).halfWidth); }
    float ground(Vector3 p) const { return ctx.ground({p.x, -p.z}); }
    bool clear(Vector3 p, float margin) const { return ctx.clear({p.x, -p.z}, margin) && !inPaddock({p.x, -p.z}); }
    // the slab behind the garages, with its lorries and motorhomes (another stretch of a folded lap can reach it)
    bool inPaddock(Vec2 q) const {
        const rr::Track& tr = ctx.track;
        if (!tr.hasPit()) return false;
        const float s0 = tr.pit().lane_start_s, span = std::fmod(tr.pit().lane_end_s - s0 + L, L);
        for (float d = 0; d <= span; d += 8.0f) {
            const float s = s0 + d;
            const Vec2 c = tr.pointAt(s, tr.pit().side * (tr.at(tr.indexAt(s)).halfWidth + rr::Track::kPitBarrier + 24.0f));
            if ((q.x - c.x) * (q.x - c.x) + (q.y - c.y) * (q.y - c.y) < 22.0f * 22.0f) return true;
        }
        return false;
    }
    bool pit(float s) const { return ctx.track.hasPit() && side == ctx.track.pit().side && ctx.track.inPitArea(wrapS(s)); }
    // the frame on the ground at s, `beyond` metres past the barrier
    Frame frame(float s, float beyond) const {
        const float lat = side * (barrier(s) + beyond);
        const Vec2 p = ctx.track.pointAt(s, lat), d = ctx.track.dirAt(s);
        const Vector3 x = {d.x, 0, -d.y}, n = {-d.y, 0, -d.x};
        return {{p.x, ctx.ground(p), -p.y}, x, n * (float)side};
    }
    // Whether x0..x1 by z0..z1 round the frame is clear of every stretch of track; then sets it on the lowest ground.
    bool settle(Frame& fr, float x0, float x1, float z0, float z1, float margin) const {
        float lo = 1e9f;
        const int nx = std::max(1, (int)std::ceil((x1 - x0) / 6.0f)), nz = std::max(1, (int)std::ceil((z1 - z0) / 6.0f));
        for (int i = 0; i <= nx; ++i)
            for (int k = 0; k <= nz; ++k) {
                const Vector3 p = fr.at(x0 + (x1 - x0) * i / nx, 0, z0 + (z1 - z0) * k / nz);
                if (!clear(p, margin)) return false;
                lo = std::min(lo, ground(p));
            }
        fr.o.y = lo;
        return true;
    }

    // ---------------- dunes SIDE s0 s1 setback height people
    // A chain of sand hills, marram grass in tufts on them, spectators sitting on the side that looks at the road.
    void dunes() {
        const float setback = arg(f, 0, 8), H = arg(f, 1, 5), people = arg(f, 2, 0.3f);
        const Col sand{0.205f, 0.14f, 0.062f}, marram{0.07f, 0.09f, 0.03f}, straw{0.18f, 0.145f, 0.052f}, scrub{0.04f, 0.06f, 0.02f};
        int k = 0;
        for (float d = 6.0f; d < len; ++k) {
            const int seed = (int)wrapS(f.s0 + d) * 7 + side * 3 + (int)setback;
            const float h = H * (0.55f + 0.75f * rnd(seed, 1, 5)), rz = h * (1.9f + 0.6f * rnd(seed, 2, 5)), rx = rz * (1.0f + 0.7f * rnd(seed, 3, 5));
            const float s = f.s0 + d + rx * 0.5f;
            d += rx * 1.25f;
            if (pit(s)) continue;
            const float back = setback + rz + 5.0f * rnd(seed, 4, 5);
            Frame fr = frame(s, back).turned(0.5f * (rnd(seed, 6, 5) - 0.5f));
            const int NA = 18, NR = 5;
            Vector3 p[NR + 1][NA];
            bool ok = true;
            auto place = [&](float r, float a) {
                const float wob = 0.82f + 0.36f * rnd((int)(a * 3.1f), seed, 9);
                const Vector3 q = fr.at(std::cos(a) * rx * r * wob, 0, std::sin(a) * rz * r * wob);
                // a crest off centre, with the steeper face away from the road
                const float e = std::max(0.0f, 1.0f - r * r);
                const float rip = 1.0f + 0.22f * std::sin(a * 3.0f + seed) * r + 0.20f * (rnd((int)(a * 7), (int)(r * 5), seed) - 0.5f);
                return Vector3{q.x, ground(q) - 0.25f + h * std::pow(e, 1.35f) * rip, q.z};
            };
            for (int i = 0; i <= NR && ok; ++i)
                for (int j = 0; j < NA; ++j) {
                    p[i][j] = place((float)i / NR, 2 * PI * j / NA);
                    if (i == NR && !clear(p[i][j], 0.8f)) { ok = false; break; }
                }
            if (!ok) continue;
            gfx::MeshBuilder& mb = *ctx.at(s).turf;
            auto colour = [&](int i, int j) {
                const float n = rnd(i * 3 + 1, j % NA, seed + 11), edge = (float)i / NR;
                Col c = n < 0.48f ? mix(sand, marram, 0.45f + n) : mix(sand, straw, (n - 0.48f) * 0.8f);
                if (edge > 0.75f) c = mix(c, scrub, (edge - 0.75f) * 2.2f * n);
                return mul(c, 0.88f + 0.24f * rnd(i, j % NA, seed + 12));
            };
            // smooth shaded: a normal at every point from its neighbours
            auto normal = [&](int i, int j) {
                if (i == 0) return Vector3{0, 1, 0};
                const Vector3 da = p[i][(j + 1) % NA] - p[i][(j + NA - 1) % NA], dr = p[std::min(i + 1, NR)][j] - p[i - 1][j];
                Vector3 n = Vector3Normalize(Vector3CrossProduct(da, dr));
                if (n.y < 0) n = n * -1.0f;
                return n;
            };
            mb.reserve((NR + 1) * NA);
            int first = -1;
            for (int i = 0; i <= NR; ++i)
                for (int j = 0; j < NA; ++j) {
                    const int id = mb.add(vtx(p[i][j], normal(i, j), {p[i][j].x * 0.25f, p[i][j].z * 0.25f}, colour(i, j), i == NR ? 0.75f : 1.0f));
                    if (first < 0) first = id;
                }
            const bool ccw = Vector3CrossProduct(p[2][0] - p[1][0], p[1][1] - p[1][0]).y > 0;
            for (int i = 0; i < NR; ++i)
                for (int j = 0; j < NA; ++j) {
                    const int a = first + i * NA + j, b = first + i * NA + (j + 1) % NA, c = a + NA, e = b + NA;
                    if (ccw) { mb.tri(a, c, b); mb.tri(b, c, e); }
                    else { mb.tri(a, b, c); mb.tri(b, e, c); }
                }
            // marram tufts: a fan of blades
            gfx::MeshBuilder& th = *ctx.at(s).thin;
            const int tufts = (int)(rx * rz * 0.45f);
            for (int t = 0; t < tufts; ++t) {
                const float r = std::sqrt(rnd(seed, t, 21)) * 1.03f, a = 2 * PI * rnd(seed, t, 22);
                Vector3 q = place(std::min(r, 1.0f), a);
                q.y -= 0.08f;
                const Col c = mul(mix(marram, straw, rnd(seed, t, 23)), 0.8f + 0.5f * rnd(seed, t, 24));
                for (int b = 0; b < 5; ++b) {
                    const float an = 2 * PI * rnd(seed + b, t, 25), ht = 0.35f + 0.55f * rnd(seed + b, t, 26);
                    const Vector3 out = {std::cos(an), 0, std::sin(an)}, across = {-out.z * 0.07f, 0, out.x * 0.07f};
                    const Vector3 tip = q + out * (0.15f + 0.3f * rnd(seed + b, t, 27)) + Vector3{0, ht, 0};
                    tri(th, q - across, q + across, tip, out + Vector3{0, 1, 0}, c, 0.55f, 1.1f);
                }
            }
            // the spectators, on the half towards the road: most of them in orange
            const int n = (int)(rx * rz * 0.45f * people * (0.3f + 1.4f * rnd(seed, 7, 5)));
            for (int q = 0; q < n; ++q) {
                const float r = 0.12f + 0.75f * std::sqrt(rnd(seed, q, 31)), a = PI * (1.08f + 0.84f * rnd(seed, q, 32));
                const Vector3 at = place(r, a);
                const bool orange = rnd(seed, q, 33) < 0.62f, sitting = rnd(seed, q, 34) < 0.6f;
                ctx.person(at, fr.z * -1.0f, sitting, 1.0f, orange ? 0.48f : 1.0f, orange ? 0.10f : 1.0f, seed * 31 + q);
            }
            // an orange flag or two
            if (people > 0.05f && rnd(seed, 8, 5) < 0.6f) {
                const Vector3 b = place(0.35f, PI * 1.5f);
                gfx::MeshBuilder& so = *ctx.at(s).solid;
                beam(th, b, b + Vector3{0, 3.4f, 0}, 0.06f, {0.5f, 0.5f, 0.5f});
                face(so, b + Vector3{0, 2.3f, 0}, b + Vector3{0, 2.2f, 0} + fr.x * 1.7f, b + Vector3{0, 3.25f, 0} + fr.x * 1.7f, b + Vector3{0, 3.4f, 0},
                     fr.z * -1.0f, {0.95f, 0.26f, 0.01f});
            }
        }
    }

    // ---------------- houses SIDE s0 s1 setback style rows spacing
    // style 0: half-timbered and slate roofs; 1: stone cottages; 2: painted seaside town; 3: a mountain rescue hut
    void house(const Frame& fr, gfx::MeshBuilder& mb, gfx::MeshBuilder& glass, int style, float w, float d, float h, int seed) {
        const Col walls[4][3] = {{{0.66f, 0.62f, 0.50f}, {0.55f, 0.47f, 0.34f}, {0.34f, 0.15f, 0.09f}},
                                 {{0.20f, 0.19f, 0.165f}, {0.27f, 0.25f, 0.21f}, {0.58f, 0.57f, 0.52f}},
                                 {{0.70f, 0.68f, 0.62f}, {0.62f, 0.40f, 0.18f}, {0.24f, 0.40f, 0.52f}},
                                 {{0.17f, 0.10f, 0.055f}, {0.17f, 0.10f, 0.055f}, {0.17f, 0.10f, 0.055f}}};
        const Col roofs[4][3] = {{{0.055f, 0.065f, 0.085f}, {0.09f, 0.095f, 0.11f}, {0.20f, 0.075f, 0.045f}},
                                 {{0.075f, 0.08f, 0.09f}, {0.12f, 0.12f, 0.12f}, {0.055f, 0.06f, 0.07f}},
                                 {{0.36f, 0.09f, 0.04f}, {0.07f, 0.08f, 0.10f}, {0.28f, 0.12f, 0.06f}},
                                 {{0.45f, 0.03f, 0.02f}, {0.45f, 0.03f, 0.02f}, {0.45f, 0.03f, 0.02f}}};
        const Col wall = walls[style][hash3(seed, 1, 41) % 3], roof = roofs[style][hash3(seed, 2, 41) % 3];
        const float rise = d * (style == 1 ? 0.32f : style == 2 ? 0.36f : 0.45f), o = 0.45f, hw = w * 0.5f;
        box(mb, fr, -hw, hw, -2.0f, h, 0, d, wall);
        for (int k = 0; k < 2; ++k) {  // the roof's two slopes, then the gable ends
            const float ze = k ? d + o : -o, ye = h - o * rise / (d * 0.5f);
            face(mb, fr.at(-hw - o, ye, ze), fr.at(hw + o, ye, ze), fr.at(hw + o, h + rise, d * 0.5f), fr.at(-hw - o, h + rise, d * 0.5f), {0, 1, 0}, mul(roof, k ? 0.85f : 1.0f), 0.85f, 1);
        }
        for (float x : {-hw, hw}) tri(mb, fr.at(x, h, 0), fr.at(x, h, d), fr.at(x, h + rise, d * 0.5f), fr.x * x, wall);
        box(mb, fr, hw * 0.35f, hw * 0.35f + 0.7f, h, h + rise + 0.9f, d * 0.45f, d * 0.45f + 0.7f, mul(wall, 0.6f));
        // windows, on the front and both ends; frames round them
        const Col frameC{0.62f, 0.62f, 0.60f}, timber{0.06f, 0.035f, 0.02f};
        auto window = [&](Vector3 a, Vector3 dx, Vector3 out, float ww, float wh) {
            const Vector3 u = {0, wh, 0}, e = dx * ww;
            face(mb, a - dx * 0.1f - Vector3{0, 0.1f, 0} + out * 0.02f, a + e + dx * 0.1f - Vector3{0, 0.1f, 0} + out * 0.02f,
                 a + e + dx * 0.1f + u * 1.08f + out * 0.02f, a - dx * 0.1f + u * 1.08f + out * 0.02f, out, frameC);
            face(glass, a + out * 0.05f, a + e + out * 0.05f, a + e + u + out * 0.05f, a + u + out * 0.05f, out, {1, 1, 1});
        };
        const int cols = std::max(2, (int)(w / 2.6f));
        for (float y = 1.0f; y + 1.3f < h; y += 2.7f) {
            for (int i = 0; i < cols; ++i)
                window(fr.at(-hw + (i + 0.5f) * w / cols - 0.55f, y, 0), fr.x, fr.z * -1.0f, 1.1f, 1.3f);
            for (float x : {-hw, hw}) window(fr.at(x, y, d * 0.5f - 0.5f), fr.z, fr.x * (x > 0 ? 1.0f : -1.0f), 1.0f, 1.3f);
        }
        if (style == 0) {  // the timber frame
            for (int i = 0; i <= cols; ++i) {
                const float x = std::clamp(-hw + i * w / cols, -hw + 0.09f, hw - 0.09f);
                box(mb, fr, x - 0.08f, x + 0.08f, 0, h, -0.05f, 0.0f, timber);
                if (i < cols) beam(mb, fr.at(x, h - 2.6f, -0.05f), fr.at(x + w / cols, h - 0.1f, -0.05f), 0.11f, timber);
            }
            for (float y : {0.15f, 2.75f, h - 0.1f}) box(mb, fr, -hw, hw, y - 0.08f, y + 0.08f, -0.07f, 0.0f, timber);
        }
        if (style == 3) {  // the red cross, the radio mast, a flag
            box(mb, fr, -0.3f, 0.3f, h - 1.3f, h + 0.7f, -0.12f, -0.06f, {0.55f, 0.02f, 0.02f}, 1);
            box(mb, fr, -1.0f, 1.0f, h - 0.6f, h + 0.0f, -0.13f, -0.07f, {0.55f, 0.02f, 0.02f}, 1);
            beam(mb, fr.at(hw - 0.3f, h, d - 0.3f), fr.at(hw - 0.3f, h + 9.0f, d - 0.3f), 0.1f, {0.4f, 0.4f, 0.4f});
            face(mb, fr.at(hw - 0.3f, h + 7.6f, d - 0.3f), fr.at(hw + 1.6f, h + 7.5f, d - 0.3f), fr.at(hw + 1.6f, h + 8.9f, d - 0.3f), fr.at(hw - 0.3f, h + 9.0f, d - 0.3f),
                 fr.z * -1.0f, {0.6f, 0.03f, 0.02f});
        }
    }
    void houses() {
        const float setback = arg(f, 0, 40), spacing = std::max(7.0f, arg(f, 3, 17));
        const int style = std::clamp((int)arg(f, 1, 0), 0, 3), rows = std::clamp((int)arg(f, 2, 1), 1, 5);
        for (int r = 0; r < rows; ++r)
            for (float d = spacing * (0.5f + 0.35f * (r % 2)); d <= len; d += spacing) {
                const int seed = (int)wrapS(f.s0 + d) * 13 + r * 101 + side;
                const float s = f.s0 + d + (rnd(seed, 1, 43) - 0.5f) * spacing * 0.3f;
                if (pit(s)) continue;
                const float w = style == 3 ? 7.0f : 7.0f + 5.0f * rnd(seed, 2, 43), dp = style == 3 ? 5.5f : 6.0f + 3.0f * rnd(seed, 3, 43);
                const float h = style == 3 ? 3.2f : style == 1 ? 3.4f + 2.2f * rnd(seed, 4, 43) : 4.2f + 3.8f * rnd(seed, 4, 43);
                Frame fr = frame(s, setback + r * 17.0f + 5.0f * rnd(seed, 5, 43)).turned((rnd(seed, 6, 43) - 0.5f) * (style == 2 ? 0.25f : 0.8f));
                if (!settle(fr, -w * 0.5f - 0.5f, w * 0.5f + 0.5f, -0.5f, dp + 0.5f, 3.0f)) continue;
                const Sink k = ctx.at(s);
                house(fr, *k.solid, *k.glass, style, w, dp, h, seed);
            }
    }
    // ---------------- church SIDE s s setback: a tower and spire over the village roofs
    void church() {
        Frame fr = frame(f.s0, arg(f, 0, 90));
        if (!settle(fr, -10, 10, -4, 8, 3.0f)) return;
        const Sink k = ctx.at(f.s0);
        const Col stone{0.36f, 0.33f, 0.27f}, slate{0.06f, 0.07f, 0.09f};
        house(fr, *k.solid, *k.glass, 1, 17, 9, 8, (int)f.s0);
        Frame t = fr;
        t.o = fr.at(-10.5f, 0, 2);
        box(*k.solid, t, -2.5f, 2.5f, -2, 19, 0, 5, stone);
        const Vector3 tip = t.at(0, 31, 2.5f);
        const Vector3 c[4] = {t.at(-2.8f, 19, -0.3f), t.at(2.8f, 19, -0.3f), t.at(2.8f, 19, 5.3f), t.at(-2.8f, 19, 5.3f)};
        for (int i = 0; i < 4; ++i) tri(*k.solid, c[i], c[(i + 1) % 4], tip, (c[i] + c[(i + 1) % 4]) * 0.5f - t.at(0, 19, 2.5f), slate);
        for (float x : {-1.0f, 0.3f}) face(*k.glass, t.at(x, 14, -0.05f), t.at(x + 0.7f, 14, -0.05f), t.at(x + 0.7f, 16.5f, -0.05f), t.at(x, 16.5f, -0.05f), t.z * -1.0f, {1, 1, 1});
    }

    // ---------------- wingroof SIDE s0 s1: a long blade of a roof over the pit building, high at its ends and middle
    // (the building's own front is kPitBarrier + 0.3 beyond the tarmac and 14 m deep)
    void wingroof() {
        if (!ctx.track.hasPit() || side != ctx.track.pit().side) return;
        const float F = ctx.track.at(ctx.track.indexAt(ctx.track.pit().lane_start_s)).halfWidth + rr::Track::kPitBarrier + 0.3f;
        const int n = std::max(4, (int)(len / 6.0f));
        const float zs[4] = {4.0f, 8.0f, 12.0f, 15.5f}, ys[4] = {12.6f, 13.8f, 14.0f, 12.4f};
        auto P = [&](int i, int j, float dy) {
            const float t = (float)i / n, s = f.s0 + len * t;
            const Vec2 p = ctx.track.pointAt(s, side * (F + zs[j]));
            const float lift = 1.6f * std::pow(std::fabs(t * 2 - 1), 3.0f) + 0.5f * std::sin(t * PI * 3);
            return Vector3{p.x, ctx.track.heightAt(s, 0) + ys[j] + lift * (j < 2 ? 1.0f : 0.5f) + dy, -p.y};
        };
        const Col white{0.72f, 0.73f, 0.74f}, red{0.47f, 0.022f, 0.025f};
        for (int i = 0; i < n; ++i) {
            const float s = f.s0 + len * i / n;
            const Sink k = ctx.at(s);
            gfx::MeshBuilder& mb = *k.solid;
            for (int j = 0; j < 3; ++j) {
                face(mb, P(i, j, 0.35f), P(i + 1, j, 0.35f), P(i + 1, j + 1, 0.35f), P(i, j + 1, 0.35f), {0, 1, 0}, mul(white, i % 2 ? 0.93f : 1.0f));
                face(mb, P(i, j, 0), P(i + 1, j, 0), P(i + 1, j + 1, 0), P(i, j + 1, 0), {0, -1, 0}, mul(white, 0.55f), 0.7f, 0.7f);
            }
            const Vector3 front = P(i, 0, 0) - P(i, 1, 0);
            face(mb, P(i, 0, -0.45f), P(i + 1, 0, -0.45f), P(i + 1, 0, 0.35f), P(i, 0, 0.35f), front, red);
            face(mb, P(i, 3, 0), P(i + 1, 3, 0), P(i + 1, 3, 0.35f), P(i, 3, 0.35f), front * -1.0f, white);
            if (i % 2 == 0) {
                const Vector3 foot = P(i, 2, 0);
                beam(mb, {foot.x, P(i, 2, 0).y - 3.6f, foot.z}, foot, 0.25f, white);
                beam(mb, {foot.x, foot.y - 2.8f, foot.z}, P(i, 0, 0.0f), 0.12f, white);
            }
        }
    }

    // ---------------- hangar SIDE s0 s1 setback depth height: arched airfield hangars, doors to the road
    void hangars() {
        const float setback = arg(f, 0, 30), depth = arg(f, 1, 30), H = arg(f, 2, 10);
        const Col skins[] = {{0.20f, 0.23f, 0.20f}, {0.36f, 0.37f, 0.36f}, {0.25f, 0.17f, 0.11f}, {0.44f, 0.43f, 0.38f}};
        const int n = std::max(1, (int)((len + 10.0f) / 48.0f));
        const float pitch = len / n;
        for (int i = 0; i < n; ++i) {
            const float s = f.s0 + pitch * (i + 0.5f), W = std::min(40.0f, pitch - 6.0f) * 0.5f;
            const int seed = (int)wrapS(s);
            Frame fr = frame(s, setback);
            if (W < 6 || pit(s) || !settle(fr, -W, W, 0, depth, 2.0f)) continue;
            gfx::MeshBuilder& mb = *ctx.at(s).solid;
            const Col skin = skins[hash3(seed, 1, 51) % 4], door = mul(skins[(hash3(seed, 1, 51) + 1) % 4], 0.6f);
            const int N = 14;
            const float wall = H * 0.4f;
            auto pt = [&](int k, float z) {
                const float a = PI * k / N;
                return fr.at(-W * std::cos(a), wall + (H - wall) * std::pow(std::sin(a), 0.8f), z);
            };
            for (int k = 0; k < N; ++k) {
                const Vector3 a = pt(k, -0.4f), b = pt(k + 1, -0.4f);
                face(mb, a, b, pt(k + 1, depth), pt(k, depth), (a + b) * 0.5f - fr.at(0, 0, -0.4f), mul(skin, k % 2 ? 0.86f : 1.05f));
                for (float z : {0.0f, depth}) {
                    const Vector3 p = pt(k, z), q = pt(k + 1, z), p0 = {p.x, fr.o.y - 1.5f, p.z}, q0 = {q.x, fr.o.y - 1.5f, q.z};
                    face(mb, p0, q0, q, p, z > 0 ? fr.z : fr.z * -1.0f, mul(skin, k % 2 ? 0.7f : 0.78f), 0.7f, 1);
                }
                face(mb, a, b, b - Vector3{0, 0.45f, 0}, a - Vector3{0, 0.45f, 0}, fr.z * -1.0f, {0.6f, 0.6f, 0.57f});
            }
            for (float x : {-W, W}) face(mb, fr.at(x, -1.5f, 0), fr.at(x, -1.5f, depth), fr.at(x, wall, depth), fr.at(x, wall, 0), fr.x * x, mul(skin, 0.85f), 0.6f, 1);
            // the sliding doors: leaves of two shades, one bay left open and dark
            const int open = (int)(hash3(seed, 2, 51) % 6);
            for (int k = 0; k < 6; ++k) {
                const float x0 = -W * 0.72f + W * 1.44f * k / 6, x1 = x0 + W * 1.44f / 6 - 0.12f, z = -0.08f - 0.06f * (k % 2);
                face(mb, fr.at(x0, 0, z), fr.at(x1, 0, z), fr.at(x1, H * 0.62f, z), fr.at(x0, H * 0.62f, z), fr.z * -1.0f,
                     k == open ? Col{0.012f, 0.012f, 0.014f} : mul(door, k % 2 ? 1.0f : 1.2f), 0.65f, 1);
            }
        }
    }

    // ---------------- controltower SIDE s s setback height: the old airfield's tower, with a windsock
    void controltower() {
        const float H = arg(f, 1, 22);
        Frame fr = frame(f.s0, arg(f, 0, 30));
        if (!settle(fr, -9, 9, -5, 9, 2.0f)) return;
        const Sink k = ctx.at(f.s0);
        gfx::MeshBuilder& mb = *k.solid;
        const Col render{0.55f, 0.52f, 0.43f}, dark{0.05f, 0.055f, 0.06f}, white{0.7f, 0.7f, 0.68f};
        box(mb, fr, -9, 9, -1.5f, 4.2f, -2, 8, render);
        box(mb, fr, -9.3f, 9.3f, 4.2f, 4.5f, -2.3f, 8.3f, white);
        for (float x = -8; x < 8; x += 2.4f) face(*k.glass, fr.at(x, 1.4f, -2.06f), fr.at(x + 1.5f, 1.4f, -2.06f), fr.at(x + 1.5f, 3.0f, -2.06f), fr.at(x, 3.0f, -2.06f), fr.z * -1.0f, {1, 1, 1});
        box(mb, fr, -3.2f, 3.2f, 4.5f, H - 4.2f, -0.5f, 5.5f, render);
        for (float y = 6.5f; y < H - 6; y += 3.2f) face(*k.glass, fr.at(-0.7f, y, -0.56f), fr.at(0.7f, y, -0.56f), fr.at(0.7f, y + 1.7f, -0.56f), fr.at(-0.7f, y + 1.7f, -0.56f), fr.z * -1.0f, {1, 1, 1});
        box(mb, fr, -5.0f, 5.0f, H - 4.2f, H - 3.8f, -2.3f, 7.3f, white);
        // the glazed cab: windows leaning out under a flat roof
        const Vector3 lo[4] = {fr.at(-3.5f, H - 3.8f, -0.8f), fr.at(3.5f, H - 3.8f, -0.8f), fr.at(3.5f, H - 3.8f, 5.8f), fr.at(-3.5f, H - 3.8f, 5.8f)};
        const Vector3 hi[4] = {fr.at(-4.3f, H - 0.8f, -1.6f), fr.at(4.3f, H - 0.8f, -1.6f), fr.at(4.3f, H - 0.8f, 6.6f), fr.at(-4.3f, H - 0.8f, 6.6f)};
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) % 4;
            face(*k.glass, lo[i], lo[j], hi[j], hi[i], (lo[i] + lo[j]) * 0.5f - fr.at(0, H - 3.8f, 2.5f), {1, 1, 1});
            beam(mb, lo[i], hi[i], 0.18f, white);
            beam(mb, (lo[i] + lo[j]) * 0.5f, (hi[i] + hi[j]) * 0.5f, 0.1f, white);
            beam(mb, fr.at(i == 1 || i == 2 ? 5 : -5, H - 2.8f, i > 1 ? 7.3f : -2.3f), fr.at(j == 1 || j == 2 ? 5 : -5, H - 2.8f, j > 1 ? 7.3f : -2.3f), 0.07f, dark);
        }
        box(mb, fr, -4.7f, 4.7f, H - 0.8f, H - 0.3f, -2.0f, 7.0f, white);
        for (float x : {-3.0f, -1.0f, 2.5f}) beam(mb, fr.at(x, H - 0.3f, 3), fr.at(x, H + 2.5f + x * 0.4f, 3), 0.09f, dark);
        // the windsock on its mast
        const Vector3 m = fr.at(13, 0, 0);
        if (clear(m, 1.0f)) {
            const float g = ground(m);
            const Vector3 top = {m.x, g + 11.0f, m.z};
            beam(mb, {m.x, g - 0.5f, m.z}, top, 0.14f, white);
            for (int q = 0; q < 4; ++q) {
                const float r0 = 0.55f - 0.1f * q, r1 = r0 - 0.1f;
                const Vector3 a = top + fr.x * (0.8f * q) - Vector3{0, 0.12f * q, 0}, b = top + fr.x * (0.8f * (q + 1)) - Vector3{0, 0.12f * (q + 1), 0};
                for (int e = 0; e < 6; ++e) {
                    const float t0 = e * PI / 3, t1 = (e + 1) * PI / 3;
                    auto R = [&](Vector3 c, float r, float t) { return c + Vector3{0, std::cos(t) * r, 0} + fr.z * (std::sin(t) * r); };
                    face(mb, R(a, r0, t0), R(a, r0, t1), R(b, r1, t1), R(b, r1, t0), R(a, 1, t0) - a, q % 2 ? white : Col{0.75f, 0.2f, 0.02f});
                }
            }
        }
    }

    // ---------------- camping SIDE s0 s1 setback depth fill: tents and caravans in loose rows
    void camping() {
        const float setback = arg(f, 0, 25), depth = arg(f, 1, 30), fill = arg(f, 2, 0.7f);
        const Col cloth[] = {{0.05f, 0.11f, 0.34f}, {0.48f, 0.04f, 0.03f}, {0.72f, 0.38f, 0.02f}, {0.05f, 0.2f, 0.1f}, {0.62f, 0.62f, 0.6f}, {0.65f, 0.18f, 0.02f}, {0.03f, 0.22f, 0.24f}};
        for (float z = setback; z < setback + depth; z += 6.5f)
            for (float d = 2; d < len; d += 4.6f) {
                const int seed = (int)(wrapS(f.s0 + d) * 4) + (int)(z * 17) + side;
                if (rnd(seed, 1, 57) > fill) continue;
                const float s = f.s0 + d + 1.5f * (rnd(seed, 2, 57) - 0.5f);
                if (pit(s)) continue;
                Frame fr = frame(s, z + 2.0f * (rnd(seed, 3, 57) - 0.5f)).turned((rnd(seed, 4, 57) - 0.5f) * 2.4f);
                if (!settle(fr, -2.2f, 2.2f, -1.4f, 1.4f, 1.5f)) continue;
                gfx::MeshBuilder& mb = *ctx.at(s).solid;
                const Col c = cloth[hash3(seed, 5, 57) % 7];
                const float kind = rnd(seed, 6, 57);
                if (kind < 0.16f) {  // a caravan or a camper van
                    box(mb, fr, -2.4f, 2.2f, 0.55f, 2.5f, -1.05f, 1.05f, {0.68f, 0.68f, 0.64f}, 0.6f);
                    box(mb, fr, -2.45f, 2.25f, 1.15f, 1.35f, -1.08f, 1.08f, c, 1);
                    box(mb, fr, -1.6f, 1.2f, 1.6f, 2.1f, -1.09f, 1.09f, {0.03f, 0.035f, 0.05f}, 1);
                    box(mb, fr, -0.6f, 0.1f, 0.0f, 0.55f, -1.0f, 1.0f, {0.02f, 0.02f, 0.02f});
                } else {
                    const float hx = 1.1f + 0.5f * rnd(seed, 7, 57), hz = 1.0f, h = 1.2f + 0.7f * rnd(seed, 8, 57);
                    for (float q : {-1.0f, 1.0f})
                        face(mb, fr.at(-hx, 0, q * hz), fr.at(hx, 0, q * hz), fr.at(hx, h, 0), fr.at(-hx, h, 0), fr.z * q + Vector3{0, 0.8f, 0}, mul(c, q > 0 ? 0.85f : 1.0f), 0.7f, 1);
                    for (float x : {-hx, hx}) tri(mb, fr.at(x, 0, -hz), fr.at(x, 0, hz), fr.at(x, h, 0), fr.x * x, mul(c, 0.6f), 0.6f, 1);
                    if (rnd(seed, 9, 57) < 0.3f)
                        ctx.person(fr.at(hx + 0.7f, 0, 0.5f), fr.z * -1.0f, rnd(seed, 10, 57) < 0.5f, 1, 1, 1, seed);
                }
            }
    }

    // ---------------- stonewall SIDE s0 s1 setback height: a dry-stone wall, stones of many greys, coping on edge
    void stonewall() {
        const float setback = arg(f, 0, 9), H = arg(f, 1, 1.1f);
        const int n = std::max(1, (int)(len / 1.1f));
        for (int i = 0; i < n; ++i) {
            const float a = f.s0 + len * i / n, e = f.s0 + len * (i + 1) / n;
            if (pit(a) || pit(e)) continue;
            const float wob = 1.2f * std::sin(a * 0.071f) + 0.6f * std::sin(a * 0.19f);
            const Frame p = frame(a, setback + wob), q = frame(e, setback + 1.2f * std::sin(e * 0.071f) + 0.6f * std::sin(e * 0.19f));
            if (!clear(p.o, 1.0f) || !clear(q.o, 1.0f) || Vector3Distance(p.o, q.o) > 3.0f) continue;
            const Sink k = ctx.at(a);
            const int id = (int)wrapS(a) * 3 + side;
            auto stone = [&](int j) {
                const float g = 0.11f + 0.17f * rnd(id, j, 63);
                return Col{g * 1.05f, g, g * 0.86f};
            };
            const Vector3 out = p.z * -1.0f, in = p.z * 0.45f, down{0, -0.4f, 0};
            const float h = H * (0.9f + 0.2f * rnd(id, 1, 63)), mid = h * (0.4f + 0.25f * rnd(id, 2, 63));
            const Vector3 m{0, mid, 0}, t{0, h, 0};
            face(*k.solid, p.o + down, q.o + down, q.o + m, p.o + m, out, stone(3), 0.55f, 0.95f);
            face(*k.solid, p.o + m, q.o + m, q.o + t, p.o + t, out, stone(4), 0.8f, 1);
            face(*k.solid, p.o + t, q.o + t, q.o + t + in, p.o + t + in, {0, 1, 0}, stone(5));
            face(*k.solid, p.o + in + down, q.o + in + down, q.o + in + t, p.o + in + t, p.z, stone(6), 0.6f, 1);
            const Vector3 c = Vector3Lerp(p.o, q.o, 0.5f) + t + in * 0.5f;
            beam(*k.thin, c + p.x * -0.22f, c + p.x * 0.22f + Vector3{0, 0.14f, 0}, 0.3f, stone(7));
        }
    }

    // ---------------- turbines SIDE s0 s1 distance height spacing: wind turbines on the far hills
    void turbines() {
        const float dist = arg(f, 0, 500), H = arg(f, 1, 55), spacing = std::max(60.0f, arg(f, 2, 120));
        int k = 0;
        for (float d = 0; d <= len; d += spacing, ++k) {
            const float s = f.s0 + d;
            Frame fr = frame(s, dist + 90.0f * rnd(k, 1, (int)f.s0));
            if (!clear(fr.o, 40.0f)) continue;
            gfx::MeshBuilder& mb = *ctx.at(s).solid;
            const Col white{0.72f, 0.73f, 0.74f};
            const Vector3 hub = fr.at(0, H, 0);
            for (int q = 0; q < 8; ++q) {
                const float t0 = q * PI / 4, t1 = (q + 1) * PI / 4;
                auto R = [&](float t, float r, float y) { return fr.at(std::cos(t) * r, y, std::sin(t) * r); };
                face(mb, R(t0, H * 0.035f, -3), R(t1, H * 0.035f, -3), R(t1, H * 0.018f, H), R(t0, H * 0.018f, H), R(t0 + 0.4f, 1, 0) - fr.o, white);
            }
            box(mb, fr, -1.0f, 1.0f, H - 0.9f, H + 1.1f, -2.6f, 1.8f, white);
            const float spin = 2 * PI * rnd(k, 2, (int)f.s0);
            for (int b = 0; b < 3; ++b) {
                const float a = spin + b * 2 * PI / 3;
                const Vector3 dir = fr.x * std::cos(a) + Vector3{0, std::sin(a), 0}, perp = fr.x * -std::sin(a) + Vector3{0, std::cos(a), 0};
                const Vector3 root = hub - fr.z * 2.8f;
                face(mb, root, root + dir * (H * 0.12f) + perp * (H * 0.04f), root + dir * (H * 0.55f), root + dir * (H * 0.1f) - perp * (H * 0.008f), fr.z * -1.0f, white);
            }
        }
    }

    // ---------------- mast SIDE s s distance height: a red and white lattice radio mast
    void mast() {
        const float H = arg(f, 1, 45);
        Frame fr = frame(f.s0, arg(f, 0, 200));
        if (!clear(fr.o, 10.0f)) return;
        gfx::MeshBuilder& mb = *ctx.at(f.s0).solid;
        const int n = 9;
        for (int i = 0; i < n; ++i) {
            const float y0 = H * i / n, y1 = H * (i + 1) / n, w0 = 2.2f - 1.8f * i / n, w1 = 2.2f - 1.8f * (i + 1) / n;
            const Col c = i % 2 ? Col{0.55f, 0.56f, 0.55f} : Col{0.5f, 0.05f, 0.02f};
            const float cx[4] = {-1, 1, 1, -1}, cz[4] = {-1, -1, 1, 1};
            for (int q = 0; q < 4; ++q) {
                const int r = (q + 1) % 4;
                beam(mb, fr.at(cx[q] * w0, y0 - (i ? 0 : 1), cz[q] * w0), fr.at(cx[q] * w1, y1, cz[q] * w1), 0.16f, c);
                beam(mb, fr.at(cx[q] * w0, y0, cz[q] * w0), fr.at(cx[r] * w1, y1, cz[r] * w1), 0.09f, c);
                beam(mb, fr.at(cx[q] * w1, y1, cz[q] * w1), fr.at(cx[r] * w1, y1, cz[r] * w1), 0.09f, c);
            }
        }
        for (float y : {H * 0.8f, H * 0.93f}) box(mb, fr, -0.9f, 0.9f, y, y + 1.4f, -0.9f, -0.6f, {0.6f, 0.6f, 0.6f});
    }
};

const char* const kKinds[] = {"dunes", "houses", "church", "hangar", "controltower", "camping", "stonewall", "turbines", "mast", "wingroof"};

}  // namespace

bool isKind(const std::string& kind) {
    return std::any_of(std::begin(kKinds), std::end(kKinds), [&](const char* k) { return kind == k; });
}

bool footprint(const Feature& f, float* from, float* to) {
    auto band = [&](float a, float b) { *from = a; *to = b; return true; };
    if (f.kind == "dunes") return band(arg(f, 0, 8) - 2.0f, arg(f, 0, 8) + arg(f, 1, 5) * 4.5f + 4.0f);
    if (f.kind == "houses") return band(arg(f, 0, 40) - 6.0f, arg(f, 0, 40) + 17.0f * arg(f, 2, 1) + 6.0f);
    if (f.kind == "church") return band(arg(f, 0, 90) - 10.0f, arg(f, 0, 90) + 18.0f);
    if (f.kind == "hangar") return band(arg(f, 0, 30) - 8.0f, arg(f, 0, 30) + arg(f, 1, 30) + 6.0f);
    if (f.kind == "controltower") return band(arg(f, 0, 30) - 8.0f, arg(f, 0, 30) + 14.0f);
    if (f.kind == "camping") return band(arg(f, 0, 25) - 3.0f, arg(f, 0, 25) + arg(f, 1, 30) + 3.0f);
    if (f.kind == "stonewall") return band(arg(f, 0, 9) - 3.0f, arg(f, 0, 9) + 3.0f);
    return false;
}

void build(const Ctx& ctx, const Feature& f, int side) {
    const float L = ctx.track.length();
    float len = L;
    if (f.s1 - f.s0 < L - 1.0f) {
        len = std::fmod(f.s1 - f.s0, L);
        if (len < 0) len += L;
    }
    Builder b{ctx, f, side, L, len};
    if (f.kind == "dunes") b.dunes();
    else if (f.kind == "houses") b.houses();
    else if (f.kind == "church") b.church();
    else if (f.kind == "hangar") b.hangars();
    else if (f.kind == "controltower") b.controltower();
    else if (f.kind == "camping") b.camping();
    else if (f.kind == "stonewall") b.stonewall();
    else if (f.kind == "turbines") b.turbines();
    else if (f.kind == "mast") b.mast();
    else if (f.kind == "wingroof") b.wingroof();
}

}  // namespace venue_a
