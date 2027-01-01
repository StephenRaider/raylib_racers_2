#include "check_hidden.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "gfx.hpp"
#include "raymath.h"
#include "rlgl.h"

// Pictures without the scenery's shadows (they never use the sets, and the far ones are drawn a part a frame) and without
// motion blur, so that two of the same place are the same to the last bit.
int checkHidden(View& view, Drive& drive, int spots, bool noTrees) {
    Renderer& r = view.r;
    const rr::Track& tr = view.race.track();
    long long different = 0, all = 0, used = 0;
    long long tris[2] = {}, calls[2] = {}, inst[2] = {};
    unsigned seed = 12345;
    auto rnd = [&](float a, float b) { return seed = seed * 1664525u + 1013904223u, a + (b - a) * (float)((seed >> 8) & 0xffff) / 65535.0f; };
    static const CamMode mode[4] = {CAM_DYNAMIC, CAM_CHASE, CAM_TCAM, CAM_NOSE};
    for (int k = 0; k < spots; ++k) {
        const float s = std::fmod((k + rnd(0, 1)) * tr.length() / spots, tr.length());
        drive.placeAt(s, 50);
        r.updateCamera(view.race, 0, mode[k / 2 % 4], 0);
        if (k & 1) {  // anywhere a camera could get to, looking anywhere
            const auto& a = tr.at(tr.indexAt(s));
            const float lat = rnd(-tr.barrierOffset(s, -1, a.halfWidth) - 2, tr.barrierOffset(s, 1, a.halfWidth) + 2);
            const rr::Vec2 p = tr.pointAt(s, lat);
            const float yaw = rnd(0, 2 * PI);
            Camera3D c{};
            c.position = {p.x, r.groundHeight(p.x, -p.y) + rnd(0.4f, 3.3f), -p.y};
            c.target = Vector3Add(c.position, {std::cos(yaw), rnd(-0.1f, 0.15f), std::sin(yaw)});
            c.up = {0, 1, 0}, c.fovy = 60, c.projection = CAMERA_PERSPECTIVE;
            r.camera = c;
        }
        const Renderer::Budget as = r.budget;
        r.budget.motionBlur = false;
        unsigned char* px[3] = {};
        long long got[3][3];
        const int w = GetScreenWidth(), h = GetScreenHeight();
        for (int turn = 0; turn < 3; ++turn) {  // (the first draws what the camera's jump left behind)
            r.budget.leaveOut = 8 | (noTrees ? 1 : 0) | (turn < 2 ? 64 : 0);
            gfx::drawn = {};
            BeginDrawing();
            view.frame();
            rlDrawRenderBatchActive();
            px[turn] = rlReadScreenPixels(w, h);
            EndDrawing();
            got[turn][0] = gfx::drawn.tris, got[turn][1] = gfx::drawn.calls, got[turn][2] = gfx::drawn.instanced;
        }
        r.budget = as;
        int off = 0, worst = 0;
        for (int i = 0; i < w * h; ++i) {
            int d = 0;
            for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(px[1][i * 4 + c] - px[2][i * 4 + c]));
            off += d > 0, worst = std::max(worst, d);
        }
        if (off) {
            char b[64];
            for (int t : {1, 2}) {
                std::snprintf(b, sizeof b, "differs_%d_%d.png", k, t);
                ExportImage({px[t], w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8}, b);
            }
        }
        for (unsigned char* p : px) MemFree(p);
        different += off, all += w * h, used += got[2][0] != got[1][0];
        for (int t = 0; t < 2; ++t) tris[t] += got[t + 1][0], calls[t] += got[t + 1][1], inst[t] += got[t + 1][2];
        const Vector3 at = r.camera.position;
        std::printf("check %d %s s %.0f at %.1f %.1f %.1f: %d pixels differ, by up to %d; scenery %lld -> %lld ktris, %lld -> %lld calls, trees %lld -> %lld ktris\n", k, k & 1 ? "free" : "game", s, at.x, at.y, at.z, off, worst,
                    got[1][0] / 1000, got[2][0] / 1000, got[1][1], got[2][1], got[1][2] / 1000, got[2][2] / 1000);
        std::fflush(stdout);
    }
    std::printf("check: %lld of %lld pixels differ at %d spots (%lld of them drew less); mean scenery %lld -> %lld ktris, %lld -> %lld calls, trees %lld -> %lld ktris\n", different, all, spots, used,
                tris[0] / spots / 1000, tris[1] / spots / 1000, calls[0] / spots, calls[1] / spots, inst[0] / spots / 1000, inst[1] / spots / 1000);
    return different ? 1 : 0;
}
