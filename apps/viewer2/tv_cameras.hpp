#pragma once
// The trackside TV cameras: where they stand, what stretch of the track each one can film, and which one takes the
// car when. Built once per track, deterministically, from the track, the terrain and everything that stands beside the
// road (Occluders: fences, hoardings, stands, buildings, trees). Nothing here is ever seen by the simulation.
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "occluders.hpp"
#include "parallel.hpp"
#include "raylib.h"
#include "raymath.h"
#include "track.hpp"

namespace tv {

enum Kind { LONG, EXIT, WIDE, HEAD, SIDE, GRID, KINDS };
inline const char* kindName(Kind k) {
    static const char* const n[KINDS] = {"LONG", "EXIT", "WIDE", "HEAD", "SIDE", "GRID"};
    return n[k];
}

struct Spot {
    Vector3 pos{};
    float s = 0;             // the track distance it stands beside
    int side = 1;            // +1 left of the track, -1 right
    Kind kind = LONG;
    float from = 0, len = 0;  // it films a car whose track distance is in [from, from + len]
    float quality = 1;        // of its picture: a clean foreground, something to see behind the car
};

// The share of the frame's width a lone car fills d metres away, seen `dip` (sine) from above. Close to and from high
// up the frame is looser, so that what lines the road stays in the picture and not only the road.
inline float fill(Kind k, float d, float dip) {
    static constexpr float f[KINDS] = {0.41f, 0.39f, 0.23f, 0.38f, 0.38f, 0.30f};
    return f[k] * std::clamp(d / 60.0f, 0.75f, 1.0f) * std::clamp(1.0f - 1.8f * (dip - 0.09f), 0.65f, 1.0f);
}
// The width a car shows: `side` 0 head-on .. 1 broadside.
inline float apparent(float side) {
    return std::max(2.2f, 5.0f * side + 1.9f * std::sqrt(std::max(0.0f, 1 - side * side)));
}
inline float lens(Kind k, float d, float side, float dip) { return 2.0f * std::atan(apparent(side) / fill(k, d, dip) * 0.5f / d); }
constexpr float kLow = 0.09f;  // of the frame's height: how far a lone car sits below its middle

class Cameras {
public:
    std::vector<Spot> spots;

    // The race's track, which may be a new object of the same circuit. False: the cameras need building.
    bool follow(const rr::Track& track) {
        if (spots.empty() || track.name() != name_ || track.size() != size_) return false;
        tr_ = &track;
        return true;
    }
    void build(const rr::Track& track, std::function<float(float, float)> ground, const Occluders* occ) {
        tr_ = &track;
        name_ = track.name(), size_ = track.size();
        ground_ = std::move(ground);
        occ_ = occ;
        pace();
        spots.clear();
        const float L = tr_->length();
        // the start: from beyond the line, looking back down the pit straight at the grid
        place(GRID, {95, 125, 75, 155, 60}, 0, {8.0f, 10.0f, 6.5f, 13.0f});
        // the corners: a long lens that watches the cars arrive, one that watches them leave, and an elevated wide
        int n = 0;
        for (const RRTurn& t : tr_->turns()) {
            const int out = -t.direction;
            const float arc = std::fmod(t.end_s - t.start_s + L, L);
            if (t.angle < 0.35f) continue;  // a kink is part of its straight
            place(LONG, {t.apex_s, t.start_s + 12, t.apex_s + 18, t.start_s - 10, t.apex_s + 35}, out, {5.0f, 6.5f, 8.5f, 11.0f});
            place(EXIT, {t.start_s + arc + 45, t.start_s + arc + 70, t.start_s + arc + 25, t.start_s + arc + 100},
                  n % 2 ? out : -out, {5.0f, 6.5f, 8.5f, 11.0f});
            if (t.angle > 0.8f) place(WIDE, {t.apex_s + 5, t.apex_s - 20, t.apex_s + 30}, out, {12.0f, 15.0f, 10.0f});
            ++n;
        }
        // the straights: head-on long lenses and side pan cameras, turn about
        float run = 0;
        int k = 0;
        for (float s = 0; s < L; s += 10) {
            run = tr_->turnAt(s) < 0 ? run + 10 : 0;
            if (run >= 230) {
                const int side = k % 2 ? 1 : -1;
                if (k % 2) place(SIDE, {s - 60, s - 90, s - 40}, 0, {5.0f, 6.5f, 8.5f});
                else place(HEAD, {s, s - 30, s + 20}, side, {5.0f, 6.5f, 8.5f, 11.0f});
                ++k;
                run = 70;
            }
        }
        // wherever no camera sees the car for a decent while to come, stand one more
        for (float secs : {3.8f, 3.0f, 2.3f, 1.5f, 0.0f})
            for (float s = 0; s < L; s += 25) {
                if (longest(s) > secs) continue;
                clean_ = secs > 3.5f ? 0.05f : secs > 2.5f ? 0.08f : secs > 2 ? 0.10f : 0.12f;
                reach_ = secs > 1 ? 0.75f : 0.6f;
                const size_t had = spots.size();
                for (Kind kind : {HEAD, WIDE}) {
                    place(kind, {s + 220, s + 160, s + 110, s + 270, s + 75, s + 45, s + 15}, 0,
                          kind == HEAD ? std::vector<float>{5.0f, 7.0f, 10.0f, 15.0f} : std::vector<float>{12.0f, 17.0f, 23.0f},  // (a mast, a crane)
                          s, secs);
                    if (spots.size() > had) break;
                }
            }
        clean_ = 0.05f, reach_ = 0.75f;
        trials_.clear();
        plan();
    }

