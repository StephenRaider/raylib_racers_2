#include "world.hpp"

#include <algorithm>
#include <cmath>

#include "rlgl.h"

namespace {

float hash01(unsigned a, unsigned b = 0) {
    unsigned h = a * 374761393u + b * 668265263u + 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xFFFFFF) / float(0x1000000);
}

Color surfaceColor(int type, float noise, float wet, int idx) {
    Color c;
    switch (type) {
        case RR_SURF_GRAVEL: c = {172, 150, 112, 255}; break;
        case RR_SURF_GRASS: c = {58, 104, 44, 255}; break;
        case RR_SURF_RUNOFF: c = {88, 88, 92, 255}; break;
        case RR_SURF_PIT: c = {70, 70, 74, 255}; break;
        case RR_SURF_KERB: c = {200, 40, 40, 255}; break;
        default: c = {66, 66, 70, 255}; break;
    }
    c = colorMul(c, 0.92f + 0.16f * noise);
    if (type == RR_SURF_GRASS) c = colorMix(c, {40, 80, 36, 255}, wet * 0.4f);
    c = colorMul(c, 1.0f - 0.38f * wet);
    (void)idx;
    return c;
}

}  // namespace

World::~World() { freeMeshes(); }

void World::freeMeshes() {
    for (auto& c : chunks_) {
        if (c.hasRoad) UnloadModel(c.road);
        if (c.hasGround) UnloadModel(c.ground);
    }
    chunks_.clear();
    if (hasSky_) UnloadModel(sky_);
    hasSky_ = false;
}

bool World::load(const std::string& path, std::string* err) { return track.load(path, err); }

