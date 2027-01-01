// Two kinds of "feature" lines: buildings (a village by the track) and distant flat skylines (the houses of a village,
// a row of towers) that fake a town beyond the hills. The rest of the trackside is venue.cpp's.
#include "track_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "raymath.h"
#include "rlgl.h"

using gfx::Vertex;
using rr::Vec2;

namespace {

uint32_t hash3(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float rnd(int x, int y, int seed) { return (hash3(x, y, seed) & 0xffffff) / 16777215.0f; }

Vector3 W(Vec2 p, float h) { return {p.x, h, -p.y}; }

// Same shape as the road builder's: height of the ground at a lateral offset from the centreline.
float edgeProfile(float z, float bank, float hw, float lat) {
    float l = std::clamp(lat, -hw, hw);
    float h = z + l * std::tan(bank);
    if (std::fabs(lat) > hw) h -= (std::fabs(lat) - hw) * 0.025f;
    return h;
}

Vertex vert(Vector3 p, Vector3 n, Vector2 uv) {
    Vertex v{};
    v.p = p;
    v.n = n;
    v.uv = uv;
    v.c[0] = v.c[1] = v.c[2] = v.c[3] = 255;
    return v;
}

void quad(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector2 ta, Vector2 tb, Vector2 tc, Vector2 td) {
    mb.reserve(4);
    Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
    int ia = mb.add(vert(a, n, ta)), ib = mb.add(vert(b, n, tb)), ic = mb.add(vert(c, n, tc)), id = mb.add(vert(d, n, td));
    mb.tri(ia, ib, ic);
    mb.tri(ia, ic, id);
}

// A quad turned so that its normal points upwards (roofs).
void quadUp(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, float u, float v) {
    Vector3 n = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
    if (n.y < 0) {
        std::swap(b, d);
        quad(mb, a, b, c, d, {0, 0}, {0, v}, {u, v}, {u, 0});
    } else {
        quad(mb, a, b, c, d, {0, 0}, {u, 0}, {u, v}, {0, v});
    }
}

// A triangle whose normal faces `outward` (the end of a gable).
void tri(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 outward) {
    Vector3 n = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
    if (Vector3DotProduct(n, outward) < 0) std::swap(b, c);
    n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
    mb.reserve(3);
    int ia = mb.add(vert(a, n, {0, 0})), ib = mb.add(vert(b, n, {Vector3Distance(a, b), 0})),
        ic = mb.add(vert(c, n, {0, Vector3Distance(a, c)}));
    mb.tri(ia, ib, ic);
}

// A six-sided block from its eight corners (bottom four, then the top four), faces outwards. `rgb` is the
// vertex colour; ao darkens the lower edge.
void block(gfx::MeshBuilder& mb, const Vector3 c[8], bool bottom = false, float aoLow = 1.0f, unsigned char rgb = 255,
           unsigned char g = 255, unsigned char b = 255) {
    Vector3 mid = {0, 0, 0};
    for (int k = 0; k < 8; ++k) mid = Vector3Add(mid, Vector3Scale(c[k], 0.125f));
    auto face = [&](Vector3 a, Vector3 bb, Vector3 cc, Vector3 d, float aoA, float aoB, float aoC, float aoD) {
        Vector3 n = Vector3CrossProduct(Vector3Subtract(bb, a), Vector3Subtract(cc, a));
        Vector3 centre = Vector3Scale(Vector3Add(Vector3Add(a, bb), Vector3Add(cc, d)), 0.25f);
        if (Vector3DotProduct(n, Vector3Subtract(centre, mid)) < 0) {
            std::swap(bb, d);
            std::swap(aoB, aoD);
        }
        float lu = Vector3Distance(a, bb), lv = Vector3Distance(a, d);
        mb.reserve(4);
        Vector3 nn = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(bb, a), Vector3Subtract(cc, a)));
        Vertex va = vert(a, nn, {0, 0}), vb = vert(bb, nn, {lu, 0}), vc = vert(cc, nn, {lu, lv}), vd = vert(d, nn, {0, lv});
        va.c[3] = (unsigned char)(aoA * 255); vb.c[3] = (unsigned char)(aoB * 255);
        vc.c[3] = (unsigned char)(aoC * 255); vd.c[3] = (unsigned char)(aoD * 255);
        for (Vertex* v : {&va, &vb, &vc, &vd}) { v->c[0] = rgb; v->c[1] = g; v->c[2] = b; }
        int ia = mb.add(va), ib = mb.add(vb), ic = mb.add(vc), id = mb.add(vd);
        mb.tri(ia, ib, ic);
        mb.tri(ia, ic, id);
    };
    for (int k = 0; k < 4; ++k) {
        int j = (k + 1) % 4;
        face(c[k], c[j], c[j + 4], c[k + 4], aoLow, aoLow, 1, 1);
    }
    face(c[4], c[5], c[6], c[7], 1, 1, 1, 1);
    if (bottom) face(c[0], c[1], c[2], c[3], aoLow, aoLow, aoLow, aoLow);
}

