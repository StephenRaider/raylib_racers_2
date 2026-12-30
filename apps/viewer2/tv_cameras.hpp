#pragma once
// The trackside TV cameras: where they stand and what stretch of the track each one can film.
// Built once per track, deterministically, from the track and the terrain. Nothing here is ever
// seen by the simulation.
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "raylib.h"
#include "raymath.h"
#include "track.hpp"

namespace tv {

enum Kind { LONG, EXIT, WIDE, HEAD, SIDE, GRID, KINDS };

struct Spot {
    Vector3 pos{};
    float s = 0;             // the track distance it stands beside
    int side = 1;            // +1 left of the track, -1 right
    Kind kind = LONG;
    float from = 0, len = 0;  // it films a car whose track distance is in [from, from + len]
};

// How much of the frame's width a lone car fills.
inline float fill(Kind k) {
    switch (k) {
        case WIDE: return 0.13f;
        case SIDE: return 0.30f;
        default: return 0.27f;
    }
}

class Cameras {
public:
    std::vector<Spot> spots;

    // The race's track, which may be a new object of the same circuit. False: the cameras need building.
    bool follow(const rr::Track& track) {
        if (spots.empty() || track.name() != name_ || track.size() != size_) return false;
        tr_ = &track;
        return true;
    }
    void build(const rr::Track& track, std::function<float(float, float)> ground) {
        tr_ = &track;
        name_ = track.name(), size_ = track.size();
        ground_ = std::move(ground);
        hashSamples();
        spots.clear();
        const float L = tr_->length();
        // the start: from beyond the line, looking back down the pit straight at the grid
        place(GRID, {95, 115, 75, 140, 60}, 0, {8.5f, 10.0f, 7.0f});
        // the corners: a long lens that watches the cars arrive, one that watches them leave, and every
        // other corner an elevated wide
        int n = 0;
        for (const RRTurn& t : tr_->turns()) {
            const int out = -t.direction;
            const float arc = std::fmod(t.end_s - t.start_s + L, L);
            if (t.angle < 0.35f) continue;  // a kink is part of its straight
            place(LONG, {t.apex_s, t.start_s + 12, t.apex_s + 15, t.start_s - 8, t.apex_s + 30}, out, {6.5f, 8.0f, 5.5f});
            place(EXIT, {t.start_s + arc + 45, t.start_s + arc + 70, t.start_s + arc + 25, t.start_s + arc + 100},
                  n % 2 ? out : -out, {5.5f, 7.0f, 9.0f});
            if (t.angle > 0.8f && n % 2 == 0)
                place(WIDE, {t.apex_s + 5, t.apex_s - 20, t.apex_s + 30}, out, {13.0f, 11.0f, 15.0f});
            ++n;
        }
        // the straights: head-on long lenses and side pan cameras, turn about
        float run = 0;
        int k = 0;
        for (float s = 0; s < L; s += 10) {
            run = tr_->turnAt(s) < 0 ? run + 10 : 0;
            if (run >= 230) {
                const int side = k % 2 ? 1 : -1;
                if (k % 2) place(SIDE, {s - 60, s - 90, s - 40}, side, {6.5f, 8.0f, 5.5f});
                else place(HEAD, {s, s - 30, s + 20}, side, {6.0f, 8.0f, 5.0f});
                ++k;
                run = 70;
            }
        }
        // wherever no camera can see the car, stand one more
        for (int pass = 0; pass < 3; ++pass) {
            for (float s = 0; s < L; s += 15) {
                if (covered(s)) continue;
                const Kind kind = pass == 2 ? SIDE : HEAD;
                for (float ahead : {70.0f, 45.0f, 100.0f, 20.0f, 130.0f, 0.0f, -20.0f}) {
                    if (!place(kind, {s + ahead}, 0, {6.5f, 9.0f, 12.0f, 16.0f})) continue;
                    if (covers(spots.back(), s)) break;
                    spots.pop_back();
                }
            }
        }
    }

