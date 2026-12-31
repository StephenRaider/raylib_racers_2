// See buildings.hpp.
#include "buildings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include "raymath.h"

using gfx::MeshBuilder;
using gfx::Vertex;

namespace buildings {
namespace {

constexpr Col kFrameWhite{0.50f, 0.49f, 0.46f}, kAlu{0.20f, 0.205f, 0.21f}, kDark{0.035f, 0.035f, 0.037f}, kZinc{0.17f, 0.175f, 0.18f};

float rnd(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffffff) / 16777216.0f;
}
Col mul(Col c, float k) { return {c.r * k, c.g * k, c.b * k}; }

Vertex vtx(Vector3 p, Vector3 n, float u, float v, Col c, float ao) {
    Vertex q{};
    q.p = p;
    q.n = n;
    q.uv = {u, v};
    const auto b = [](float x) { return (unsigned char)std::clamp(x * 255.0f + 0.5f, 0.0f, 255.0f); };
    q.c[0] = b(c.r);
    q.c[1] = b(c.g);
    q.c[2] = b(c.b);
    q.c[3] = b(ao);
    return q;
}
// Four corners in order round it, facing `out`, with the texture from (u0, v0) at a to (u1, v1) at c. `shade`: the normal
// to light it with, when not its own.
void quad(MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 out, float u0, float v0, float u1, float v1, Col col, float aoA = 1, float aoC = 1,
          const Vector3* shade = nullptr) {
    Vector3 n = Vector3Normalize(Vector3CrossProduct(b - a, d - a));
    const bool flip = Vector3DotProduct(n, out) < 0;
    if (flip) n = n * -1.0f;
    if (shade) n = *shade;
    mb.reserve(4);
    const int i = mb.add(vtx(a, n, u0, v0, col, aoA));
    mb.add(vtx(b, n, u1, v0, col, aoA));
    mb.add(vtx(c, n, u1, v1, col, aoC));
    mb.add(vtx(d, n, u0, v1, col, aoC));
    if (flip) { mb.tri(i, i + 2, i + 1); mb.tri(i, i + 3, i + 2); }
    else { mb.tri(i, i + 1, i + 2); mb.tri(i, i + 2, i + 3); }
}
// a gable: from x0 to x1 on the wall at height y, its point at (xm, y + rise)
void gable(MeshBuilder& mb, const Face& f, float x0, float x1, float xm, float y, float rise, Col c) {
    mb.reserve(3);
    const bool flip = Vector3DotProduct(Vector3CrossProduct(f.u, {0, 1, 0}), f.n) < 0;
    const int i = mb.add(vtx(f.at(x0, y, 0), f.n, f.uo + x0, f.vo + y, c, 1));
    mb.add(vtx(f.at(x1, y, 0), f.n, f.uo + x1, f.vo + y, c, 1));
    mb.add(vtx(f.at(xm, y + rise, 0), f.n, f.uo + xm, f.vo + y + rise, c, 1));
    if (flip) mb.tri(i, i + 2, i + 1);
    else mb.tri(i, i + 1, i + 2);
}
// one pane of glass, set a hair out of true, as they are
void pane(const Sink& k, const Face& f, float x0, float x1, float y0, float y1, float out, int seed, float lit, float blinds) {
    const Vector3 n = Vector3Normalize(f.n + f.u * (0.035f * (rnd(seed, 1, 71) - 0.5f)) + Vector3{0, 0.030f * (rnd(seed, 2, 71) - 0.5f), 0});
    const bool on = rnd(seed, 3, 71) < lit;
    const float dim = 0.55f + 0.75f * rnd(seed, 4, 71);
    const Col c = on ? mul({0.125f, 0.120f, 0.108f}, dim) : mul({0.100f, 0.124f, 0.138f}, dim);
    MeshBuilder& mb = on ? *k.lit : *k.pane;
    float top = y1;
    if (rnd(seed, 5, 71) < blinds) {  // a blind or a curtain, let down this far
        top = y1 - (y1 - y0) * (0.15f + 0.75f * rnd(seed, 6, 71));
        const float g = 0.24f + 0.16f * rnd(seed, 7, 71);
        quad(*k.pane, f.at(x0, top, out), f.at(x1, top, out), f.at(x1, y1, out), f.at(x0, y1, out), f.n, x0, top, x1, y1, {g, g * 0.97f, g * 0.90f}, 1, 0.8f, &n);
    }
    quad(mb, f.at(x0, y0, out), f.at(x1, y0, out), f.at(x1, top, out), f.at(x0, top, out), f.n, x0, y0, x1, top, c, 1, 0.75f, &n);
}

struct Sides { Face front, back, left, right; };  // of a block; x runs from 0 along each
Sides sides(const Frame& f, float x0, float x1, float z0, float z1, float uo) {
    return {{f.at(x0, 0, z0), f.x, f.z * -1.0f, uo, 0}, {f.at(x0, 0, z1), f.x, f.z, uo + 31.7f, 0},
            {f.at(x0, 0, z0), f.z, f.x * -1.0f, uo + 57.3f, 0}, {f.at(x1, 0, z0), f.z, f.x, uo + 83.9f, 0}};
}

}  // namespace