    float lapTime() const { return time_.back(); }  // of the lap the running order is planned for
    // Whether a mast at `foot`, as high as `top`, would stand before a car some camera is filming, or close beside it.
    bool inTheWay(Vector3 foot, float top) const {
        const float L = tr_ ? tr_->length() : 0.0f;
        for (const Spot& c : spots) {
            const float mx = foot.x - c.pos.x, mz = foot.z - c.pos.z;
            if (mx * mx + mz * mz > 400.0f * 400.0f) continue;
            if (mx * mx + mz * mz < 4.0f) return true;
            for (float a = 0; a <= c.len + 10.0f; a += 4.0f) {
                const float s = std::fmod(c.from + a + L, L);
                const rr::Vec2 p = tr_->pointAt(s, 0);
                const float dx = p.x - c.pos.x, dz = -p.y - c.pos.z, dd = std::max(dx * dx + dz * dz, 1.0f);
                const float t = (mx * dx + mz * dz) / dd;
                if (t <= 0 || t > 0.97f || c.pos.y + (tr_->heightAt(s, 0) - c.pos.y) * t > top + 1.0f) continue;
                if (std::fabs(mx * dz - mz * dx) / std::sqrt(dd) < 0.5f + 5.0f * t) return true;
            }
        }
        return false;
    }
    // Track distance left before the car leaves this camera's stretch, or -1 if it is not in it.
    float remaining(const Spot& c, float s) const {
        const float d = wrapped(s - c.from);
        return d <= c.len ? c.len - d : -1.0f;
    }
    bool covers(const Spot& c, float s) const { return remaining(c, s) >= 0; }
    float wrapped(float d) const {
        d = std::fmod(d, tr_->length());
        return d < 0 ? d + tr_->length() : d;
    }

    // The point a car at track distance s (middle of the road) presents to a camera.
    Vector3 carPoint(float s, float lateral = 0) const {
        const rr::Vec2 v = tr_->pointAt(s, lateral);
        return {v.x, tr_->heightAt(s, lateral) + 0.6f, -v.y};
    }

    // Is the line from a camera to a car by the road clear of the ground and of everything beside the track?
    bool clearLine(Vector3 from, Vector3 to) const {
        const float len = Vector3Distance(from, to);
        const int n = std::max(2, (int)(len / 4.0f));
        for (int i = 1; i < n; ++i) {
            const Vector3 p = Vector3Lerp(from, to, (float)i / n);
            if (p.y < ground_(p.x, p.z) + 0.2f) return false;
        }
        return occ_->hit(from, Vector3Lerp(to, from, std::min(0.5f, 1.2f / std::max(len, 0.1f)))) < 0;
    }

