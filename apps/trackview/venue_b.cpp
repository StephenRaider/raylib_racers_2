// A few more trackside pieces beside venue.cpp's kit, for "feature" lines of the venue files (VENUES.md):
// palm plantations, drainage channels, vineyard rows, village houses, business-park blocks, leaf-shaped grandstand roofs, light
// towers and a flag stand. Plain vertex-coloured geometry, merged by 300 m of track. Drawing only.
#include "track_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>

#include "raymath.h"

using gfx::Vertex;
using rr::Vec2;
using Feature = rr::Track::Feature;

namespace {

uint32_t hashB(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float rndB(int x, int y, int seed) { return (hashB(x, y, seed) & 0xffffff) / 16777215.0f; }

struct Rgb { float r, g, b; };  // linear albedo
constexpr Rgb kWhiteB{0.70f, 0.70f, 0.68f}, kSteelB{0.28f, 0.29f, 0.30f}, kDarkB{0.06f, 0.065f, 0.07f}, kConcreteB{0.38f, 0.37f, 0.34f};
Rgb shade(Rgb c, float k) { return {c.r * k, c.g * k, c.b * k}; }
Vector3 lift(Vector3 p, float h) { return {p.x, p.y + h, p.z}; }

// A flat triangle or quad, lit from the side `out` points to (the materials are double sided).
void triB(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 out, Rgb col, float ao = 1.0f) {
    Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
    if (Vector3DotProduct(n, out) < 0) {
        n = Vector3Scale(n, -1.0f);
        std::swap(b, c);
    }
    auto v = [&](Vector3 p) {
        Vertex x{};
        x.p = p;
        x.n = n;
        x.uv = {std::fmod(std::fabs(p.x + p.z), 3.0f), std::fmod(std::fabs(p.y), 3.0f)};
        x.c[0] = (unsigned char)std::clamp(col.r * 255.0f + 0.5f, 0.0f, 255.0f);
        x.c[1] = (unsigned char)std::clamp(col.g * 255.0f + 0.5f, 0.0f, 255.0f);
        x.c[2] = (unsigned char)std::clamp(col.b * 255.0f + 0.5f, 0.0f, 255.0f);
        x.c[3] = (unsigned char)(ao * 255.0f);
        return x;
    };
    mb.reserve(3);
    const int i = mb.add(v(a));
    mb.add(v(b));
    mb.add(v(c));
    mb.tri(i, i + 1, i + 2);
}
void quadB(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 out, Rgb col, float ao = 1.0f) {
    triB(mb, a, b, c, out, col, ao);
    triB(mb, a, c, d, out, col, ao);
}
void beamB(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, float w, Rgb col) {
    const Vector3 d = Vector3Normalize(Vector3Subtract(b, a));
    const Vector3 s = Vector3Scale(Vector3Normalize(Vector3CrossProduct(d, std::fabs(d.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0})), w * 0.5f);
    const Vector3 t = Vector3Scale(Vector3Normalize(Vector3CrossProduct(d, s)), w * 0.5f);
    const Vector3 o[4] = {Vector3Add(s, t), Vector3Subtract(t, s), Vector3Subtract(Vector3Scale(s, -1), t), Vector3Subtract(s, t)};
    for (int k = 0; k < 4; ++k) {
        const Vector3 p = o[k], q = o[(k + 1) % 4];
        quadB(mb, Vector3Add(a, p), Vector3Add(a, q), Vector3Add(b, q), Vector3Add(b, p), Vector3Add(p, q), col);
    }
}
// An object's own axes: x and z flat, y up.
struct Box {
    Vector3 o, x, z;
    Vector3 at(float px, float py, float pz) const { return {o.x + x.x * px + z.x * pz, o.y + py, o.z + x.z * px + z.z * pz}; }
    void block(gfx::MeshBuilder& mb, float x0, float x1, float y0, float y1, float z0, float z1, Rgb c, float ao = 0.75f) const {
        const Vector3 mid = at((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
        auto f = [&](Vector3 a, Vector3 b, Vector3 cc, Vector3 d, float k) {
            const Vector3 m = Vector3Scale(Vector3Add(a, cc), 0.5f);
            quadB(mb, a, b, cc, d, Vector3Subtract(m, mid), c, k);
        };
        f(at(x0, y0, z0), at(x1, y0, z0), at(x1, y1, z0), at(x0, y1, z0), ao);
        f(at(x0, y0, z1), at(x1, y0, z1), at(x1, y1, z1), at(x0, y1, z1), ao);
        f(at(x0, y0, z0), at(x0, y0, z1), at(x0, y1, z1), at(x0, y1, z0), ao);
        f(at(x1, y0, z0), at(x1, y0, z1), at(x1, y1, z1), at(x1, y1, z0), ao);
        f(at(x0, y1, z0), at(x1, y1, z0), at(x1, y1, z1), at(x0, y1, z1), 1);
    }
};

struct CellB { gfx::MeshBuilder solid, glass; };

}  // namespace

void TrackScene::buildVenueB() {
    const rr::Track& tr = *tr_;
    const float L = tr.length();
    std::map<int, CellB> cells;
    auto cell = [&](float s) -> CellB& {
        s = std::fmod(s, L);
        return cells[(int)((s < 0 ? s + L : s) / 300.0f)];
    };
    auto barrier = [&](float s, int side) { return tr.barrierOffset(s, side, tr.at(tr.indexAt(s)).halfWidth); };
    auto W = [&](float s, float lat, float h) { const Vec2 p = tr.pointAt(s, lat); return Vector3{p.x, h, -p.y}; };
    auto ground = [&](float s, int side, float lat) { const Vec2 p = tr.pointAt(s, side * lat); return groundHeight(p.x, -p.y); };
    // the axes at a spot beside the road: x along it, z away from it, turned by `yaw`
    auto spot = [&](float s, int side, float lat, float yaw) {
        const Vec2 d = tr.dirAt(s);
        const Vector3 x = {d.x, 0, -d.y}, z = {-d.y * side, 0, -d.x * side};
        const float c = std::cos(yaw), sn = std::sin(yaw);
        return Box{W(s, side * lat, ground(s, side, lat)), {x.x * c + z.x * sn, 0, x.z * c + z.z * sn}, {z.x * c - x.x * sn, 0, z.z * c - x.z * sn}};
    };
    auto clearAt = [&](float s, int side, float lat, float margin) { return clearOf(tr.pointAt(s, side * lat), margin); };
    auto standsAt = [&](float s, int side, float beyond) {
        for (const Feature& g : features_) {
            float from = 0, to = 0;
            if (g.kind != "grandstand" || (g.side != 0 && g.side != side) || !tr.inSpan(s, g.s0 - 5, g.s1 + 5)) continue;
            if (featureFootprint(g, &from, &to) && beyond > from - 3 && beyond < to + 3) return true;
        }
        return false;
    };

    for (const Feature& f : features_) {
        float len = std::fmod(f.s1 - f.s0, L);
        if (len < 0) len += L;
        if (f.s1 - f.s0 >= L - 1.0f) len = L;
        auto arg = [&](size_t i, float d) { return i < f.args.size() ? f.args[i] : d; };
        for (int side : {1, -1}) {
            if (f.side != 0 && f.side != side) continue;
            const int seed = (int)f.s0 * 13 + side;

            // palms SIDE s0 s1 setback depth spacing: an oil-palm plantation in rows
            if (f.kind == "palms") {
                const float back = arg(0, 14), depth = arg(1, 30), sp = std::max(5.0f, arg(2, 9));
                int k = 0;
                for (float z = back; z <= back + depth; z += sp * 0.87f, ++k)
                    for (float d = (k & 1) * sp * 0.5f; d < len; d += sp) {
                        const int i = (int)(d / sp);
                        const float s = f.s0 + d + (rndB(i, k, seed) - 0.5f) * 2.0f;
                        const float lat = barrier(s, side) + z + (rndB(i, k, seed + 1) - 0.5f) * 2.0f;
                        if (rndB(i, k, seed + 2) < 0.07f || !clearAt(s, side, lat, 7.0f) || standsAt(s, side, lat - barrier(s, side))) continue;
                        // on the inside of a bend the rows of a long span fold over each other
                        if (std::fabs(tr.at(tr.indexAt(s)).curvature) * lat > 0.9f && tr.at(tr.indexAt(s)).curvature * side > 0) continue;
                        gfx::MeshBuilder& mb = cell(s).solid;
                        const Box b = spot(s, side, lat, 0);
                        const float h = 5.0f + 4.0f * rndB(i, k, seed + 3), turn = 6.28f * rndB(i, k, seed + 4);
                        const Rgb bark = shade({0.13f, 0.09f, 0.055f}, 0.8f + 0.4f * rndB(i, k, seed + 5));
                        const float r = 0.22f;
                        for (int q = 0; q < 4; ++q) {
                            const float t0 = q * PI / 2, t1 = (q + 1) * PI / 2;
                            const Vector3 p = {std::cos(t0) * r, 0, std::sin(t0) * r}, n = {std::cos(t1) * r, 0, std::sin(t1) * r};
                            quadB(mb, b.at(p.x * 1.4f, -0.4f, p.z * 1.4f), b.at(n.x * 1.4f, -0.4f, n.z * 1.4f), b.at(n.x, h, n.z), b.at(p.x, h, p.z),
                                  Vector3Add(p, n), bark, 0.7f);
                        }
                        const bool nearRow = z < back + sp * 0.8f;
                        const int fronds = nearRow ? 9 : 5, segs = nearRow ? 4 : 3;
                        const Vector3 top = b.at(0, h, 0);
                        for (int q = 0; q < fronds; ++q) {
                            const float a = turn + q * 6.28f / fronds + 0.4f * rndB(q, i, seed + k);
                            const Vector3 dir = {std::cos(a), 0, std::sin(a)}, across = {-dir.z, 0, dir.x};
                            const float fl = 4.0f + 1.8f * rndB(q, k, seed + i), rise = 1.0f + 1.8f * ((q % 3) / 2.0f);
                            const Rgb leaf = shade({0.032f, 0.088f, 0.018f}, 0.75f + 0.6f * rndB(q, i + k, seed + 9));
                            Vector3 spine = top, el = top, er = top;
                            for (int m = 1; m <= segs; ++m) {
                                const float t = (float)m / segs, w = (1.0f - t * t) * 0.72f * (m & 1 ? 1.35f : 0.6f) + 0.04f;
                                const Vector3 p = Vector3Add(top, {dir.x * fl * t, rise * 2.6f * t - (rise + 1.6f) * 1.6f * t * t, dir.z * fl * t});
                                const Vector3 l = lift(Vector3Add(p, Vector3Scale(across, w)), -0.35f * w), rr = lift(Vector3Add(p, Vector3Scale(across, -w)), -0.35f * w);
                                quadB(mb, spine, p, l, el, {0, 1, 0}, leaf, 0.65f + 0.35f * t);
                                quadB(mb, spine, p, rr, er, {0, 1, 0}, shade(leaf, 0.85f), 0.65f + 0.35f * t);
                                spine = p, el = l, er = rr;
                            }
                        }
                    }
            }

            // drain SIDE s0 s1 setback: an open concrete drainage channel along the road
            else if (f.kind == "drain") {
                const float back = arg(0, 5), step = 4.0f;
                for (float d = 0; d + 0.5f < len; d += step) {
                    const float s = f.s0 + d, e = std::min(s + step, f.s0 + len);
                    const float la = barrier(s, side) + back, le = barrier(e, side) + back;
                    if (!clearAt(s, side, la, 1.0f) || !clearAt(e, side, le + 2.2f, 1.0f) || standsAt(s, side, back)) continue;
                    gfx::MeshBuilder& mb = cell(s).solid;
                    const float z[4] = {0, 0.45f, 1.75f, 2.2f};
                    const Rgb c[3] = {kConcreteB, {0.035f, 0.040f, 0.030f}, kConcreteB};
                    for (int q = 0; q < 3; ++q) {
                        auto P = [&](float ss, float l) { return W(ss, side * l, ground(ss, side, l) + (q == 1 ? 0.05f : 0.11f)); };
                        quadB(mb, P(s, la + z[q]), P(e, le + z[q]), P(e, le + z[q + 1]), P(s, la + z[q + 1]), {0, 1, 0}, c[q]);
                    }
                }
            }

            // vines SIDE s0 s1 setback depth: rows of vines along the road
            else if (f.kind == "vines") {
                const float back = arg(0, 20), depth = arg(1, 30), sp = 3.4f, step = 6.0f;
                for (float z = back; z <= back + depth; z += sp)
                    for (float d = 0; d < len; d += step) {
                        const float s = f.s0 + d, e = s + step - (std::fmod(d, 60.0f) >= 54.0f ? 2.5f : 0.0f);  // gaps to walk through
                        const float la = barrier(s, side) + z, le = barrier(e, side) + z;
                        if (!clearAt(s, side, la, 2.0f) || !clearAt(e, side, le, 2.0f) || standsAt(s, side, z)) continue;
                        gfx::MeshBuilder& mb = cell(s).solid;
                        const float ga = ground(s, side, la), ge = ground(e, side, le), h = 1.15f + 0.3f * rndB((int)d, (int)z, seed);
                        const Rgb c = shade({0.060f, 0.115f, 0.025f}, 0.7f + 0.6f * rndB((int)d, (int)z, seed + 1));
                        const Vector3 a = W(s, side * (la - 0.55f), ga), b = W(e, side * (le - 0.55f), ge), at = W(s, side * la, ga + h), bt = W(e, side * le, ge + h),
                                      a2 = W(s, side * (la + 0.55f), ga), b2 = W(e, side * (le + 0.55f), ge);
                        const Vector3 in = Vector3Subtract(W(s, 0, ga), W(s, side * 10.0f, ga));
                        quadB(mb, a, b, bt, at, lift(in, 6), c, 0.8f);
                        quadB(mb, a2, b2, bt, at, lift(Vector3Scale(in, -1), 6), shade(c, 0.85f), 0.8f);
                        triB(mb, a, a2, at, Vector3Subtract(a, b), c, 0.7f);
                        triB(mb, b, b2, bt, Vector3Subtract(b, a), c, 0.7f);
                    }
            }

            // village SIDE s0 s1 setback depth spacing: houses with tiled roofs, one of them a church
            else if (f.kind == "village") {
                const float back = arg(0, 60), depth = arg(1, 50), sp = std::max(8.0f, arg(2, 16));
                const Rgb walls[] = {{0.62f, 0.56f, 0.42f}, {0.68f, 0.66f, 0.60f}, {0.55f, 0.32f, 0.16f}, {0.66f, 0.50f, 0.24f}, {0.50f, 0.50f, 0.48f}};
                const Rgb roofs[] = {{0.36f, 0.085f, 0.035f}, {0.27f, 0.060f, 0.030f}, {0.44f, 0.14f, 0.05f}, {0.10f, 0.09f, 0.09f}};
                int k = 0;
                for (float d = 0; d < len; d += sp, ++k)
                    for (int row = 0; row * 22.0f < depth; ++row) {
                        if (rndB(k, row, seed) < 0.28f) continue;
                        const float s = f.s0 + d + 7.0f * (rndB(k, row, seed + 1) - 0.5f);
                        const float lat = barrier(s, side) + back + row * 22.0f + 9.0f * rndB(k, row, seed + 2);
                        if (!clearAt(s, side, lat, 12.0f)) continue;
                        gfx::MeshBuilder& mb = cell(s).solid;
                        Box b = spot(s, side, lat, 1.2f * (rndB(k, row, seed + 3) - 0.5f) + (rndB(k, row, seed + 4) < 0.3f ? PI / 2 : 0.0f));
                        const bool church = row > 0 && k % 9 == 4;
                        const float w = 3.8f + 2.6f * rndB(k, row, seed + 5), dp = 3.0f + 1.2f * rndB(k, row, seed + 6),
                                    h = 3.0f + 2.8f * rndB(k, row, seed + 7), rise = dp * 0.75f;
                        const Rgb wc = walls[hashB(k, row, seed + 8) % 5], rc = roofs[hashB(k, row, seed + 9) % 4];
                        b.block(mb, -w, w, -2.5f, h, -dp, dp, wc, 0.65f);
                        for (float z : {-1.0f, 1.0f}) {
                            quadB(mb, b.at(-w - 0.4f, h - 0.15f, z * (dp + 0.45f)), b.at(w + 0.4f, h - 0.15f, z * (dp + 0.45f)), b.at(w + 0.4f, h + rise, 0),
                                  b.at(-w - 0.4f, h + rise, 0), {b.z.x * z, 1, b.z.z * z}, rc);
                            for (float x = -w + 1.0f; x + 0.9f < w; x += 2.2f)
                                for (float y = 0.9f; y + 1.2f < h; y += 2.6f)
                                    quadB(mb, b.at(x, y, z * (dp + 0.03f)), b.at(x + 0.9f, y, z * (dp + 0.03f)), b.at(x + 0.9f, y + 1.2f, z * (dp + 0.03f)),
                                          b.at(x, y + 1.2f, z * (dp + 0.03f)), Vector3Scale(b.z, z), kDarkB);
                        }
                        for (float x : {-1.0f, 1.0f})
                            triB(mb, b.at(x * w, h, -dp), b.at(x * w, h, dp), b.at(x * w, h + rise, 0), Vector3Scale(b.x, x), wc);
                        if (church) {
                            const float tx = w + 2.0f, th = 13.0f;
                            b.block(mb, tx - 1.8f, tx + 1.8f, -2.5f, th, -1.8f, 1.8f, kWhiteB, 0.65f);
                            const Vector3 tip = b.at(tx, th + 6.0f, 0);
                            const Vector3 c[4] = {b.at(tx - 2.0f, th, -2.0f), b.at(tx + 2.0f, th, -2.0f), b.at(tx + 2.0f, th, 2.0f), b.at(tx - 2.0f, th, 2.0f)};
                            for (int q = 0; q < 4; ++q)
                                triB(mb, c[q], c[(q + 1) % 4], tip, Vector3Subtract(lift(Vector3Lerp(c[q], c[(q + 1) % 4], 0.5f), 2), b.at(tx, th, 0)), roofs[1]);
                        }
                    }
            }

            // offices SIDE s0 s1 setback depth spacing: flat-roofed blocks of a business park, banded with glass
            else if (f.kind == "offices") {
                const float back = arg(0, 70), depth = arg(1, 40), sp = std::max(20.0f, arg(2, 55));
                int k = 0;
                for (float d = sp * 0.5f; d < len; d += sp, ++k) {
                    const float s = f.s0 + d;
                    const float w = sp * (0.24f + 0.14f * rndB(k, 1, seed)), dp = 6.0f + 4.0f * rndB(k, 2, seed);
                    const float lat = barrier(s, side) + back + dp + depth * rndB(k, 3, seed);
                    bool ok = true;
                    for (float x : {-w, 0.0f, w})
                        for (float z : {-dp, dp}) ok = ok && clearAt(s + x, side, lat + z, 14.0f);
                    if (!ok) continue;
                    CellB& cc = cell(s);
                    const Box b = spot(s, side, lat, 0.3f * (rndB(k, 4, seed) - 0.5f));
                    const int floors = 2 + (int)(hashB(k, 5, seed) % 4);
                    const float fh = 3.5f, h = floors * fh + 0.6f;
                    const Rgb cols[] = {kWhiteB, {0.45f, 0.47f, 0.49f}, {0.60f, 0.55f, 0.46f}, {0.16f, 0.18f, 0.21f}};
                    const Rgb c = cols[hashB(k, 6, seed) % 4];
                    b.block(cc.solid, -w, w, -3.0f, h, -dp, dp, c, 0.65f);
                    for (int q = 0; q < floors; ++q) {
                        const float y0 = q * fh + 1.1f, y1 = y0 + 2.0f, o = 0.06f;
                        for (float z : {-1.0f, 1.0f})
                            quadB(cc.glass, b.at(-w + 0.5f, y0, z * (dp + o)), b.at(w - 0.5f, y0, z * (dp + o)), b.at(w - 0.5f, y1, z * (dp + o)),
                                  b.at(-w + 0.5f, y1, z * (dp + o)), Vector3Scale(b.z, z), {1, 1, 1});
                        for (float x : {-1.0f, 1.0f})
                            quadB(cc.glass, b.at(x * (w + o), y0, -dp + 0.5f), b.at(x * (w + o), y0, dp - 0.5f), b.at(x * (w + o), y1, dp - 0.5f),
                                  b.at(x * (w + o), y1, -dp + 0.5f), Vector3Scale(b.x, x), {1, 1, 1});
                        for (float x = -w + 3.0f; x < w - 1.0f; x += 3.0f) b.block(cc.solid, x, x + 0.18f, y0, y1, -dp - 0.14f, -dp, shade(c, 0.8f), 1);
                    }
                    b.block(cc.solid, -w - 0.3f, w + 0.3f, h, h + 0.35f, -dp - 0.3f, dp + 0.3f, kWhiteB, 1);
                    for (int q = 0; q < 3; ++q) {
                        const float x = -w * 0.7f + q * w * 0.55f;
                        b.block(cc.solid, x, x + 2.0f + rndB(k, q, seed + 7), h + 0.35f, h + 1.4f, -dp * 0.4f, dp * 0.3f, kSteelB, 1);
                    }
                }
            }

            // leafroof SIDE s0 s1 setback rows: a row of big leaf-shaped membranes over an open grandstand of those numbers
            else if (f.kind == "leafroof") {
                const float back = arg(0, 6);
                const int rows = std::clamp((int)arg(1, 14), 3, 40);
                const float depth = 1.3f + rows * 0.82f, top = 1.9f + rows * 0.43f;
                const int n = std::max(1, (int)std::lround(len / 26.0f));
                const float mod = len / n;
                for (int i = 0; i < n; ++i) {
                    const float sm = f.s0 + (i + 0.5f) * mod, lb = barrier(sm, side) + back;
                    if (!clearAt(sm - mod * 0.45f, side, lb, 0.5f) || !clearAt(sm + mod * 0.45f, side, lb, 0.5f) || !clearAt(sm, side, lb + depth + 3.0f, 0.5f)) continue;
                    gfx::MeshBuilder& mb = cell(sm).solid;
                    const float g = std::min(ground(sm, side, lb), ground(sm, side, lb + depth)), h = top + 3.4f + (i & 1) * 0.5f;
                    constexpr int kSeg = 12;
                    Vector3 mid[kSeg + 1], e[2][kSeg + 1];
                    for (int m = 0; m <= kSeg; ++m) {
                        const float t = (float)m / kSeg, z = -2.5f + (depth + 7.0f) * t, sn = std::sin(PI * std::clamp(t, 0.0f, 1.0f));
                        const float half = mod * 0.56f * std::pow(std::max(0.0f, sn), 0.65f);
                        const float y = g + h + 2.6f * sn + 2.2f * (1.0f - t) * (1.0f - t);  // the tip over the track lifts
                        const float lat = barrier(sm, side) + back + z;
                        mid[m] = W(sm, side * lat, y);
                        e[0][m] = W(sm - half, side * lat, y - 1.5f * sn);
                        e[1][m] = W(sm + half, side * lat, y - 1.5f * sn);
                    }
                    const Rgb skin{0.74f, 0.74f, 0.71f};
                    for (int m = 0; m < kSeg; ++m)
                        for (int k = 0; k < 2; ++k) {
                            quadB(mb, mid[m], mid[m + 1], e[k][m + 1], e[k][m], {0, 1, 0}, shade(skin, m % 2 ? 0.94f : 1.0f));
                            // the edge beam, and a vein out from the midrib
                            beamB(mb, e[k][m], e[k][m + 1], 0.35f, kWhiteB);
                            if (m % 3 == 2) beamB(mb, lift(mid[m], -0.15f), lift(e[k][m + 1], -0.15f), 0.14f, kSteelB);
                        }
                    for (int m = 0; m < kSeg; ++m) beamB(mb, lift(mid[m], -0.25f), lift(mid[m + 1], -0.25f), 0.45f, kSteelB);
                    // the mast behind the back row, and its stays
                    const float zb = barrier(sm, side) + back + depth + 1.6f;
                    const Vector3 foot = W(sm, side * zb, g - 0.6f), head = W(sm, side * zb, g + h + 8.0f);
                    beamB(mb, foot, head, 0.55f, kWhiteB);
                    for (int m : {2, 6}) beamB(mb, head, mid[m], 0.10f, kSteelB);
                    beamB(mb, W(sm, side * zb, g + top + 0.5f), lift(mid[8], -0.3f), 0.3f, kWhiteB);
                }
            }

            // floodlight SIDE s0 s1 setback height spacing: tall lattice light towers
            else if (f.kind == "floodlight") {
                const float back = arg(0, 26), h = arg(1, 34), sp = std::max(30.0f, arg(2, 180));
                for (float d = sp * 0.5f; d < std::max(len, sp * 0.5f + 1); d += sp) {
                    const float s = f.s0 + d, lat = barrier(s, side) + back;
                    if (!clearAt(s, side, lat, 3.0f)) continue;
                    gfx::MeshBuilder& mb = cell(s).solid;
                    const Box b = spot(s, side, lat, 0);
                    auto leg = [&](int q, float y) {
                        const float w = 1.7f - 1.1f * y / h;
                        return b.at((q == 1 || q == 2) ? w : -w, y, q >= 2 ? w : -w);
                    };
                    for (int q = 0; q < 4; ++q) beamB(mb, leg(q, -0.5f), leg(q, h), 0.18f, kSteelB);
                    for (float y = 0.3f; y < h - 3.0f; y += 3.4f)
                        for (int q = 0; q < 4; ++q) beamB(mb, leg(q, y), leg((q + 1) % 4, y + 3.4f), 0.08f, kSteelB);
                    b.block(mb, -3.6f, 3.6f, h, h + 3.2f, -0.4f, 0.1f, kDarkB, 1);
                    for (int x = 0; x < 6; ++x)
                        for (int y = 0; y < 3; ++y)
                            quadB(mb, b.at(-3.4f + x * 1.15f, h + 0.2f + y, -0.43f), b.at(-2.5f + x * 1.15f, h + 0.2f + y, -0.43f),
                                  b.at(-2.5f + x * 1.15f, h + 0.95f + y, -0.43f), b.at(-3.4f + x * 1.15f, h + 0.95f + y, -0.43f), Vector3Scale(b.z, -1), {0.9f, 0.9f, 0.84f});
                    b.block(mb, -2.4f, 2.4f, -0.6f, 0.5f, -2.4f, 2.4f, kConcreteB);
                }
            }

            // flagstand SIDE s s: the starter's stand on the wall at the line, with the chequered flag out
            else if (f.kind == "flagstand") {
                const float s = f.s0, lat = barrier(s, side) + 1.6f;
                if (!clearAt(s, side, lat, 0.3f)) continue;
                gfx::MeshBuilder& mb = cell(s).solid;
                const Box b = spot(s, side, lat, 0);
                for (float x : {-1.3f, 1.3f})
                    for (float z : {0.0f, 1.2f}) beamB(mb, b.at(x, -0.5f, z), b.at(x, 4.0f, z), 0.16f, kWhiteB);
                b.block(mb, -1.6f, 1.6f, 4.0f, 4.2f, -1.4f, 1.4f, kWhiteB, 1);
                b.block(mb, -1.6f, 1.6f, 4.2f, 5.2f, -1.42f, -1.34f, {0.45f, 0.02f, 0.02f}, 1);
                for (float x : {-1.5f, 1.5f}) beamB(mb, b.at(x, 4.2f, 1.3f), b.at(x, 6.6f, 1.3f), 0.08f, kSteelB);
                b.block(mb, -1.9f, 1.9f, 6.6f, 6.8f, -1.6f, 1.6f, {0.45f, 0.02f, 0.02f}, 1);
                b.block(mb, -0.25f, 0.25f, 4.2f, 5.6f, 0.0f, 0.3f, kDarkB, 1);
                b.block(mb, -0.15f, 0.15f, 5.6f, 5.95f, 0.0f, 0.3f, {0.30f, 0.16f, 0.10f}, 1);
                beamB(mb, b.at(0.2f, 5.3f, -0.2f), b.at(0.9f, 6.3f, -1.8f), 0.05f, kSteelB);
                for (int x = 0; x < 6; ++x)
                    for (int y = 0; y < 4; ++y) {
                        const Rgb c = (x + y) & 1 ? kDarkB : kWhiteB;
                        quadB(mb, b.at(0.9f + x * 0.22f, 5.5f + y * 0.22f, -1.8f), b.at(1.12f + x * 0.22f, 5.5f + y * 0.22f, -1.8f),
                              b.at(1.12f + x * 0.22f, 5.72f + y * 0.22f, -1.8f), b.at(0.9f + x * 0.22f, 5.72f + y * 0.22f, -1.8f), Vector3Scale(b.z, -1), c);
                    }
            }
        }
    }

    gfx::Material solid;  // as venue.cpp's
    solid.layer[0] = &concrete_;
    solid.scale[0] = 5.0f;
    solid.tint = {1.62f, 1.60f, 2.02f};
    solid.vertexTint = true;
    solid.normalStrength = 0.4f;
    solid.roughness = 0.85f;
    solid.doubleSided = true;
    gfx::Material glass;
    glass.layer[0] = &metal_;
    glass.scale[0] = 6.0f;
    glass.tint = {0.10f, 0.13f, 0.15f};
    glass.roughness = 0.10f;
    glass.normalStrength = 0.0f;
    glass.metalness = 0.6f;
    glass.doubleSided = true;
    long tris = 0;
    int meshes = 0;
    auto part = [&](gfx::MeshBuilder CellB::*which, const gfx::Material& mat) {
        Part p;
        p.mat = mat;
        for (auto& [key, c] : cells)
            for (Mesh& m : (c.*which).build()) {
                tris += m.triangleCount;
                ++meshes;
                p.meshes.push_back(m);
            }
        if (!p.meshes.empty()) parts_.push_back(std::move(p));
    };
    part(&CellB::solid, solid);
    part(&CellB::glass, glass);
    if (meshes) std::printf("venue extras: %d meshes, %ld k triangles\n", meshes, tris / 1000);
}