void rect(MeshBuilder& mb, const Face& f, float x0, float x1, float y0, float y1, float out, Col c, float aoLow, float aoHigh) {
    quad(mb, f.at(x0, y0, out), f.at(x1, y0, out), f.at(x1, y1, out), f.at(x0, y1, out), f.n, f.uo + x0, f.vo + y0, f.uo + x1, f.vo + y1, c, aoLow, aoHigh);
}
void slab(MeshBuilder& mb, const Face& f, float x0, float x1, float y0, float y1, float o0, float o1, Col c, float ao) {
    rect(mb, f, x0, x1, y0, y1, o1, c, ao, 1);
    const float d = o1 - o0;
    quad(mb, f.at(x0, y1, o1), f.at(x1, y1, o1), f.at(x1, y1, o0), f.at(x0, y1, o0), {0, 1, 0}, f.uo + x0, 0, f.uo + x1, d, c);
    quad(mb, f.at(x0, y0, o1), f.at(x1, y0, o1), f.at(x1, y0, o0), f.at(x0, y0, o0), {0, -1, 0}, f.uo + x0, 0, f.uo + x1, d, c, 0.75f, 0.5f);
    quad(mb, f.at(x0, y0, o0), f.at(x0, y0, o1), f.at(x0, y1, o1), f.at(x0, y1, o0), f.u * -1.0f, 0, f.vo + y0, d, f.vo + y1, c, ao, 1);
    quad(mb, f.at(x1, y0, o0), f.at(x1, y0, o1), f.at(x1, y1, o1), f.at(x1, y1, o0), f.u, 0, f.vo + y0, d, f.vo + y1, c, ao, 1);
}
void wall(MeshBuilder& mb, const Face& f, float x0, float x1, float y0, float y1, Col c) {
    const float foot = std::min(1.3f, y1);
    if (y0 < 0) rect(mb, f, x0, x1, y0, 0, 0, c, 0.6f, 0.6f);
    rect(mb, f, x0, x1, std::max(y0, 0.0f), foot, 0, c, 0.6f, 1);
    if (y1 > foot) rect(mb, f, x0, x1, foot, y1, 0, c);
}
void glazing(const Sink& k, const Face& f, float x0, float x1, float y0, float y1, float out, float w, Col frame, int seed, float lit, float blinds) {
    const int n = std::max(1, (int)std::lround((x1 - x0) / w));
    const float p = (x1 - x0) / n;
    for (int i = 0; i < n; ++i) pane(k, f, x0 + p * i, x0 + p * (i + 1), y0, y1, out, seed * 97 + i, lit, blinds);
    for (int i = 0; i <= n; ++i) {
        const float x = std::clamp(x0 + p * i, x0 + 0.03f, x1 - 0.03f);
        slab(*k.thin, f, x - 0.03f, x + 0.03f, y0, y1, out, out + 0.07f, frame);
    }
    for (float y : {y0, y1}) slab(*k.thin, f, x0 - 0.03f, x1 + 0.03f, y - 0.05f, y + 0.05f, out - 0.02f, out + 0.09f, frame);
}
void window(const Sink& k, const Face& f, float x, float y, float w, float h, int nx, int ny, Col frame, int seed, float lit) {
    // the shadow of the reveal, the frame, the panes between its bars, the sill
    rect(*k.plaster, f, x - 0.05f, x + w + 0.05f, y - 0.03f, y + h + 0.06f, 0.012f, kDark);
    rect(*k.plaster, f, x, x + w, y, y + h, 0.025f, frame, 0.95f, 0.7f);
    const float b = 0.055f, pw = (w - b * (nx + 1)) / nx, ph = (h - b * (ny + 1)) / ny;
    const bool on = rnd(seed, 1, 73) < lit;
    const float curtain = rnd(seed, 2, 73) < 0.35f ? 0.8f : 0.05f;
    for (int i = 0; i < nx; ++i)
        for (int j = 0; j < ny; ++j)
            pane(k, f, x + b + (pw + b) * i, x + b + (pw + b) * i + pw, y + b + (ph + b) * j, y + b + (ph + b) * j + ph, 0.035f, seed * 31 + i * 7 + j, on ? 1.0f : 0.0f, ny > 1 ? 0.0f : curtain);
    slab(*k.plaster, f, x - 0.10f, x + w + 0.10f, y - 0.12f, y - 0.02f, 0, 0.10f, {0.30f, 0.29f, 0.27f});
}
void door(const Sink& k, const Face& f, float x, float y, float w, float h, Col c, Col frame) {
    rect(*k.plaster, f, x - 0.08f, x + w + 0.08f, y, y + h + 0.08f, 0.015f, frame, 0.6f, 0.8f);
    rect(*k.clad, f, x, x + w, y + 0.02f, y + h, 0.03f, c, 0.7f, 0.85f);
}
void box(MeshBuilder& mb, const Frame& f, float x0, float x1, float y0, float y1, float z0, float z1, Col c, float ao) {
    const Sides s = sides(f, x0, x1, z0, z1, x0 * 1.7f + y0 * 0.9f);
    rect(mb, s.front, 0, x1 - x0, y0, y1, 0, c, ao, 1);
    rect(mb, s.back, 0, x1 - x0, y0, y1, 0, c, ao, 1);
    rect(mb, s.left, 0, z1 - z0, y0, y1, 0, c, ao, 1);
    rect(mb, s.right, 0, z1 - z0, y0, y1, 0, c, ao, 1);
    quad(mb, f.at(x0, y1, z0), f.at(x1, y1, z0), f.at(x1, y1, z1), f.at(x0, y1, z1), {0, 1, 0}, f.o.x + x0, f.o.z + z0, f.o.x + x1, f.o.z + z1, c);
}
void beam(MeshBuilder& mb, Vector3 a, Vector3 b, float w, Col c) {
    const Vector3 d = Vector3Normalize(b - a);
    const Vector3 s = Vector3Normalize(Vector3CrossProduct(d, std::fabs(d.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0})) * (w * 0.5f);
    const Vector3 t = Vector3Normalize(Vector3CrossProduct(d, s)) * (w * 0.5f);
    const Vector3 o[4] = {s + t, t - s, s * -1.0f - t, s - t};
    const float len = Vector3Distance(a, b);
    for (int k = 0; k < 4; ++k) quad(mb, a + o[k], a + o[(k + 1) % 4], b + o[(k + 1) % 4], b + o[k], o[k] + o[(k + 1) % 4], k * w, 0, (k + 1) * w, len, c);
}