    // Track distance left before the car leaves this camera's stretch, or -1 if it is not in it.
    float remaining(const Spot& c, float s) const {
        const float d = wrapped(s - c.from);
        return d <= c.len ? c.len - d : -1.0f;
    }
    bool covers(const Spot& c, float s) const { return remaining(c, s) >= 0; }
    bool covered(float s) const {
        for (const Spot& c : spots)
            if (covers(c, s)) return true;
        return false;
    }
    float wrapped(float d) const {
        d = std::fmod(d, tr_->length());
        return d < 0 ? d + tr_->length() : d;
    }

    // The point a car at track distance s (middle of the road) presents to a camera.
    Vector3 carPoint(float s, float lateral = 0) const {
        const rr::Vec2 v = tr_->pointAt(s, lateral);
        return {v.x, tr_->heightAt(s, lateral) + 0.6f, -v.y};
    }

    // Is the line from a camera to a point by the road clear? It may not dip into the ground, pass through
    // a footbridge, or leave the corridor between the barriers low down (trees, stands and buildings).
    bool clearLine(Vector3 from, Vector3 to) const {
        const float len = Vector3Distance(from, to);
        const int n = std::max(2, (int)(len / 4.0f));
        for (int i = 1; i < n; ++i) {
            const float t = (float)i / n;
            const Vector3 p = Vector3Lerp(from, to, t);
            if (p.y < ground_(p.x, p.z) + 0.25f) return false;
            if (t * len < 7.0f) continue;  // the camera's own stand, just behind the barrier
            float lat;
            const int k = nearest({p.x, -p.z}, &lat);
            if (k < 0) {
                if (p.y < ground_(p.x, p.z) + 12.0f) return false;
                continue;
            }
            const auto& a = tr_->at(k);
            if (std::fabs(lat) > tr_->barrierOffset(a.s, lat > 0 ? 1 : -1, a.halfWidth) + 2.5f && p.y < a.z + 9.0f)
                return false;
        }
        for (const auto& f : tr_->features()) {
            if (f.kind != "bridge") continue;
            const auto& a = tr_->at(tr_->indexAt(f.s0));
            // where the line crosses the bridge's two faces
            const float d0 = (from.x - a.p.x) * a.t.x + (-from.z - a.p.y) * a.t.y;
            const float d1 = (to.x - a.p.x) * a.t.x + (-to.z - a.p.y) * a.t.y;
            for (float face : {-2.6f, 2.6f}) {
                if ((d0 - face) * (d1 - face) >= 0) continue;
                const Vector3 p = Vector3Lerp(from, to, (face - d0) / (d1 - d0));
                const float across = (p.x - a.p.x) * a.n.x + (-p.z - a.p.y) * a.n.y;
                if (std::fabs(across) < a.halfWidth + 25.0f && p.y > a.z + 6.8f && p.y < a.z + 10.8f) return false;
            }
        }
        return true;
    }

    // Whether the camera can film a car at s: near enough, in sight, and not from behind.
    bool films(const Spot& c, float s, float lateral = 0) const {
        const Vector3 p = carPoint(s, lateral);
        const float dx = c.pos.x - p.x, dz = c.pos.z - p.z;
        const float d = std::sqrt(dx * dx + dz * dz);
        const float maxD = c.kind == WIDE ? 190.0f : c.kind == SIDE ? 130.0f : 265.0f;
        if (d < 9.0f || d > maxD) return false;
        const rr::Vec2 t = tr_->dirAt(s);
        const float cosA = (t.x * dx - t.y * dz) / d;  // 1: coming straight at the lens
        if (cosA < -0.45f) return false;               // going away
        return clearLine(c.pos, p);
    }

