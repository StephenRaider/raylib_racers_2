#include "hidden.hpp"

#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>

#include "parallel.hpp"
#include "raymath.h"

namespace {
constexpr uint32_t kMagic = 0x32444948;  // "HID2"
constexpr float kNone = -1e9f;
constexpr float kLower = 0.05f;  // m the land is taken lower when baking: more than another processor's rounding makes of it
constexpr float kSame = 0.03f;   // m load() lets it differ
constexpr float kStep = 0.5f;    // m a few single points may differ
constexpr float kSlack = 0.10f;  // m a thing's top is taken higher, for the same reason
constexpr float kCells[HiddenMap::kGrids] = {32, 128};

// Heights in sixteen steps above the square's lowest land, rounded down. 0: nothing is hidden.
constexpr float kSteps[16] = {kNone, 0, 0.5f, 1, 2, 3, 4.5f, 6, 8, 10, 13, 16, 20, 25, 30, 40};
unsigned char pack(float up) {
    int v = 0;
    while (v < 15 && up >= kSteps[v + 1]) ++v;
    return (unsigned char)v;
}

// A field of the land's lowest drawn height, with ever coarser copies (each the lowest of four).
struct Field {
    float x0 = 0, z0 = 0;
    struct Level { float cell; int nx, nz; std::vector<float> h; };
    std::vector<Level> level;

    void open(float ax, float az, float bx, float bz, float cell) {
        x0 = ax, z0 = az;
        Level l{cell, (int)((bx - ax) / cell), (int)((bz - az) / cell), {}};
        l.h.assign((size_t)l.nx * l.nz, 1e9f);
        level.assign(1, l);
    }
    void triangle(const Vector3* v) {
        const float area = (v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z);
        if (std::fabs(area) < 1e-3f) return;  // upright: the skirts under the land's edges
        Level& l = level[0];
        const float gx = ((v[1].y - v[0].y) * (v[2].z - v[0].z) - (v[2].y - v[0].y) * (v[1].z - v[0].z)) / area;
        const float gz = ((v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y)) / area;
        const float low = std::min({v[0].y, v[1].y, v[2].y});
        const float ax = std::min({v[0].x, v[1].x, v[2].x}), bx = std::max({v[0].x, v[1].x, v[2].x});
        const float az = std::min({v[0].z, v[1].z, v[2].z}), bz = std::max({v[0].z, v[1].z, v[2].z});
        const float c = l.cell, e = 0.01f;
        const int i0 = std::max(0, (int)std::floor((ax - e - x0) / c)), i1 = std::min(l.nx - 1, (int)std::floor((bx + e - x0) / c));
        const int j0 = std::max(0, (int)std::floor((az - e - z0) / c)), j1 = std::min(l.nz - 1, (int)std::floor((bz + e - z0) / c));
        const float turn = area > 0 ? 1.0f : -1.0f;
        for (int j = j0; j <= j1; ++j)
            for (int i = i0; i <= i1; ++i) {
                const float mx = x0 + (i + 0.5f) * c, mz = z0 + (j + 0.5f) * c, r = 0.5f * c + e;
                bool out = false;  // (the square lies wholly beyond one of the sides)
                for (int k = 0; k < 3 && !out; ++k) {
                    const Vector3 &p = v[k], &q = v[(k + 1) % 3];
                    const float nx = -(q.z - p.z) * turn, nz = (q.x - p.x) * turn;
                    out = nx * (mx - p.x) + nz * (mz - p.z) + r * (std::fabs(nx) + std::fabs(nz)) < 0;
                }
                if (out) continue;
                const float y = std::max(low, v[0].y + gx * (mx - v[0].x) + gz * (mz - v[0].z) - r * (std::fabs(gx) + std::fabs(gz)));
                float& h = l.h[(size_t)j * l.nx + i];
                h = std::min(h, y);
            }
    }
    static void lowestRound(Level& l) {  // each square takes the lowest of itself and its neighbours
        const std::vector<float> was = l.h;
        parallelFor(l.nz, [&](int j) {
            for (int i = 0; i < l.nx; ++i) {
                float m = 1e9f;
                for (int b = j - 1; b <= j + 1; ++b)
                    for (int a = i - 1; a <= i + 1; ++a) m = std::min(m, a < 0 || b < 0 || a >= l.nx || b >= l.nz ? kNone : was[(size_t)b * l.nx + a]);
                l.h[(size_t)j * l.nx + i] = m;
            }
        });
    }
    // Lowered twice by a square all round: once for the cameras' rounding, once for the gaps between the lines of sight.
    void close(int levels) {
        for (float& h : level[0].h) h = h > 1e8f ? kNone : h - kLower;
        lowestRound(level[0]);
        for (int k = 1; k < levels; ++k) {
            const Level& f = level.back();
            Level l{f.cell * 2, f.nx / 2, f.nz / 2, {}};
            l.h.resize((size_t)l.nx * l.nz);
            for (int j = 0; j < l.nz; ++j)
                for (int i = 0; i < l.nx; ++i) {
                    const float* a = &f.h[(size_t)(2 * j) * f.nx + 2 * i];
                    l.h[(size_t)j * l.nx + i] = std::min({a[0], a[1], a[f.nx], a[f.nx + 1]});
                }
            level.push_back(std::move(l));
        }
        for (Level& l : level) lowestRound(l);
    }
    float at(int k, float x, float z) const {  // kNone outside
        const Level& l = level[k];
        const float u = (x - x0) / l.cell, w = (z - z0) / l.cell;
        if (u < 0 || w < 0 || u >= l.nx || w >= l.nz) return kNone;
        return l.h[(size_t)(int)w * l.nx + (int)u];
    }
};
}  // namespace