// A roof of two slopes over x0..x1 (its ridge along x) by z0..z1, from the eaves at height h, with its verges and gutters.
static void pitched(const Sink& k, const Frame& f, float x0, float x1, float z0, float z1, float h, float rise, Col tile, Col trim, float uo) {
    const float o = 0.35f, zm = 0.5f * (z0 + z1), half = zm - z0, drop = o * rise / half, slope = std::sqrt((half + o) * (half + o) + (rise + drop) * (rise + drop));
    for (int s = 0; s < 2; ++s) {
        const float ze = s ? z1 + o : z0 - o, ye = h - drop;
        quad(*k.tiles, f.at(x0 - o, ye, ze), f.at(x1 + o, ye, ze), f.at(x1 + o, h + rise, zm), f.at(x0 - o, h + rise, zm), {0, 1, 0}, uo + s * 37.0f, 0, uo + s * 37.0f + x1 - x0 + 2 * o, slope, tile, 0.95f, 1);
        beam(*k.thin, f.at(x0 - o, ye, ze), f.at(x1 + o, ye, ze), 0.13f, kZinc);
        for (float x : {x0 - o, x1 + o}) beam(*k.plaster, f.at(x, ye - 0.05f, ze), f.at(x, h + rise - 0.05f, zm), 0.17f, trim);
    }
    beam(*k.tiles, f.at(x0 - o, h + rise + 0.02f, zm), f.at(x1 + o, h + rise + 0.02f, zm), 0.24f, mul(tile, 0.8f));
}

