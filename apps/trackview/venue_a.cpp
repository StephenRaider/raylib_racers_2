// See venue_a.hpp. The arguments of each kind are listed beside it; setback is metres beyond the barrier.
#include "venue_a.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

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
    const float u0 = std::fmod(std::fabs(a.x) + std::fabs(a.z), 60.0f);  // (no two walls start their texture at the same place)
    const int i = mb.add(vtx(a, n, {u0, 0}, col, aoA));
    mb.add(vtx(b, n, {u0 + u, 0}, col, aoA));
    mb.add(vtx(c, n, {u0 + u, v}, col, aoC));
    mb.add(vtx(d, n, {u0, v}, col, aoC));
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
    bool weathered;  // brick, render and tiles of buildings.cpp instead of the plain shapes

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
    // A rolling ridge of sand along the fence, marram grass in tufts on it, spectators on the side that looks at the road.
    // Smooth 0..1 noise over the plane, one bump a unit or so.
    static float soft(float x, float y, int seed) {
        const float fx = std::floor(x), fy = std::floor(y);
        const int ix = (int)fx, iy = (int)fy;
        float u = x - fx, v = y - fy;
        u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
        const float a = rnd(ix, iy, seed), b = rnd(ix + 1, iy, seed), c = rnd(ix, iy + 1, seed), d = rnd(ix + 1, iy + 1, seed);
        return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v;
    }
    void dunes() {
        const float setback = arg(f, 0, 8), H = arg(f, 1, 5), people = arg(f, 2, 0.3f);
        const Col sand{0.205f, 0.14f, 0.062f}, marram{0.092f, 0.096f, 0.036f}, straw{0.165f, 0.137f, 0.056f};
        const int n = std::max(4, (int)(len / 2.6f)), K = 9, seed = (int)f.s0 * 7 + side * 3;
        const float step = len / n;
        // its outline: the front and the back wander on their own
        auto front = [&](float d) { return setback + H * 1.5f * soft(d / 19.0f, 0.5f, seed + 1) + H * 0.35f * soft(d / 6.0f, 3.5f, seed + 1); };
        auto deep = [&](float d) { return H * (3.6f + 2.0f * soft(d / 24.0f, 0.5f, seed + 2)); };
        // how much of the width has room, running out gently at either end and before anything in the way
        std::vector<float> wide(n + 1, 0.0f);
        for (int i = 0; i <= n; ++i) {
            const float d = i * step, s = f.s0 + d;
            if (pit(s)) continue;
            for (float w = 1.0f; w > 0.28f; w -= 0.06f) {
                bool ok = true;
                for (int k = 0; k <= 4 && ok; ++k) ok = clear(frame(s, front(d) + deep(d) * w * k / 4).o, 0.8f);
                const float back = front(d) + deep(d) * w;
                if (ok && Vector3Distance(frame(s, back).o, frame(s + step, back).o) > 0.35f * step) { wide[i] = w; break; }
            }
        }
        wide[0] = wide[n] = 0;
        std::vector<float> ends(n + 1);
        for (int i = 0; i <= n; ++i) ends[i] = wide[i] > 0 ? 1.0f : 0.0f;
        for (int i = 1; i <= n; ++i) {
            ends[i] = std::min(ends[i], ends[i - 1] + step / 15.0f);
            if (wide[i - 1] > 0) wide[i] = std::min(wide[i], wide[i - 1] + step / 40.0f);
        }
        for (int i = n - 1; i >= 0; --i) {
            ends[i] = std::min(ends[i], ends[i + 1] + step / 15.0f);
            if (wide[i + 1] > 0) wide[i] = std::min(wide[i], wide[i + 1] + step / 40.0f);
        }
        for (int i = 0; i <= n; ++i)
            if (wide[i] <= 0) wide[i] = wide[i > 0 && wide[i - 1] > 0 ? i - 1 : std::min(i + 1, n)];  // (for the last piece)
        // the ribs across it, evened out along the ridge: round the inside of a bend they crowd together at the back
        std::vector<Vector3> fore(n + 1), rear(n + 1);
        for (int i = 0; i <= n; ++i) {
            const float d = i * step;
            fore[i] = frame(f.s0 + d, front(d)).o, rear[i] = frame(f.s0 + d, front(d) + deep(d) * wide[i]).o;
        }
        for (int pass = 0; pass < 24; ++pass)
            for (std::vector<Vector3>* v : {&rear, &fore}) {
                if (v == &fore && pass > 2) continue;
                const std::vector<Vector3> was = *v;
                for (int i = 1; i < n; ++i)
                    if (ends[i] > 0) (*v)[i] = was[i] * 0.5f + (was[i - 1] + was[i + 1]) * 0.25f;
            }
        // the ridge's own shape at (d, t), t 0..1 from the front to the back
        auto bump = [&](float d, float t) {
            const float c = 0.36f + 0.18f * soft(d / 21.0f, 0.5f, seed + 3);
            const float x = t < c ? 0.5f * t / c : 0.5f + 0.5f * (t - c) / (1 - c), b = std::sin(PI * std::clamp(x, 0.0f, 1.0f));
            return b * b;  // (level with the grass at the rim)
        };
        auto place = [&](float d, float t) {
            const float q = std::clamp(d / step, 0.0f, (float)n - 0.001f);
            const int i0 = (int)q;
            const float e = ends[i0] + (ends[i0 + 1] - ends[i0]) * (q - i0);
            const float across = 0.5f * (1 - std::sqrt(e)) + std::sqrt(e) * t;  // (the ends come to a rounded point)
            Vector3 p = Vector3Lerp(Vector3Lerp(fore[i0], fore[i0 + 1], q - i0), Vector3Lerp(rear[i0], rear[i0 + 1], q - i0), across);
            const float room = Vector3Distance(fore[i0], rear[i0]);
            const float tall = std::min(0.19f * room, H * (0.36f + 0.80f * soft(p.x / 15.0f, p.z / 15.0f, 44))) * e * (2 - e);
            const float lumps = 0.78f + 0.44f * soft(p.x / 6.5f, p.z / 6.5f, 45), b = bump(d, t);
            p.y = ground(p) + tall * b * lumps - 0.04f * (1 - b) * (1 - b);
            return p;
        };
        auto colour = [&](Vector3 p, float t) {
            const float big = soft(p.x / 9.0f, p.z / 9.0f, 41), small = soft(p.x / 3.1f, p.z / 3.1f, 42), rim = std::min(t, 1 - t) * 2;
            Col c = mix(sand, straw, 0.6f * small);
            c = mix(c, marram, std::clamp((0.65f * big + 0.35f * small - 0.36f) * 2.6f, 0.0f, 0.85f));
            const float g = std::clamp(1.35f - rim * 2.1f - 0.5f * (big - 0.5f), 0.0f, 1.0f);
            return mul(mix(c, mix(grass(), straw, 0.22f), g * g * (3 - 2 * g)), 0.92f + 0.16f * small);
        };
        for (int i = 0; i < n; ++i) {
            if (ends[i] <= 0 && ends[i + 1] <= 0) continue;
            const Sink k = ctx.at(f.s0 + i * step);
            gfx::MeshBuilder& mb = *k.turf;
            mb.reserve(2 * (K + 1));
            int first = -1;
            Vector3 rim[2][2], in[2][2];
            for (int e = 0; e < 2; ++e)
                for (int j = 0; j <= K; ++j) {
                    const float d = (i + e) * step, t = (float)j / K;
                    const Vector3 p = place(d, t), dx = place(std::min(d + 0.8f, len), t) - place(std::max(d - 0.8f, 0.0f), t),
                                  dz = place(d, std::min(t + 0.04f, 1.0f)) - place(d, std::max(t - 0.04f, 0.0f));
                    Vector3 nn = Vector3CrossProduct(dz, dx);
                    if (Vector3LengthSqr(nn) < 1e-8f) nn = {0, 1, 0};
                    nn = Vector3Normalize(nn);
                    if (nn.y < 0) nn = nn * -1.0f;
                    const int id = mb.add(vtx(p, nn, {p.x * 0.25f, p.z * 0.25f}, colour(p, t), 1.0f));
                    if (first < 0) first = id;
                    if (j == 0 || j == K) rim[e][j ? 1 : 0] = p;
                    if (j == 1 || j == K - 1) in[e][j == 1 ? 0 : 1] = p;
                }
            const Vector3 u = place((i + 0.5f) * step, 0.45f), v = place((i + 0.5f) * step, 0.55f), w = place((i + 1.0f) * step, 0.5f);
            const bool ccw = Vector3CrossProduct(w - u, v - u).y < 0;
            for (int j = 0; j < K; ++j) {
                const int a = first + j, b = a + 1, c = a + K + 1, e = c + 1;
                if (ccw) { mb.tri(a, b, e); mb.tri(a, e, c); }
                else { mb.tri(a, e, b); mb.tri(a, c, e); }
            }
            // sand blown out over the grass, thinning to nothing
            gfx::MeshBuilder& pa = *k.paint;
            for (int q = 0; q < 2; ++q) {
                pa.reserve(4);
                Vector3 o[2];
                for (int e = 0; e < 2; ++e) {
                    const Vector3 away = Vector3Normalize({rim[e][q].x - in[e][q].x + 1e-4f, 0, rim[e][q].z - in[e][q].z});
                    o[e] = onGround(rim[e][q] + away * (1.5f + 2.5f * soft((i + e) * step / 5.0f, (float)q, seed + 6)), 0.05f);
                }
                const Col c = mix(grass(), straw, 0.30f);
                const float a0 = ends[i] > 0 ? 0.8f : 0.0f, a1 = ends[i + 1] > 0 ? 0.8f : 0.0f;
                auto fine = [&](Vector3 p, float a) { Vertex v = dab(p, c, a); v.uv = {v.uv.x * 4.0f, v.uv.y * 4.0f}; return pa.add(v); };
                const Vector3 r0 = onGround(rim[0][q], 0.05f), r1 = onGround(rim[1][q], 0.05f);
                const int id = fine(r0, a0);
                fine(r1, a1), fine(o[1], 0), fine(o[0], 0);
                if (Vector3CrossProduct(r1 - r0, (o[0] + o[1] - r0 - r1) * 0.5f).y > 0) { pa.tri(id, id + 1, id + 2); pa.tri(id, id + 2, id + 3); }
                else { pa.tri(id, id + 2, id + 1); pa.tri(id, id + 3, id + 2); }  // (face up: the underside is lit from below)
            }
        }
        // marram tufts: a fan of blades
        for (int i = 0; i < n; ++i) {
            if (ends[i] < 0.12f) continue;
            const Sink k = ctx.at(f.s0 + i * step);
            const int m = (int)(step * H * 0.8f * wide[i] * ends[i] + rnd(i, 1, seed + 7));
            for (int t = 0; t < m; ++t) {
                const int id = i * 64 + t;
                Vector3 q = place((i + rnd(id, 2, seed + 7)) * step, 0.03f + 0.94f * rnd(id, 3, seed + 7));
                q.y -= 0.08f;
                const Col c = mul(mix(marram, straw, rnd(id, 4, seed + 7)), 1.5f + 0.7f * rnd(id, 5, seed + 7));
                for (int b = 0; b < 5; ++b) {
                    const float an = 2 * PI * rnd(id, b, seed + 8), ht = 0.35f + 0.55f * rnd(id, b, seed + 9);
                    const Vector3 out = {std::cos(an), 0, std::sin(an)}, across = {-out.z * 0.07f, 0, out.x * 0.07f};
                    const Vector3 tip = q + out * (0.15f + 0.3f * rnd(id, b, seed + 10)) + Vector3{0, ht, 0};
                    tri(*k.thin, q - across, q + across, tip, out + Vector3{0, 1, 0}, c, 0.55f, 1.1f);
                }
            }
            // the spectators, on the half towards the road: most of them in orange
            const float s = f.s0 + i * step;
            const Vector3 look = frame(s, 0).z * -1.0f;
            const float crowd = step * H * 0.85f * people * wide[i] * ends[i] * (0.3f + 1.4f * soft(i * step / 9.0f, 0.5f, seed + 11));
            for (int q = 0; q < (int)(crowd + rnd(i, 2, seed + 11)); ++q) {
                const int id = i * 64 + q;
                const bool orange = rnd(id, 3, seed + 12) < 0.62f, sitting = rnd(id, 4, seed + 12) < 0.6f;
                ctx.person(place((i + rnd(id, 1, seed + 12)) * step, 0.10f + 0.42f * rnd(id, 2, seed + 12)), look, sitting, 1.0f, orange ? 0.48f : 1.0f, orange ? 0.10f : 1.0f, seed * 31 + id);
            }
            // an orange flag here and there
            if (people > 0.05f && ends[i] > 0.4f && rnd(i, 5, seed + 13) < step / 30.0f) {
                const Frame fr = frame(s, 0);
                const Vector3 b = place(i * step, 0.3f);
                beam(*k.thin, b, b + Vector3{0, 3.4f, 0}, 0.06f, {0.5f, 0.5f, 0.5f});
                const float ph = 6.28f * rnd(i, 6, seed + 13);
                auto edge = [&](int j, bool top) { const float t = j / 6.0f, a = ph + t * 8.0f; return b + fr.x * (1.65f * t) + fr.z * (0.22f * std::sqrt(t) * std::sin(a)) + Vector3{0, (top ? 3.4f : 2.3f) - 0.3f * t * t + 0.07f * t * std::cos(a), 0}; };
                for (int j = 0; j < 6; ++j) face(*k.solid, edge(j, false), edge(j + 1, false), edge(j + 1, true), edge(j, true), fr.z * -1.0f, {0.80f, 0.23f, 0.025f});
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
                if (weathered) buildings::house(k.walls, {fr.o, fr.x, fr.z}, style, w, dp, h, seed);
                else house(fr, *k.solid, *k.glass, style, w, dp, h, seed);
            }
    }
    // ---------------- church SIDE s s setback: a tower and spire over the village roofs
    void church() {
        Frame fr = frame(f.s0, arg(f, 0, 90));
        if (!settle(fr, -10, 10, -4, 8, 3.0f)) return;
        const Sink k = ctx.at(f.s0);
        const Col stone{0.36f, 0.33f, 0.27f}, slate{0.06f, 0.07f, 0.09f};
        if (weathered) return buildings::church(k.walls, {fr.o, fr.x, fr.z}, (int)arg(f, 1, 1), (int)f.s0);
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
            if (weathered) {
                buildings::hangar(ctx.at(s).walls, {fr.o, fr.x, fr.z}, W, depth, H, seed);
                continue;
            }
            gfx::MeshBuilder& mb = *ctx.at(s).solid;
            const Col skin = skins[hash3(seed, 1, 51) % 4], door = mul(skins[(hash3(seed, 1, 51) + 1) % 4], 0.6f);
            const int N = 14;
            const float wall = H * 0.4f;
            auto pt = [&](int k, float z) {
                const float a = PI * k / N;
                return fr.at(-W * std::cos(a), wall + (H - wall) * std::pow(std::max(0.0f, std::sin(a)), 0.8f), z);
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
        if (weathered) buildings::controltower(k.walls, {fr.o, fr.x, fr.z}, H);
        else {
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
        }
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

    // ---------------- stonewall SIDE s0 s1 setback height setback_end: a dry-stone wall, stones of many greys, coping on edge
    void stonewall() {
        const float z0 = arg(f, 0, 9), z1 = arg(f, 2, z0), H = arg(f, 1, 1.1f);  // (a third number: where it ends, for walls across the fields)
        const int n = std::max(1, (int)(std::max(len, std::fabs(z1 - z0)) / 1.1f));
        for (int i = 0; i < n; ++i) {
            const float a = f.s0 + len * i / n, e = f.s0 + len * (i + 1) / n;
            if (pit(a) || pit(e)) continue;
            const float wob = 1.2f * std::sin(a * 0.071f) + 0.6f * std::sin(a * 0.19f);
            const float setback = z0 + (z1 - z0) * i / n, next = z0 + (z1 - z0) * (i + 1) / n;
            const Frame p = frame(a, setback + wob), q = frame(e, next + 1.2f * std::sin(e * 0.071f) + 0.6f * std::sin(e * 0.19f));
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

    // ================================================================ the ground beyond the fences (round 3)
    // Strokes on the ground are blended over it (Sink::paint: vertex alpha is opacity), a hand above it.
    static Vertex dab(Vector3 p, Col c, float alpha) { return vtx(p, {0, 1, 0}, {p.x * 0.6f, p.z * 0.6f}, c, alpha); }
    Vector3 onGround(Vector3 p, float up) const { return {p.x, ground(p) + up, p.z}; }
    static Col soil() { return {0.150f, 0.118f, 0.070f}; }
    static Col grass() { return {0.066f, 0.084f, 0.026f}; }

    // The surfaces of lanes and yards.
    static Col surface(int kind) {
        static const Col c[] = {{0.115f, 0.112f, 0.108f}, {0.215f, 0.190f, 0.150f}, {0.165f, 0.130f, 0.078f}, {0.30f, 0.29f, 0.265f}};
        return c[std::clamp(kind, 0, 3)];
    }

    // A strip along points on the ground. surface 0 tarmac, 1 gravel, 2 a farm track (two ruts, grass between), 3 concrete
    void strip(const std::vector<Vector3>& p, float w, int kind, int seed) {
        const Col c = surface(kind);
        struct Rib { float x, a; };
        static const Rib made[] = {{-0.56f, 0.0f}, {-0.46f, 0.92f}, {0.0f, 0.95f}, {0.46f, 0.92f}, {0.56f, 0.0f}};
        static const Rib rough[] = {{-0.62f, 0.0f}, {-0.34f, 0.80f}, {-0.02f, 0.30f}, {0.34f, 0.80f}, {0.62f, 0.0f}};
        const Rib* rib = kind == 2 ? rough : made;
        const int n = (int)p.size();
        for (int i = 0; i + 1 < n; ++i) {
            const Vector3 d0 = p[std::min(i + 1, n - 1)] - p[std::max(i - 1, 0)], d1 = p[std::min(i + 2, n - 1)] - p[i];
            const Vector3 r0 = Vector3Normalize({-d0.z, 0, d0.x}), r1 = Vector3Normalize({-d1.z, 0, d1.x});
            bool ok = Vector3Distance(p[i], p[i + 1]) < 9.0f;
            for (float x : {-0.5f, 0.5f}) ok = ok && clear(p[i] + r0 * (x * w), 1.0f) && clear(p[i + 1] + r1 * (x * w), 1.0f);
            if (!ok) continue;
            gfx::MeshBuilder& mb = *ctx.at(f.s0 + len * i / n).paint;
            mb.reserve(10);
            int first = -1;
            for (int e = 0; e < 2; ++e)
                for (int k = 0; k < 5; ++k) {
                    const Vector3 q = onGround(p[i + e] + (e ? r1 : r0) * (rib[k].x * w * (0.93f + 0.14f * rnd(i + e, k, seed))), 0.07f);
                    const float end = std::min(1.0f, 0.2f * std::min(i + e, n - 1 - i - e));  // (it peters out over 20 m)
                    const int id = mb.add(dab(q, mul(c, 0.86f + 0.24f * rnd(i + e, k, seed + 1)), rib[k].a * end * (kind == 0 ? 1.0f : 0.85f + 0.15f * rnd(i + e, k, seed + 2))));
                    if (first < 0) first = id;
                }
            for (int k = 0; k < 4; ++k) { mb.tri(first + k, first + k + 1, first + k + 6); mb.tri(first + k, first + k + 6, first + k + 5); }
        }
    }
    // the way from (s0, z0) to (s0 + length, z1), z beyond the barrier, winding a little
    std::vector<Vector3> way(float z0, float z1, float wind, float step) const {
        const int n = std::max(2, (int)std::ceil(std::max(len, std::fabs(z1 - z0)) / step));
        std::vector<Vector3> p;
        for (int i = 0; i <= n; ++i) {
            const float t = (float)i / n, s = f.s0 + len * t, u = (len + std::fabs(z1 - z0)) * t;
            const float w = wind * (std::sin(u * 0.043f + f.s0) + 0.55f * std::sin(u * 0.097f + 2.1f * f.s0));
            p.push_back(frame(s + (len < 40.0f ? w : 0.0f), z0 + (z1 - z0) * (len < 40.0f ? t : t * t * (3 - 2 * t)) + (len < 40.0f ? 0.0f : w)).o);
        }
        return p;
    }
    // ---------------- lane SIDE s0 s1 setback setback_end width surface wind
    void lane() {
        const float z0 = arg(f, 0, 12);
        strip(way(z0, arg(f, 1, z0), arg(f, 4, 1.4f), 4.0f), arg(f, 2, 3.4f), (int)arg(f, 3, 1), (int)f.s0 + side);
    }

    // An irregular blot on the ground, solid in the middle and thin at the rim.
    bool blot(Vector3 o, float rx, float rz, float turn, Col a, Col b, float alpha, float margin, float s, int seed, float up = 0.10f) {
        const int N = 14, R = 3;
        Vector3 p[R + 1][N];
        for (int i = 0; i <= R; ++i)
            for (int j = 0; j < N; ++j) {
                const float t = 2 * PI * j / N, r = (float)i / R, wob = 1.0f + (0.62f * (rnd(j, seed, 101) - 0.5f) + 0.25f * std::sin(t * 2 + seed)) * r;
                const float x = std::cos(t) * rx * r * wob, z = std::sin(t) * rz * r * wob;
                p[i][j] = onGround({o.x + x * std::cos(turn) + z * std::sin(turn), 0, o.z - x * std::sin(turn) + z * std::cos(turn)}, up);
                if (i == R && !clear(p[i][j], margin)) return false;
            }
        gfx::MeshBuilder& mb = *ctx.at(s).paint;
        mb.reserve((R + 1) * N);
        int first = -1;
        for (int i = 0; i <= R; ++i)
            for (int j = 0; j < N; ++j) {
                const float al = i == R ? 0.0f : alpha * (i == R - 1 ? 0.35f + 0.65f * rnd(j, seed, 102) : 0.8f + 0.2f * rnd(j, seed + i, 103));
                Vertex v = dab(p[i][j], mix(a, b, rnd(i * 7 + j, seed, 104)), al);
                v.uv = {v.uv.x * 4.0f, v.uv.y * 4.0f};  // (a fine grain, gone from the air, where a coarse one shows as rows of specks)
                const int id = mb.add(v);
                if (first < 0) first = id;
            }
        for (int i = 0; i < R; ++i)
            for (int j = 0; j < N; ++j) {
                const int k = first + i * N + j, l = first + i * N + (j + 1) % N;
                if (i > 0) mb.tri(k, l, k + N);
                mb.tri(l, l + N, k + N);
            }
        return true;
    }
    // A low bush or tussock: a lumpy, six-sided cushion, shaded round.
    void tussock(Vector3 o, float r, float h, Col c, float s, int seed) { mound(o, r, h, c, s, seed, 6, 2, 0.6f); }
    // A heap of soil or stone, rounded, its foot spilling out.
    void heap(Vector3 o, float r, float h, Col c, float s, int seed) { mound(o, r, h, c, s, seed, 9, 3, 0.95f); }
    void mound(Vector3 o, float r, float h, Col c, float s, int seed, int N, int rings, float footAo) {
        gfx::MeshBuilder& mb = *ctx.at(s).turf;
        const bool low = rings == 2;
        const float rr[3] = {1.0f, low ? 0.68f : 0.62f, 0.24f}, hh[3] = {low ? -0.25f : -0.05f, low ? 0.78f : 0.5f, 0.92f};
        mb.reserve(rings * N + 1);
        int first = -1;
        for (int i = 0; i < rings; ++i)
            for (int j = 0; j < N; ++j) {
                const float t = 2 * PI * j / N + (low ? seed * 0.7f : 0.0f), k = r * rr[i] * (0.80f + 0.40f * rnd(j, seed + i / 2, 109));
                Vector3 p = {o.x + std::cos(t) * k, 0, o.z + std::sin(t) * k};
                p.y = ground(p) + h * hh[i] * (0.85f + 0.3f * rnd(j, seed + i, 110));
                const int id = mb.add(vtx(p, Vector3Normalize({std::cos(t) * h, 0.75f * r * (i + 0.6f), std::sin(t) * h}), {p.x * 0.3f, p.z * 0.3f}, mul(c, 0.78f + 0.4f * rnd(j, seed + i, 111)), i ? 1.0f : footAo));
                if (first < 0) first = id;
            }
        const int peak = mb.add(vtx(onGround(o, h), {0, 1, 0}, {0, 0}, c, 1));
        const int last = first + (rings - 1) * N;
        for (int j = 0; j < N; ++j) {
            const int n = (j + 1) % N;
            for (int i = 0; i + 1 < rings; ++i) {
                const int a = first + i * N + j, b = first + i * N + n;
                mb.tri(a, b + N, b);
                mb.tri(a, a + N, b + N);
            }
            mb.tri(last + j, peak, last + n);
        }
    }
    // ---------------- patches SIDE s0 s1 setback depth spacing size what
    // what: 0 worn earth, 1 heather, 2 bracken, 3 dry grass, 4 lush grass, 5 gravel, 6 gorse
    void patches() {
        const int what = std::clamp((int)arg(f, 4, 0), 0, 6);
        const float z0 = arg(f, 0, 12), depth = arg(f, 1, 40), sp = std::max(4.0f, arg(f, 2, 22)), size = arg(f, 3, 7) * (what == 3 || what == 4 ? 1.4f : 1.0f);
        static const Col a[] = {{0.170f, 0.133f, 0.080f}, {0.092f, 0.052f, 0.066f}, {0.150f, 0.082f, 0.030f}, {0.200f, 0.165f, 0.075f}, {0.050f, 0.088f, 0.022f}, {0.29f, 0.26f, 0.21f}, {0.050f, 0.070f, 0.022f}};
        static const Col b[] = {{0.120f, 0.100f, 0.056f}, {0.072f, 0.058f, 0.040f}, {0.095f, 0.080f, 0.030f}, {0.150f, 0.135f, 0.060f}, {0.070f, 0.104f, 0.030f}, {0.21f, 0.19f, 0.15f}, {0.085f, 0.090f, 0.030f}};
        for (float z = z0 + size * 0.5f; z < z0 + depth; z += sp * 0.8f)
            for (float d = 0; d < len; d += sp) {
                const int seed = (int)(wrapS(f.s0 + d) * 3) + (int)(z * 11) + side * 5 + what * 977;
                // thinner further from the road
                if (rnd(seed, 1, 111) > 0.82f - 0.35f * (z - z0) / depth) continue;
                const float s = f.s0 + d + sp * (rnd(seed, 2, 111) - 0.5f), zz = z + sp * 0.8f * (rnd(seed, 3, 111) - 0.5f);
                if (pit(s)) continue;
                const Frame fr = frame(s, std::max(zz, z0));
                const float r = size * (0.45f + 0.95f * rnd(seed, 4, 111) * rnd(seed, 5, 111) + 0.2f);
                if (ctx.built(fr.o) || !blot(fr.o, r * 1.5f, r, 2.4f * (rnd(seed, 6, 111) - 0.5f) + std::atan2(-fr.x.z, fr.x.x), a[what], b[what], what == 0 ? 0.46f : what == 5 ? 0.70f : what == 3 || what == 4 ? 0.42f : 0.85f, 0.8f, s, seed)) continue;
                if (what != 1 && what != 2 && what != 6) continue;
                const int n = (int)(r * (z < z0 + 28 ? 2.0f : 0.5f));
                for (int k = 0; k < n; ++k) {
                    const float t = 2 * PI * rnd(k, seed, 112), q = r * std::sqrt(rnd(k, seed, 113));
                    const Vector3 at = fr.o + fr.x * (std::cos(t) * q * 1.4f) + fr.z * (std::sin(t) * q);
                    if (!clear(at, 1.2f)) continue;
                    Col c = mix(a[what], b[what], rnd(k, seed, 114));
                    if (what == 6 && rnd(k, seed, 115) < 0.5f) c = {0.30f, 0.21f, 0.015f};  // in flower
                    if (what == 1 && rnd(k, seed, 115) < 0.45f) c = {0.112f, 0.060f, 0.082f};
                    const float big = what == 6 ? 1.0f : 0.62f;
                    tussock(at, big * (1.1f + 1.3f * rnd(k, seed, 116)), big * (0.35f + 0.5f * rnd(k, seed, 117)), c, s, seed + k);
                }
            }
    }

    // ---------------- earthbank SIDE s0 s1 setback height width: a grassed bank thrown up along the fence, a worn path on its crest
    void earthbank() {
        const float back = arg(f, 0, 10), H = arg(f, 1, 3), W = std::max(4.0f, arg(f, 2, 14));
        const int n = std::max(3, (int)(len / 5.0f));
        static const float zs[7] = {0, 0.16f, 0.36f, 0.48f, 0.60f, 0.80f, 1.0f}, hs[7] = {-0.06f, 0.42f, 0.95f, 1.0f, 0.94f, 0.45f, -0.06f};
        std::vector<std::array<Vector3, 7>> ring(n + 1);
        std::vector<char> ok(n + 1, 1);
        for (int i = 0; i <= n; ++i) {
            const float s = f.s0 + len * i / n, e = std::min(i, n - i) * 5.0f;
            const float grow = std::min(1.0f, e / 18.0f), h = H * grow * grow * (3 - 2 * grow) * (0.82f + 0.36f * (0.5f + 0.5f * std::sin(s * 0.061f)) * rnd(i / 3, side, 121));
            const float off = 1.8f * std::sin(s * 0.037f) + 1.0f * std::sin(s * 0.11f);
            for (int k = 0; k < 7; ++k) {
                const Frame fr = frame(s, back + 2.8f + off + W * zs[k]);
                ring[i][k] = onGround(fr.o, h * hs[k] - (k == 0 || k == 6 ? 0.3f : 0.0f));
                if (!clear(fr.o, 0.8f) || pit(s)) ok[i] = 0;
            }
        }
        for (int i = 0; i < n; ++i) {
            if (!ok[i] || !ok[i + 1]) continue;
            gfx::MeshBuilder& mb = *ctx.at(f.s0 + len * i / n).turf;
            mb.reserve(14);
            int first = -1;
            for (int e = 0; e < 2; ++e)
                for (int k = 0; k < 7; ++k) {
                    const int q = i + e, l = std::max(q - 1, 0), m = std::min(q + 1, n);
                    Vector3 nn = Vector3Normalize(Vector3CrossProduct(ring[m][k] - ring[l][k], ring[q][std::min(k + 1, 6)] - ring[q][std::max(k - 1, 0)]));
                    if (nn.y < 0) nn = nn * -1.0f;
                    const float t = rnd(q, k, (int)f.s0 + 5);
                    Col c = mix(grass(), {0.110f, 0.098f, 0.040f}, 0.65f * t);
                    if (k == 3) c = mix(c, soil(), 0.35f + 0.6f * rnd(q, 9, 122));
                    const int id = mb.add(vtx(ring[q][k], nn, {ring[q][k].x * 0.25f, ring[q][k].z * 0.25f}, c, k == 0 || k == 6 ? 0.75f : 1.0f));
                    if (first < 0) first = id;
                }
            const bool ccw = Vector3CrossProduct(ring[i][1] - ring[i][0], ring[i + 1][0] - ring[i][0]).y > 0;
            for (int k = 0; k < 6; ++k) {
                const int a = first + k, b = a + 1, c = a + 7, d = a + 8;
                if (ccw) { mb.tri(a, b, d); mb.tri(a, d, c); }
                else { mb.tri(a, d, b); mb.tri(a, c, d); }
            }
        }
    }

    // ---------------- pond SIDE s s setback length width: still water in an earth rim, reeds round it
    void pond() {
        const float rx = arg(f, 1, 22), rz = arg(f, 2, 12);
        const Frame fr = frame(f.s0, arg(f, 0, 25) + rz);
        const int N = 28, seed = (int)f.s0 + side;
        Vector3 rim[N];
        float level = -1e9f, low = 1e9f;
        for (int j = 0; j < N; ++j) {
            const float t = 2 * PI * j / N, k = 1.0f + 0.16f * std::sin(2 * t + seed) + 0.10f * std::sin(3 * t + 2.0f * seed) + 0.05f * rnd(j, seed, 131);
            rim[j] = fr.at(std::cos(t) * rx * k, 0, std::sin(t) * rz * k);
            if (!clear(rim[j], 4.0f)) return;
            level = std::max(level, ground(rim[j])), low = std::min(low, ground(rim[j]));
        }
        level = std::max(level, ground(fr.o)) + 0.12f;
        if (level - low > 3.5f) return;
        const Sink k = ctx.at(f.s0);
        const Vector3 mid = {fr.o.x, level, fr.o.z};
        const Col mud{0.105f, 0.085f, 0.050f};
        for (int j = 0; j < N; ++j) {
            const Vector3 a = {rim[j].x, level, rim[j].z}, b = {rim[(j + 1) % N].x, level, rim[(j + 1) % N].z};
            tri(*k.glass, a, b, mid, {0, 1, 0}, {1, 1, 1});
            auto shore = [&](Vector3 p, float o, float up) { const Vector3 d = Vector3Normalize(p - mid); return p + d * o + Vector3{0, up, 0}; };
            auto foot = [&](Vector3 p) { Vector3 q = shore(p, 2.0f + 2.2f * std::max(0.0f, level - ground(p)), 0); q.y = ground(q) - 0.15f; return q; };
            const Vector3 a1 = shore(a, 0.9f, 0.22f), b1 = shore(b, 0.9f, 0.22f);
            face(*k.turf, a - Vector3{0, 0.05f, 0}, b - Vector3{0, 0.05f, 0}, b1, a1, {0, 1, 0}, mud, 0.7f, 1);
            face(*k.turf, a1, b1, foot(b), foot(a), {0, 1, 0}, mix(mud, grass(), 0.8f));
            if (rnd(j, seed, 132) < 0.55f)
                for (int q = 0; q < 7; ++q) {
                    const Vector3 at = Vector3Lerp(a, b, rnd(q, j, seed + 3)) + Vector3Normalize(mid - a) * (1.2f * rnd(q, j, seed + 4) - 0.4f);
                    const Vector3 lean = {0.35f * (rnd(q, j, seed + 5) - 0.5f), 1.0f + 0.9f * rnd(q, j, seed + 6), 0.35f * (rnd(q, j, seed + 7) - 0.5f)};
                    tri(*k.thin, at - fr.x * 0.09f, at + fr.x * 0.09f, at + lean, fr.z, mix({0.12f, 0.13f, 0.04f}, {0.23f, 0.18f, 0.08f}, rnd(q, j, seed + 8)), 0.6f, 1);
                }
        }
    }

    // ================================================================ things that stand about
    // a box whose top is a smaller rectangle
    static void hull(gfx::MeshBuilder& mb, const Frame& fr, float x0, float x1, float z, float y0, float tx0, float tx1, float tz, float y1, Col c, float ao = 0.7f) {
        const Vector3 b[4] = {fr.at(x0, y0, -z), fr.at(x1, y0, -z), fr.at(x1, y0, z), fr.at(x0, y0, z)};
        const Vector3 t[4] = {fr.at(tx0, y1, -tz), fr.at(tx1, y1, -tz), fr.at(tx1, y1, tz), fr.at(tx0, y1, tz)};
        const Vector3 out[4] = {fr.z * -1.0f, fr.x, fr.z, fr.x * -1.0f};
        for (int k = 0; k < 4; ++k) face(mb, b[k], b[(k + 1) % 4], t[(k + 1) % 4], t[k], out[k], c, ao, 1);
        face(mb, t[0], t[1], t[2], t[3], {0, 1, 0}, c);
    }
    // a wheel or a bale: a drum lying across the frame's x
    static void drum(gfx::MeshBuilder& mb, const Frame& fr, float x, float y, float z, float r, float half, Col side, Col end, int n = 8) {
        for (int k = 0; k < n; ++k) {
            const float t0 = 2 * PI * k / n, t1 = 2 * PI * (k + 1) / n;
            auto P = [&](float t, float zz) { return fr.at(x + std::cos(t) * r, y + std::sin(t) * r, zz); };
            const Vector3 out = P(0.5f * (t0 + t1), z) - fr.at(x, y, z);
            face(mb, P(t0, z - half), P(t1, z - half), P(t1, z + half), P(t0, z + half), out, side, 0.8f, 0.8f);
            for (float q : {-half, half}) tri(mb, P(t0, z + q), P(t1, z + q), fr.at(x, y, z + q), fr.z * q, end);
        }
    }
    // 0 pickup, 1 van, 2 recovery lorry, 3 tractor, 4 medical car, 5 fire tender, 6 buggy; x forward
    void vehicle(const Frame& fr, const Sink& k, int type, int seed) {
        gfx::MeshBuilder& mb = *k.solid;
        const Col black{0.022f, 0.022f, 0.024f}, white{0.62f, 0.62f, 0.60f}, orange{0.68f, 0.17f, 0.03f}, red{0.42f, 0.02f, 0.018f}, yellow{0.66f, 0.42f, 0.02f}, lime{0.42f, 0.55f, 0.03f};
        const Col body[] = {white, white, white, {0.30f, 0.31f, 0.32f}, {0.045f, 0.05f, 0.055f}, orange, {0.05f, 0.07f, 0.16f}, yellow};
        const Col c = body[hash3(seed, 1, 141) % (type == 1 ? 5 : 8)];
        auto wheels = [&](float a, float b, float r, float z) {
            for (float x : {a, b}) box(mb, fr, x - r, x + r, 0, 2 * r, -z, z, black, 0.6f);
        };
        auto beacon = [&](float x, float y, Col b) { box(mb, fr, x - 0.12f, x + 0.12f, y, y + 0.14f, -0.55f, 0.55f, b, 1); };
        if (type == 0) {
            hull(mb, fr, -2.6f, 2.55f, 0.92f, 0.36f, -2.58f, 2.4f, 0.88f, 1.0f, c, 0.6f);
            hull(*k.glass, fr, -0.75f, 1.35f, 0.84f, 0.98f, -0.55f, 0.65f, 0.72f, 1.68f, {1, 1, 1}, 1);
            box(mb, fr, -0.58f, 0.68f, 1.66f, 1.74f, -0.73f, 0.73f, c, 1);
            box(mb, fr, -2.45f, -0.9f, 0.98f, 1.02f, -0.78f, 0.78f, black, 1);
            if (seed & 1) box(mb, fr, -2.2f, -1.2f, 1.0f, 1.35f, -0.6f, 0.5f, seed & 2 ? orange : Col{0.2f, 0.2f, 0.2f});
            wheels(-1.65f, 1.6f, 0.37f, 0.95f);
            beacon(0.1f, 1.74f, orange);
        } else if (type == 1 || type == 4) {
            const Col b = type == 4 ? white : c;
            hull(mb, fr, -2.7f, 1.55f, 0.98f, 0.34f, -2.65f, 0.95f, 0.9f, 2.25f, b, 0.6f);
            hull(mb, fr, 1.4f, 2.6f, 0.95f, 0.34f, 1.4f, 2.45f, 0.9f, 1.12f, b, 0.6f);
            hull(*k.glass, fr, 0.4f, 1.72f, 0.955f, 1.12f, 0.4f, 1.06f, 0.905f, 1.95f, {1, 1, 1}, 1);
            for (float z : {-0.965f, 0.965f})
                face(mb, fr.at(-2.6f, 0.95f, z * 1.01f), fr.at(1.3f, 0.95f, z * 1.01f), fr.at(1.3f, 1.25f, z), fr.at(-2.6f, 1.25f, z), fr.z * z, type == 4 ? lime : mul(b, 0.5f));
            wheels(-1.75f, 1.7f, 0.36f, 1.0f);
            if (type == 4) beacon(0.6f, 2.25f, {0.02f, 0.10f, 0.60f});
        } else if (type == 2 || type == 5) {
            const Col b = type == 5 ? red : c;
            hull(mb, fr, 1.9f, 3.7f, 1.15f, 0.55f, 1.95f, 3.5f, 1.08f, 2.7f, b, 0.6f);
            hull(*k.glass, fr, 2.5f, 3.72f, 1.16f, 1.6f, 2.5f, 3.62f, 1.11f, 2.35f, {1, 1, 1}, 1);
            box(mb, fr, -3.8f, 2.0f, 0.6f, 0.95f, -1.0f, 1.0f, black);
            if (type == 5) {
                box(mb, fr, -3.8f, 1.7f, 0.95f, 2.65f, -1.18f, 1.18f, b);
                box(mb, fr, -3.7f, 1.6f, 1.2f, 1.45f, -1.2f, 1.2f, yellow, 1);
                box(mb, fr, -3.2f, 1.0f, 2.65f, 2.85f, -0.35f, 0.35f, {0.4f, 0.4f, 0.4f}, 1);
            } else {
                box(mb, fr, -3.9f, 1.7f, 0.95f, 1.12f, -1.2f, 1.2f, {0.28f, 0.28f, 0.27f});
                beam(mb, fr.at(1.45f, 1.1f, 0), fr.at(1.2f, 3.3f, 0), 0.3f, yellow);
                beam(mb, fr.at(1.2f, 3.3f, 0), fr.at(-2.2f, 3.9f, 0.2f), 0.24f, yellow);
                beam(*k.thin, fr.at(-2.2f, 3.9f, 0.2f), fr.at(-2.2f, 2.4f, 0.2f), 0.05f, black);
            }
            wheels(-2.5f, 2.8f, 0.5f, 1.17f);
            beacon(2.7f, 2.7f, type == 5 ? Col{0.02f, 0.10f, 0.60f} : orange);
        } else if (type == 3) {
            const Col b = seed & 1 ? Col{0.05f, 0.17f, 0.04f} : Col{0.42f, 0.03f, 0.02f};
            box(mb, fr, 0.2f, 2.0f, 0.8f, 1.55f, -0.42f, 0.42f, b);
            hull(*k.glass, fr, -1.35f, 0.3f, 0.75f, 1.3f, -1.2f, 0.1f, 0.68f, 2.6f, {1, 1, 1}, 1);
            box(mb, fr, -1.4f, 0.3f, 2.6f, 2.7f, -0.8f, 0.8f, b, 1);
            box(mb, fr, -1.3f, 0.3f, 0.7f, 1.3f, -0.6f, 0.6f, black);
            for (float z : {-0.95f, 0.95f}) {
                drum(mb, fr, -0.8f, 0.82f, z, 0.82f, 0.22f, black, {0.36f, 0.30f, 0.05f});
                drum(mb, fr, 1.5f, 0.52f, z * 0.85f, 0.52f, 0.16f, black, {0.36f, 0.30f, 0.05f}, 6);
            }
        } else {
            box(mb, fr, -1.4f, 1.3f, 0.35f, 0.75f, -0.65f, 0.65f, c);
            box(mb, fr, -0.8f, 0.6f, 1.75f, 1.82f, -0.62f, 0.62f, black, 1);
            for (float z : {-0.58f, 0.58f}) {
                beam(*k.thin, fr.at(-0.75f, 0.7f, z), fr.at(-0.7f, 1.78f, z), 0.06f, black);
                beam(*k.thin, fr.at(0.95f, 0.7f, z), fr.at(0.5f, 1.78f, z), 0.06f, black);
            }
            wheels(-0.95f, 0.9f, 0.3f, 0.72f);
        }
    }
    void container(const Frame& fr, const Sink& k, int seed) {
        if (weathered) return buildings::container(k.walls, {fr.o, fr.x, fr.z}, seed);
        gfx::MeshBuilder& mb = *k.solid;
        static const Col cs[] = {{0.42f, 0.43f, 0.44f}, {0.04f, 0.11f, 0.24f}, {0.22f, 0.055f, 0.03f}, {0.055f, 0.105f, 0.075f}, {0.34f, 0.33f, 0.29f}};
        const Col c = cs[hash3(seed, 3, 141) % 5];
        const float L2 = seed % 3 ? 3.03f : 6.1f;
        box(mb, fr, -L2, L2, -0.3f, 2.6f, -1.22f, 1.22f, c);
        const int ribs = L2 > 4 ? 14 : 7;
        for (int k = 0; k < ribs; ++k)
            for (float z : {-1.235f, 1.235f}) {
                const float x = -L2 + 2 * L2 * (k + 0.3f) / ribs, w = 2 * L2 / ribs * 0.42f;
                face(mb, fr.at(x, 0.12f, z), fr.at(x + w, 0.12f, z), fr.at(x + w, 2.48f, z), fr.at(x, 2.48f, z), fr.z * z, mul(c, 0.62f));
            }
        for (float z : {-0.6f, 0.6f}) box(mb, fr, L2, L2 + 0.05f, 0.1f, 2.4f, z - 0.05f, z + 0.05f, {0.4f, 0.4f, 0.4f}, 1);
    }
    void cabin(const Frame& fr, const Sink& k, int seed) {
        if (weathered) return buildings::cabin(k.walls, {fr.o, fr.x, fr.z}, seed);
        const Col c = seed % 3 ? Col{0.50f, 0.51f, 0.50f} : Col{0.20f, 0.27f, 0.22f};
        box(*k.solid, fr, -3.6f, 3.6f, 0.25f, 2.85f, -1.45f, 1.45f, c);
        box(*k.solid, fr, -3.7f, 3.7f, 2.85f, 3.0f, -1.55f, 1.55f, {0.62f, 0.62f, 0.60f}, 1);
        for (float z : {-1.47f, 1.47f})
            for (float x : {-2.6f, 1.2f}) face(*k.glass, fr.at(x, 1.3f, z), fr.at(x + 1.4f, 1.3f, z), fr.at(x + 1.4f, 2.3f, z), fr.at(x, 2.3f, z), fr.z * z, {1, 1, 1});
        face(*k.solid, fr.at(-0.5f, 0.3f, -1.47f), fr.at(0.4f, 0.3f, -1.47f), fr.at(0.4f, 2.4f, -1.47f), fr.at(-0.5f, 2.4f, -1.47f), fr.z * -1.0f, {0.05f, 0.09f, 0.22f});
        box(*k.solid, fr, -0.7f, 0.6f, 0, 0.25f, -2.3f, -1.45f, {0.2f, 0.2f, 0.2f});
    }
    // one odd thing: 0 toilets, 1 tyre stacks, 2 barrier blocks, 3 generator, 4 cable drums, 5 spoil heap, 6 round bales, 7 sheep
    void thing(const Frame& fr, const Sink& k, int what, float s, int seed) {
        gfx::MeshBuilder& mb = *k.solid;
        const auto R = [&](int i) { return rnd(seed, i, 151); };
        if (what == 0 && weathered) return buildings::toilets(k.walls, {fr.o, fr.x, fr.z}, 2 + seed % 4, seed);
        if (what == 0) {
            const int n = 2 + seed % 4;
            for (int i = 0; i < n; ++i) {
                const float x = (i - n * 0.5f) * 1.25f;
                box(mb, fr, x, x + 1.1f, 0, 2.15f, -0.55f, 0.55f, {0.03f, 0.13f, 0.30f});
                box(mb, fr, x - 0.03f, x + 1.13f, 2.15f, 2.32f, -0.6f, 0.6f, {0.55f, 0.55f, 0.53f}, 1);
            }
        } else if (what == 1) {
            for (int i = 0; i < 7; ++i) {
                const float x = (i % 4) * 0.72f - 1.1f, z = (i / 4) * 0.74f, h = 0.5f + 0.25f * (hash3(seed, i, 152) % 4);
                const Col c = i % 3 == 1 ? Col{0.5f, 0.5f, 0.48f} : Col{0.025f, 0.025f, 0.027f};
                Vector3 q[6];
                for (int j = 0; j < 6; ++j) q[j] = fr.at(x + 0.35f * std::cos(j * PI / 3), 0, z + 0.35f * std::sin(j * PI / 3));
                const Vector3 up{0, h, 0}, m = fr.at(x, h - 0.08f, z);
                for (int j = 0; j < 6; ++j) {
                    face(mb, q[j], q[(j + 1) % 6], q[(j + 1) % 6] + up, q[j] + up, q[j] - fr.at(x, 0, z), c, 0.6f, 1);
                    tri(mb, q[j] + up, q[(j + 1) % 6] + up, m, {0, 1, 0}, mul(c, 0.6f));
                }
            }
        } else if (what == 2) {
            for (int i = 0; i < 6; ++i) {
                const float x = (i % 3) * 2.15f - 3.2f, y = i > 3 ? 0.82f : 0, z = i > 2 && i < 4 ? 0.9f : 0;
                hull(mb, fr, x, x + 2.0f, 0.3f + z * 0.0f, y, x + 0.05f, x + 1.95f, 0.12f, y + 0.8f, i % 4 == 1 ? Col{0.45f, 0.05f, 0.03f} : Col{0.42f, 0.41f, 0.38f});
            }
        } else if (what == 3) {
            box(mb, fr, -1.5f, 1.5f, 0.3f, 1.75f, -0.65f, 0.65f, seed & 1 ? Col{0.62f, 0.40f, 0.03f} : Col{0.05f, 0.15f, 0.08f});
            box(mb, fr, -1.6f, 1.6f, 0.1f, 0.3f, -0.5f, 0.5f, {0.03f, 0.03f, 0.03f});
            face(mb, fr.at(-1.2f, 0.6f, -0.66f), fr.at(-0.1f, 0.6f, -0.66f), fr.at(-0.1f, 1.5f, -0.66f), fr.at(-1.2f, 1.5f, -0.66f), fr.z * -1.0f, {0.04f, 0.04f, 0.04f});
            beam(mb, fr.at(1.0f, 1.7f, 0), fr.at(1.0f, 2.3f, 0), 0.12f, {0.15f, 0.15f, 0.15f});
        } else if (what == 4) {
            for (int i = 0; i < 2; ++i)
                for (float z : {-0.35f, 0.35f}) drum(mb, fr, i * 1.7f - 0.8f, 0.75f, z, 0.75f, 0.05f, {0.22f, 0.15f, 0.08f}, {0.27f, 0.19f, 0.10f}, 10);
        } else if (what == 5) {
            const Col c = seed & 1 ? soil() : Col{0.25f, 0.22f, 0.175f};
            for (int i = 0; i < 2; ++i) heap(fr.at((i - 0.5f) * 3.2f, 0, R(i + 3) * 2), 2.2f + 1.3f * R(i + 5), 1.5f + 1.0f * R(i + 8), c, s, seed + i);
        } else if (what == 6) {
            const int n = 1 + seed % 3;
            for (int i = 0; i < n; ++i) {
                Frame g = fr;
                g.o = onGround(fr.at(i * (3.5f + 3 * R(i)), 0, 5 * R(i + 4)), 0);
                drum(mb, g.turned(3 * R(i + 7)), 0, 0.68f, 0, 0.72f, 0.62f, {0.30f, 0.23f, 0.10f}, {0.24f, 0.18f, 0.075f}, 9);
            }
        } else {
            const int n = 3 + seed % 5;
            for (int i = 0; i < n; ++i) {
                Frame g = fr;
                g.o = fr.at(12 * (R(i) - 0.5f), 0, 11 * (R(i + 9) - 0.5f));
                if (!clear(g.o, 2.0f)) continue;
                g.o = onGround(g.o, 0);
                g = g.turned(6.2f * R(i + 18));
                hull(mb, g, -0.55f, 0.5f, 0.27f, 0.42f, -0.45f, 0.4f, 0.16f, 0.98f, {0.52f, 0.49f, 0.42f}, 0.6f);
                const bool grazing = R(i + 27) < 0.6f;
                box(mb, g, 0.5f, 0.78f, grazing ? 0.16f : 0.8f, grazing ? 0.46f : 1.08f, -0.10f, 0.10f, {0.035f, 0.03f, 0.028f}, 1);
                for (float x : {-0.38f, 0.32f}) box(mb, g, x - 0.05f, x + 0.05f, 0, 0.45f, -0.18f, 0.18f, {0.04f, 0.035f, 0.03f});
            }
        }
    }
    // Sets a thing of that size down at (s, z): on clear ground nothing else has taken.
    bool spotFor(float s, float z, float turn, float hx, float hz, Frame* out) const {
        if (pit(s)) return false;
        *out = frame(s, z).turned(turn);
        if (ctx.built(out->o) || ctx.built(out->at(hx, 0, 0)) || ctx.built(out->at(-hx, 0, 0))) return false;
        float lo = 1e9f, hi = -1e9f;
        for (float x : {-hx, 0.0f, hx})
            for (float q : {-hz, hz}) {
                const Vector3 p = out->at(x, 0, q);
                if (!clear(p, 1.2f)) return false;
                lo = std::min(lo, ground(p)), hi = std::max(hi, ground(p));
            }
        out->o.y = 0.6f * lo + 0.4f * hi;
        if (hi - lo > 0.9f) return false;
        // nor on top of another
        const float r = 0.8f * hx + 0.6f;
        for (const Vector4& t : *ctx.taken)
            if ((t.x - out->o.x) * (t.x - out->o.x) + (t.z - out->o.z) * (t.z - out->o.z) < (t.w + r) * (t.w + r)) return false;
        ctx.taken->push_back({out->o.x, out->o.y, out->o.z, r});
        return true;
    }
    float cornerNear(float s) const {  // 1 at an apex, 0 from 110 m away
        float best = 1e9f;
        for (const RRTurn& t : ctx.track.turns()) best = std::min(best, std::fabs(std::remainder(s - t.apex_s, L)));
        return std::max(0.0f, 1.0f - best / 110.0f);
    }
    // ---------------- depot SIDE s0 s1 setback spacing: yards behind the fence where the circuit's own vehicles wait,
    // on a gravel standing: recovery lorries, pickups, a medical car, cabins, containers
    void depot() {
        const float back = arg(f, 0, 9), sp = std::max(25.0f, arg(f, 1, 150));
        for (float d = std::min(sp, len) * 0.5f; d <= len; d += sp) {
            const int seed = (int)wrapS(f.s0 + d) * 5 + side;
            const float s = f.s0 + d + (len > sp ? sp * 0.3f * (rnd(seed, 1, 161) - 0.5f) : 0.0f), z = back + 5.5f + 3 * rnd(seed, 2, 161);
            if (pit(s)) continue;
            const Frame mid = frame(s, z);
            const float tilt = std::atan2(-mid.x.z, mid.x.x);
            blot(mid.o, 13 + 5 * rnd(seed, 3, 161), 5.5f, tilt, surface(1), {0.20f, 0.17f, 0.12f}, 0.92f, 1.0f, s, seed, 0.09f);
            const int n = 2 + (int)(hash3(seed, 4, 161) % 3);
            for (int i = 0; i < n; ++i) {
                static const int kinds[] = {0, 2, 1, 4, 0, 5, 3, 6};
                Frame fr;
                const float turn = (rnd(seed, i, 162) < 0.35f ? PI / 2 : rnd(seed, i, 163) < 0.5f ? 0 : PI) + 0.5f * (rnd(seed, i, 164) - 0.5f);
                if (!spotFor(s + (i - n * 0.5f + 0.5f) * 6.8f, z + 3.0f * (rnd(seed, i, 165) - 0.6f), turn, 3.0f, 1.2f, &fr)) continue;
                vehicle(fr, ctx.at(s), kinds[hash3(seed, i, 166) % 8], seed + i * 7);
                if (rnd(seed, i, 167) < 0.5f) ctx.person(fr.at(0.4f, 0, -1.9f), fr.z * -1.0f, false, 1.0f, 0.42f, 0.10f, seed + i);
            }
            Frame fr;
            if (spotFor(s + 13 * (rnd(seed, 5, 161) - 0.5f), z + 7.5f, 0.12f * (rnd(seed, 6, 161) - 0.5f), 3.8f, 1.6f, &fr)) {
                if (seed % 2) cabin(fr, ctx.at(s), seed);
                else container(fr, ctx.at(s), seed);
            }
            if (spotFor(s + 15, z + 2, rnd(seed, 7, 161), 1.6f, 1.0f, &fr)) thing(fr, ctx.at(s), (int)(hash3(seed, 8, 161) % 5), s, seed);
        }
    }
    // ---------------- scatter SIDE s0 s1 setback depth spacing what: single things in no order, more of them near the
    // fence and the corners. what 0: a circuit's odds and ends; 1: a farm's
    void scatter() {
        const float z0 = arg(f, 0, 8), depth = arg(f, 1, 45), sp = std::max(5.0f, arg(f, 2, 26));
        const bool farm = arg(f, 3, 0) > 0.5f;
        for (float z = z0; z < z0 + depth; z += sp * 0.6f)
            for (float d = 0; d < len; d += sp) {
                const int seed = (int)(wrapS(f.s0 + d) * 3) + (int)(z * 13) + side;
                const float s = f.s0 + d + sp * 0.9f * (rnd(seed, 1, 171) - 0.5f), zz = z + sp * 0.55f * rnd(seed, 2, 171);
                if (rnd(seed, 3, 171) > (0.62f + 0.35f * cornerNear(s)) * (1.0f - 0.65f * (z - z0) / depth)) continue;
                const float turn = rnd(seed, 4, 171) < 0.6f ? 0.3f * (rnd(seed, 5, 171) - 0.5f) : 6.28f * rnd(seed, 6, 171);
                const int pick = (int)(hash3(seed, 7, 171) % 16);
                const bool large = !farm && pick < 9;
                Frame fr;
                if (!spotFor(s, zz, turn, large ? 3.6f : 1.8f, large ? 1.5f : 1.0f, &fr)) continue;
                const Sink k = ctx.at(s);
                if (!farm) {
                    if (pick < 5) {
                        static const int kinds[] = {0, 1, 0, 6, 2};
                        vehicle(fr, k, kinds[pick], seed);
                    } else if (pick < 7) container(fr, k, seed);
                    else if (pick < 9) cabin(fr, k, seed);
                    else thing(fr, k, pick % 6, s, seed);
                    if (pick != 14) blot(fr.o, 4.5f + 2 * rnd(seed, 8, 171), 3.0f, std::atan2(-fr.x.z, fr.x.x), soil(), surface(1), 0.72f, 0.8f, s, seed, 0.08f);
                } else if (pick < 9) thing(fr, k, 7, s, seed);
                else if (pick < 14) thing(fr, k, 6, s, seed);
                else vehicle(fr, k, 3, seed);
            }
    }

    // ================================================================ landmarks
    // ---------------- viaduct both s s height length turn: a stone railway viaduct striding over the road on tall arches,
    // `length` metres each way; its middle arch clears the road from barrier to barrier
    void viaduct() {
        const float H = arg(f, 0, 17), reach = arg(f, 1, 150), turn = arg(f, 2, 12) * DEG2RAD, half = 2.6f;
        const Frame road = [&] { const Vec2 p = ctx.track.pointAt(f.s0, 0), d = ctx.track.dirAt(f.s0); return Frame{{p.x, ctx.track.heightAt(f.s0, 0), -p.y}, {d.x, 0, -d.y}, {-d.y, 0, -d.x}}; }();
        Frame fr = road.turned(PI / 2 + turn);  // x now runs across the road
        const float top = road.o.y + H;
        const Col stones[] = {{0.27f, 0.245f, 0.20f}, {0.235f, 0.215f, 0.18f}, {0.30f, 0.275f, 0.225f}, {0.21f, 0.195f, 0.165f}};
        auto stone = [&](int i, int j) { return mul(stones[hash3(i, j, 181) % 4], 0.88f + 0.2f * rnd(i, j, 182)); };
        // the arch between two piers' faces: soffit, spandrels, and the wall above up to the parapet
        auto span = [&](float x0, float x1, float spring, float crown, int id) {
            const int N = x1 - x0 > 20 ? 14 : 8;
            const Sink k = ctx.at(f.s0);
            for (int q = 0; q < N; ++q) {
                auto P = [&](int j, float z) { const float t = PI * j / N; return fr.at(0.5f * (x0 + x1) - 0.5f * (x1 - x0) * std::cos(t), spring + (crown - spring) * std::sin(t) - fr.o.y, z); };
                const Vector3 a = P(q, -half), b = P(q + 1, -half), c = P(q + 1, half), d = P(q, half);
                face(*k.solid, a, b, c, d, {0, -1, 0}, mul(stone(id, q), 0.62f), 0.7f, 0.7f);
                for (float z : {-half, half}) {
                    const Vector3 l = P(q, z), r = P(q + 1, z), lu = {l.x, top - 1.0f, l.z}, ru = {r.x, top - 1.0f, r.z};
                    // the ring of voussoirs, paler, then the wall
                    const Vector3 rl = l + (lu - l) * std::min(1.0f, 0.75f / std::max(0.3f, lu.y - l.y)), rr = r + (ru - r) * std::min(1.0f, 0.75f / std::max(0.3f, ru.y - r.y));
                    face(*k.solid, l + fr.z * (z * 0.02f), r + fr.z * (z * 0.02f), rr + fr.z * (z * 0.02f), rl + fr.z * (z * 0.02f), fr.z * z, mul(stone(q, id + 7), 1.25f));
                    face(*k.solid, rl, rr, ru, lu, fr.z * z, stone(id + 3, q));
                }
            }
        };
        auto pier = [&](float x0, float x1, float g) {
            const Sink k = ctx.at(f.s0);
            const int n = std::max(1, (int)((top - 1.0f - g) / 3.0f));
            for (int q = 0; q < n; ++q) {  // courses, battered towards the top
                const float y0 = g + (top - 1.0f - g) * q / n, y1 = g + (top - 1.0f - g) * (q + 1) / n, b0 = 0.5f * (1 - (float)q / n), b1 = 0.5f * (1 - (float)(q + 1) / n);
                const Col c = stone((int)(x0 * 3), q);
                const Vector3 lo[4] = {fr.at(x0 - b0, y0 - fr.o.y, -half - b0), fr.at(x1 + b0, y0 - fr.o.y, -half - b0), fr.at(x1 + b0, y0 - fr.o.y, half + b0), fr.at(x0 - b0, y0 - fr.o.y, half + b0)};
                const Vector3 hi[4] = {fr.at(x0 - b1, y1 - fr.o.y, -half - b1), fr.at(x1 + b1, y1 - fr.o.y, -half - b1), fr.at(x1 + b1, y1 - fr.o.y, half + b1), fr.at(x0 - b1, y1 - fr.o.y, half + b1)};
                const Vector3 out[4] = {fr.z * -1.0f, fr.x, fr.z, fr.x * -1.0f};
                for (int m = 0; m < 4; ++m) face(*k.solid, lo[m], lo[(m + 1) % 4], hi[(m + 1) % 4], hi[m], out[m], mul(c, m % 2 ? 0.92f : 1.0f));
            }
        };
        auto deck = [&](float x0, float x1) {
            const Sink k = ctx.at(f.s0);
            for (float z : {-half - 0.35f, half - 0.15f}) box(*k.solid, fr, x0, x1, top - 1.0f - fr.o.y, top + 0.35f - fr.o.y, z, z + 0.5f, stone((int)x0, 5), 0.9f);
            box(*k.solid, fr, x0, x1, top - 1.0f - fr.o.y, top - 0.55f - fr.o.y, -half - 0.55f, half + 0.55f, mul(stone((int)x0, 6), 1.2f), 0.9f);
        };
        // half the middle span: out to clear ground on both sides
        float mid = 0;
        for (float x = 6; x < 60 && mid == 0; x += 0.5f) {
            bool ok = true;
            for (float q : {-1.0f, 1.0f})
                for (float z : {-half - 0.6f, half + 0.6f}) ok = ok && clear(fr.at(q * x, 0, z), 0.8f) && clear(fr.at(q * (x + 3.2f), 0, z), 0.8f);
            if (ok) mid = x;
        }
        if (mid == 0) { std::fprintf(stderr, "venue: no room for the viaduct at %.0f\n", f.s0); return; }
        const float P = 3.0f, S = 11.5f;  // a pier's length, a small arch's width
        span(-mid, mid, road.o.y + 3.0f, top - 2.2f, 0);
        deck(-mid, mid);
        for (float q : {-1.0f, 1.0f})
            for (float x = mid; x < reach; x += P + S) {
                auto at = [&](float u, float z) { return fr.at(q * u, 0, z); };
                float g = 1e9f;
                bool ok = true;
                for (float u : {x, x + P})
                    for (float z : {-half - 0.6f, half + 0.6f}) ok = ok && clear(at(u, z), 0.7f), g = std::min(g, ground(at(u, z)));
                if (!ok) break;
                pier(std::min(q * x, q * (x + P)), std::max(q * x, q * (x + P)), g - 1.0f);
                deck(std::min(q * x, q * (x + P)), std::max(q * x, q * (x + P)));
                const float x1 = x + P + S;
                const float gm = ground(at(x + P + S * 0.5f, 0));
                bool next = x1 + P < reach && gm < top - 4.5f;
                for (float u : {x1, x1 + P})
                    for (float z : {-half - 0.6f, half + 0.6f}) next = next && clear(at(u, z), 0.7f);
                if (!next) {  // the abutment runs into the hill
                    if (gm >= top - 6.5f) deck(std::min(q * x, q * (x + 18)), std::max(q * x, q * (x + 18)));
                    break;
                }
                span(std::min(q * (x + P), q * x1), std::max(q * (x + P), q * x1), std::max(top - 1.7f - S * 0.62f, gm + 1.0f), top - 1.7f, (int)x);
                deck(std::min(q * (x + P), q * x1), std::max(q * (x + P), q * x1));
            }
    }

    // ---------------- archbridge both s s height rise r g b: a footbridge hung from one leaning steel arch
    void archbridge() {
        const float H = arg(f, 0, 7.2f), rise = arg(f, 1, 17);
        const Col paint{arg(f, 2, 0.55f), arg(f, 3, 0.36f), arg(f, 4, 0.02f)}, white{0.66f, 0.67f, 0.67f}, steel{0.28f, 0.29f, 0.30f};
        const Vec2 p = ctx.track.pointAt(f.s0, 0), d = ctx.track.dirAt(f.s0);
        const Frame fr = {{p.x, ctx.track.heightAt(f.s0, 0), -p.y}, {-d.y, 0, -d.x}, {d.x, 0, -d.y}};  // x across, to the left
        const float hw = ctx.track.at(ctx.track.indexAt(f.s0)).halfWidth, x1 = ctx.track.barrierOffset(f.s0, 1, hw) + 3.0f, x0 = -ctx.track.barrierOffset(f.s0, -1, hw) - 3.0f;
        for (float x : {x0 - 4, x0, x1, x1 + 4})
            for (float z : {-3.0f, 11.0f}) if (!clear(fr.at(x, 0, z), 0.5f)) { std::fprintf(stderr, "venue: no room for the footbridge at %.0f\n", f.s0); return; }
        const Sink k = ctx.at(f.s0);
        gfx::MeshBuilder& mb = *k.solid;
        box(mb, fr, x0 - 3, x1 + 3, H, H + 0.45f, -1.7f, 1.7f, white, 0.9f);
        face(mb, fr.at(x0 - 3, H, -1.7f), fr.at(x1 + 3, H, -1.7f), fr.at(x1 + 3, H, 1.7f), fr.at(x0 - 3, H, 1.7f), {0, -1, 0}, mul(white, 0.6f));
        for (float z : {-1.7f, 1.62f}) {
            box(*k.glass, fr, x0 - 3, x1 + 3, H + 0.45f, H + 1.5f, z, z + 0.08f, {1, 1, 1}, 1);
            box(mb, fr, x0 - 3, x1 + 3, H + 1.5f, H + 1.6f, z - 0.03f, z + 0.11f, paint, 1);
        }
        // the arch: a square tube, thicker at its feet, leaning over the road
        const int N = 22;
        auto A = [&](int i, float a, float b) {
            const float t = (float)i / N, y = 4 * t * (1 - t) * rise, w = 0.95f - 0.35f * 4 * t * (1 - t);
            return fr.at(x0 - 1.5f + (x1 - x0 + 3.0f) * t, y - 0.5f + a * w, 3.4f - 2.6f * (y / rise) + b * w);
        };
        for (int i = 0; i < N; ++i) {
            static const float cs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            for (int q = 0; q < 4; ++q) {
                const float* u = cs[q];
                const float* v = cs[(q + 1) % 4];
                const Vector3 a = A(i, u[0], u[1]), b = A(i, v[0], v[1]), c = A(i + 1, v[0], v[1]), e = A(i + 1, u[0], u[1]);
                face(mb, a, b, c, e, (a + b) * 0.5f - A(i, 0, 0), mul(paint, q == 0 ? 0.8f : 1.0f));
            }
            const Vector3 m = A(i, 0, 0);
            if (i > 0 && m.y - fr.o.y > H + 2) {
                const float t = (float)i / N, x = x0 - 1.5f + (x1 - x0 + 3.0f) * t;
                for (float z : {-1.65f, 1.65f}) beam(*k.thin, m, fr.at(x, H + 0.4f, z), 0.07f, steel);
            }
        }
        // stairs and a lift shaft on both banks
        for (int q = 0; q < 2; ++q) {
            const float e = q ? x1 : x0, o = q ? 1.0f : -1.0f;
            box(mb, fr, std::min(e, e + o * 2.6f), std::max(e, e + o * 2.6f), -1.5f, H + 3.4f, -1.4f, 1.4f, white);
            box(mb, fr, std::min(e, e + o * 2.7f), std::max(e, e + o * 2.7f), H + 3.4f, H + 3.7f, -1.6f, 1.6f, paint, 1);
            face(*k.glass, fr.at(e + o * 0.4f, 1, -1.43f), fr.at(e + o * 2.2f, 1, -1.43f), fr.at(e + o * 2.2f, H + 3, -1.43f), fr.at(e + o * 0.4f, H + 3, -1.43f), fr.z * -1.0f, {1, 1, 1});
            for (int i = 0; i < 12; ++i) box(mb, fr, std::min(e, e + o * 2.4f), std::max(e, e + o * 2.4f), H * (11 - i) / 12.0f, H * (12 - i) / 12.0f, 1.4f + i * 0.75f, 2.15f + i * 0.75f, {0.36f, 0.36f, 0.35f});
        }
    }

    // ---------------- spire SIDE s s setback height r g b: a slim observation tower, three saucers on a concrete stem
    void spire() {
        const float H = arg(f, 1, 48);
        const Col band{arg(f, 2, 0.60f), arg(f, 3, 0.40f), arg(f, 4, 0.02f)}, cast{0.52f, 0.52f, 0.50f}, white{0.68f, 0.69f, 0.69f};
        Frame fr = frame(f.s0, arg(f, 0, 30));
        if (!settle(fr, -9, 9, -9, 9, 2.0f)) return;
        const Sink k = ctx.at(f.s0);
        const int N = 12;
        auto ring = [&](gfx::MeshBuilder& mb, float r0, float y0, float r1, float y1, Col c) {
            for (int j = 0; j < N; ++j) {
                const float a = 2 * PI * j / N, b = 2 * PI * (j + 1) / N;
                auto P = [&](float r, float y, float t) { return fr.at(std::cos(t) * r, y, std::sin(t) * r); };
                const Vector3 out = P(1, 0, 0.5f * (a + b)) - fr.o + Vector3{0, (r0 - r1) / std::max(0.1f, std::fabs(y1 - y0)), 0};
                face(mb, P(r0, y0, a), P(r0, y0, b), P(r1, y1, b), P(r1, y1, a), out, mul(c, j % 2 ? 0.96f : 1.0f), 0.9f, 1);
            }
        };
        ring(*k.solid, 9, -1, 8.6f, 4.2f, cast);
        ring(*k.glass, 8.62f, 1.0f, 8.62f, 3.3f, {1, 1, 1});
        ring(*k.solid, 9.4f, 4.2f, 0.2f, 5.2f, white);
        ring(*k.solid, 2.3f, 4.5f, 1.5f, H, cast);
        const float y[3] = {H * 0.62f, H * 0.78f, H * 0.94f}, r[3] = {5.0f, 6.4f, 4.4f};
        for (int q = 0; q < 3; ++q) {
            ring(*k.solid, 1.8f, y[q] - 1.6f, r[q], y[q], white);
            ring(*k.glass, r[q], y[q], r[q] + 0.35f, y[q] + 2.2f, {1, 1, 1});
            ring(*k.solid, r[q] + 0.6f, y[q] + 2.2f, r[q] + 0.6f, y[q] + 2.9f, band);
            ring(*k.solid, r[q] + 0.6f, y[q] + 2.9f, 1.0f, y[q] + 3.7f, white);
        }
        beam(*k.solid, fr.at(0, H, 0), fr.at(0, H + 12, 0), 0.35f, {0.5f, 0.05f, 0.03f});
        beam(*k.thin, fr.at(1.2f, H + 1, 0), fr.at(1.2f, H + 6, 0), 0.12f, white);
    }

    // ---------------- windmill SIDE s s setback height: a white weatherboarded mill with four sails
    void windmill() {
        const float H = arg(f, 1, 15);
        Frame fr = frame(f.s0, arg(f, 0, 35));
        if (!settle(fr, -6, 6, -9, 6, 2.0f)) return;
        fr = fr.turned(0.35f);
        const Sink k = ctx.at(f.s0);
        gfx::MeshBuilder& mb = *k.solid;
        const Col white{0.70f, 0.69f, 0.64f}, brick{0.22f, 0.085f, 0.050f}, tar{0.035f, 0.035f, 0.038f}, wood{0.55f, 0.54f, 0.50f};
        auto oct = [&](gfx::MeshBuilder& to, float r0, float y0, float r1, float y1, Col c) {
            for (int j = 0; j < 8; ++j) {
                const float a = (j - 0.5f) * PI / 4, b = (j + 0.5f) * PI / 4;
                auto P = [&](float r, float y, float t) { return fr.at(std::cos(t) * r, y, std::sin(t) * r); };
                face(to, P(r0, y0, a), P(r0, y0, b), P(r1, y1, b), P(r1, y1, a), P(1, 0.2f, 0.5f * (a + b)) - fr.o, mul(c, j % 2 ? 0.94f : 1.0f), 0.85f, 1);
            }
        };
        if (weathered) {
            oct(*k.walls.brick, 4.3f, -1.5f, 4.2f, 3.2f, {0.20f, 0.095f, 0.062f});
            oct(*k.walls.clad, 4.36f, 3.2f, 2.4f, H, {0.50f, 0.49f, 0.455f});
        } else oct(mb, 4.3f, -1.5f, 4.2f, 3.2f, brick);
        const int boards = 9;
        for (int q = 0; q < boards && !weathered; ++q) {
            const float y0 = 3.2f + (H - 3.2f) * q / boards, y1 = 3.2f + (H - 3.2f) * (q + 1) / boards;
            auto r = [&](float y) { return 4.3f - 1.9f * (y - 3.2f) / (H - 3.2f); };
            oct(mb, r(y0) + 0.06f, y0, r(y1), y1, mul(white, q % 2 ? 0.95f : 1.0f));
        }
        for (float zz : {5.3f}) box(mb, fr, -zz, zz, 3.9f, 4.05f, -zz, zz, wood, 1);
        for (float y : {5.6f, 9.0f}) face(*k.glass, fr.at(-0.5f, y, -4.15f + (y - 3.2f) * 0.13f), fr.at(0.5f, y, -4.15f + (y - 3.2f) * 0.13f), fr.at(0.5f, y + 1.2f, -4.0f + (y - 3.2f) * 0.13f), fr.at(-0.5f, y + 1.2f, -4.0f + (y - 3.2f) * 0.13f), fr.z * -1.0f, {1, 1, 1});
        hull(mb, fr, -2.5f, 2.5f, 2.9f, H, -0.7f, 0.7f, 2.3f, H + 2.7f, tar);
        const Vector3 hub = fr.at(0, H + 0.9f, -3.7f);
        beam(mb, fr.at(0, H + 0.9f, -2.0f), hub, 0.5f, tar);
        for (int q = 0; q < 4; ++q) {
            const float a = 0.55f + q * PI / 2;
            const Vector3 u = fr.x * std::cos(a) + Vector3{0, std::sin(a), 0}, v = fr.x * -std::sin(a) + Vector3{0, std::cos(a), 0};
            beam(mb, hub, hub + u * 9.0f, 0.22f, white);
            for (int m = 0; m < 9; ++m) beam(*k.thin, hub + u * (1.7f + m * 0.85f), hub + u * (1.7f + m * 0.85f) + v * 1.9f, 0.08f, white);
            beam(mb, hub + u * 1.6f + v * 1.9f, hub + u * 8.9f + v * 1.9f, 0.10f, white);
            face(mb, hub + u * 1.7f + v * 0.15f, hub + u * 8.6f + v * 0.15f, hub + u * 8.6f + v * 1.0f, hub + u * 1.7f + v * 1.0f, fr.z * -1.0f, mul(white, 0.92f));
        }
    }

    // ---------------- lighthouse SIDE s s setback height: red and white bands, a gallery and a lantern
    void lighthouse() {
        const float H = arg(f, 1, 30);
        Frame fr = frame(f.s0, arg(f, 0, 45));
        if (!settle(fr, -5, 5, -5, 5, 2.0f)) return;
        const Sink k = ctx.at(f.s0);
        if (weathered) return buildings::lighthouse(k.walls, {fr.o, fr.x, fr.z}, H);
        const int N = 12;
        auto ring = [&](gfx::MeshBuilder& mb, float r0, float y0, float r1, float y1, Col c) {
            for (int j = 0; j < N; ++j) {
                const float a = 2 * PI * j / N, b = 2 * PI * (j + 1) / N;
                auto P = [&](float r, float y, float t) { return fr.at(std::cos(t) * r, y, std::sin(t) * r); };
                face(mb, P(r0, y0, a), P(r0, y0, b), P(r1, y1, b), P(r1, y1, a), P(1, 0.15f + (r0 - r1) / std::max(0.2f, y1 - y0), 0.5f * (a + b)) - fr.o, c, 0.9f, 1);
            }
        };
        const Col red{0.45f, 0.025f, 0.02f}, white{0.70f, 0.70f, 0.68f};
        for (int q = 0; q < 5; ++q) ring(*k.solid, 3.6f - 0.32f * q, q ? H * q / 5 : -6.0f, 3.6f - 0.32f * (q + 1), H * (q + 1) / 5, q % 2 ? white : red);
        ring(*k.solid, 2.0f, H, 3.0f, H + 0.5f, white);
        ring(*k.solid, 3.0f, H + 0.5f, 0.2f, H + 0.6f, white);
        ring(*k.thin, 2.95f, H + 1.4f, 2.95f, H + 1.55f, red);
        ring(*k.glass, 1.5f, H + 0.5f, 1.5f, H + 3.2f, {1, 1, 1});
        ring(*k.solid, 1.9f, H + 3.2f, 0.1f, H + 5.0f, red);
        for (float y = 3; y < H - 3; y += H / 5) face(*k.solid, fr.at(-0.4f, y, -3.75f + y * 0.05f), fr.at(0.4f, y, -3.75f + y * 0.05f), fr.at(0.4f, y + 1.3f, -3.7f + y * 0.05f), fr.at(-0.4f, y + 1.3f, -3.7f + y * 0.05f), fr.z * -1.0f, {0.03f, 0.03f, 0.03f});
    }

    // ---------------- castle SIDE s s setback height: a keep, two round towers and a broken curtain wall on a knoll
    void castle() {
        const float H = arg(f, 1, 13);
        Frame fr = frame(f.s0, arg(f, 0, 90));
        if (!settle(fr, -20, 20, -4, 18, 3.0f)) return;
        fr.o.y += 1.0f;
        const Sink k = ctx.at(f.s0);
        gfx::MeshBuilder& mb = weathered ? *k.walls.stone : *k.solid;
        const Col stone = weathered ? Col{0.36f, 0.33f, 0.265f} : Col{0.40f, 0.34f, 0.25f}, tile{0.30f, 0.085f, 0.040f}, dark{0.03f, 0.028f, 0.025f};
        box(mb, fr, -6, 5, -6, H, 3, 13, stone);
        for (int i = 0; i < 6; ++i) for (float z : {3.0f, 12.3f}) box(mb, fr, -6 + i * 1.95f, -5 + i * 1.95f, H, H + 1.2f, z, z + 0.7f, mul(stone, 1.06f), 1);
        for (float x : {-4.0f, -0.8f, 2.4f}) for (float y : {4.5f, 8.5f}) face(mb, fr.at(x, y, 2.96f), fr.at(x + 0.9f, y, 2.96f), fr.at(x + 0.9f, y + 1.8f, 2.96f), fr.at(x, y + 1.8f, 2.96f), fr.z * -1.0f, dark);
        auto turret = [&](float x, float z, float r, float h, bool roof) {
            for (int j = 0; j < 10; ++j) {
                const float a = j * PI / 5, b = (j + 1) * PI / 5;
                auto P = [&](float q, float y, float t) { return fr.at(x + std::cos(t) * q, y, z + std::sin(t) * q); };
                const Vector3 out = P(1, 0, a + 0.3f) - fr.at(x, 0, z);
                face(mb, P(r, -6, a), P(r, -6, b), P(r * 0.94f, h, b), P(r * 0.94f, h, a), out, mul(stone, 0.9f + 0.14f * rnd(j, (int)x, 191)), 0.7f, 1);
                if (roof && weathered) continue;
                if (roof) tri(mb, P(r * 1.15f, h, a), P(r * 1.15f, h, b), fr.at(x, h + r * 2.1f, z), out + Vector3{0, 0.6f, 0}, mul(tile, j % 2 ? 0.9f : 1.0f));
                else if (j % 2) box(mb, fr, x + std::cos(a) * r * 0.9f - 0.4f, x + std::cos(a) * r * 0.9f + 0.4f, h, h + 1.0f, z + std::sin(a) * r * 0.9f - 0.4f, z + std::sin(a) * r * 0.9f + 0.4f, stone, 1);
            }
            if (roof && weathered) buildings::cone(*k.walls.tiles, fr.at(x, h - 0.1f, z), r * 1.15f, r * 2.1f, {0.175f, 0.070f, 0.044f});
        };
        turret(-17, 1, 3.2f, H * 0.85f, false);
        turret(7.5f, 5, 3.0f, H * 1.25f, true);
        turret(18, 3, 2.7f, H * 0.6f, false);
        for (int i = 0; i < 9; ++i) {  // the wall, broken down towards one end
            const float x = -15 + i * 3.6f, h = 5.5f - (i > 5 ? 0.9f * (i - 5) : 0) + 0.7f * rnd(i, 1, 192);
            box(mb, fr, x, x + 3.6f, -6, h, -0.6f, 0.6f, mul(stone, 0.9f + 0.15f * rnd(i, 2, 192)));
        }
        beam(mb, fr.at(7.5f, H * 1.25f + 6, 5), fr.at(7.5f, H * 1.25f + 10, 5), 0.12f, {0.5f, 0.5f, 0.5f});
    }

    // ---------------- banklights SIDE s0 s1 setback height spacing: tall curved poles leaning over the banking, a rack of lamps on each
    void banklights() {
        const float back = arg(f, 0, 2.5f), H = arg(f, 1, 26), sp = std::max(15.0f, arg(f, 2, 42));
        for (float d = sp * 0.5f; d < len; d += sp) {
            const float s = f.s0 + d;
            Frame fr = frame(s, back);
            if (pit(s) || !settle(fr, -0.8f, 0.8f, -0.8f, 0.8f, 0.6f)) continue;
            const Sink k = ctx.at(s);
            const Col white{0.62f, 0.63f, 0.63f}, dark{0.05f, 0.05f, 0.055f};
            box(*k.solid, fr, -0.8f, 0.8f, -0.5f, 0.7f, -0.8f, 0.8f, {0.40f, 0.39f, 0.36f});
            Vector3 prev = fr.o;
            for (int i = 1; i <= 7; ++i) {
                const float t = i / 7.0f;
                const Vector3 p = fr.at(0, H * std::sin(t * 1.35f) / std::sin(1.35f), -5.5f * t * t * t);
                beam(*k.solid, prev, p, 0.55f - 0.3f * t, white);
                prev = p;
            }
            Frame h = fr;
            h.o = prev;
            box(*k.solid, h, -2.6f, 2.6f, -0.35f, 0.35f, -1.1f, 0.4f, dark, 1);
            for (int i = 0; i < 6; ++i) face(*k.solid, h.at(-2.45f + i * 0.84f, -0.37f, -1.0f), h.at(-1.75f + i * 0.84f, -0.37f, -1.0f), h.at(-1.75f + i * 0.84f, -0.37f, 0.3f), h.at(-2.45f + i * 0.84f, -0.37f, 0.3f), {0, -1, 0}, {0.9f, 0.9f, 0.84f});
        }
    }

    // ---------------- tunnel SIDE s s setback: where the road to the infield dives under the track: a portal in a low
    // headwall, wing walls, a height bar; the approach lane climbs away from it (give it a "bank" line of -4 to stand in)
    void tunnel() {
        Frame fr = frame(f.s0, arg(f, 0, 15));
        if (!settle(fr, -9, 9, 0, 14, 0.8f)) return;
        const Sink k = ctx.at(f.s0);
        gfx::MeshBuilder& mb = *k.solid;
        const Col cast{0.42f, 0.41f, 0.38f}, dark{0.010f, 0.010f, 0.011f}, yellow{0.72f, 0.45f, 0.02f}, black{0.02f, 0.02f, 0.02f};
        box(mb, fr, -9, -3.6f, -1, 5.0f, -3.5f, 0.5f, cast);
        box(mb, fr, 3.6f, 9, -1, 5.0f, -3.5f, 0.5f, cast);
        box(mb, fr, -9.2f, 9.2f, 4.2f, 5.3f, -3.5f, 0.7f, mul(cast, 1.15f), 1);
        face(mb, fr.at(-3.6f, 0, -2.5f), fr.at(3.6f, 0, -2.5f), fr.at(3.6f, 4.3f, -2.5f), fr.at(-3.6f, 4.3f, -2.5f), fr.z, dark);
        for (float q : {-1.0f, 1.0f})
            for (int i = 0; i < 4; ++i) {
                const float x = q * (3.6f + i * 0.5f), h0 = 5 - i * 1.15f, h1 = 5 - (i + 1) * 1.15f;
                const Vector3 a = fr.at(x, -0.5f, 0.5f + i * 3.2f), b = fr.at(x + q * 0.5f, -0.5f, 0.5f + (i + 1) * 3.2f);
                face(mb, a, b, b + Vector3{0, h1 + 0.5f, 0}, a + Vector3{0, h0 + 0.5f, 0}, fr.x * -q, mul(cast, 0.9f));
            }
        for (int i = 0; i < 12; ++i) box(mb, fr, -3.6f + i * 0.6f, -3.0f + i * 0.6f, 3.75f, 4.2f, 0.7f, 0.8f, i % 2 ? yellow : black, 1);
        const std::vector<Vector3> road = {fr.at(0, 0, -2.4f), fr.at(0, 0, 2), fr.at(0, 0, 7), fr.at(1, 0, 13), fr.at(3, 0, 19), fr.at(6, 0, 26), fr.at(11, 0, 33), fr.at(17, 0, 39)};
        strip(road, 6.0f, 0, (int)f.s0);
    }

    // ---------------- runway SIDE s s setback turn length width: what is left of an airfield's runway, cracked concrete
    // bays with grass in the joints, worn centreline and numbers bars; anything the track has cut off is left out
    void runway() {
        const float turn = arg(f, 1, 20) * DEG2RAD, X = arg(f, 2, 300), W = arg(f, 3, 36), B = 6.0f;
        const Frame fr = frame(f.s0, arg(f, 0, 50)).turned(turn);
        const int nz = std::max(2, (int)(W / B));
        const Col slab{0.27f, 0.26f, 0.235f}, paint{0.55f, 0.55f, 0.52f};
        gfx::MeshBuilder* mb = ctx.at(f.s0).paint;
        for (int i = 0; i < (int)(X / B); ++i)
            for (int j = 0; j < nz; ++j) {
                const float x = -X * 0.5f + i * B, z = (j - nz * 0.5f) * B, wear = rnd(i / 3, j / 2, 201);
                const Vector3 q[4] = {fr.at(x, 0, z), fr.at(x + B, 0, z), fr.at(x + B, 0, z + B), fr.at(x, 0, z + B)};
                bool ok = rnd(i, j, 202) > (j == 0 || j == nz - 1 ? 0.22f : 0.03f) && !ctx.built(fr.at(x + B * 0.5f, 0, z + B * 0.5f));
                for (const Vector3& p : q) ok = ok && clear(p, 1.5f);
                if (!ok) continue;
                if (i % 40 == 0 && j == 0) mb = ctx.at(f.s0).paint;
                auto quad = [&](float x0, float x1, float z0, float z1, float up, Col c, float a) {
                    mb->reserve(4);
                    const int k = mb->add(dab(onGround(fr.at(x0, 0, z0), up), c, a));
                    mb->add(dab(onGround(fr.at(x1, 0, z0), up), c, a));
                    mb->add(dab(onGround(fr.at(x1, 0, z1), up), c, a));
                    mb->add(dab(onGround(fr.at(x0, 0, z1), up), c, a));
                    if (side > 0) { mb->tri(k, k + 1, k + 2); mb->tri(k, k + 2, k + 3); }
                    else { mb->tri(k, k + 2, k + 1); mb->tri(k, k + 3, k + 2); }
                };
                quad(x + 0.10f, x + B - 0.10f, z + 0.10f, z + B - 0.10f, 0.08f, mul(slab, 0.72f + 0.4f * rnd(i, j, 203)), 0.72f + 0.22f * wear);
                if (j == nz / 2 && (i / 4) % 2 == 0) quad(x, x + B, z - 0.45f, z + 0.45f, 0.10f, paint, 0.75f);
                if ((i < 5 && i > 0) || (i > (int)(X / B) - 6 && i < (int)(X / B) - 1)) quad(x, x + B, z + 1.6f, z + 3.6f, 0.10f, paint, 0.7f);
            }
    }

    // ---------------- aircraft SIDE s s setback turn scale: an old four-engined transport standing on the grass
    void aircraft() {
        Frame fr = frame(f.s0, arg(f, 0, 30)).turned(arg(f, 1, 25) * DEG2RAD);
        const float k0 = arg(f, 2, 1.0f);
        {
            Frame t = fr;
            if (!settle(t, -13 * k0, 13 * k0, -15 * k0, 15 * k0, 2.0f)) { std::fprintf(stderr, "venue: no room for the aircraft at %.0f\n", f.s0); return; }
            fr.o.y = t.o.y + 0.3f;
        }
        const Sink k = ctx.at(f.s0);
        gfx::MeshBuilder& mb = *k.solid;
        const Col silver{0.50f, 0.51f, 0.52f}, white{0.66f, 0.66f, 0.65f}, red{0.42f, 0.03f, 0.02f}, dark{0.03f, 0.03f, 0.034f};
        auto at = [&](float x, float y, float z) { return fr.at(x * k0, y * k0, z * k0); };
        struct St { float x, y, r; };
        static const St st[] = {{12.5f, 2.9f, 0.05f}, {11.8f, 3.0f, 0.75f}, {10.2f, 3.2f, 1.3f}, {7.5f, 3.4f, 1.6f}, {-3.0f, 3.5f, 1.6f}, {-8.5f, 4.0f, 1.1f}, {-12.5f, 4.5f, 0.35f}};
        const int N = 10;
        for (int i = 0; i < 6; ++i)
            for (int j = 0; j < N; ++j) {
                const float a = 2 * PI * j / N, b = 2 * PI * (j + 1) / N;
                auto P = [&](const St& s, float t) { return at(s.x, s.y + std::sin(t) * s.r, std::cos(t) * s.r); };
                const float up = std::sin(0.5f * (a + b));
                face(mb, P(st[i], a), P(st[i], b), P(st[i + 1], b), P(st[i + 1], a), P({0, 0, 1}, 0.5f * (a + b)) - at(0, 0, 0), up > 0.3f ? white : up > -0.1f ? red : silver);
            }
        for (float x = -5; x < 8; x += 1.5f) for (float z : {-1.0f, 1.0f}) face(*k.glass, at(x, 3.65f, z * 1.62f), at(x + 0.6f, 3.65f, z * 1.62f), at(x + 0.6f, 4.15f, z * 1.52f), at(x, 4.15f, z * 1.52f), fr.z * z, {1, 1, 1});
        hull(*k.glass, {at(9.6f, 4.05f, 0), fr.x, fr.z}, -0.9f, 0.9f, 0.85f, 0, -0.7f, 0.2f, 0.5f, 0.65f, {1, 1, 1}, 1);
        auto blade = [&](Vector3 rootF, Vector3 rootB, Vector3 tipF, Vector3 tipB, float th, Vector3 up, Col c) {
            face(mb, rootF, rootB, tipB, tipF, up, c);
            const Vector3 o = up * (-th);
            face(mb, rootF + o, rootB + o, tipB + o, tipF + o, up * -1.0f, mul(c, 0.7f));
            face(mb, rootF, tipF, tipF + o, rootF + o, fr.x, c);
            face(mb, rootB, tipB, tipB + o, rootB + o, fr.x * -1.0f, c);
            face(mb, tipF, tipB, tipB + o, tipF + o, tipF - rootF, c);
        };
        for (float q : {-1.0f, 1.0f}) {
            blade(at(4.0f, 2.8f, q * 1.2f), at(-0.8f, 2.8f, q * 1.2f), at(2.2f, 3.9f, q * 15.0f), at(0.4f, 3.9f, q * 15.0f), 0.3f * k0, {0, 1, 0}, silver);
            blade(at(-9.3f, 4.6f, q * 0.4f), at(-12.0f, 4.6f, q * 0.4f), at(-10.3f, 4.8f, q * 5.2f), at(-11.8f, 4.8f, q * 5.2f), 0.15f * k0, {0, 1, 0}, silver);
            for (float z : {4.8f, 9.2f}) {
                const float y = 2.6f + 0.08f * z;
                Frame e = {at(4.6f - 0.1f * z, y, q * z), fr.x, fr.z};
                hull(mb, {e.o, fr.x, fr.z}, -2.4f * k0, 1.4f * k0, 0.55f * k0, -0.55f * k0, -2.4f * k0, 1.2f * k0, 0.4f * k0, 0.6f * k0, silver);
                for (int m = 0; m < 3; ++m) {
                    const float t = m * 2 * PI / 3 + z;
                    beam(*k.thin, e.at(1.5f * k0, 0, 0), e.at(1.5f * k0, 1.9f * k0 * std::sin(t), 1.9f * k0 * std::cos(t)), 0.24f * k0, dark);
                }
            }
            beam(mb, at(2.2f, 2.8f, q * 4.6f), at(2.2f, 0.4f, q * 4.6f), 0.25f * k0, dark);
            drum(mb, {at(2.2f, 0, q * 4.6f), fr.x, fr.z}, 0, 0.35f * k0, 0, 0.62f * k0, 0.25f * k0, dark, silver);
        }
        face(mb, at(-9.0f, 5.0f, 0), at(-12.2f, 4.7f, 0), at(-12.6f, 9.4f, 0), at(-11.2f, 9.4f, 0), fr.z, red);
        beam(mb, at(9.5f, 2.2f, 0), at(9.5f, 0, 0), 0.25f * k0, dark);
        drum(mb, {at(9.5f, 0, 0), fr.x, fr.z}, 0, 0.2f * k0, 0, 0.45f * k0, 0.2f * k0, dark, silver);
    }
};

const char* const kKinds[] = {"dunes", "houses", "church", "hangar", "controltower", "camping", "stonewall", "turbines", "mast", "wingroof",
                              "lane", "patches", "earthbank", "pond", "depot", "scatter", "viaduct", "archbridge", "spire", "windmill", "lighthouse", "castle", "banklights",
                              "tunnel", "runway", "aircraft"};

}  // namespace

bool isKind(const std::string& kind) {
    return std::any_of(std::begin(kKinds), std::end(kKinds), [&](const char* k) { return kind == k; });
}

bool footprint(const Feature& f, float* from, float* to) {
    auto band = [&](float a, float b) { *from = a; *to = b; return true; };
    if (f.kind == "dunes") return band(arg(f, 0, 8) - 2.0f, arg(f, 0, 8) + arg(f, 1, 5) * 7.5f + 3.0f);
    if (f.kind == "houses") return band(arg(f, 0, 40) - 6.0f, arg(f, 0, 40) + 17.0f * arg(f, 2, 1) + 6.0f);
    if (f.kind == "church") return band(arg(f, 0, 90) - 10.0f, arg(f, 0, 90) + 18.0f);
    if (f.kind == "hangar") return band(arg(f, 0, 30) - 8.0f, arg(f, 0, 30) + arg(f, 1, 30) + 6.0f);
    if (f.kind == "controltower") return band(arg(f, 0, 30) - 8.0f, arg(f, 0, 30) + 14.0f);
    if (f.kind == "camping") return band(arg(f, 0, 25) - 3.0f, arg(f, 0, 25) + arg(f, 1, 30) + 3.0f);
    if (f.kind == "stonewall") return arg(f, 2, arg(f, 0, 9)) == arg(f, 0, 9) && band(arg(f, 0, 9) - 3.0f, arg(f, 0, 9) + 3.0f);
    if (f.kind == "lane") return std::fabs(arg(f, 1, arg(f, 0, 12)) - arg(f, 0, 12)) < 12.0f &&
                                 band(std::min(arg(f, 0, 12), arg(f, 1, arg(f, 0, 12))) - 3.0f, std::max(arg(f, 0, 12), arg(f, 1, arg(f, 0, 12))) + 3.0f + arg(f, 2, 3.4f) * 0.5f);
    if (f.kind == "earthbank") return band(arg(f, 0, 10) - 1.0f, arg(f, 0, 10) + 6.0f + arg(f, 2, 14));
    if (f.kind == "pond") return band(arg(f, 0, 25) - 5.0f, arg(f, 0, 25) + 2.4f * arg(f, 2, 12) + 5.0f);
    if (f.kind == "viaduct") return band(-1.0f, 160.0f);
    if (f.kind == "archbridge") return band(-1.0f, 9.0f);
    if (f.kind == "spire") return band(arg(f, 0, 30) - 13.0f, arg(f, 0, 30) + 13.0f);
    if (f.kind == "windmill") return band(arg(f, 0, 35) - 14.0f, arg(f, 0, 35) + 10.0f);
    if (f.kind == "lighthouse") return band(arg(f, 0, 45) - 8.0f, arg(f, 0, 45) + 8.0f);
    if (f.kind == "castle") return band(arg(f, 0, 90) - 20.0f, arg(f, 0, 90) + 25.0f);
    if (f.kind == "tunnel") return band(arg(f, 0, 15) - 4.0f, arg(f, 0, 15) + 30.0f);
    if (f.kind == "aircraft") return band(arg(f, 0, 30) - 17.0f, arg(f, 0, 30) + 17.0f);
    return false;
}

void build(const Ctx& ctx, const Feature& f, int side, bool weathered) {
    const float L = ctx.track.length();
    float len = L;
    if (f.s1 - f.s0 < L - 1.0f) {
        len = std::fmod(f.s1 - f.s0, L);
        if (len < 0) len += L;
    }
    Builder b{ctx, f, side, L, len, weathered};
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
    else if (f.kind == "lane") b.lane();
    else if (f.kind == "patches") b.patches();
    else if (f.kind == "earthbank") b.earthbank();
    else if (f.kind == "pond") b.pond();
    else if (f.kind == "depot") b.depot();
    else if (f.kind == "scatter") b.scatter();
    else if (f.kind == "spire") b.spire();
    else if (f.kind == "windmill") b.windmill();
    else if (f.kind == "lighthouse") b.lighthouse();
    else if (f.kind == "castle") b.castle();
    else if (f.kind == "banklights") b.banklights();
    else if (f.kind == "tunnel") b.tunnel();
    else if (f.kind == "runway") b.runway();
    else if (f.kind == "aircraft") b.aircraft();
    else if (f.kind == "viaduct" && side == 1) b.viaduct();  // (over the road: once, not once a side)
    else if (f.kind == "archbridge" && side == 1) b.archbridge();
}

}  // namespace venue_a