// ---- the skyline texture: rows of flat house or tower silhouettes, alpha outside them

void rect(Image* im, int x, int y, int w, int h, Color c) { ImageDrawRectangle(im, x, y, w, h, c); }

// A gable roof as a stack of horizontal runs.
void gable(Image* im, int x, int baseY, int w, int rise, Color c) {
    for (int r = 0; r < rise; ++r) {
        int inset = (int)(w * 0.5f * (float)r / rise);
        rect(im, x + inset, baseY - r - 1, w - 2 * inset, 1, c);
    }
}

Color shade(Color c, float k) {
    return {(unsigned char)std::clamp(c.r * k, 0.0f, 255.0f), (unsigned char)std::clamp(c.g * k, 0.0f, 255.0f),
            (unsigned char)std::clamp(c.b * k, 0.0f, 255.0f), c.a};
}

Image makeSkyline(int style, int seed) {
    const int W = 2048, H = 256;
    Image im = GenImageColor(W, H, BLANK);
    if (style == 0) {
        // A village: hedges and trees along the bottom, pitched-roof houses in rows, a church with a spire.
        const Color walls[] = {{226, 214, 190, 255}, {212, 196, 168, 255}, {236, 228, 214, 255}, {190, 150, 120, 255},
                               {205, 190, 175, 255}};
        const Color roofs[] = {{150, 70, 48, 255}, {120, 60, 44, 255}, {88, 92, 100, 255}, {138, 80, 56, 255}};
        // a back row of houses and trees, hazier
        for (int pass = 0; pass < 2; ++pass) {
            const float k = pass == 0 ? 0.78f : 1.0f;
            int x = (int)(rnd(pass, 1, seed) * 30);
            const int ground = H - 1 - (pass == 0 ? 22 : 0);
            while (x < W - 30) {
                int w = 34 + (int)(rnd(x, pass, seed) * 56), h = 28 + (int)(rnd(x, pass + 3, seed) * 38);
                if (pass == 0) h = (int)(h * 0.8f);
                if (rnd(x, pass + 7, seed) < 0.22f) {  // a tree or a clump of them
                    int tw = 26 + (int)(rnd(x, 9, seed) * 30), th = 46 + (int)(rnd(x, 11, seed) * 40);
                    Color g = shade({52, 78, 44, 255}, k * (0.8f + 0.4f * rnd(x, 13, seed)));
                    for (int r = 0; r < th; ++r) {  // a conifer
                        int rw = (int)(tw * 0.5f * (float)(r + 6) / (th + 6));
                        rect(&im, x + tw / 2 - rw / 2, ground - th + r, std::max(2, rw), 1, g);
                    }
                    x += tw + 3;
                    continue;
                }
                const Color wall = shade(walls[(int)(rnd(x, 15, seed) * 5) % 5], k);
                const Color roof = shade(roofs[(int)(rnd(x, 17, seed) * 4) % 4], k);
                rect(&im, x, ground - h, w, h, wall);
                gable(&im, x - 3, ground - h, w + 6, 14 + (int)(rnd(x, 19, seed) * 10), roof);
                // windows
                for (int wy = ground - h + 8; wy < ground - 8; wy += 14)
                    for (int wx = x + 7; wx < x + w - 9; wx += 16) rect(&im, wx, wy, 6, 8, shade({70, 80, 92, 255}, k));
                x += w + 2 + (int)(rnd(x, 21, seed) * 10);
            }
        }
        // the church, a little right of the middle
        const int cx = 1220, ground = H - 1 - 10;
        rect(&im, cx, ground - 70, 46, 70, {214, 204, 186, 255});
        gable(&im, cx - 3, ground - 70, 52, 20, {96, 62, 50, 255});
        rect(&im, cx + 12, ground - 120, 22, 52, {208, 198, 180, 255});
        for (int r = 0; r < 52; ++r) {  // the spire widens down to the tower
            const int sw = 2 + r * 22 / 52;
            rect(&im, cx + 23 - sw / 2, ground - 172 + r, sw, 1, {70, 76, 84, 255});
        }
        // a hedge of trees across the whole foot of it
        for (int x = 0; x < W; x += 9) {
            int th = 14 + (int)(rnd(x, 23, seed) * 14);
            rect(&im, x, H - th, 12, th, shade({46, 70, 40, 255}, 0.8f + 0.4f * rnd(x, 25, seed)));
        }
    } else {
        // A row of towers: flat boxes with lit window grids, a few with a crown or an antenna.
        const Color bodies[] = {{110, 128, 150, 255}, {150, 160, 172, 255}, {92, 104, 122, 255}, {180, 186, 192, 255}, {120, 120, 132, 255}};
        int x = 0;
        while (x < W - 40) {
            int w = 54 + (int)(rnd(x, 31, seed) * 90), h = 70 + (int)(rnd(x, 33, seed) * 170);
            if (rnd(x, 35, seed) < 0.3f) h = (int)(h * 0.55f);
            Color body = bodies[(int)(rnd(x, 37, seed) * 5) % 5];
            rect(&im, x, H - h, w, h, body);
            rect(&im, x, H - h, 3, h, shade(body, 1.2f));
            for (int wy = H - h + 8; wy < H - 6; wy += 9)
                for (int wx = x + 7; wx < x + w - 6; wx += 8)
                    if (rnd(wx, wy, seed) < 0.8f) rect(&im, wx, wy, 4, 5, rnd(wx + 1, wy, seed) < 0.1f ? Color{236, 220, 150, 255} : shade(body, 0.62f));
            if (rnd(x, 39, seed) < 0.35f) rect(&im, x + w / 2 - 1, H - h - 28, 3, 28, shade(body, 0.8f));  // antenna
            x += w + 2 + (int)(rnd(x, 41, seed) * 14);
        }
    }
    return im;
}

}  // namespace

