// What the night and rain presets need from the track: the floodlight masts and the ground map, a picture of the
// circuit from above that says how much floodlight falls where, which line dries first and where water stands.
// Drawing only; nothing here is built until a preset asks for it, so a dry day costs nothing.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "track_scene.hpp"

#include "raymath.h"
#include "rlgl.h"

using gfx::Vertex;
using rr::Vec2;

namespace {

float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// A box round `o` with half extents along three axes, open at none of its sides.
void box(gfx::MeshBuilder& mb, Vector3 o, Vector3 ax, Vector3 ay, Vector3 az, float grey) {
    const Vector3 a[3] = {ax, ay, az};
    const unsigned char g = (unsigned char)(std::clamp(grey, 0.0f, 1.0f) * 255);
    for (int k = 0; k < 3; ++k)
        for (float s : {1.0f, -1.0f}) {
            const Vector3 c = o + a[k] * s, n = Vector3Normalize(a[k] * s), u = a[(k + 1) % 3], v = a[(k + 2) % 3] * s;
            const Vector3 p[4] = {c + u * -1.0f + v * -1.0f, c + u + v * -1.0f, c + u + v, c + u * -1.0f + v};
            const Vector2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            mb.reserve(4);
            int i[4];
            for (int j = 0; j < 4; ++j) {
                Vertex w{};
                w.p = p[j];
                w.n = n;
                w.uv = uv[j];
                w.c[0] = w.c[1] = w.c[2] = g;
                w.c[3] = 255;
                i[j] = mb.add(w);
            }
            mb.tri(i[0], i[1], i[2]);
            mb.tri(i[0], i[2], i[3]);
        }
}

}  // namespace

void TrackScene::drawCutouts(gfx::Renderer& r) const {
    const Vector3 cam = r.cameraPosition();
    for (const Part& p : parts_)
        if (p.cutout && !leftOut(p))
            for (size_t i = 0; i < p.meshes.size(); ++i) {
                const BoundingBox& b = p.boxes[i];
                const float dx = std::max({b.min.x - cam.x, 0.0f, cam.x - b.max.x}), dz = std::max({b.min.z - cam.z, 0.0f, cam.z - b.max.z});
                if (r.inView(b) && !hides(Vector3Scale(Vector3Add(b.min, b.max), 0.5f), Vector3Scale(Vector3Subtract(b.max, b.min), 0.5f)) && (p.maxDist <= 0 || dx * dx + dz * dz < p.maxDist * p.maxDist)) r.draw(p.meshes[i], p.mat, MatrixIdentity());
            }
}

void TrackScene::setLamps(bool on, const std::function<bool(Vector3, float)>& inTheWay) {
    lampsOn_ = on;
    if (on && !lampsBuilt_) {
        buildLamps(inTheWay);
        poolLight();
    }
}