    // Outside the barrier of every part of the track, and above the ground.
    bool standable(Vector3 p) const {
        const rr::Vec2 v{p.x, -p.z};
        for (int i = 0; i < tr_->size(); i += 2) {
            const auto& a = tr_->at(i);
            const rr::Vec2 d = v - a.p;
            const float d2 = rr::dot(d, d);
            if (d2 > 60.0f * 60.0f) continue;
            const float barrier = tr_->barrierOffset(a.s, rr::dot(d, a.n) > 0 ? 1 : -1, a.halfWidth);
            if (d2 < (barrier + 0.8f) * (barrier + 0.8f)) return false;
        }
        return p.y > ground_(p.x, p.z) + 2.0f;
    }

private:
    // Tries the track distances in turn (on the given side, or both for 0) and the heights above the road;
    // keeps the candidate that films the longest stretch.
    bool place(Kind kind, const std::vector<float>& at, int side, const std::vector<float>& heights) {
        const float L = tr_->length();
        Spot best;
        float bestScore = 0;
        for (float s0 : at) {
            const float s = wrapped(s0);
            bool bridge = false;
            for (const auto& f : tr_->features())
                if (f.kind == "bridge" && std::fabs(std::remainder(f.s0 - s, L)) < 14.0f) bridge = true;
            if (bridge) continue;
            for (int sd : {1, -1}) {
                if (side != 0 && sd != side) continue;
                // not in the pit lane or among its garages
                if (tr_->hasPit() && sd == tr_->pit().side && tr_->inPitArea(s)) continue;
                const auto& sm = tr_->at(tr_->indexAt(s));
                const float back = kind == WIDE ? 2.2f : 1.4f;
                const float lat = sd * (tr_->barrierOffset(s, sd, sm.halfWidth) + back);
                const rr::Vec2 v = tr_->pointAt(s, lat);
                const float road = tr_->heightAt(s, 0);
                for (float h : heights) {
                    Spot c;
                    c.kind = kind, c.s = s, c.side = sd;
                    c.pos = {v.x, std::max(road + h, ground_(v.x, -v.y) + std::min(h, 3.5f)), -v.y};
                    if (!standable(c.pos)) continue;
                    stretch(c);
                    bool twin = false;  // as good as a camera that is already there
                    for (const Spot& o : spots)
                        if (Vector3Distance(o.pos, c.pos) < 18.0f) twin = true;
                    if (twin || c.len < 55.0f) continue;
                    if (c.len > bestScore * 1.2f) bestScore = c.len, best = c;  // (the earlier choices are the better ones)
                    break;  // the preferred height that works
                }
            }
        }
        if (bestScore <= 0) return false;
        spots.push_back(best);
        return true;
    }

    // The longest unbroken stretch of track the camera can film.
    void stretch(Spot& c) const {
        constexpr float kStep = 6.0f;
        float runFrom = 0, run = -1;
        c.len = 0;
        for (float d = -300.0f; d <= 80.0f; d += kStep) {
            if (films(c, wrapped(c.s + d))) {
                if (run < 0) runFrom = d, run = 0;
                else run += kStep;
                if (run > c.len) c.len = run, c.from = wrapped(c.s + runFrom);
            } else {
                run = -1;
            }
        }
    }