    // Whether the camera can film a car at s: near enough, in sight wherever on the road it is, not just its back.
    bool films(const Spot& c, float s) const {
        const Vector3 p = carPoint(s);
        const float dx = c.pos.x - p.x, dz = c.pos.z - p.z;
        const float d = std::sqrt(dx * dx + dz * dz);
        const float maxD = c.kind == WIDE ? 240.0f : c.kind == SIDE ? 150.0f : 340.0f;
        if (d < 13.0f || d > maxD) return false;
        if (c.pos.y - p.y > (c.kind == WIDE ? 0.55f : 0.30f) * d) return false;  // looking down on it: nothing but road
        const rr::Vec2 t = tr_->dirAt(s);
        const float cosA = (t.x * dx - t.y * dz) / d;  // 1: coming straight at the lens
        if (cosA < (c.kind == WIDE ? -0.92f : d < 140.0f ? -0.82f : -0.40f)) return false;  // going away
        const float half = (c.kind == WIDE ? 0.75f : reach_) * tr_->at(tr_->indexAt(s)).halfWidth;
        return clearLine(c.pos, p) && clearLine(c.pos, carPoint(s, half)) && clearLine(c.pos, carPoint(s, -half));
    }

    // Outside the barrier of every part of the track, above the ground, with room round it.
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
        return p.y > ground_(p.x, p.z) + 2.0f && occ_->room(p, 1.0f);
    }

    // Which camera takes a car at s next, and where along the track the one after it should (*until). `from` is the
    // camera on air (-1: none). It looks a few laps' worth of shots ahead, at racing speed, so that taking a camera
    // now does not leave a scrap of a shot behind it.
    int choose(int from, float s, const Vector3& car, bool lone, int cuts, float* until) const {
        const int k = cell(s);
        int best = -1;
        float bestScore = -1e30f;
        for (int i = 0; i < (int)spots.size(); ++i) {
            const Spot& c = spots[i];
            if (i == from || remaining(c, s) < kDs) continue;
            int e = 0;
            float score = shot(i, k, &e);
            const uint32_t h = (uint32_t)(cuts * 7919 + i * 104729) * 2654435761u;
            score += 0.9f * (float)(h >> 16) / 65536.0f;  // not the same cameras every lap
            if (c.kind == WIDE && lone) score -= 1.5f;  // small in a wide picture
            if ((c.kind == WIDE && !lone && cuts % 4 == 2) || (c.kind == SIDE && cuts % 4 == 0)) score += 1.2f;
            if (from >= 0) {
                const Spot& o = spots[from];
                if (o.kind == c.kind) score -= 0.9f;
                const Vector3 a = Vector3Normalize(Vector3Subtract(car, o.pos)), b = Vector3Normalize(Vector3Subtract(car, c.pos));
                const float ratio = Vector3Distance(c.pos, car) / std::max(1.0f, Vector3Distance(o.pos, car));
                if (Vector3DotProduct(a, b) > 0.87f && ratio > 0.6f && ratio < 1.7f) score -= 1.6f;  // a jump cut
            }
            if (score > bestScore) bestScore = score, best = i, *until = wrapped(e * kDs);
        }
        if (best >= 0) return best;
        // no camera has this spot in its stretch: the nearest that can see it, or failing that the nearest
        float bd = 1e30f;
        for (int i = 0; i < (int)spots.size(); ++i) {
            const float d = Vector3Distance(spots[i].pos, car);
            if (d < bd) {
                const float w = d + (clearLine(spots[i].pos, car) ? 0.0f : 1000.0f);
                if (w < bd) bd = w, best = i;
            }
        }
        *until = wrapped(s + 60);
        return best;
    }

private:
    // Tries the track distances in turn (on the given side, or both for 0), how far behind the barrier and the heights
    // above the road; keeps the one with the best picture for the longest. With `mustS` it has to film a car there, for
    // more than `mustSecs` from then on.
    bool place(Kind kind, const std::vector<float>& at, int side, const std::vector<float>& heights, float mustS = -1, float mustSecs = 0) {
        struct Candidate { Trial* t; float weight; Spot c; float score; };
        std::vector<Candidate> list;
        float order = 1.0f;
        for (float s0 : at) {
            order *= 0.96f;
            const float s = wrapped(s0);
            for (int sd : {1, -1}) {
                if (side != 0 && sd != side) continue;
                // not in the pit lane or among its garages
                if (tr_->hasPit() && sd == tr_->pit().side && tr_->inPitArea(s)) continue;
                const auto& sm = tr_->at(tr_->indexAt(s));
                const float road = tr_->heightAt(s, 0);
                for (float back : {1.5f, 5.0f, 11.0f}) {
                    if (back > 6 && (mustS < 0 || kind != WIDE)) continue;
                    const float lat = sd * (tr_->barrierOffset(s, sd, sm.halfWidth) + back);
                    const rr::Vec2 v = tr_->pointAt(s, lat);
                    float high = 1.0f;
                    for (float h : heights) {
                        high *= 0.96f;
                        Spot c;
                        c.kind = kind, c.s = s, c.side = sd;
                        c.pos = {v.x, std::max(road + h, ground_(v.x, -v.y) + std::min(h, 3.5f)), -v.y};
                        bool twin = false;  // as good as a camera that is already there
                        for (const Spot& o : spots)
                            if (Vector3Distance(o.pos, c.pos) < 18.0f && (mustS < 0 || covers(o, mustS))) twin = true;
                        if (!twin) list.push_back({&trials_[{(int)kind, s, sd, back, h}], order * high * (back > 4 ? 0.97f : 1.0f), c, 0.0f});
                    }
                }
            }
        }
        // All of them side by side. One that cannot beat the best so far is dropped early (quality is never above 1.2), so
        // neither the order they are tried in nor the number of threads changes which one wins.
        std::atomic<float> sofar{0.0f};
        parallelFor((int)list.size(), [&](int i) {
            Trial& t = *list[i].t;
            Spot& c = list[i].c;
            if (t.stands < 0) t.stands = standable(c.pos);
            if (!t.stands || (mustS >= 0 && !films(c, mustS, t))) return;
            stretch(c, mustS, t);
            auto worth = [&]() {
                if (c.len < 55.0f) return 0.0f;
                const float all = std::min(secs(c.from, c.len), 6.0f);
                return (mustS < 0 ? all : 0.15f * all + std::min(secs(mustS, remaining(c, mustS)), 5.0f)) * list[i].weight;
            };
            if (worth() * 1.35f <= sofar) return;
            if (mustS >= 0 && (!covers(c, mustS) || secs(mustS, remaining(c, mustS)) <= mustSecs)) return;
            look(c, mustS, t);
            if (mustS >= 0 && (!covers(c, mustS) || secs(mustS, remaining(c, mustS)) <= mustSecs)) return;
            const float score = list[i].score = worth() * c.quality;
            for (float was = sofar; score > was && !sofar.compare_exchange_weak(was, score);) {}
        });
        const Candidate* best = nullptr;
        for (const Candidate& c : list)
            if (c.score > (best ? best->score : 0.0f)) best = &c;
        if (!best) return false;
        spots.push_back(best->c);
        return true;
    }