// Masts of six floodlights every 45 m on alternate sides, wherever the venue has no lamp posts of its own within
// 90 m, and a lit face under every lamp head. A mast that would be `inTheWay` of a camera moves back, along or
// across the road, and is left out where nothing helps.
void TrackScene::buildLamps(const std::function<bool(Vector3, float)>& inTheWay) {
    lampsBuilt_ = true;
    const rr::Track& tr = *tr_;
    const float L = tr.length();
    const std::vector<Vector3> venue = lampHeads_;
    gfx::MeshBuilder steel, light;
    for (const Vector3& p : venue) box(light, p, {0.15f, 0, 0}, {0, 0.02f, 0}, {0, 0, 0.15f}, 1.0f);
    int masts = 0, dropped = 0;
    const int n = std::max(8, (int)std::lround(L / 45.0f));
    for (int k = 0; k < n; ++k) {
        const int first = (k & 1) ? 1 : -1;
        bool done = false, blocked = false;
        for (int t = 0; t < 10 * 6 && !done; ++t) {
            static constexpr float kAlong[5] = {0, 9, -9, 18, -18}, kBack[6] = {4.0f, 2.5f, 7.0f, 1.6f, 10.0f, 14.0f};
            const float s = std::fmod((k + 0.5f) * L / n + kAlong[t / 12] + L, L), hw = tr.at(tr.indexAt(s)).halfWidth, back = kBack[t % 6];
            const int side = t / 6 % 2 ? -first : first;
            const float lat = side * (tr.barrierOffset(s, side, hw) + back);
            const Vec2 q = tr.pointAt(s, lat);
            if (!clearOf(q, 1.2f) || (tr.hasPit() && side == tr.pit().side && tr.inPitArea(s))) continue;
            if (builtUpon(s, side, back, true)) continue;
            const float g = groundHeight(q.x, -q.y), top = std::max(g, tr.heightAt(s, 0)) + 15.0f;
            bool near = false;
            for (const Vector3& v : venue)
                if (std::hypot(v.x - q.x, v.z + q.y) < 90.0f) near = true;
            if (near) break;
            if (inTheWay && inTheWay({q.x, g, -q.y}, top + 1.2f)) {
                blocked = true;
                continue;
            }
            const Vec2 d = tr.dirAt(s);
            const Vector3 along = {d.x, 0, -d.y}, in = Vector3{-d.y, 0, -d.x} * (float)-side;  // in: towards the road
            const Vector3 foot = {q.x, g, -q.y}, up = {0, 1, 0};
            const float h = top - g;
            box(steel, foot + up * (h * 0.5f - 0.3f), along * 0.13f, up * (h * 0.5f + 0.3f), in * 0.13f, 0.30f);
            box(steel, foot + up * h + in * 0.25f, along * 1.7f, up * 0.06f, in * 0.06f, 0.30f);
            box(steel, foot + up * (h + 0.75f) + in * 0.25f, along * 1.7f, up * 0.06f, in * 0.06f, 0.30f);
            const Vector3 face = Vector3Normalize(in * 0.62f + up * -0.78f), tilt = Vector3Normalize(Vector3CrossProduct(face, along));
            for (int row = 0; row < 2; ++row)
                for (int c = 0; c < 3; ++c) {
                    const Vector3 o = foot + up * (h + 0.75f * row) + in * 0.45f + along * ((c - 1) * 1.15f);
                    box(steel, o + face * -0.10f, along * 0.34f, tilt * 0.26f, face * 0.09f, 0.12f);
                    box(light, o, along * 0.30f, tilt * 0.22f, face * 0.012f, 1.0f);
                }
            lampHeads_.push_back(foot + up * (h + 0.4f) + in * 0.5f);
            ++masts;
            done = true;
        }
        dropped += blocked && !done;
    }
    auto part = [&](gfx::MeshBuilder& mb, const gfx::Material& mat) {
        Part p;
        p.kind = kind_;
        p.meshes = mb.build();
        p.mat = mat;
        p.shadows = false;  // (a mast's own shadow by its own light: none)
        p.night = true;
        p.kind = gfx::Lab::LAMPS;
        finishPart(p);
        if (!p.meshes.empty()) parts_.push_back(std::move(p));
    };
    gfx::Material m;
    m.layer[0] = &concrete_;
    m.scale[0] = 5.0f;
    m.tint = {1.62f, 1.60f, 2.02f};
    m.vertexTint = true;
    m.normalStrength = 0.0f;
    m.roughness = 0.8f;
    // light strips along the roofs, and the lamps of car parks, camps and villages out in the dark
    gfx::MeshBuilder strip, warm;
    for (const auto& [a, b] : lightStrips_) {
        const Vector3 half = (b - a) * 0.5f;
        if (Vector3Length(half) < 0.1f) continue;
        const Vector3 out = Vector3Normalize(Vector3CrossProduct(half, {0, 1, 0}));
        box(strip, (a + b) * 0.5f, half * 0.94f, {0, 0.05f, 0}, out * 0.05f, 1.0f);
    }
    // low lamps on thin posts along the service roads behind the barriers
    for (int k = 0; k < 2 * (int)(L / 34.0f); ++k) {
        const int side = k & 1 ? 1 : -1;
        const float s = std::fmod(k * 17.0f + 8.0f, L), back = 7.0f + 11.0f * (float)((k * 37) % 17) / 16.0f;
        const Vec2 q = tr.pointAt(s, side * (tr.barrierOffset(s, side, tr.at(tr.indexAt(s)).halfWidth) + back));
        if (!clearOf(q, 1.0f) || builtUpon(s, side, back) || (tr.hasPit() && side == tr.pit().side && tr.inPitArea(s))) continue;
        const Vector3 foot = {q.x, groundHeight(q.x, -q.y), -q.y};
        const float h = 3.4f + 1.2f * (float)((k * 53) % 11) / 10.0f;
        if (inTheWay && inTheWay(foot, foot.y + h + 0.5f)) continue;
        box(steel, foot + Vector3{0, 0.5f * h, 0}, {0.04f, 0, 0}, {0, 0.5f * h, 0}, {0, 0, 0.04f}, 0.2f);
        box(warm, foot + Vector3{0, h, 0}, {0.13f, 0, 0}, {0, 0.07f, 0}, {0, 0, 0.13f}, 1.0f);
        smallLamps_.push_back(foot + Vector3{0, h, 0});
    }
    const float wide = 0.5f * extent_ + 420.0f;
    for (int k = 0, put = 0; k < 4000 && put < 700; ++k) {
        auto rnd = [&](int j) {
            std::uint32_t h = (std::uint32_t)(k * 7919 + j * 104729 + 17) * 2654435761u;
            h = (h ^ (h >> 15)) * 2246822519u;
            return (float)((h ^ (h >> 13)) & 0xffff) / 65535.0f;
        };
        // (in clusters: a village, a car park)
        const int c = k / 9;
        std::uint32_t q = (std::uint32_t)(c + 5) * 2654435761u;
        q = (q ^ (q >> 15)) * 2246822519u, q ^= q >> 13;
        const float cx = centre_.x + ((q & 0xffff) / 32767.5f - 1) * wide, cz = centre_.z + ((q >> 16) / 32767.5f - 1) * wide;
        const float x = cx + (rnd(0) - 0.5f) * 90.0f, z = cz + (rnd(1) - 0.5f) * 90.0f;
        float d;
        if (nearest({x, -z}, 75.0f, &d) >= 0) continue;
        const float r = 0.20f + 0.20f * rnd(2);
        box(rnd(3) < 0.7f ? warm : strip, {x, groundHeight(x, z) + 5.0f + 9.0f * rnd(4), z}, {r, 0, 0}, {0, r, 0}, {0, 0, r}, 0.5f + 0.5f * rnd(5));
        ++put;
    }
    part(steel, m);
    m.glow = 2.2f;
    m.tint = {1.62f, 1.68f, 2.30f};
    part(strip, m);
    m.glow = 14.0f;
    m.tint = {1.75f, 1.05f, 0.62f};
    part(warm, m);
    m.glow = 34.0f;
    m.tint = {1.62f, 1.68f, 2.30f};
    m.doubleSided = true;
    part(light, m);
    std::printf("lamps: %d posts of the venue, %d masts, %d left out of the cameras' way\n", (int)venue.size(), masts, dropped);
}

