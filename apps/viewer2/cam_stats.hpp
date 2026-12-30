#pragma once
// RR_CAM_STATS=<seconds> (with --screenshot and --at, as for a saved frame): instead of drawing, runs the race that
// long and prints what the camera made of it, shot by shot: how long, how much of the width the followed car
// fills, how often something stands before it, how much of the picture is taken up by things nearer than the car.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "occluders.hpp"
#include "raylib.h"
#include "raymath.h"

class CamStats {
public:
    struct Car { Vector3 pos, fwd, left; };
    struct Shot {
        std::string name;
        double t0 = 0, t1 = 0;
        int n = 0;
        double width = 0, blocked = 0, fore = 0, foreMax = 0, cars = 0, tilt = 0, back = 0, away = 0;
        int out = 0;
    };

    // Once a frame; `cut`: a new shot. cars[0] is the followed one.
    template <class Ground>
    void sample(double t, bool cut, const std::string& name, const Camera3D& c, float aspect, const std::vector<Car>& cars,
                const Occluders& occ, const Ground& ground, float dt) {
        if (cut || shots_.empty()) shots_.push_back({name, t, t}), haveDir_ = 0;
        Shot& s = shots_.back();
        s.t1 = t;
        const Vector3 f = Vector3Normalize(Vector3Subtract(c.target, c.position));
        const Vector3 r = Vector3Normalize(Vector3CrossProduct(f, c.up)), u = Vector3CrossProduct(r, f);
        const float th = std::tan(c.fovy * DEG2RAD * 0.5f), tw = th * aspect;
        // how the picture speeds up: the change of the pan rate, in frame widths a second, per second
        const float ang = std::atan2(f.x, f.z);
        if (haveDir_ >= 1) {
            const float w = std::remainder(ang - lastAng_, 2 * PI) / dt / (2 * std::atan(tw));
            if (haveDir_ >= 2) shake_ += std::fabs(w - lastW_) / dt, ++shakes_;
            lastW_ = w;
        }
        lastAng_ = ang, haveDir_ = std::min(haveDir_ + 1, 2);
        if (++tick_ % 4) return;
        auto project = [&](Vector3 p, float* x, float* y) {
            const Vector3 d = Vector3Subtract(p, c.position);
            const float z = Vector3DotProduct(d, f);
            if (z < 0.5f) return false;
            *x = Vector3DotProduct(d, r) / (z * tw), *y = Vector3DotProduct(d, u) / (z * th);
            return true;
        };
        ++s.n;
        const Car& me = cars[0];
        float x0 = 9, x1 = -9;
        int hidden = 0;
        for (float a : {-2.6f, 2.4f})
            for (float b : {-0.95f, 0.95f})
                for (float h : {0.1f, 0.9f}) {
                    float x, y;
                    if (project(Vector3Add(me.pos, Vector3Add(Vector3Scale(me.fwd, a), Vector3Add(Vector3Scale(me.left, b), {0, h, 0}))), &x, &y))
                        x0 = std::min(x0, x), x1 = std::max(x1, x);
                }
        for (float a : {-2.0f, 0.0f, 2.0f}) {
            Vector3 p = Vector3Add(me.pos, Vector3Add(Vector3Scale(me.fwd, a), {0, 0.7f, 0}));
            p = Vector3Lerp(p, c.position, std::min(0.5f, 1.2f / Vector3Distance(p, c.position)));
            hidden += occ.hit(c.position, p) >= 0 || underground(c.position, p, ground);
        }
        s.blocked += hidden / 3.0;
        s.width += std::max(0.0f, x1 - x0) * 0.5f;
        float x = 9, y = 9;
        if (name != "ONBOARD" && (!project(Vector3Add(me.pos, {0, 0.5f, 0}), &x, &y) || std::fabs(x) > 1 || std::fabs(y) > 1)) ++s.out;
        for (const Car& k : cars)
            if (project(Vector3Add(k.pos, {0, 0.5f, 0}), &x, &y) && std::fabs(x) < 1 && std::fabs(y) < 1 && Vector3Distance(k.pos, c.position) < 450) ++s.cars;
        const float d = Vector3Distance(me.pos, c.position);
        const float close = std::max(0.8f * d, d - 10.0f);  // (what lines the road by the car is not in front of it)
        int fore = 0, back = 0, nf = 0, nb = 0;
        for (int j = 0; j < 7; ++j)
            for (int i = 0; i < 12; ++i) {
                const float px = ((i + 0.5f) / 12 * 2 - 1) * tw, py = ((j + 0.5f) / 7 * 2 - 1) * th;
                const Vector3 dir = Vector3Normalize(Vector3Add(f, Vector3Add(Vector3Scale(r, px), Vector3Scale(u, py))));
                bool nearer = false, behind = false;
                for (float t = 0.3f; t < d + 150; t += t < close ? 0.7f : 1.4f) {
                    const Vector3 p = Vector3Add(c.position, Vector3Scale(dir, t));
                    if (occ.solid(p)) { (t < close ? nearer : behind) = true; break; }
                    if (p.y < ground(p.x, p.z)) break;
                }
                ++nf, fore += nearer;
                if (j >= 4) ++nb, back += behind;
            }
        const double share = (double)fore / nf;
        s.fore += share, s.foreMax = std::max(s.foreMax, share);
        s.back += (double)back / nb;
        s.tilt += std::asin(std::clamp(-f.y, -1.0f, 1.0f)) * RAD2DEG;
        s.away += Vector3DotProduct(f, me.fwd) > 0.4f;
        ++frames_, badFrames_ += share > 0.10, hiddenFrames_ += hidden > 0;
    }

