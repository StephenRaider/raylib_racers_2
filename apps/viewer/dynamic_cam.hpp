#pragma once
// The dynamic follow camera: low and close behind the car, on springs. It swings out in corners and looks into them,
// leans a little, drops back and widens as the car pulls, closes up under braking, and trembles with speed.
// Everything is held relative to the car, so it never trails further behind just because the car is fast.
#include <algorithm>
#include <cmath>

#include "raylib.h"
#include "raymath.h"

class DynamicCam {
public:
    struct Input {
        Vector3 origin, forward, velocity;     // the car on the road, m and m/s, y up
        float ahead = 0, left = 0;             // its accelerations, m/s2
        float yawRate = 0;                     // rad/s, + turning left
        float boost = 0;                       // 0..1: KERS or DRS at work
        bool offRoad = false;
    };

    // Starts settled, as if the car had been doing this for a while.
    void reset() { started_ = false; }

    void update(const Input& in, float dt, Camera3D& cam) {
        const float speed = Vector3Length(in.velocity), k = std::clamp(speed / 85.0f, 0.0f, 1.0f);
        Vector3 dir = Vector3Normalize({in.forward.x, 0, in.forward.z});
        if (speed > 6) {  // partly along the way it moves: a slide shows, and a spin does not whip the camera round
            const Vector3 go = Vector3Normalize({in.velocity.x, 0, in.velocity.z});
            const Vector3 mix = Vector3Lerp(dir, go, std::clamp((speed - 6) / 14, 0.0f, 1.0f) * 0.5f);
            if (Vector3Length(mix) > 0.2f) dir = Vector3Normalize(mix);
        }
        const float yaw = std::atan2(dir.x, dir.z);
        const float push = std::clamp(in.ahead / 12.0f, -3.2f, 1.0f), corner = std::clamp(in.left / 32.0f, -1.0f, 1.0f);
        const float wantDist = 6.3f + 0.35f * k + (push > 0 ? 0.45f : 0.28f) * push;
        const float wantHigh = 1.62f - 0.22f * k - 0.05f * std::min(push, 0.0f);
        const float wantFov = 50.0f + 12.0f * std::pow(k, 1.4f) + 2.0f * in.boost + (push > 0 ? 1.0f : 0.7f) * push;
        const float slope = in.forward.y;
        if (!started_) {
            started_ = true;
            yaw_ = {yaw - in.yawRate * kSwing, in.yawRate};
            dist_ = {wantDist, 0}, high_ = {wantHigh, 0}, fov_ = {wantFov, 0}, corner_ = {corner, 0}, slope_ = {slope, 0}, shake_ = {0, 0};
        }
        dt = std::min(dt, 0.1f);
        clock_ = std::fmod(clock_ + dt, 1000.0f);
        yaw_.to(yaw_.x + std::remainder(yaw - yaw_.x, 2 * PI), kSwing, dt);
        // however hard it spins, the car stays in the picture
        const float lag = std::remainder(yaw - yaw_.x, 2 * PI);
        if (std::fabs(lag) > 0.5f) yaw_.x += lag - std::copysign(0.5f, lag);
        dist_.to(wantDist, 0.32f, dt);
        high_.to(wantHigh, 0.35f, dt);
        fov_.to(wantFov, 0.45f, dt);
        corner_.to(corner, 0.28f, dt);
        slope_.to(slope, 0.18f, dt);
        shake_.to(0.010f * k * k + (in.offRoad ? 0.05f * std::min(1.0f, speed / 25.0f) : 0.0f), 0.15f, dt);

        const Vector3 back = {std::sin(yaw_.x), 0, std::cos(yaw_.x)};
        const Vector3 left = {dir.z, 0, -dir.x};
        auto wobble = [&](float a, float b) { return 0.6f * std::sin(clock_ * a) + 0.4f * std::sin(clock_ * b + 1.7f); };
        cam.position = Vector3Subtract(in.origin, Vector3Scale(back, dist_.x));
        cam.position.y += high_.x - slope_.x * dist_.x + shake_.x * wobble(37.0f, 61.0f);
        cam.position = Vector3Add(cam.position, Vector3Scale(left, 0.6f * shake_.x * wobble(29.0f, 53.0f)));
        cam.target = Vector3Add(in.origin, Vector3Add(Vector3Scale(dir, 7.0f), Vector3Scale(left, 0.9f * corner_.x)));
        cam.target.y += 0.78f + slope_.x * 7.0f;
        const float lean = 2.2f * DEG2RAD * corner_.x;
        cam.up = Vector3Normalize(Vector3Add({0, 1, 0}, Vector3Scale(left, std::tan(lean))));
        cam.fovy = fov_.x;
        cam.projection = CAMERA_PERSPECTIVE;
    }

private:
    static constexpr float kSwing = 0.24f;  // s the camera's bearing trails the car's
    struct Spring {  // critically damped
        float x = 0, v = 0;
        void to(float target, float time, float dt) {
            const float w = 2.0f / time, e = std::exp(-w * dt), d = x - target, k = (v + w * d) * dt;
            x = target + (d + k) * e;
            v = (v - w * k) * e;
        }
    };
    Spring yaw_, dist_, high_, fov_, corner_, slope_, shake_;
    float clock_ = 0;
    bool started_ = false;
};