void HiddenMap::layout(const Land& land, Grid* g, int* cells) {
    *cells = 0;
    for (int k = 0; k < kGrids; ++k) {
        const float c = kCells[k];
        g[k].cell = c;
        g[k].x0 = std::floor(land.x0[k] / c + 0.01f) * c, g[k].z0 = std::floor(land.z0[k] / c + 0.01f) * c;
        g[k].nx = (int)std::ceil((land.x1[k] - g[k].x0) / c - 0.01f), g[k].nz = (int)std::ceil((land.z1[k] - g[k].z0) / c - 0.01f);
        g[k].from = *cells;
        *cells += g[k].nx * g[k].nz;
    }
}

std::vector<float> HiddenMap::print(const Land& land) {
    std::vector<float> h;
    for (int k = 0; k < kGrids; ++k) {
        const int n = k ? 48 : 128;
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i)
                h.push_back(land.ground(land.x0[k] + (land.x1[k] - land.x0[k]) * (i + 0.5f) / n, land.z0[k] + (land.z1[k] - land.z0[k]) * (j + 0.5f) / n));
    }
    return h;
}

int HiddenMap::stretchAt(Vector3 p, const Land& land) const {
    if (!ready()) return -1;
    if (p.y > land.ground(p.x, p.z) + kEyeUp - 0.1f) return -1;
    // (the middle of its square, as bake() went over them)
    const int s = land.stretch((std::floor(p.x / kEye) + 0.5f) * kEye, (std::floor(p.z / kEye) + 0.5f) * kEye);
    return s < stretches_ ? s : -1;
}

void HiddenMap::use(int stretch) {
    if (stretch == in_) return;
    in_ = stretch;
    if (stretch < 0) return;
    const size_t n = now_.size();
    around_.assign(n, 1e9f);
    for (int o : {-1, 1, 0}) {
        size_t a = n * ((stretch + o + stretches_) % stretches_);
        for (size_t k = 0; k < n; ++k, ++a) {
            const int v = steps_[a / 2] >> (a & 1) * 4 & 15;
            now_[k] = v ? base_[k] + kSteps[v] : kNone;
            around_[k] = std::min(around_[k], now_[k]);
        }
    }
}

