#pragma once
// What stands beside the track, as blocks of 1 x 0.5 x 1 m: every fence, post, hoarding, stand, building and tree the
// scene draws, rasterised from the very triangles. For placing cameras (line of sight), nothing else; the ground
// itself is not in it.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "raylib.h"
#include "raymath.h"

class Occluders {
public:
    static constexpr int kTile = 32;       // m
    static constexpr float kLayer = 0.5f;  // m; 64 layers: 32 m up from the ground
    static constexpr float kFloor = 0.6f;  // m: whatever is lower (road, kerbs, a rail's foot) hides no car

    // `near`: whether a plan-view point is close enough to the track to matter.
    template <class Near>
    void reset(float x0, float z0, float x1, float z1, Near near) {
        x0_ = std::floor(x0), z0_ = std::floor(z0);
        w_ = std::max(1, (int)((x1 - x0_) / kTile) + 1), h_ = std::max(1, (int)((z1 - z0_) / kTile) + 1);
        tiles_.clear();
        tiles_.resize((size_t)w_ * h_);
        for (int j = 0; j < h_; ++j)
            for (int i = 0; i < w_; ++i)
                if (near(x0_ + (i + 0.5f) * kTile, z0_ + (j + 0.5f) * kTile)) tiles_[(size_t)j * w_ + i] = std::make_unique<Tile>();
    }
    bool ready() const { return !tiles_.empty(); }

    template <class Ground>
    void mark(Vector3 p, const Ground& ground) {
        int c;
        Tile* t = tileAt(p.x, p.z, &c);
        if (!t) return;
        if (t->base[c] < 0.5f * kUnset) t->base[c] = ground(p.x, p.z);
        const float up = p.y - t->base[c];
        if (up < kFloor || up >= 64 * kLayer) return;
        t->bits[c] |= 1ull << (int)(up / kLayer);
    }
    template <class Ground>
    void triangle(Vector3 a, Vector3 b, Vector3 c, const Ground& ground) {
        constexpr float kStep = 0.45f;
        // rows from a-b towards c, each no further apart than a step
        const int rows = 1 + (int)(std::max(Vector3Distance(a, c), Vector3Distance(b, c)) / kStep);
        if (rows > 2000) return;
        for (int r = 0; r <= rows; ++r) {
            const float v = (float)r / rows;
            const Vector3 p = Vector3Lerp(a, c, v), q = Vector3Lerp(b, c, v);
            const int n = 1 + (int)(Vector3Distance(p, q) / kStep);
            for (int k = 0; k <= n; ++k) mark(Vector3Lerp(p, q, (float)k / n), ground);
        }
    }
    // A tree: its crown from a fifth of the way up (bushes from the ground).
    template <class Ground>
    void tree(Vector3 base, float height, float radius, bool bush, const Ground& ground) {
        for (float x = -radius; x <= radius; x += 0.9f)
            for (float z = -radius; z <= radius; z += 0.9f) {
                const float r = std::sqrt(x * x + z * z) / std::max(radius, 0.1f);
                if (r > 1) continue;
                const float mid = bush ? 0.4f : 0.6f, half = (bush ? 0.6f : 0.42f) * std::sqrt(1 - r * r);
                for (float y = std::max(0.0f, mid - half) * height; y < (mid + half) * height; y += 0.45f)
                    mark({base.x + x, base.y + y, base.z + z}, ground);
            }
        for (float y = 0; y < 0.5f * height; y += 0.45f) mark({base.x, base.y + y, base.z}, ground);
    }

    bool solid(Vector3 p) const {
        int c;
        const Tile* t = tileAt(p.x, p.z, &c);
        if (!t || !t->bits[c]) return false;
        const float up = p.y - t->base[c];
        return up >= 0 && up < 64 * kLayer && (t->bits[c] >> (int)(up / kLayer) & 1);
    }
    // How far along from..to (m, from `skip`) the line first meets something, or -1.
    float hit(Vector3 from, Vector3 to, float skip = 0) const {
        const Vector3 d = Vector3Subtract(to, from);
        const float len = Vector3Length(d);
        if (len < 0.01f) return -1;
        const Vector3 u = Vector3Scale(d, 1 / len);
        for (float t = skip; t < len; t += 0.9f)
            if (solid(Vector3Add(from, Vector3Scale(u, t)))) return t;
        return -1;
    }
    // Room for a camera and its operator at p.
    bool room(Vector3 p, float r) const {
        for (float x : {-r, 0.0f, r})
            for (float z : {-r, 0.0f, r})
                for (float y : {-0.6f, 0.0f, 0.6f})
                    if (solid({p.x + x, p.y + y, p.z + z})) return false;
        return true;
    }

private:
    static constexpr float kUnset = -1e9f;
    struct Tile {
        uint64_t bits[kTile * kTile] = {};
        float base[kTile * kTile];
        Tile() { std::fill(base, base + kTile * kTile, kUnset); }
    };
    Tile* tileAt(float x, float z, int* cell) const {
        const float fx = x - x0_, fz = z - z0_;
        if (fx < 0 || fz < 0) return nullptr;
        const int ix = (int)fx, iz = (int)fz;
        if (ix >= w_ * kTile || iz >= h_ * kTile) return nullptr;
        *cell = (iz % kTile) * kTile + ix % kTile;
        return tiles_[(size_t)(iz / kTile) * w_ + ix / kTile].get();
    }
    float x0_ = 0, z0_ = 0;
    int w_ = 0, h_ = 0;
    std::vector<std::unique_ptr<Tile>> tiles_;
};