void World::build(const EnvLook& env) {
    freeMeshes();
    const int n = track.size();
    const int stride = std::max(1, (int)std::lround(2.0f / track.spacing()));
    const int chunkLen = 260;  // samples per chunk
    const int chunkCount = (n + chunkLen - 1) / chunkLen;
    const float wet = env.wet;
    const bool night = env.night > 0.5f;

    for (int ci = 0; ci < chunkCount; ++ci) {
        MeshBuilder road, ground;
        const int i0 = ci * chunkLen, i1 = std::min(n, i0 + chunkLen);
        Vector3 sum{0, 0, 0};
        int cnt = 0;
        for (int i = i0; i < i1; i += stride) {
            const int j = i + stride;
            const rr::TrackSample& a = track.at(i);
            const rr::TrackSample& b = track.at(j);
            const float sa = a.s, sb = (j >= n) ? track.length() : b.s;
            const float hwA = a.halfWidth, hwB = b.halfWidth;
            auto P = [&](const rr::TrackSample& s, float sArc, float lat, float lift) {
                rr::Vec2 p = s.p + s.n * lat;
                return toWorld(p, track.heightAt(std::fmod(sArc, track.length()), lat) + lift);
            };
            const float nz = hash01(i, 7);
            sum = Vector3Add(sum, P(a, sa, 0, 0));
            ++cnt;

            // --- tarmac: four strips across, the middle two a little darker (rubber)
            const float lats[5] = {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f};
            const float shade[4] = {1.0f, 0.90f, 0.90f, 1.0f};
            for (int k = 0; k < 4; ++k) {
                const Color c = surfaceColor(RR_SURF_TARMAC, nz, wet, i);
                const Color cc = colorMul(c, shade[k]);
                road.quadN(P(a, sa, lats[k] * hwA, 0), P(a, sa, lats[k + 1] * hwA, 0), P(b, sb, lats[k + 1] * hwB, 0),
                           P(b, sb, lats[k] * hwB, 0), {0, 1, 0}, cc, cc, cc, cc);
            }
            // --- white edge lines and the centre dashes on the start straight are skipped: just edges
            const Color white = colorMul({225, 225, 225, 255}, 1.0f - 0.25f * wet);
            for (int side = -1; side <= 1; side += 2) {
                const float o0 = 0.30f, o1 = 0.05f;
                road.quadN(P(a, sa, side * (hwA - o0), 0.04f), P(a, sa, side * (hwA - o1), 0.04f),
                           P(b, sb, side * (hwB - o1), 0.04f), P(b, sb, side * (hwB - o0), 0.04f), {0, 1, 0},
                           white, white, white, white);
            }
            // --- both sides: kerb, run-off, wall and the country beyond
            for (int side = -1; side <= 1; side += 2) {
                const float kerbW = rr::Track::kKerbWidth;
                const bool kerb = track.kerbAt(i);
                float inner = hwA;
                if (kerb) {
                    const bool red = ((i / (4 * stride)) & 1) == 0;
                    Color kc = red ? Color{205, 38, 36, 255} : Color{235, 235, 235, 255};
                    kc = colorMul(kc, 1.0f - 0.3f * wet);
                    road.quadN(P(a, sa, side * hwA, 0.05f), P(a, sa, side * (hwA + kerbW), 0.05f),
                               P(b, sb, side * (hwB + kerbW), 0.05f), P(b, sb, side * hwB, 0.05f), {0, 1, 0}, kc, kc, kc, kc);
                    inner = hwA + kerbW;
                }
                const float wall = track.barrierOffset(sa, side, hwA);
                const float mid1 = inner + 0.6f;
                const float split = hwA + 2.0f;
                const int t1 = track.surfaceAt(sa, side * (std::max(mid1, inner + 0.3f)), hwA);
                const float outMid = (split + wall) * 0.5f;
                const int t2 = track.surfaceAt(sa, side * std::max(outMid, split + 0.1f), hwA);
                const int t1u = (t1 == RR_SURF_KERB) ? RR_SURF_TARMAC : t1;
                const int t2u = (t2 == RR_SURF_KERB) ? RR_SURF_TARMAC : t2;
                auto strip = [&](float l0, float l1, int type, float lift) {
                    if (l1 <= l0 + 0.01f) return;
                    const Color c = surfaceColor(type, nz, wet, i);
                    const bool isRoad = (type == RR_SURF_RUNOFF || type == RR_SURF_PIT);
                    MeshBuilder& mb = isRoad ? road : ground;
                    mb.quadN(P(a, sa, side * l0, lift), P(a, sa, side * l1, lift), P(b, sb, side * l1, lift),
                             P(b, sb, side * l0, lift), {0, 1, 0}, c, c, c, c);
                };
                strip(inner, split, t1u, 0.0f);
                strip(std::max(split, inner), wall, t2u, -0.02f);
                // wall: concrete with a painted band
                {
                    const Color wc = colorMul(((i / (6 * stride)) & 3) == 0 ? Color{170, 30, 30, 255} : Color{176, 176, 178, 255},
                                              1.0f - 0.25f * wet);
                    const float h = 1.1f;
                    Vector3 w0 = P(a, sa, side * wall, 0), w1 = P(b, sb, side * wall, 0);
                    Vector3 t0 = {w0.x, w0.y + h, w0.z}, t1v = {w1.x, w1.y + h, w1.z};
                    if (side > 0) ground.quad(w0, w1, t1v, t0, wc);  // faces the track
                    else ground.quad(w1, w0, t0, t1v, wc);
                    const Color top = colorMul(wc, 0.8f);
                    Vector3 o0 = P(a, sa, side * (wall + 0.5f), h), o1 = P(b, sb, side * (wall + 0.5f), h);
                    ground.quadN(t0, t1v, o1, o0, {0, 1, 0}, top, top, top, top);
                }
                // the country: grass out to 60 m, then forest floor out to 420 m
                {
                    const float g0 = wall + 0.5f, g1 = wall + 60.0f, g2 = wall + 420.0f;
                    const Color gc = surfaceColor(RR_SURF_GRASS, nz, wet, i);
                    const Color gd = colorMul(gc, 0.7f);
                    const float h0 = 0.0f;
                    auto G = [&](const rr::TrackSample& s, float sArc, float lat, float lift) {
                        return P(s, sArc, lat, lift);
                    };
                    ground.quadN(G(a, sa, side * g0, h0), G(a, sa, side * g1, h0 + 1.0f), G(b, sb, side * g1, h0 + 1.0f),
                                 G(b, sb, side * g0, h0), {0, 1, 0}, gc, gc, gc, gc);
                    ground.quadN(G(a, sa, side * g1, h0 + 1.0f), G(a, sa, side * g2, h0 + 14.0f),
                                 G(b, sb, side * g2, h0 + 14.0f), G(b, sb, side * g1, h0 + 1.0f), {0, 1, 0}, gd, gd, gd, gd);
                }
                // trees: dark pines in clumps on the verge
                if (track.scenery() != "none") {
                    for (int t = 0; t < stride * 2; ++t) {
                        const unsigned key = (unsigned)(i * 7 + t) * 2u + (side > 0 ? 1u : 0u);
                        if (hash01(key, 3) > 0.42f) continue;
                        const float dist = wall + 7.0f + hash01(key, 5) * 55.0f;
                        const float h = 7.0f + hash01(key, 9) * 8.0f;
                        const float r = h * 0.15f;
                        const float s = sa + (hash01(key, 11) * stride);
                        const rr::TrackSample& ts = (hash01(key, 11) < 0.5f) ? a : b;
                        Vector3 base = P(ts, std::fmod(s, track.length()), side * dist, -0.1f);
                        Color tc = colorMul({28, 66, 34, 255}, 0.8f + 0.5f * hash01(key, 13));
                        if (night) tc = colorMul(tc, 0.9f);
                        const int seg = 6;
                        for (int layer = 0; layer < 3; ++layer) {
                            const float y0 = base.y + h * (0.12f + 0.26f * layer);
                            const float rr_ = r * (1.5f - 0.38f * layer);
                            const float hh = h * (0.5f - 0.08f * layer);
                            const Vector3 apex = {base.x, y0 + hh, base.z};
                            const Color cb = colorMul(tc, 0.7f), ct = colorMul(tc, 1.15f);
                            for (int q = 0; q < seg; ++q) {
                                const float a0 = q * 6.2831853f / seg, a1 = (q + 1) * 6.2831853f / seg;
                                Vector3 p0 = {base.x + std::cos(a0) * rr_, y0, base.z + std::sin(a0) * rr_};
                                Vector3 p1 = {base.x + std::cos(a1) * rr_, y0, base.z + std::sin(a1) * rr_};
                                ground.tri(p1, p0, apex, cb, cb, ct);
                            }
                        }
                        // trunk: a thin dark quad pair
                        const Color trunk = {50, 38, 28, 255};
                        const float w = 0.25f;
                        ground.quad({base.x - w, base.y, base.z}, {base.x + w, base.y, base.z},
                                    {base.x + w, base.y + h * 0.3f, base.z}, {base.x - w, base.y + h * 0.3f, base.z}, trunk);
                        ground.quad({base.x, base.y, base.z + w}, {base.x, base.y, base.z - w},
                                    {base.x, base.y + h * 0.3f, base.z - w}, {base.x, base.y + h * 0.3f, base.z + w}, trunk);
                    }
                }
            }
        }
        // start/finish: a chequered line and a gantry in the first chunk
        if (ci == 0) {
            const rr::TrackSample& a = track.at(0);
            const float hw = a.halfWidth;
            const rr::Vec2 fwd = a.t;
            for (int cx = 0; cx < 14; ++cx) {
                for (int cz = 0; cz < 2; ++cz) {
                    const float l0 = -hw + (2 * hw) * cx / 14.0f, l1 = -hw + (2 * hw) * (cx + 1) / 14.0f;
                    const Color c = ((cx + cz) & 1) ? Color{20, 20, 20, 255} : Color{240, 240, 240, 255};
                    auto Q = [&](float lat, float along) {
                        rr::Vec2 p = a.p + a.n * lat + fwd * along;
                        return toWorld(p, track.heightAt(0, lat) + 0.05f);
                    };
                    road.quadN(Q(l0, cz * 0.8f), Q(l1, cz * 0.8f), Q(l1, (cz + 1) * 0.8f), Q(l0, (cz + 1) * 0.8f), {0, 1, 0}, c, c, c, c);
                }
            }
            const float gh = 7.0f, off = hw + 2.5f;
            const Color steel = {120, 124, 130, 255}, banner = {196, 24, 28, 255};
            auto Gp = [&](float lat, float along, float up) {
                rr::Vec2 p = a.p + a.n * lat + fwd * (along + 4.0f);
                return toWorld(p, track.heightAt(0, 0) + up);
            };
            for (int side = -1; side <= 1; side += 2) {
                const float l = side * off, w = 0.4f;
                ground.quad(Gp(l - w, -w, 0), Gp(l + w, -w, 0), Gp(l + w, -w, gh), Gp(l - w, -w, gh), steel);
                ground.quad(Gp(l + w, -w, 0), Gp(l + w, w, 0), Gp(l + w, w, gh), Gp(l + w, -w, gh), steel);
                ground.quad(Gp(l + w, w, 0), Gp(l - w, w, 0), Gp(l - w, w, gh), Gp(l + w, w, gh), steel);
                ground.quad(Gp(l - w, w, 0), Gp(l - w, -w, 0), Gp(l - w, -w, gh), Gp(l - w, w, gh), steel);
            }
            ground.quad(Gp(-off, 0.4f, gh - 1.8f), Gp(off, 0.4f, gh - 1.8f), Gp(off, 0.4f, gh + 0.4f), Gp(-off, 0.4f, gh + 0.4f), banner);
            ground.quad(Gp(off, -0.4f, gh - 1.8f), Gp(-off, -0.4f, gh - 1.8f), Gp(-off, -0.4f, gh + 0.4f), Gp(off, -0.4f, gh + 0.4f), banner);
        }
        Chunk ch;
        if (cnt) ch.centre = Vector3Scale(sum, 1.0f / cnt);
        ch.radius = chunkLen * track.spacing() * 0.55f + 460.0f;
        if (road.vertexCount()) {
            ch.road = LoadModelFromMesh(road.build());
            ch.hasRoad = true;
        }
        if (ground.vertexCount()) {
            ch.ground = LoadModelFromMesh(ground.build());
            ch.hasGround = true;
        }
        chunks_.push_back(ch);
    }

    // --- sky dome: horizon to zenith, with the sun's halo
    {
        MeshBuilder sk;
        const int rings = 14, segs = 36;
        const float R = 3000;
        auto col = [&](float el, float az) {
            const float t = std::pow(std::fmax(0.0f, std::sin(el)), 0.6f);
            Color c = colorMix(env.skyHorizon, env.skyTop, t);
            const Vector3 d = {std::cos(el) * std::sin(az), std::sin(el), -std::cos(el) * std::cos(az)};
            const float g = std::fmax(0.0f, Vector3DotProduct(d, env.sunDir));
            const float glow = env.sunGlow * (std::pow(g, 8.0f) * 0.35f + std::pow(g, 400.0f) * 3.0f);
            const float k = std::fmin(1.0f, glow);
            c = colorMix(c, {255, 244, 220, 255}, k);
            return c;
        };
        auto pt = [&](float el, float az) {
            return Vector3{R * std::cos(el) * std::sin(az), R * std::sin(el), -R * std::cos(el) * std::cos(az)};
        };
        for (int r = 0; r < rings; ++r) {
            const float e0 = -0.12f + (1.62f + 0.12f) * r / rings, e1 = -0.12f + (1.62f + 0.12f) * (r + 1) / rings;
            for (int s = 0; s < segs; ++s) {
                const float a0 = 6.2831853f * s / segs, a1 = 6.2831853f * (s + 1) / segs;
                // inside-facing: wind so the normals point inwards (unlit anyway; culling off while drawing)
                sk.quad(pt(e0, a0), pt(e1, a0), pt(e1, a1), pt(e0, a1), col(e0, a0), col(e1, a0), col(e1, a1), col(e0, a1));
            }
        }
        // stars at night
        if (env.night > 0.5f) {
            for (int s = 0; s < 220; ++s) {
                const float el = 0.15f + 1.35f * hash01(s, 1), az = 6.2831853f * hash01(s, 2);
                const Vector3 c = pt(el, az);
                const float sz = 6.0f + 6.0f * hash01(s, 3);
                const Color sc = colorMul({255, 255, 255, 255}, (1.0f - env.cloud) * (0.5f + 0.5f * hash01(s, 4)));
                sk.quad({c.x - sz, c.y - sz, c.z}, {c.x + sz, c.y - sz, c.z}, {c.x + sz, c.y + sz, c.z}, {c.x - sz, c.y + sz, c.z}, sc);
            }
        }
        sky_ = LoadModelFromMesh(sk.build());
        hasSky_ = true;
    }
}