// ---------------------------------------------------------------- build

void TrackScene::buildFeatures(const std::string&) {
    const rr::Track& tr = *tr_;
    const float L = tr.length();
    auto TP = [&](float s, float lat, float h) { return W(tr.pointAt(s, lat), h); };
    auto ground = [&](float s, float lat) {
        const auto& a = tr.at(tr.indexAt(s));
        return edgeProfile(a.z, a.bank, a.halfWidth, lat);
    };
    // a block between two track distances and two lateral offsets (any order), heights h0..h1
    auto blk = [&](gfx::MeshBuilder& mb, float s0, float s1, float l0, float l1, float h0, float h1, bool bottom = false,
                   float ao = 1.0f) {
        Vector3 c[8] = {TP(s0, l0, h0), TP(s1, l0, h0), TP(s1, l1, h0), TP(s0, l1, h0),
                        TP(s0, l0, h1), TP(s1, l0, h1), TP(s1, l1, h1), TP(s0, l1, h1)};
        block(mb, c, bottom, ao);
    };
    gfx::MeshBuilder wallA, wallB, roofA, roofB, glassF, skylineMb;
    auto spanOf = [&](const rr::Track::Feature& f) {
        float d = std::fmod(f.s1 - f.s0, L);
        return d < 0 ? d + L : d;
    };
    auto arg = [](const rr::Track::Feature& f, size_t i, float dflt) { return i < f.args.size() ? f.args[i] : dflt; };
    int bld = 0, nSky = 0;
    for (const rr::Track::Feature& f : features_) {
        const float len = spanOf(f);
        for (int side : {1, -1}) {
            if (f.side != 0 && f.side != side) continue;
            // ---- a building: walls with window panes by the floor, a pitched roof
            if (f.kind == "building" && style_.buildings == 2) continue;  // (Kit::hall in venue.cpp)
            if (f.kind == "building") {
                const float h = arg(f, 0, 12.0f), setback = arg(f, 1, 14.0f), dep = arg(f, 2, 16.0f);
                const int id = bld++;
                const float mid = f.s0 + len * 0.5f;
                const float L0 = tr.barrierOffset(mid, side, tr.at(tr.indexAt(mid)).halfWidth) + setback;
                const float l0 = side * L0, l1 = side * (L0 + dep);
                const float g = std::min({ground(f.s0, l0), ground(f.s0 + len, l0), ground(f.s0, l1), ground(f.s0 + len, l1)}) + 0.02f;
                gfx::MeshBuilder& wall = (id % 2) ? wallB : wallA;
                gfx::MeshBuilder& roof = ((id / 2) % 2) ? roofB : roofA;
                blk(wall, f.s0, f.s0 + len, l0, l1, g - 3.0f, g + h, false, 0.7f);
                // windows: panes in rows facing the track and out the back
                for (int face = 0; face < 2; ++face) {
                    const float lf = face ? l1 : l0;
                    const float out = face ? side : -side;
                    for (float fy = g + 1.3f; fy + 1.6f < g + h; fy += 3.3f)
                        for (float x = f.s0 + 1.6f; x + 1.4f < f.s0 + len - 0.8f; x += 3.0f)
                            blk(glassF, x, x + 1.4f, lf, lf + out * 0.07f, fy, fy + 1.6f);
                }
                // a gable roof along the track with a small overhang
                const float o = 0.7f, rise = std::max(2.5f, dep * 0.26f);
                const float lm = (l0 + l1) * 0.5f, lo0 = l0 - side * o, lo1 = l1 + side * o;
                const float s0o = f.s0 - o, s1o = f.s0 + len + o;
                quadUp(roof, TP(s0o, lo0, g + h), TP(s1o, lo0, g + h), TP(s1o, lm, g + h + rise), TP(s0o, lm, g + h + rise), len + 2 * o, dep * 0.6f);
                quadUp(roof, TP(s0o, lo1, g + h), TP(s1o, lo1, g + h), TP(s1o, lm, g + h + rise), TP(s0o, lm, g + h + rise), len + 2 * o, dep * 0.6f);
                tri(wall, TP(f.s0, l0, g + h), TP(f.s0, l1, g + h), TP(f.s0, lm, g + h + rise), TP(f.s0 - 1, lm, g + h));
                tri(wall, TP(f.s0 + len, l0, g + h), TP(f.s0 + len, l1, g + h), TP(f.s0 + len, lm, g + h + rise), TP(f.s0 + len + 1, lm, g + h));
                // a chimney
                blk(wallB, f.s0 + len * 0.7f, f.s0 + len * 0.7f + 0.8f, lm - 0.4f, lm + 0.4f, g + h, g + h + rise + 1.4f);
            }
            // ---- a flat skyline far off: houses or towers on a cut-out, to fake a town beyond the hills
            else if (f.kind == "skyline") {
                const float dist = arg(f, 0, 900.0f), height = arg(f, 1, 60.0f);
                const int style = (int)arg(f, 2, 0);
                if (!skylineTex_.id) {
                    Image im = makeSkyline(style, 5);
                    skylineTex_ = LoadTextureFromImage(im);
                    UnloadImage(im);
                    GenTextureMipmaps(&skylineTex_);
                    SetTextureFilter(skylineTex_, TEXTURE_FILTER_TRILINEAR);
                    SetTextureWrap(skylineTex_, TEXTURE_WRAP_CLAMP);
                    skyline_ = gfx::flatTextureSet(skylineTex_, 1.0f);
                }
                const float tile = height * 8.0f;  // the texture is 8:1
                const int n = std::max(1, (int)std::ceil(len / tile));
                for (int t = 0; t < n; ++t) {
                    const int sub = 6;
                    for (int q = 0; q < sub; ++q) {
                        const float sA = f.s0 + (t + (float)q / sub) * len / n, sB = f.s0 + (t + (float)(q + 1) / sub) * len / n;
                        const Vec2 pa = tr.pointAt(sA, side * dist), pb = tr.pointAt(sB, side * dist);
                        const float ya = groundHeight(pa.x, -pa.y) - 6.0f, yb = groundHeight(pb.x, -pb.y) - 6.0f;
                        const float u0 = (float)q / sub, u1 = (float)(q + 1) / sub;
                        // facing the track
                        Vector3 a0 = W(pa, ya), a1 = W(pb, yb), a2 = W(pb, yb + height), a3 = W(pa, ya + height);
                        quad(skylineMb, a0, a1, a2, a3, {u0, 1}, {u1, 1}, {u1, 0}, {u0, 0});
                    }
                }
                ++nSky;
            }
        }
    }

    auto part = [&](gfx::MeshBuilder& mb, gfx::Material mat, bool shadows, unsigned alphaTex = 0) {
        Part p;
        p.kind = kind_;
        p.meshes = mb.build();
        p.mat = mat;
        p.shadows = shadows;
        p.alphaTex = alphaTex;
        if (!p.meshes.empty()) parts_.push_back(std::move(p));
    };
    auto concrete = [&](Vector3 tint, float rough = 0.85f, float scale = 3.0f) {
        gfx::Material m;
        m.layer[0] = &concrete_;
        m.scale[0] = scale;
        m.tint = tint;
        m.roughness = rough;
        m.normalStrength = 0.5f;
        return m;
    };
    kind_ = gfx::Lab::BUILDINGS;
    part(wallA, concrete({0.95f, 0.88f, 0.76f}), true);
    part(wallB, concrete({0.66f, 0.34f, 0.26f}), true);
    {
        gfx::Material m = concrete({0.62f, 0.27f, 0.16f}, 0.8f, 2.0f);
        m.doubleSided = true;
        part(roofA, m, true);
        m.tint = {0.2f, 0.22f, 0.25f};
        part(roofB, m, true);
    }
    {
        gfx::Material m;
        m.layer[0] = &metal_;
        m.scale[0] = 6.0f;
        m.tint = {0.25f, 0.32f, 0.38f};
        m.roughness = 0.08f;
        m.normalStrength = 0.0f;
        part(glassF, m, true);
    }
    if (nSky > 0 && skyline_.ok()) {
        gfx::Material m;
        m.layer[0] = &skyline_;
        m.scale[0] = 1.0f;
        m.alphaCut = 0.5f;
        m.doubleSided = true;
        m.metalness = 0.0f;
        m.roughness = 1.0f;
        m.normalStrength = 0.0f;
        m.tint = {1.0f, 1.0f, 1.0f};
        kind_ = gfx::Lab::FARLAND;
        part(skylineMb, m, false);
    }
}