bool HiddenMap::below(const std::vector<float>& heights, Vector3 c, Vector3 h, bool flat) const {
    const float top = c.y + h.y + kSlack;
    for (const Grid& g : grid_) {
        const float a = (c.x - h.x - 0.1f - g.x0) / g.cell, b = (c.x + h.x + 0.1f - g.x0) / g.cell;
        const float d = (c.z - h.z - 0.1f - g.z0) / g.cell, e = (c.z + h.z + 0.1f - g.z0) / g.cell;
        if (a < 0 || d < 0 || b >= g.nx || e >= g.nz) continue;
        for (int j = (int)d; j <= (int)e; ++j)
            for (int i = (int)a; i <= (int)b; ++i) {
                const size_t k = (size_t)g.from + (size_t)j * g.nx + i;
                if (heights[k] <= (flat ? std::min(top, top_[k]) : top)) return false;
            }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- the file

bool HiddenMap::load(const std::string& path, const Land& land, std::string* why) {
    clear();
    std::ifstream in(path, std::ios::binary);
    if (!in) { *why = "no " + path; return false; }
    const std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t at = 0;
    bool ok = true;
    auto get = [&](void* to, size_t n) {
        ok = ok && n <= all.size() - at;
        if (ok && n) std::memcpy(to, all.data() + at, n), at += n;
    };
    uint32_t head[6] = {};
    get(head, sizeof head);
    int cells = 0;
    layout(land, grid_, &cells);
    std::vector<float> now = print(land);
    if (!ok || head[0] != kMagic || head[1] != (uint32_t)land.stretches || head[2] != (uint32_t)cells || head[3] != now.size() || head[4] != land.stable.size()) {
        *why = "made for another track or version";
        clear();
        return false;
    }
    std::vector<float> was(now.size());
    std::vector<int> stable(land.stable.size());
    std::vector<unsigned char> runs(std::min<size_t>(head[5], all.size()));
    base_.resize(cells), top_.resize(cells);
    get(was.data(), was.size() * 4), get(stable.data(), stable.size() * 4), get(base_.data(), base_.size() * 4), get(top_.data(), top_.size() * 4);
    get(runs.data(), runs.size());
    // Each stretch as what changed (exclusive or) since the one before, all in one row of runs: length - 1 and value, four bits each.
    const size_t n = (size_t)cells * land.stretches;
    std::vector<unsigned char> steps(n / 2 + 1, 0);
    size_t k = 0;
    auto old = [&](size_t a) { return a < (size_t)cells ? 0 : steps[(a - cells) / 2] >> ((a - cells) & 1) * 4 & 15; };
    for (size_t i = 0; ok && i < runs.size(); ++i)
        for (int len = (runs[i] >> 4) + 1; len > 0 && k < n; --len, ++k) steps[k / 2] |= (unsigned char)(((runs[i] & 15) ^ old(k)) << (k & 1) * 4);
    ok = ok && k == n;
    // (another processor's rounding puts a point here and there on the other side of a border, where the height steps a little)
    float off = 0;
    size_t odd = 0;
    for (size_t i = 0; ok && i < was.size(); ++i) {
        const float d = std::fabs(was[i] - now[i]);
        off = std::max(off, d), odd += !(d <= kSame);
    }
    bool same = off <= kStep && odd <= was.size() / 100;
    for (size_t i = 0; ok && i < stable.size(); ++i) same = same && std::abs(stable[i] - land.stable[i]) <= stable[i] / 100;
    if (!ok || !same) {
        char b[96];
        std::snprintf(b, sizeof b, ok ? "the land has changed (%d points, by up to %.3f m; or its triangles)" : "the file is damaged", (int)odd, off);
        *why = b;
        clear();
        return false;
    }
    stretches_ = land.stretches, steps_ = std::move(steps);
    now_.assign(cells, kNone);
    char b[96];
    std::snprintf(b, sizeof b, "%d stretches, %.0f kB, land within %.4f m, %d points off", land.stretches, all.size() / 1024.0f, off, (int)odd);
    *why = b;
    return true;
}

// ---------------------------------------------------------------- baking
// The land is a height field, and that makes it simple to be safe. From a camera, look out along 2048 lines: the steepest
// slope to the land met so far is that line's horizon, and what lies below it further out is hidden. Lower cameras see
// less, so only the highest matters. One camera speaks for its whole square of 3 m, and one line for the wedge round it,
// because each square of land is taken as low as the lowest within reach (a line of sight shifted sideways by d meets the
// land shifted by at most d). Buildings, fences and trees hide nothing here.
bool HiddenMap::bake(const std::string& path, const Land& land) {
    Grid g[kGrids];
    int cells = 0;
    layout(land, g, &cells);
    std::vector<float> base(cells, 1e9f), top(cells, kNone);
    Field f[kGrids];
    // (the near land's outermost squares are left to the far land)
    f[0].open(land.x0[0], land.z0[0], land.x1[0], land.z1[0], 2.0f);
    f[1].open(land.x0[1], land.z0[1], land.x1[1], land.z1[1], 16.0f);
    land.triangles([&](int which, const Vector3* v) { f[which].triangle(v); });
    f[0].close(4), f[1].close(3);
    auto spread = [&](const Vector3* v, const auto& put) {
        const Vector3 lo = Vector3Min(v[0], Vector3Min(v[1], v[2])), hi = Vector3Max(v[0], Vector3Max(v[1], v[2]));
        for (const Grid& q : g)
            for (int j = std::max(0, (int)std::floor((lo.z - 0.1f - q.z0) / q.cell)); j <= std::min(q.nz - 1, (int)std::floor((hi.z + 0.1f - q.z0) / q.cell)); ++j)
                for (int i = std::max(0, (int)std::floor((lo.x - 0.1f - q.x0) / q.cell)); i <= std::min(q.nx - 1, (int)std::floor((hi.x + 0.1f - q.x0) / q.cell)); ++i)
                    put(q.from + j * q.nx + i, lo.y, hi.y);
    };
    land.flat([&](const Vector3* v) { spread(v, [&](int k, float lo, float hi) { base[k] = std::min(base[k], lo), top[k] = std::max(top[k], hi + kSlack); }); });
    for (int k = 0; k < cells; ++k)
        if (base[k] > 1e8f) base[k] = 0, top[k] = 1e9f;

    // the cameras' squares, by stretch
    std::vector<std::vector<std::pair<int, int>>> eyes(land.stretches);
    for (int j = (int)std::floor(land.z0[0] / kEye); j <= (int)(land.z1[0] / kEye); ++j)
        for (int i = (int)std::floor(land.x0[0] / kEye); i <= (int)(land.x1[0] / kEye); ++i) {
            const int s = land.stretch((i + 0.5f) * kEye, (j + 0.5f) * kEye);
            if (s >= 0) eyes[s].push_back({i, j});
        }

    // how far out along each line the land is looked at
    constexpr int kLines = 2048;
    std::vector<float> dist{4.0f};
    while (dist.back() < 9000) dist.push_back(dist.back() + std::max(2.0f, 0.01f * dist.back()));
    const int nd = (int)dist.size();
    std::vector<Vector2> dir(kLines);
    for (int a = 0; a < kLines; ++a) dir[a] = {(float)std::cos(a * 2 * PI / kLines), (float)std::sin(a * 2 * PI / kLines)};

    std::vector<std::vector<unsigned char>> packed(land.stretches);
    std::atomic<int> done{0};
    parallelFor(land.stretches, [&](int s) {
        std::vector<float> hid(cells, 1e9f), up((size_t)kLines * nd);
        for (const auto& [ei, ej] : eyes[s]) {
            const float x = (ei + 0.5f) * kEye, z = (ej + 0.5f) * kEye;
            float y = kNone;
            for (float b = -kEye / 2; b <= kEye / 2; b += kEye / 4)
                for (float a = -kEye / 2; a <= kEye / 2; a += kEye / 4) y = std::max(y, land.ground(x + a, z + b));
            y += kEyeUp + 0.1f;
            for (int a = 0; a < kLines; ++a) {
                float m = kNone;
                float* out = &up[(size_t)a * nd];
                for (int k = 0; k < nd; ++k) {
                    out[k] = m;  // the horizon before dist[k]
                    const float r = dist[k], px = x + dir[a].x * r, pz = z + dir[a].y * r;
                    // (a line speaks for r * pi / 2048 to each side: less than a square)
                    const float half = r * PI / kLines;
                    float h = f[0].at(half <= 2 ? 0 : half <= 4 ? 1 : half <= 8 ? 2 : 3, px, pz);
                    if (h <= kNone) h = f[1].at(half <= 16 ? 0 : 1, px, pz);
                    if (h > kNone) m = std::max(m, (h - y) / r);
                }
            }
            for (const Grid& q : g)
                for (int j = 0; j < q.nz; ++j)
                    for (int i = 0; i < q.nx; ++i) {
                        float& to = hid[q.from + j * q.nx + i];
                        if (to == kNone) continue;
                        // (0.5 m wider all round: rounding)
                        const float ax = q.x0 + i * q.cell - 0.5f - x, bx = ax + q.cell + 1, az = q.z0 + j * q.cell - 0.5f - z, bz = az + q.cell + 1;
                        const float dx = std::max({ax, 0.0f, -bx}), dz = std::max({az, 0.0f, -bz});
                        const float near = std::sqrt(dx * dx + dz * dz), mx = std::max(-ax, bx), mz = std::max(-az, bz), far = std::sqrt(mx * mx + mz * mz);
                        if (near < 8) { to = kNone; continue; }
                        const float mid = std::atan2(az + bz, ax + bx);
                        float wide = 0;
                        for (float cx : {ax, bx})
                            for (float cz : {az, bz}) wide = std::max(wide, std::fabs(std::remainder(std::atan2(cz, cx) - mid, 2 * PI)));
                        const int l0 = (int)std::floor((mid - wide) * kLines / (2 * PI) - 0.5f), l1 = (int)std::ceil((mid + wide) * kLines / (2 * PI) + 0.5f);
                        const int k = (int)(std::upper_bound(dist.begin(), dist.end(), near) - dist.begin()) - 1;
                        float m = 1e9f;
                        for (int l = l0; l <= l1; ++l) m = std::min(m, up[(size_t)(l & (kLines - 1)) * nd + k]);
                        to = m <= kNone ? kNone : std::min(to, y + m * (m < 0 ? far : near));
                    }
        }
        packed[s].resize(cells);
        for (int k = 0; k < cells; ++k) packed[s][k] = eyes[s].empty() || hid[k] == kNone ? 0 : pack(hid[k] - base[k]);
        if (++done % 25 == 0) std::printf("hidden: %d of %d stretches\n", (int)done, land.stretches), std::fflush(stdout);
    });

    std::vector<unsigned char> runs;  // (see load())
    for (int s = 0; s < land.stretches; ++s)
        for (int k = 0; k < cells; ++k) {
            const unsigned char v = packed[s][k] ^ (s ? packed[s - 1][k] : 0);
            if (runs.size() && (runs.back() & 15) == v && runs.back() < 0xf0) runs.back() += 16;
            else runs.push_back(v);
        }
    const std::vector<float> h = print(land);
    const uint32_t head[6] = {kMagic, (uint32_t)land.stretches, (uint32_t)cells, (uint32_t)h.size(), (uint32_t)land.stable.size(), (uint32_t)runs.size()};
    std::ofstream out(path, std::ios::binary);
    auto put = [&](const void* p, size_t n) { out.write((const char*)p, (std::streamsize)n); };
    put(head, sizeof head), put(h.data(), h.size() * 4), put(land.stable.data(), land.stable.size() * 4), put(base.data(), base.size() * 4), put(top.data(), top.size() * 4);
    put(runs.data(), runs.size());
    out.close();
    size_t n = 0;
    for (const auto& e : eyes) n += e.size();
    std::printf("hidden: %d stretches, %d squares, %zu camera places, %.0f kB in %s\n", land.stretches, cells, n, runs.size() / 1024.0, path.c_str());
    return (bool)out;
}