void World::drawSky(Vector3 cam, LitShader& sh) {
    if (!hasSky_) return;
    sh.setUnlit(true);
    rlDisableDepthMask();
    rlDisableDepthTest();
    rlDisableBackfaceCulling();
    sky_.materials[0].shader = sh.sh;
    DrawModel(sky_, cam, 1.0f, WHITE);
    rlEnableBackfaceCulling();
    rlEnableDepthTest();
    rlEnableDepthMask();
    sh.setUnlit(false);
}

void World::draw(Vector3 cam, LitShader& sh, const EnvLook& env) {
    rlDisableBackfaceCulling();  // the ground and walls are drawn from both sides
    auto visible = [&](const Chunk& c) { return Vector3Distance(c.centre, cam) < c.radius + env.fogEnd * 0.0f + 900.0f + 0.0f * 1 && Vector3Distance(c.centre, cam) < (env.fogEnd + c.radius); };
    sh.setSpecular(0.2f + 0.8f * env.wet);
    for (auto& c : chunks_)
        if (c.hasRoad && visible(c)) {
            c.road.materials[0].shader = sh.sh;
            DrawModel(c.road, {0, 0, 0}, 1.0f, WHITE);
        }
    sh.setSpecular(0.0f);
    for (auto& c : chunks_)
        if (c.hasGround && visible(c)) {
            c.ground.materials[0].shader = sh.sh;
            DrawModel(c.ground, {0, 0, 0}, 1.0f, WHITE);
        }
    rlEnableBackfaceCulling();
}