// The line the cars take, near enough: the path of least curvature inside the tarmac, relaxed at 32, 16, 8 and 4 m.
std::vector<float> TrackScene::racingLine() const {
    const rr::Track& tr = *tr_;
    const float L = tr.length();
    std::vector<float> off;
    for (float step : {32.0f, 16.0f, 8.0f, 4.0f}) {
        const int n = std::max(16, (int)std::lround(L / step));
        std::vector<float> o(n, 0.0f), room(n);
        std::vector<Vec2> c(n), nr(n), p(n);
        for (int i = 0; i < n; ++i) {
            const float s = L * i / n;
            c[i] = tr.pointAt(s, 0);
            nr[i] = tr.pointAt(s, 1) - c[i];
            room[i] = std::max(0.5f, tr.at(tr.indexAt(s)).halfWidth - 1.1f);
            if (!off.empty()) {
                const float x = (float)off.size() * i / n;
                const int k = (int)x;
                o[i] = off[k % off.size()] * (1 - (x - k)) + off[(k + 1) % off.size()] * (x - k);
            }
            p[i] = c[i] + nr[i] * o[i];
        }
        for (int it = 0; it < 260; ++it)
            for (int i = 0; i < n; ++i) {
                const Vec2 &a = p[(i + n - 2) % n], &b = p[(i + n - 1) % n], &d = p[(i + 1) % n], &e = p[(i + 2) % n];
                const Vec2 m = ((b + d) * 4.0f - a - e) * (1.0f / 6.0f) - c[i];
                o[i] = std::clamp(m.x * nr[i].x + m.y * nr[i].y, -room[i], room[i]);
                p[i] = c[i] + nr[i] * o[i];
            }
        off = o;
    }
    std::vector<float> out(tr.size());
    for (int i = 0; i < tr.size(); ++i) {
        const float x = tr.at(i).s / L * off.size();
        const int k = (int)x;
        out[i] = off[k % off.size()] * (1 - (x - k)) + off[(k + 1) % off.size()] * (x - k);
    }
    return out;
}