    // What has been found out about a place to stand: the same ones come up again and again while the gaps are filled.
    struct Trial {
        int stands = -1;  // (not known yet)
        std::vector<std::pair<float, bool>> films[2];  // by track distance, for either reach_
        struct Picture { float s; int lane, hits, seen; float behind, down; };
        std::vector<Picture> pictures;
    };
    std::map<std::tuple<int, float, int, float, float>, Trial> trials_;  // by kind, track distance, side, how far back, height
    bool films(const Spot& c, float s, Trial& t) const {
        auto& known = t.films[reach_ > 0.7f];
        for (const auto& [at, yes] : known)
            if (at == s) return yes;
        known.push_back({s, films(c, s)});
        return known.back().second;
    }

    static constexpr float kStep = 10.0f;
    // The longest unbroken stretch of track the camera can film, or the one with `must` in it.
    void stretch(Spot& c, float must, Trial& t) const {
        float runFrom = 0, run = -1;
        c.len = 0;
        for (float d = -340.0f; d <= 150.0f; d += kStep) {
            if (films(c, wrapped(c.s + d), t)) {
                if (run < 0) runFrom = d, run = 0;
                else run += kStep;
                if (run > c.len) c.len = run, c.from = wrapped(c.s + runFrom);
            } else {
                if (must >= 0 && c.len > 0 && covers(c, must)) return;
                if (must >= 0) c.len = 0;
                run = -1;
            }
        }
    }
    static constexpr int kNx = 8, kNy = 5;
    static constexpr float kLoose = 1.6f;  // (the lens may open up for a group)
    // The view of a car at s, `lane` (-1, 0, 1) of the road: what is in front of it and behind it.
    Trial::Picture picture(const Spot& c, float s, int lane, Trial& t) const {
        for (const Trial::Picture& p : t.pictures)
            if (p.s == s && p.lane == lane) return p;
        // (cars on either side of the road in turn: through a long lens they are different pictures)
        const float lat = (float)lane * 0.65f * tr_->at(tr_->indexAt(s)).halfWidth;
        const Vector3 p = Vector3Add(carPoint(s, lat), {0, 0.3f, 0}), rel = Vector3Subtract(p, c.pos);
        const float dist = Vector3Length(rel);
        const Vector3 f = Vector3Scale(rel, 1 / dist), r = Vector3Normalize(Vector3CrossProduct(f, {0, 1, 0})), u = Vector3CrossProduct(r, f);
        const rr::Vec2 along = tr_->dirAt(s);
        const float tw = kLoose * std::tan(0.5f * lens(c.kind, dist, std::fabs(along.x * r.x - along.y * r.z), -f.y)), th = tw * 9 / 16;
        Trial::Picture out{s, lane, 0, 0, 0, -f.y};
        for (int j = 0; j < kNy; ++j)
            for (int i = 0; i < kNx; ++i) {
                const Vector3 dir = Vector3Normalize(Vector3Add(f, Vector3Add(Vector3Scale(r, ((i + 0.5f) / kNx * 2 - 1) * tw),
                                                                              Vector3Scale(u, ((j + 0.5f) / kNy * 2 - 0.9f) * th))));
                const float near = std::max(0.8f * dist, dist - 10.0f);
                float x = 0.3f;
                bool stop = false;
                for (; x < near && !stop; x += 1.0f) {
                    const Vector3 q = Vector3Add(c.pos, Vector3Scale(dir, x));
                    if (occ_->solid(q)) ++out.hits, stop = true;
                    else if (dir.y < 0 && q.y < ground_(q.x, q.z)) stop = true;
                }
                if (j < kNy - 2) continue;
                ++out.seen;
                for (; x < dist + 130 && !stop; x += 1.4f) {
                    const Vector3 q = Vector3Add(c.pos, Vector3Scale(dir, x));
                    const float g = ground_(q.x, q.z);
                    if (q.y < g) stop = true;
                    else if (q.y > g + 2.0f && occ_->solid(q)) ++out.behind, stop = true;
                }
            }
        t.pictures.push_back(out);
        return out;
    }
    // The picture along that stretch, through the lens it will have: what stands between the lens and the road,
    // and whether there is anything behind the car. Shortens the stretch to its longest part with a clean foreground.
    void look(Spot& c, float must, Trial& t) const {
        float runFrom = 0, run = -1, len = 0, from = 0, behind = 0, fore = 0;
        int n = 0, nb = 0;
        float dip = 0;
        const float step = kStep;
        for (float d = 0; d <= c.len; d += step) {
            const float s = wrapped(c.from + d);
            const Trial::Picture p = picture(c, s, (int)(d / step) % 3 - 1, t);
            nb += p.seen, behind += p.behind;
            const float share = (float)p.hits / (kNx * kNy);
            if (share <= (c.kind == WIDE ? std::max(clean_, 0.075f) : clean_)) {  // (looking down over a fence is no harm)
                if (run < 0) runFrom = d, run = 0;
                else run += step;
                if (run > len) len = run, from = runFrom;
                fore += share, dip += p.down, ++n;
            } else {
                if (must >= 0 && len > 0 && wrapped(must - c.from - from) <= len) break;
                if (must >= 0) len = 0;
                run = -1;
            }
        }
        c.from = wrapped(c.from + from), c.len = len;
        const float b = nb ? behind / nb : 0;
        c.quality = (1.0f - (c.kind == WIDE ? 4.0f : 5.0f) * (n ? fore / n : 0.2f)) * (0.8f + 0.6f * std::min(b, 0.6f));
        if (n && c.kind != WIDE) c.quality *= std::clamp(1.0f - 3.0f * (dip / n - 0.07f), 0.5f, 1.0f);
        // straight across the road at nothing but a wall: no picture
        if (c.kind == SIDE && b < (tr_->inPitArea(c.s) ? 0.35f : 0.18f)) c.len = 0;
        if (c.kind == WIDE) c.quality *= 0.88f;
    }