    void report(const std::string& track) const {
        std::vector<double> len, width;
        std::printf("  shot  kind        from     s   width  blocked  fore  (max)  behind  cars  tilt\n");
        int n = 0, shortShots = 0;
        double cars = 0, tilt = 0, longW = 0;
        int longN = 0, out = 0, lone = 0;
        for (size_t i = 0; i < shots_.size(); ++i) {
            const Shot& s = shots_[i];
            if (!s.n) continue;
            const double l = s.t1 - s.t0;
            std::printf("  %3zu   %-9s %6.1f %5.1f   %4.0f%%  %5.0f%%  %4.0f%%  %4.0f%%   %4.0f%%  %4.1f  %4.0f%s\n", i, s.name.c_str(), s.t0, l, 100 * s.width / s.n,
                        100 * s.blocked / s.n, 100 * s.fore / s.n, 100 * s.foreMax, 100 * s.back / s.n, s.cars / s.n, s.tilt / s.n, s.out ? "  car out of frame" : "");
            if (i + 1 < shots_.size()) len.push_back(l), shortShots += l < 2.45;  // (the last is cut off by the end)
            if (s.name != "WIDE" && s.name != "HELI" && s.name != "ONBOARD") longW += s.width, longN += s.n;
            width.push_back(s.width / s.n);
            cars += s.cars, tilt += s.tilt, n += s.n, out += s.out, lone += s.cars / s.n < 1.5;
        }
        std::sort(len.begin(), len.end());
        if (!n) return;
        std::printf("CAMSTATS %-12s shots %zu  median %.1f s  shortest %.1f s  under 2.5 s: %d  width(long) %.0f%%  hidden %.1f%%  fore>10%%: %.1f%%  cars %.1f  "
                    "lone shots %d  out %.1f%%  tilt %.0f  shake %.2f\n",
                    track.c_str(), shots_.size(), len.empty() ? 0.0 : len[len.size() / 2], len.empty() ? 0.0 : len[0], shortShots,
                    longN ? 100 * longW / longN : 0.0, 100.0 * hiddenFrames_ / frames_, 100.0 * badFrames_ / frames_, cars / n, lone, 100.0 * out / n, tilt / n,
                    shakes_ ? shake_ / shakes_ : 0.0);
    }

private:
    template <class Ground>
    static bool underground(Vector3 a, Vector3 b, const Ground& ground) {
        const int n = 1 + (int)(Vector3Distance(a, b) / 3);
        for (int i = 1; i < n; ++i) {
            const Vector3 p = Vector3Lerp(a, b, (float)i / n);
            if (p.y < ground(p.x, p.z)) return true;
        }
        return false;
    }
    std::vector<Shot> shots_;
    int frames_ = 0, badFrames_ = 0, hiddenFrames_ = 0, tick_ = 0, haveDir_ = 0, shakes_ = 0;
    float lastAng_ = 0, lastW_ = 0;
    double shake_ = 0;
};