// The floodlight gathers in a pool under every mast and thins out between them.
void TrackScene::poolLight() {
    GroundMap& g = groundMap_;
    if (g.px.empty() || lampHeads_.empty()) return;
    const float texel = 1.0f / (g.rect.z * g.w), reach = 60.0f;
    std::vector<float> sum((size_t)g.w * g.h, 0.0f);
    for (const Vector3& p : lampHeads_) {
        // (it is aimed at the road: the brightest spot lies some way in front of the mast, which is close enough to under it)
        const float h = std::clamp(p.y - groundHeight(p.x, p.z), 9.0f, 22.0f);
        const int cx = (int)((p.x - g.rect.x) / texel), cz = (int)((p.z - g.rect.y) / texel), r = (int)(reach / texel);
        for (int z = std::max(0, cz - r); z <= std::min(g.h - 1, cz + r); ++z)
            for (int x = std::max(0, cx - r); x <= std::min(g.w - 1, cx + r); ++x) {
                const float dx = (x - cx) * texel, dz = (z - cz) * texel, q = (dx * dx + dz * dz) / (h * h * 1.7f);
                sum[(size_t)z * g.w + x] += 1.0f / ((1 + q) * (1 + q)) * (1.0f - smooth(0.6f * reach, reach, std::sqrt(dx * dx + dz * dz)));
            }
    }
    for (size_t k = 0; k < sum.size(); ++k)
        if (g.flood[k]) {
            const float pool = 0.30f + 0.78f * (1.0f - std::exp(-1.15f * sum[k]));
            g.px[k * 4] = g.flood[k] = (unsigned char)std::min(255.0f, g.flood[k] * pool + 0.5f);
        }
    rlUpdateTexture(g.tex, 0, 0, g.w, g.h, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, g.px.data());
    g.px.clear(), g.px.shrink_to_fit();
}

float TrackScene::GroundMap::floodAt(float x, float z) const {
    const int i = (int)((x - rect.x) * rect.z * w), k = (int)((z - rect.y) * rect.w * h);
    return i < 0 || k < 0 || i >= w || k >= h || flood.empty() ? 0.0f : flood[(size_t)k * w + i] / 255.0f;
}