    // Centreline samples by plan-view cell, for the line of sight.
    void hashSamples() {
        x0_ = y0_ = 1e9f;
        float x1 = -1e9f, y1 = -1e9f;
        for (int i = 0; i < tr_->size(); ++i) {
            const auto& a = tr_->at(i);
            x0_ = std::min(x0_, a.p.x), y0_ = std::min(y0_, a.p.y);
            x1 = std::max(x1, a.p.x), y1 = std::max(y1, a.p.y);
        }
        x0_ -= kCell, y0_ -= kCell;
        w_ = (int)((x1 - x0_) / kCell) + 2, h_ = (int)((y1 - y0_) / kCell) + 2;
        cells_.assign((size_t)w_ * h_, {});
        for (int i = 0; i < tr_->size(); i += 3) {
            const auto& a = tr_->at(i);
            cells_[(size_t)((a.p.y - y0_) / kCell) * w_ + (size_t)((a.p.x - x0_) / kCell)].push_back(i);
        }
    }
    int nearest(rr::Vec2 p, float* lateral) const {
        const int cx = (int)std::floor((p.x - x0_) / kCell), cy = (int)std::floor((p.y - y0_) / kCell);
        int best = -1;
        float bd = 1e30f;
        for (int y = std::max(0, cy - 1); y <= std::min(h_ - 1, cy + 1); ++y)
            for (int x = std::max(0, cx - 1); x <= std::min(w_ - 1, cx + 1); ++x)
                for (int i : cells_[(size_t)y * w_ + x]) {
                    const rr::Vec2 d = p - tr_->at(i).p;
                    const float d2 = rr::dot(d, d);
                    if (d2 < bd) bd = d2, best = i;
                }
        if (best >= 0) *lateral = rr::dot(p - tr_->at(best).p, tr_->at(best).n);
        return best;
    }

    static constexpr float kCell = 48.0f;
    const rr::Track* tr_ = nullptr;
    std::string name_;
    int size_ = 0;
    std::function<float(float, float)> ground_;
    float x0_ = 0, y0_ = 0;
    int w_ = 0, h_ = 0;
    std::vector<std::vector<int>> cells_;
};

// Which camera takes the car next. `from` is the camera on air (-1: none). Prefers a long stretch still
// to come, the car seen coming, and an angle unlike the one on air.
inline int choose(const Cameras& cams, int from, float s, float speed, const Vector3& car, int cuts) {
    int best = -1;
    float bestScore = -1e30f;
    for (int i = 0; i < (int)cams.spots.size(); ++i) {
        const Spot& c = cams.spots[i];
        const float rem = cams.remaining(c, s);
        if (rem < 0 || (i == from)) continue;
        const float d = Vector3Distance(c.pos, car);
        if (d > 265.0f) continue;
        const float secs = rem / std::max(speed, 8.0f);
        // above all a shot that lasts
        float score = 1.5f * std::min(secs, 4.0f);
        if (secs < 2.5f) score -= 1.0f + 2.0f * (2.5f - secs);
        score -= std::max(0.0f, d - 170.0f) / 80.0f;
        if (c.kind == LONG) score += 0.5f;
        if (c.kind == WIDE) score += (cuts % 5 == 3) ? 0.9f : -0.6f;
        if (c.kind == GRID) score += 0.4f;
        if (from >= 0) {
            const Spot& o = cams.spots[from];
            if (o.kind == c.kind) score -= 0.3f;
            const Vector3 a = Vector3Normalize(Vector3Subtract(car, o.pos)), b = Vector3Normalize(Vector3Subtract(car, c.pos));
            const float ratio = d / std::max(1.0f, Vector3Distance(o.pos, car));
            if (Vector3DotProduct(a, b) > 0.87f && ratio > 0.6f && ratio < 1.7f) score -= 1.2f;  // a jump cut
        }
        if (score > bestScore) bestScore = score, best = i;
    }
    if (best >= 0) return best;
    // no camera has this spot in its stretch: the nearest that can see it, or failing that the nearest
    float bd = 1e30f;
    for (int i = 0; i < (int)cams.spots.size(); ++i) {
        const float d = Vector3Distance(cams.spots[i].pos, car) + (cams.clearLine(cams.spots[i].pos, car) ? 0.0f : 1000.0f);
        if (d < bd) bd = d, best = i;
    }
    return best;
}

// Critically damped easing of x towards target, reaching it in about `time` seconds.
inline void damp(float& x, float& v, float target, float time, float dt) {
    const float w = 2.0f / time, e = std::exp(-w * dt);
    const float d = x - target, k = (v + w * d) * dt;
    x = target + (d + k) * e;
    v = (v - w * k) * e;
}

}  // namespace tv