void house(const Sink& k, const Frame& f, float w, float d, float h, int seed) {
    const auto R = [&](int i) { return rnd(seed, i, 75); };
    const Col bricks[] = {{0.255f, 0.105f, 0.062f}, {0.185f, 0.088f, 0.058f}, {0.30f, 0.155f, 0.090f}, {0.29f, 0.215f, 0.135f}, {0.145f, 0.085f, 0.065f}};
    const Col renders[] = {{0.52f, 0.485f, 0.40f}, {0.46f, 0.42f, 0.34f}, {0.52f, 0.505f, 0.465f}, {0.46f, 0.38f, 0.26f}};
    const Col roofs[] = {{0.235f, 0.082f, 0.042f}, {0.165f, 0.068f, 0.041f}, {0.060f, 0.062f, 0.066f}, {0.105f, 0.062f, 0.047f}, {0.20f, 0.085f, 0.048f}};
    const Col doors[] = {{0.028f, 0.055f, 0.045f}, {0.030f, 0.038f, 0.065f}, {0.13f, 0.030f, 0.024f}, {0.10f, 0.062f, 0.038f}};
    const bool brick = R(1) < 0.62f, across = R(2) < 0.42f;  // across: the gable to the street
    const float shade = 0.85f + 0.25f * R(3), uo = 90.0f * R(4);
    const Col wc = mul(brick ? bricks[(int)(R(5) * 5)] : renders[(int)(R(5) * 4)], shade), rc = mul(roofs[(int)(R(6) * 5)], 0.85f + 0.3f * R(7));
    const Col trim = mul(kFrameWhite, 0.8f + 0.25f * R(8)), dc = doors[(int)(R(9) * 4)];
    MeshBuilder& wm = brick ? *k.brick : *k.plaster;
    // its own axes: the ridge along x, centred
    Frame g{f.at(0, 0, d * 0.5f), across ? f.z : f.x, across ? f.x * -1.0f : f.z};
    const float lx = (across ? d + 2.0f * R(10) : w) * 0.5f, lz = (across ? w * 0.82f : d) * 0.5f, rise = lz * (0.85f + 0.30f * R(11));
    const Sides s = sides(g, -lx, lx, -lz, lz, uo);
    const float height = std::max(3.1f, h * (across ? 0.92f : 0.85f));
    const int floors = height > 5.3f ? 2 : 1;
    int n = 0;
    for (const Face* side : {&s.front, &s.back, &s.left, &s.right}) {
        const bool end = n >= 2;
        const float len = end ? 2 * lz : 2 * lx;
        wall(wm, *side, 0, len, -2.0f, height, wc);
        if (brick) rect(*k.plaster, *side, 0, len, -0.5f, 0.35f, 0.02f, {0.16f, 0.155f, 0.145f}, 0.6f, 0.8f);
        if (end) {
            gable(wm, *side, 0, len, lz, height, rise, wc);
            window(k, *side, lz - 0.45f, height + 0.35f, 0.9f, std::min(1.25f, rise * 0.4f), 2, 1, trim, seed * 7 + n);
        }
        const int cols = std::max(2, (int)(len / 2.9f)), doorAt = n % 2 == 0 ? (int)(rnd(seed, n, 76) * cols) : -1;
        for (int fl = 0; fl < floors; ++fl)
            for (int i = 0; i < cols; ++i) {
                const float xc = len * (i + 0.5f) / cols, y = 0.85f + fl * 2.75f;
                if (fl == 0 && i == doorAt) {
                    door(k, *side, xc - 0.5f, 0.05f, 1.0f, 2.15f, dc, trim);
                    if (R(12) < 0.6f) slab(*k.plaster, *side, xc - 0.85f, xc + 0.85f, 2.45f, 2.58f, 0, 0.75f, trim);
                    continue;
                }
                if (rnd(seed * 5 + n, i + fl * 9, 77) < 0.13f) continue;  // (a blank stretch of wall)
                const bool wide = fl == 0 && R(13) < 0.6f;
                const float ww = wide ? 1.75f : 1.1f, wh = std::min(1.45f, height - y - 0.3f);
                window(k, *side, xc - ww * 0.5f, y, ww, wh, wide ? 3 : 2, R(14) < 0.45f ? 2 : 1, trim, seed * 13 + n * 40 + fl * 10 + i);
                if (brick) rect(*k.brick, *side, xc - ww * 0.5f - 0.12f, xc + ww * 0.5f + 0.12f, y + wh + 0.05f, y + wh + 0.28f, 0.015f, mul(wc, 0.72f));
            }
        // a downpipe at one corner
        if (!end) beam(*k.thin, side->at(0.15f, 0, 0.08f), side->at(0.15f, height - 0.05f, 0.08f), 0.09f, kZinc);
        ++n;
    }
    pitched(k, g, -lx, lx, -lz, lz, height, rise, rc, trim, uo);
    // chimneys, one or two
    for (int q = 0; q < (R(15) < 0.4f ? 2 : 1); ++q) {
        const float x = q ? -lx * 0.7f : lx * (0.45f + 0.35f * R(16)), z = lz * 0.18f;
        box(*k.brick, g, x - 0.38f, x + 0.38f, height + rise * 0.4f, height + rise + 0.95f, z - 0.30f, z + 0.30f, brick ? mul(wc, 0.8f) : bricks[1], 1);
        box(*k.plaster, g, x - 0.44f, x + 0.44f, height + rise + 0.95f, height + rise + 1.05f, z - 0.36f, z + 0.36f, {0.22f, 0.215f, 0.20f}, 1);
        for (float p : {-0.17f, 0.17f}) beam(*k.thin, g.at(x + p, height + rise + 1.0f, z), g.at(x + p, height + rise + 1.4f, z), 0.17f, {0.20f, 0.075f, 0.045f});
    }
    // a low garden wall or a clipped hedge to the street
    {
        const float zg = -3.6f - 1.2f * R(19), gap = -w * 0.5f + w * (0.25f + 0.5f * R(20)), H = R(21) < 0.5f ? 0.85f : 1.25f;
        const bool hedge = R(21) >= 0.5f;
        const Col gc = hedge ? Col{0.034f, 0.052f, 0.020f} : mul(bricks[(int)(R(22) * 5)], 0.85f);
        MeshBuilder& gm = hedge ? *k.plaster : *k.brick;
        const float th = hedge ? 0.35f : 0.12f;
        for (const auto& [a, b] : {std::pair{-w * 0.5f - 0.8f, gap - 0.6f}, std::pair{gap + 0.6f, w * 0.5f + 0.8f}})
            if (b - a > 0.5f) box(gm, f, a, b, -1.5f, H, zg - th, zg + th, gc, 0.6f);
        for (float x : {-w * 0.5f - 0.8f, w * 0.5f + 0.8f}) box(gm, f, x - th, x + th, -1.5f, H, zg, 0.5f, gc, 0.6f);
    }
    // dormers in the roof
    if (R(17) < 0.55f && rise > 2.4f)
        for (int e = 0; e < 2; ++e) {
            const float dir = e ? 1.0f : -1.0f, x = lx * (R(18 + e) - 0.5f) * 0.9f, y0 = height + rise * 0.18f, y1 = y0 + 1.45f;
            const float zf = dir * lz * 0.84f, zb = dir * lz * std::max(0.05f, 1.0f - (y1 - height) / rise);
            const Face df{g.at(x - 0.95f, 0, zf), g.x, g.z * dir, uo, 0};
            rect(*k.clad, df, 0, 1.9f, y0 - 0.3f, y1, 0, trim);
            for (float q : {-0.95f, 0.95f}) quad(*k.clad, g.at(x + q, y0 - 0.3f, zf), g.at(x + q, y0 - 0.3f, zb), g.at(x + q, y1, zb), g.at(x + q, y1, zf), g.x * q, 0, 0, std::fabs(zf - zb), y1 - y0, mul(kZinc, 0.9f));
            window(k, df, 0.2f, y0 + 0.1f, 1.5f, 1.1f, 2, 1, trim, seed * 3 + e);
            box(*k.plaster, g, x - 1.1f, x + 1.1f, y1, y1 + 0.13f, std::min(zf + dir * 0.15f, zb), std::max(zf + dir * 0.15f, zb), kZinc, 1);
        }
}