const TrackScene::GroundMap& TrackScene::groundMap() {
    if (groundMap_.tex) return groundMap_;
    const rr::Track& tr = *tr_;
    GroundMap& g = groundMap_;
    const float margin = 150.0f, size = extent_ + 2 * margin, texel = std::max(0.8f, size / 2048.0f);
    const int n = std::min(2048, (int)std::ceil(size / texel));
    g.w = g.h = n;
    const float x0 = centre_.x - 0.5f * size, z0 = centre_.z - 0.5f * size;
    g.rect = {x0, z0, 1.0f / (n * texel), 1.0f / (n * texel)};
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < tr.size(); ++i) lo = std::min(lo, tr.at(i).z), hi = std::max(hi, tr.at(i).z);
    lo -= 2, hi += 2;
    g.y = {lo, hi - lo};

    // paint the road and the ground out to the barriers, half a texel at a time
    const std::vector<float> line = racingLine();
    const size_t cells = (size_t)n * n;
    std::vector<float> dist(cells, 1e9f), across(cells, 1e9f), inside(cells, 0.0f);
    std::vector<unsigned char> px(cells * 4, 0);
    const float L = tr.length(), ds = 0.5f * texel;
    for (float s = 0; s < L; s += ds) {
        const int i = tr.indexAt(s);
        const auto& a = tr.at(i);
        const float left = tr.barrierOffset(s, 1, a.halfWidth), right = -tr.barrierOffset(s, -1, a.halfWidth);
        const Vec2 c = tr.pointAt(s, 0), nr = tr.pointAt(s, 1) - c;
        const float sag = std::clamp(a.vcurv / 0.0025f, 0.0f, 1.0f) * (1.0f - smooth(0.0f, 0.03f, std::fabs(a.grade)));
        const unsigned char height = (unsigned char)std::clamp((a.z - lo) / (hi - lo) * 255 + 0.5f, 0.0f, 255.0f);
        for (float l = right; l <= left; l += 0.5f * texel) {
            const Vec2 q = c + nr * l;
            const int ix = (int)((q.x - x0) / texel), iz = (int)((-q.y - z0) / texel);
            if (ix < 0 || iz < 0 || ix >= n || iz >= n) continue;
            const size_t k = (size_t)iz * n + ix;
            // (where two stretches overlap, or the spoke fans cross inside a bend, the nearer to its centreline wins)
            if (std::fabs(l) >= across[k]) continue;
            across[k] = std::fabs(l);
            dist[k] = 0;
            inside[k] = 1.0f - 0.5f * smooth(0.5f, 13.0f, std::fabs(l) - a.halfWidth);  // aimed at the road
            const float u = l / a.halfWidth;
            const float dl = (l - line[i]) / 1.7f;
            const float drier = std::fabs(l) < a.halfWidth ? std::exp(-dl * dl) : 0.0f;
            // water runs to the lower side of a banked road, to both edges of a flat one, and stands in dips
            const float low = std::clamp(0.5f - 14.0f * a.bank * (u > 0 ? 1.0f : -1.0f), 0.0f, 1.0f);
            const float hold = std::fabs(u) < 1.0f ? 0.25f + 0.55f * low * smooth(0.45f, 0.95f, std::fabs(u)) + 0.4f * sag : 0.45f;
            px[k * 4 + 1] = (unsigned char)(drier * 255);
            px[k * 4 + 2] = (unsigned char)(std::clamp(hold, 0.0f, 1.0f) * 255);
            px[k * 4 + 3] = height;
        }
    }
    // distance to the nearest barrier outside them (two sweeps), carrying the road's height and water along
    auto relax = [&](size_t k, size_t from, float d) {
        if (dist[from] + d >= dist[k]) return;
        dist[k] = dist[from] + d;
        inside[k] = inside[from];
        px[k * 4 + 2] = px[from * 4 + 2];
        px[k * 4 + 3] = px[from * 4 + 3];
    };
    const float d1 = texel, d2 = 1.4142f * texel;
    for (int z = 1; z < n - 1; ++z)
        for (int x = 1; x < n - 1; ++x) {
            const size_t k = (size_t)z * n + x;
            relax(k, k - 1, d1), relax(k, k - n, d1), relax(k, k - n - 1, d2), relax(k, k - n + 1, d2);
        }
    for (int z = n - 2; z > 0; --z)
        for (int x = n - 2; x > 0; --x) {
            const size_t k = (size_t)z * n + x;
            relax(k, k + 1, d1), relax(k, k + n, d1), relax(k, k + n + 1, d2), relax(k, k + n - 1, d2);
        }
    // light between the barriers, falling off quickly behind them (even, until poolLight)
    g.flood.assign(cells, 0);
    for (size_t k = 0; k < cells; ++k) {
        const float d = std::max(0.0f, dist[k] - 2.0f) / 7.0f;
        const float f = dist[k] > 140.0f ? 0.0f : inside[k] * (1.0f / (1.0f + d * d)) * (1.0f - smooth(70.0f, 140.0f, dist[k]));
        px[k * 4] = g.flood[k] = (unsigned char)(f * 255 + 0.5f);
    }
    g.tex = rlLoadTexture(px.data(), n, n, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    g.px = std::move(px);
    if (lampsBuilt_) poolLight();
    rlTextureParameters(g.tex, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(g.tex, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(g.tex, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(g.tex, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    return g;
}