    // ---- the running order
    static constexpr float kDs = 10.0f;  // m of track to a cell
    int cells() const { return (int)time_.size() - 1; }
    int cell(float s) const { return std::clamp((int)(wrapped(s) / kDs), 0, cells() - 1); }
    // Seconds a car at racing speed takes for `len` metres from s.
    float secs(float s, float len) const {
        const int n = cells(), a = cell(s), b = a + (int)(len / kDs);
        return time_[b % n] - time_[a] + (float)(b / n) * time_[n];
    }
    // A plausible lap: how fast the corners allow, with braking and acceleration.
    void pace() {
        const int n = std::max(8, (int)(tr_->length() / kDs));
        std::vector<float> v(n);
        for (int i = 0; i < n; ++i) {
            const rr::Vec2 a = tr_->dirAt(wrapped(i * kDs - 8)), b = tr_->dirAt(wrapped(i * kDs + 8));
            const float k = std::acos(std::clamp(rr::dot(a, b), -1.0f, 1.0f)) / 16.0f;
            v[i] = std::clamp(std::sqrt(28.0f / std::max(k, 1e-4f)), 17.0f, 88.0f);
        }
        for (int i = 2 * n; i-- > 0;) v[i % n] = std::min(v[i % n], std::sqrt(v[(i + 1) % n] * v[(i + 1) % n] + 2 * 32.0f * kDs));
        for (int i = 0; i < 2 * n; ++i) {
            const float w = v[i % n], acc = 13.0f * std::max(0.0f, 1 - w * w / 8100.0f) + 0.5f;
            v[(i + 1) % n] = std::min(v[(i + 1) % n], std::sqrt(w * w + 2 * acc * kDs));
        }
        time_.assign(n + 1, 0);
        for (int i = 0; i < n; ++i) time_[i + 1] = time_[i] + kDs / v[i];
    }
public:
    // The longest any camera can stay with a car from s on.
    float longest(float s) const {
        float t = 0;
        for (const Spot& c : spots)
            if (const float r = remaining(c, s); r >= 0) t = std::max(t, secs(s, r));
        return t;
    }
private:
    // The worth of taking camera i from cell k until the best cell to leave it (*end), with all that follows.
    float shot(int i, int k, int* end) const {
        const int n = cells();
        const Spot& c = spots[i];
        const int most = std::min((int)(remaining(c, k * kDs) / kDs), n - 1);
        float best = -1e30f;
        for (int m = 1; m <= most; ++m) {
            const float t = secs(k * kDs, m * kDs);
            float r = c.quality * (std::min(t, 6.0f) + 0.4f * std::clamp(t - 6.0f, 0.0f, 3.0f)) - 2.0f;
            if (t < 4.0f) r -= 3.0f * (4.0f - t);  // (a cut every few seconds is restless)
            if (t < 3.0f) r -= 5.0f * (3.0f - t);
            const float w = r + (k + m < n ? next_[k + m] : after_[k + m - n]);
            if (w > best) best = w, *end = (k + m) % n;
        }
        return best;
    }
    // Backwards round a few laps: next_[k] is the worth of the best programme from cell k on, after_ the same from the
    // next time round.
    void plan() {
        const int n = cells();
        next_.assign(n, 0.0f);
        for (int lap = 0; lap < 4; ++lap) {
            after_ = next_;
            for (int k = n; k-- > 0;) {
                float best = (k + 1 < n ? next_[k + 1] : after_[0]) - 4.0f;  // nobody can film this
                for (int i = 0; i < (int)spots.size(); ++i) {
                    int e;
                    if (remaining(spots[i], k * kDs) >= kDs) best = std::max(best, shot(i, k, &e));
                }
                next_[k] = best;
            }
        }
    }

    const rr::Track* tr_ = nullptr;
    std::string name_;
    int size_ = 0;
    std::function<float(float, float)> ground_;
    const Occluders* occ_ = nullptr;
    float clean_ = 0.05f;      // how much of the picture may be hidden by things nearer than the car
    float reach_ = 0.75f;      // how far off the middle of the road (of its half width) a car has to be in sight
    std::vector<float> time_;  // when a car at racing speed passes each cell
    std::vector<float> next_, after_;
};

// Critically damped easing of x towards target, reaching it in about `time` seconds.
inline void damp(float& x, float& v, float target, float time, float dt) {
    const float w = 2.0f / time, e = std::exp(-w * dt);
    const float d = x - target, k = (v + w * d) * dt;
    x = target + (d + k) * e;
    v = (v - w * k) * e;
}

}  // namespace tv