void church(const Sink& k, const Frame& f, int seed) {
    const Col brick{0.205f, 0.098f, 0.062f}, stone{0.34f, 0.32f, 0.27f}, slate{0.058f, 0.063f, 0.072f};
    // the nave: lancet windows between buttresses under a steep slate roof
    const float hw = 9.5f, D = 9.0f, h = 7.0f;
    const Sides s = sides(f, -hw, hw, 0, D, 11.0f);
    for (const Face* side : {&s.front, &s.back, &s.left, &s.right}) wall(*k.brick, *side, 0, side == &s.left || side == &s.right ? D : 2 * hw, -2, h, brick);
    for (const Face* side : {&s.left, &s.right}) gable(*k.brick, *side, 0, D, D * 0.5f, h, 6.2f, brick);
    pitched(k, f, -hw, hw, 0, D, h, 6.2f, slate, stone, 5.0f);
    for (const Face* side : {&s.front, &s.back})
        for (int i = 0; i < 6; ++i) {
            const float x = 2 * hw * i / 5.0f;
            slab(*k.brick, *side, std::max(0.0f, x - 0.35f), std::min(2 * hw, x + 0.35f), -1, h - 1.2f, 0, 0.65f, mul(brick, 0.9f), 0.7f);
            if (i < 5) {
                window(k, *side, x + 1.25f, 2.0f, 1.3f, 3.3f, 2, 5, stone, seed + i, 0.0f);
                gable(*k.plaster, {side->at(0, 0, 0.03f), side->u, side->n}, x + 1.2f, x + 2.6f, x + 1.9f, 5.35f, 0.8f, stone);
            }
        }
    // the tower: string courses, belfry louvres, clocks, a slate spire with a weathercock
    Frame t = f;
    t.o = f.at(-12.2f, 0, 2.0f);
    const float W = 5.4f, H = 19.0f;
    const Sides ts = sides(t, -W * 0.5f, W * 0.5f, 0, W, 47.0f);
    for (const Face* side : {&ts.front, &ts.back, &ts.left, &ts.right}) {
        wall(*k.brick, *side, 0, W, -2, H, mul(brick, 1.06f));
        for (float y : {5.6f, 11.6f, 18.6f}) slab(*k.plaster, *side, -0.12f, W + 0.12f, y, y + 0.35f, 0, 0.13f, stone);
        for (float x : {0.0f, W - 0.7f}) slab(*k.brick, *side, x, x + 0.7f, -1, 11.6f, 0, 0.3f, mul(brick, 0.95f), 0.7f);
        for (float x : {1.05f, 3.05f}) {
            rect(*k.plaster, *side, x - 0.1f, x + 1.4f, 14.7f, 18.1f, 0.02f, stone);
            for (int j = 0; j < 6; ++j) slab(*k.clad, *side, x, x + 1.3f, 14.85f + j * 0.52f, 15.15f + j * 0.52f, 0.02f, 0.10f, {0.075f, 0.070f, 0.062f});
        }
        rect(*k.plaster, *side, W * 0.5f - 0.95f, W * 0.5f + 0.95f, 12.35f, 14.25f, 0.03f, {0.42f, 0.41f, 0.38f});
        rect(*k.plaster, *side, W * 0.5f - 0.80f, W * 0.5f + 0.80f, 12.50f, 14.10f, 0.045f, {0.030f, 0.034f, 0.045f});
        rect(*k.thin, *side, W * 0.5f - 0.04f, W * 0.5f + 0.04f, 13.25f, 14.0f, 0.06f, {0.45f, 0.36f, 0.12f});
        rect(*k.thin, *side, W * 0.5f, W * 0.5f + 0.5f, 13.26f, 13.34f, 0.06f, {0.45f, 0.36f, 0.12f});
        window(k, *side, W * 0.5f - 0.45f, 7.4f, 0.9f, 2.4f, 1, 4, stone, seed + 50, 0.0f);
    }
    const Vector3 tip = t.at(0, 33, W * 0.5f);
    const float e = 0.35f;
    const Vector3 c[4] = {t.at(-W * 0.5f - e, H, -e), t.at(W * 0.5f + e, H, -e), t.at(W * 0.5f + e, H, W + e), t.at(-W * 0.5f - e, H, W + e)};
    for (int i = 0; i < 4; ++i) {
        const Vector3 a = c[i], b = c[(i + 1) % 4], top = Vector3Lerp((a + b) * 0.5f, tip, 1.0f);
        quad(*k.tiles, a, b, top + (b - a) * 0.004f, top - (b - a) * 0.004f, (a + b) * 0.5f - t.at(0, H, W * 0.5f), i * 13.0f, 0, i * 13.0f + W, 14.3f, slate, 0.95f, 1);
    }
    beam(*k.thin, tip - Vector3{0, 0.3f, 0}, tip + Vector3{0, 1.8f, 0}, 0.09f, kDark);
    beam(*k.thin, tip + Vector3{0, 1.2f, 0} - t.x * 0.5f, tip + Vector3{0, 1.2f, 0} + t.x * 0.5f, 0.09f, {0.35f, 0.26f, 0.08f});
}

void lighthouse(const Sink& k, const Frame& f, float H) {
    const int N = 28;
    const auto P = [&](float r, float y, float a) { return f.at(std::cos(a) * r, y, std::sin(a) * r); };
    const auto dir = [&](float a, float y) { return Vector3Normalize(P(1, y, a) - f.o); };
    // round and smoothly lit: every corner has its own normal
    const auto ring = [&](MeshBuilder& mb, float r0, float y0, float r1, float y1, Col c, float ao = 1.0f) {
        const float lift = (r0 - r1) / std::max(0.05f, std::fabs(y1 - y0)), ru = std::max(r0, r1);
        for (int j = 0; j < N; ++j) {
            const float a = 2 * PI * j / N, b = 2 * PI * (j + 1) / N;
            const float up = std::clamp(lift, -20.0f, 20.0f);
            mb.reserve(4);
            const float v0 = y0, v1 = y0 + std::max(std::fabs(y1 - y0), std::fabs(r1 - r0));
            const int i = mb.add(vtx(P(r0, y0, a), dir(a, up), a * ru, v0, c, ao));
            mb.add(vtx(P(r0, y0, b), dir(b, up), b * ru, v0, c, ao));
            mb.add(vtx(P(r1, y1, b), dir(b, up), b * ru, v1, c, 1));
            mb.add(vtx(P(r1, y1, a), dir(a, up), a * ru, v1, c, 1));
            if (Vector3DotProduct(Vector3CrossProduct(P(r0, y0, b) - P(r0, y0, a), P(r1, y1, a) - P(r0, y0, a)), dir(0.5f * (a + b), up)) < 0) { mb.tri(i, i + 2, i + 1); mb.tri(i, i + 3, i + 2); }
            else { mb.tri(i, i + 1, i + 2); mb.tri(i, i + 2, i + 3); }
        }
    };
    const Col red{0.285f, 0.040f, 0.030f}, white{0.50f, 0.49f, 0.45f}, stone{0.20f, 0.19f, 0.17f};
    const auto radius = [&](float y) { return 3.7f - 1.55f * std::pow(std::max(0.0f, y) / H, 0.8f); };  // wider at the foot
    ring(*k.brick, 4.15f, -6, 4.15f, 1.0f, {0.17f, 0.092f, 0.066f}, 0.65f);
    ring(*k.plaster, 4.25f, 1.0f, 4.25f, 1.2f, stone);
    ring(*k.plaster, 4.25f, 1.2f, 3.6f, 1.25f, stone);
    for (int q = 0; q < 10; ++q) {
        const float y0 = H * q / 10, y1 = H * (q + 1) / 10;
        ring(*k.plaster, radius(y0), y0, radius(y1), y1, (q / 2) % 2 ? white : red, q ? 1.0f : 0.65f);
    }
    // the gallery on its corbel, with a railing; the lantern, its bars and its copper roof
    const float r = radius(H);
    ring(*k.plaster, r, H - 0.7f, r + 1.0f, H, white);
    ring(*k.plaster, r + 1.0f, H, r + 1.0f, H + 0.25f, stone);
    ring(*k.plaster, r + 1.0f, H + 0.25f, 0.3f, H + 0.27f, stone);
    for (int j = 0; j < N; ++j) {
        const float a = 2 * PI * j / N, b = 2 * PI * (j + 1) / N;
        beam(*k.thin, P(r + 0.93f, H + 0.25f, a), P(r + 0.93f, H + 1.35f, a), 0.045f, kDark);
        for (float y : {0.75f, 1.35f}) beam(*k.thin, P(r + 0.93f, H + y, a), P(r + 0.93f, H + y, b), 0.05f, kDark);
    }
    ring(*k.plaster, 1.55f, H + 0.25f, 1.55f, H + 1.0f, white);
    ring(*k.pane, 1.5f, H + 1.0f, 1.5f, H + 3.1f, {0.09f, 0.10f, 0.10f});
    for (int j = 0; j < 12; ++j) beam(*k.thin, P(1.53f, H + 1.0f, j * PI / 6), P(1.53f, H + 3.1f, j * PI / 6), 0.07f, {0.30f, 0.05f, 0.04f});
    ring(*k.plaster, 1.85f, H + 3.05f, 1.75f, H + 3.25f, {0.16f, 0.032f, 0.026f});
    ring(*k.plaster, 1.8f, H + 3.25f, 1.1f, H + 4.2f, {0.10f, 0.155f, 0.125f});
    ring(*k.plaster, 1.1f, H + 4.2f, 0.12f, H + 4.7f, {0.10f, 0.155f, 0.125f});
    beam(*k.thin, f.at(0, H + 4.6f, 0), f.at(0, H + 6.2f, 0), 0.08f, kDark);
    // windows winding up with the stairs, and the door, all facing the way they stand
    for (int q = 0; q < 6; ++q) {
        const float y = 3.6f + q * (H - 7.0f) / 5.5f, a = -PI * 0.5f + q * 0.62f - 1.2f;
        const Vector3 n = Vector3Normalize(P(1, 0, a) - f.o), u = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, n));
        window(k, {f.o + n * (radius(y) + 0.02f) - u * 0.45f, u, n}, 0, y, 0.9f, 1.35f, 2, 2, kFrameWhite, q, 0.4f);
    }
    const Face front{f.at(-0.7f, 0, -4.18f), f.x, f.z * -1.0f};
    door(k, front, 0, 0.0f, 1.4f, 2.3f, {0.028f, 0.05f, 0.042f}, stone);
}

void cabin(const Sink& k, const Frame& f, int seed) {
    const Col skins[] = {{0.36f, 0.355f, 0.33f}, {0.13f, 0.17f, 0.135f}, {0.27f, 0.285f, 0.29f}, {0.31f, 0.265f, 0.19f}};
    const Col c = mul(skins[(int)(rnd(seed, 1, 81) * 4)], 0.85f + 0.3f * rnd(seed, 2, 81)), rim = mul(c, 0.55f);
    const float X = 3.6f, Z = 1.45f, uo = 80.0f * rnd(seed, 3, 81);
    const Sides s = sides(f, -X, X, -Z, Z, uo);
    int n = 0;
    for (const Face* side : {&s.front, &s.back, &s.left, &s.right}) {
        const float len = n < 2 ? 2 * X : 2 * Z;
        rect(*k.clad, *side, 0, len, 0.25f, 1.0f, 0, c, 0.62f, 1);
        rect(*k.clad, *side, 0, len, 1.0f, 2.85f, 0, c);
        for (float x : {0.0f, len - 0.12f}) slab(*k.plaster, *side, x, x + 0.12f, 0.2f, 2.85f, 0, 0.03f, rim, 0.7f);
        slab(*k.plaster, *side, 0, len, 0.2f, 0.36f, 0, 0.035f, rim, 0.6f);
        slab(*k.plaster, *side, -0.06f, len + 0.06f, 2.78f, 2.98f, -0.02f, 0.07f, rim);
        if (n < 2) {
            for (float x : {0.9f, 4.7f}) window(k, *side, x, 1.15f, 1.5f, 1.1f, 2, 1, kFrameWhite, seed * 9 + n * 3 + (int)x);
            if (n == 0) door(k, *side, 3.1f, 0.3f, 0.92f, 2.05f, {0.10f, 0.11f, 0.12f}, rim);
        } else if (n == 2) {
            slab(*k.plaster, *side, 0.9f, 1.8f, 1.5f, 2.1f, 0, 0.32f, {0.36f, 0.355f, 0.33f});  // the air conditioner
            rect(*k.plaster, *side, 1.0f, 1.5f, 1.56f, 2.04f, 0.33f, {0.06f, 0.06f, 0.06f});
        }
        ++n;
    }
    quad(*k.plaster, f.at(-X, 2.97f, -Z), f.at(X, 2.97f, -Z), f.at(X, 2.97f, Z), f.at(-X, 2.97f, Z), {0, 1, 0}, uo, 0, uo + 2 * X, 2 * Z, {0.13f, 0.13f, 0.125f});
    for (float x : {-3.2f, 0.0f, 3.2f}) box(*k.plaster, f, x - 0.25f, x + 0.25f, -0.4f, 0.25f, -1.2f, 1.2f, {0.20f, 0.195f, 0.18f}, 0.6f);
    for (int q = 0; q < 2; ++q) box(*k.plaster, f, -0.6f, 0.45f, -0.4f, 0.12f + 0.13f * q, -2.2f + 0.35f * q, -Z, {0.17f, 0.165f, 0.155f}, 0.7f);
}

void container(const Sink& k, const Frame& f, int seed) {
    static const Col cs[] = {{0.27f, 0.275f, 0.275f}, {0.040f, 0.085f, 0.155f}, {0.165f, 0.050f, 0.031f}, {0.052f, 0.088f, 0.066f}, {0.245f, 0.225f, 0.18f}};
    const Col c = mul(cs[(int)(rnd(seed, 3, 81) * 5)], 0.85f + 0.3f * rnd(seed, 4, 81)), rim = mul(c, 0.72f);
    const float X = seed % 3 ? 3.03f : 6.1f, Z = 1.22f, uo = 80.0f * rnd(seed, 5, 81);
    // corrugated: the boards of the cladding stood on end, so its texture lies on its side here
    const auto side = [&](Vector3 a, Vector3 b, Vector3 out, float len) {
        const Vector3 h{0, 2.45f, 0};
        const int i = (k.clad->reserve(4), k.clad->add(vtx(a, out, 0, uo, c, 0.55f)));
        k.clad->add(vtx(b, out, 0, uo + len, c, 0.55f));
        k.clad->add(vtx(b + h, out, 2.45f, uo + len, c, 1));
        k.clad->add(vtx(a + h, out, 2.45f, uo, c, 1));
        k.clad->tri(i, i + 1, i + 2);
        k.clad->tri(i, i + 2, i + 3);
    };
    for (float z : {-1.0f, 1.0f}) side(f.at(-X, 0.05f, z * (Z - 0.03f)), f.at(X, 0.05f, z * (Z - 0.03f)), f.z * z, 2 * X);
    side(f.at(-X + 0.03f, 0.05f, -Z), f.at(-X + 0.03f, 0.05f, Z), f.x * -1.0f, 2 * Z);
    const Face end{f.at(X - 0.02f, 0, -Z), f.z, f.x, uo, 0};
    rect(*k.plaster, end, 0, 2 * Z, 0.05f, 2.5f, 0, c, 0.6f, 1);  // the doors
    rect(*k.plaster, end, Z - 0.02f, Z + 0.02f, 0.15f, 2.45f, 0.01f, kDark);
    for (float x : {0.45f, 0.95f, 1.5f, 2.0f}) beam(*k.thin, end.at(x, 0.12f, 0.05f), end.at(x, 2.48f, 0.05f), 0.05f, {0.30f, 0.30f, 0.29f});
    for (float x : {-X, X})
        for (float z : {-Z, Z}) beam(*k.plaster, f.at(x, -0.1f, z), f.at(x, 2.6f, z), 0.16f, rim);
    for (float y : {0.05f, 2.54f}) {
        for (float z : {-Z, Z}) beam(*k.plaster, f.at(-X, y, z), f.at(X, y, z), 0.13f, rim);
        for (float x : {-X, X}) beam(*k.plaster, f.at(x, y, -Z), f.at(x, y, Z), 0.13f, rim);
    }
    quad(*k.plaster, f.at(-X, 2.56f, -Z), f.at(X, 2.56f, -Z), f.at(X, 2.56f, Z), f.at(-X, 2.56f, Z), {0, 1, 0}, uo, 0, uo + 2 * X, 2 * Z, mul(c, 0.85f));
}

void motorhome(const Sink& k, const Frame& f, float drop, Col team, int seed) {
    const auto R = [&](int i) { return rnd(seed, i, 83); };
    const float X = 7.5f, uo = 80.0f * R(1), base = -drop - 0.3f;
    const Col low = mul({0.36f, 0.36f, 0.345f}, 0.8f + 0.35f * R(2)), up{team.r * 0.72f + 0.012f, team.g * 0.72f + 0.012f, team.b * 0.72f + 0.012f}, grey{0.24f, 0.24f, 0.235f};
    const Sides lo = sides(f, -X, X, -1.8f, 2.8f, uo), hi = sides(f, -X, X, -2.4f, 2.8f, uo + 20);
    const float stair = R(3) < 0.5f ? 1.0f : 11.6f;  // where the way in is
    int n = 0;
    for (const Face* s : {&lo.front, &lo.back, &lo.left, &lo.right}) {
        const float len = n < 2 ? 2 * X : 4.6f;
        if (base < 0) rect(*k.panel, *s, 0, len, base, 0, 0, mul(low, 0.6f), 0.6f, 0.6f);
        rect(*k.panel, *s, 0, len, 0, 0.7f, 0, low, 0.62f, 0.9f);
        rect(*k.panel, *s, 0, len, 0.7f, 3.0f, 0, low);
        ++n;
    }
    // below: glass doors and a shop front towards the lane, a few small windows and a service door at the back
    glazing(k, lo.front, stair < 5 ? 4.6f : 0.6f, stair < 5 ? 14.4f : 10.4f, 0.35f, 2.65f, 0.02f, 1.4f, kAlu, seed, 0.5f, 0.15f);
    glazing(k, lo.front, stair, stair + 2.4f, 0.06f, 2.45f, 0.02f, 1.2f, kDark, seed + 1, 0.8f, 0);
    for (int q = 0; q < 3; ++q) window(k, lo.back, 1.2f + q * 3.1f, 1.35f, 1.3f, 0.85f, 1, 1, kAlu, seed * 5 + q, 0.4f);
    door(k, lo.back, 11.2f, 0.05f, 1.0f, 2.1f, grey, kAlu);
    slab(*k.plaster, lo.back, 13.0f, 14.1f, 0.2f, 1.2f, 0, 0.5f, grey, 0.7f);
    // above: the team's colour, with its panels' joints
    n = 0;
    for (const Face* s : {&hi.front, &hi.back, &hi.left, &hi.right}) {
        const float len = n < 2 ? 2 * X : 5.2f;
        rect(*k.panel, *s, 0, len, 3.0f, 6.2f, 0, up);
        for (float x = 2.5f; x < len - 0.5f; x += 2.5f) rect(*k.thin, *s, x - 0.012f, x + 0.012f, 3.0f, 6.2f, 0.008f, mul(up, 0.35f));
        slab(*k.panel, *s, -0.12f, len + 0.12f, 6.15f, 6.42f, -0.1f, 0.14f, grey);
        slab(*k.panel, *s, -0.02f, len + 0.02f, 2.92f, 3.06f, -0.02f, 0.06f, grey);
        if (n >= 2) window(k, *s, 1.7f, 3.95f, 1.8f, 1.3f, 2, 1, kAlu, seed * 3 + n, 0.4f);
        ++n;
    }
    quad(*k.plaster, hi.front.at(0, 3.0f, 0), hi.front.at(2 * X, 3.0f, 0), lo.front.at(2 * X, 3.0f, 0), lo.front.at(0, 3.0f, 0), {0, -1, 0}, 0, 0, 2 * X, 0.6f, grey, 0.6f, 0.5f);
    const float a = 0.8f + 1.6f * R(4), b = 14.2f - 3.0f * R(5);
    glazing(k, hi.front, a, b, 3.75f, 5.55f, 0.02f, 1.55f, kAlu, seed + 2, 0.45f, 0.25f);
    for (int q = 0; q < 4; ++q)
        if (rnd(seed, q, 84) < 0.75f) window(k, hi.back, 1.0f + q * 3.5f, 3.95f, 2.0f, 1.2f, 2, 1, kAlu, seed * 7 + q, 0.4f);
    // the roof, and what stands on it
    quad(*k.plaster, f.at(-X, 6.3f, -2.4f), f.at(X, 6.3f, -2.4f), f.at(X, 6.3f, 2.8f), f.at(-X, 6.3f, 2.8f), {0, 1, 0}, uo, 0, uo + 2 * X, 5.2f, {0.17f, 0.17f, 0.165f});
    for (int q = 0; q < 2; ++q) {
        const float x = -5.5f + 7.5f * q + 2.5f * rnd(seed, q, 85);
        box(*k.clad, f, x, x + 1.5f, 6.3f, 7.15f, 0.4f, 1.5f, {0.30f, 0.30f, 0.29f}, 0.8f);
        box(*k.plaster, f, x + 0.2f, x + 1.3f, 7.15f, 7.2f, 0.55f, 1.35f, kDark, 1);
    }
    beam(*k.thin, f.at(6.4f, 6.3f, 1.9f), f.at(6.4f, 9.0f, 1.9f), 0.07f, kZinc);
    // the awning before it, on thin posts
    const float ax = stair < 5 ? -2.6f : -6.6f;
    quad(*k.plaster, f.at(ax, 2.95f, -1.9f), f.at(ax + 9.2f, 2.95f, -1.9f), f.at(ax + 9.2f, 2.55f, -5.4f), f.at(ax, 2.55f, -5.4f), {0, 1, 0}, uo, 0, uo + 9.2f, 3.5f, {0.40f, 0.395f, 0.37f});
    for (float x : {ax + 0.1f, ax + 4.6f, ax + 9.1f}) beam(*k.thin, f.at(x, 0, -5.3f), f.at(x, 2.55f, -5.3f), 0.07f, kZinc);
}

}  // namespace buildings
