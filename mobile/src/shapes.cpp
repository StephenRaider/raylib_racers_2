#include "shapes.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "raymath.h"
#include "rlgl.h"

namespace soft {
float pixel = 1;

namespace {
struct P { Vector2 v; unsigned char a; };
void open() {
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);  // (as raylib's own shapes and its text, so that they share a batch)
    rlNormal3f(0, 0, 1);
}
void close() {
    rlEnd();
    rlSetTexture(0);
}
void quad(Color c, P a, P b, P d, P e) {
    // (raylib culls what faces away)
    const float area = (b.v.x - a.v.x) * (d.v.y - a.v.y) - (b.v.y - a.v.y) * (d.v.x - a.v.x) + (d.v.x - a.v.x) * (e.v.y - a.v.y) - (d.v.y - a.v.y) * (e.v.x - a.v.x);
    if (area > 0) std::swap(b, e);
    for (const P& p : {a, b, d, e}) {
        rlColor4ub(c.r, c.g, c.b, p.a);
        rlTexCoord2f(0.5f, 0.5f);
        rlVertex2f(p.v.x, p.v.y);
    }
}
// Corners for a whole circle: as many as it takes for its sides to stay within an eighth of a pixel of the round.
int corners(float radius) {
    const float px = std::max(radius / pixel, 1.0f);
    return std::clamp((int)std::ceil(2 * PI * std::sqrt(px)), 12, 160);
}
Color faint(Color c, float k) { return {c.r, c.g, c.b, (unsigned char)std::lround(c.a * std::clamp(k, 0.0f, 1.0f))}; }
}  // namespace

void poly(const Vector2* p, int n, Color c) {
    if (n < 3 || !c.a) return;
    float area = 0;
    for (int i = 0; i < n; ++i) area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
    const float way = area > 0 ? 1.0f : -1.0f, h = 0.5f * pixel;
    std::vector<Vector2> in(n), out(n);
    for (int i = 0; i < n; ++i) {
        const Vector2 u = Vector2Normalize(Vector2Subtract(p[i], p[(i + n - 1) % n])), v = Vector2Normalize(Vector2Subtract(p[(i + 1) % n], p[i]));
        const Vector2 a{u.y * way, -u.x * way}, b{v.y * way, -v.x * way}, m = Vector2Add(a, b);  // (the two edges' outward normals)
        const Vector2 d = Vector2Scale(m, h / std::max(0.5f * Vector2LengthSqr(m), 0.25f));
        out[i] = Vector2Add(p[i], d), in[i] = Vector2Subtract(p[i], d);
    }
    open();
    for (int i = 1; i + 1 < n; i += 2) {
        const int k = std::min(i + 2, n - 1);
        quad(c, {in[0], c.a}, {in[i], c.a}, {in[i + 1], c.a}, {in[k], c.a});
    }
    for (int i = 0; i < n; ++i) {
        const int k = (i + 1) % n;
        quad(c, {in[i], c.a}, {in[k], c.a}, {out[k], 0}, {out[i], 0});
    }
    close();
}

Strip::Strip(Color c) : c_(c) { open(); }
Strip::~Strip() { close(); }
void Strip::row(const Vector2 (&p)[4], bool visible) {
    if (have_)
        for (int k = 0; k < 3; ++k) {
            const auto a = [&](int j, bool seen) { return (unsigned char)(seen && (j == 1 || j == 2) ? c_.a : 0); };
            quad(c_, {last_[k], a(k, lastSeen_)}, {last_[k + 1], a(k + 1, lastSeen_)}, {p[k + 1], a(k + 1, visible)}, {p[k], a(k, visible)});
        }
    std::copy(p, p + 4, last_);
    have_ = true, lastSeen_ = visible;
}

void ring(Vector2 c, float inner, float outer, float from, float to, int, Color col) {
    if (to < from) std::swap(from, to);
    if (outer < inner) std::swap(inner, outer);
    if (to <= from || outer <= 0) return;
    const float thick = outer - inner, mid = 0.5f * (inner + outer), h = 0.5f * pixel;
    if (thick < pixel) col = faint(col, thick / pixel), inner = mid - h, outer = mid + h;
    const bool whole = to - from >= 359.99f;
    const float cap = h / std::max(mid, 0.01f) * RAD2DEG;
    if (!whole && to - from < 2 * cap) {  // (narrower than a pixel)
        const float m = 0.5f * (from + to);
        col = faint(col, (to - from) / (2 * cap)), from = m - cap, to = m + cap;
    }
    const int segments = std::max(1, (int)std::ceil(corners(outer) * (to - from) / 360));
    Strip s(col);
    auto row = [&](float deg, bool visible) {
        const Vector2 d{std::cos(deg * DEG2RAD), std::sin(deg * DEG2RAD)};
        const float r[4] = {std::max(inner - h, 0.0f), inner + h, outer - h, outer + h};
        Vector2 p[4];
        for (int k = 0; k < 4; ++k) p[k] = {c.x + d.x * r[k], c.y + d.y * r[k]};
        s.row(p, visible);
    };
    if (!whole) row(from - cap, false), from += cap, to -= cap;
    for (int i = 0; i <= segments; ++i) row(from + (to - from) * i / segments, true);
    if (!whole) row(to + 2 * cap, false);
}

void circle(Vector2 c, float radius, Color col) {
    if (radius <= 0) return;
    const float h = 0.5f * pixel;
    if (radius < h) col = faint(col, radius * radius / (h * h)), radius = h;
    const int n = (corners(radius) + 1) & ~1;
    open();
    auto at = [&](int i, float r) { const float a = 2 * PI * i / n; return Vector2{c.x + std::cos(a) * r, c.y + std::sin(a) * r}; };
    for (int i = 0; i < n; i += 2) quad(col, {c, col.a}, {at(i, radius - h), col.a}, {at(i + 1, radius - h), col.a}, {at(i + 2, radius - h), col.a});
    for (int i = 0; i < n; ++i) quad(col, {at(i, radius - h), col.a}, {at(i + 1, radius - h), col.a}, {at(i + 1, radius + h), 0}, {at(i, radius + h), 0});
    close();
}

void line(Vector2 a, Vector2 b, float thick, Color c) {
    const Vector2 d = Vector2Subtract(b, a);
    const float l = Vector2Length(d);
    if (l < 1e-4f || thick <= 0) return;
    if (thick < pixel) c = faint(c, thick / pixel), thick = pixel;
    const Vector2 n{-d.y / l * 0.5f * thick, d.x / l * 0.5f * thick};
    const Vector2 p[4] = {Vector2Add(a, n), Vector2Subtract(a, n), Vector2Subtract(b, n), Vector2Add(b, n)};
    poly(p, 4, c);
}

void triangle(Vector2 a, Vector2 b, Vector2 d, Color c) {
    const Vector2 p[3] = {a, b, d};
    poly(p, 3, c);
}

void rect(Rectangle r, Color c) {
    if (r.width <= 0 || r.height <= 0) return;
    if (r.width < pixel) c = faint(c, r.width / pixel), r.x -= 0.5f * (pixel - r.width), r.width = pixel;
    if (r.height < pixel) c = faint(c, r.height / pixel), r.y -= 0.5f * (pixel - r.height), r.height = pixel;
    const Vector2 p[4] = {{r.x, r.y}, {r.x, r.y + r.height}, {r.x + r.width, r.y + r.height}, {r.x + r.width, r.y}};
    poly(p, 4, c);
}

void frame(Rectangle r, float thick, Color c) {
    const float h = 0.5f * pixel;
    if (thick < pixel) c = faint(c, thick / pixel), thick = pixel;
    const float in[4] = {-h, h, thick - h, thick + h};
    Strip s(c);
    for (int i = 0; i <= 4; ++i) {
        const float x = i % 4 == 0 || i == 3 ? r.x : r.x + r.width, y = i % 4 < 2 ? r.y : r.y + r.height;
        const float sx = x == r.x ? 1.0f : -1.0f, sy = y == r.y ? 1.0f : -1.0f;
        Vector2 p[4];
        for (int k = 0; k < 4; ++k) p[k] = {x + sx * in[k], y + sy * in[k]};
        s.row(p);
    }
}

void rounded(Rectangle r, float roundness, int segments, Color c) {
    const float rad = 0.5f * std::min(r.width, r.height) * std::clamp(roundness, 0.0f, 1.0f);
    if (rad < 0.5f * pixel) { rect(r, c); return; }
    std::vector<Vector2> p;
    for (int q = 0; q < 4; ++q)
        for (int i = 0; i <= segments; ++i) {
            const float a = (q + (float)i / segments) * 0.5f * PI;
            const float cx = q == 0 || q == 3 ? r.x + r.width - rad : r.x + rad, cy = q < 2 ? r.y + r.height - rad : r.y + rad;
            p.push_back({cx + std::cos(a) * rad, cy + std::sin(a) * rad});
        }
    poly(p.data(), (int)p.size(), c);
}

namespace {
// How far (x, y) is from a wheel of radius 1, less than 0 inside. Everything runs into the rest: one piece.
float wheelShape(float x, float y) {
    auto blend = [](float a, float b, float k) { const float h = std::max(k - std::fabs(a - b), 0.0f) / k; return std::min(a, b) - h * h * k * 0.25f; };
    auto box = [](float px, float py, float hx, float hy, float r) {
        const float qx = std::fabs(px) - hx + r, qy = std::fabs(py) - hy + r;
        return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
    };
    const float len = std::hypot(x, y), a = std::atan2(y, std::fabs(x));  // (y down; both sides alike)
    // the rim, thicker where the hands hold it, cut flat at the bottom
    const float grip = std::exp(-std::pow((a + 0.12f) / 0.42f, 4.0f));
    const float thick = 0.088f + 0.022f * grip, rc = 1 - 0.112f;
    float rim = std::fabs(len - rc) - thick;
    const float flat = 0.80f;
    rim = std::max(rim, y - flat - thick);
    const float bar = box(x, y - flat + 0.01f, 0.40f, thick * 0.95f, 0.06f);
    rim = blend(rim, bar, 0.10f);
    // the middle and its spokes: two level ones that widen towards the rim, two close together going down
    float body = box(x, y - 0.02f, 0.27f, 0.20f, 0.13f);
    const float ax = std::fabs(x), spread = 0.075f + 0.07f * std::max(0.0f, (ax - 0.3f) / 0.55f);
    body = blend(body, std::max(std::fabs(y + 0.02f - 0.05f * ax) - spread, std::max(ax - rc, 0.1f - ax)), 0.16f);
    const float slant = ax - 0.13f - 0.10f * (y - 0.2f);
    body = blend(body, std::max(std::fabs(slant) - 0.052f, std::max(y - flat, 0.1f - y)), 0.12f);
    return blend(rim, body, 0.13f);
}
Texture2D wheelTexture() {
    constexpr int N = 512;
    constexpr float reach = 1.04f;
    std::vector<unsigned char> px(N * N * 4);
    const float e = 2 * reach / N;
    auto mix = [](float a, float b, float t) { return a + (b - a) * std::clamp(t, 0.0f, 1.0f); };
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            const float x = (i + 0.5f) * e - reach, y = (j + 0.5f) * e - reach, d = wheelShape(x, y);
            // rounded like a tube near the edge, lit from above
            const float gx = (wheelShape(x + e, y) - wheelShape(x - e, y)) / (2 * e), gy = (wheelShape(x, y + e) - wheelShape(x, y - e)) / (2 * e);
            const float round = std::clamp(1 + d / 0.085f, 0.0f, 1.0f), lit = -gy * round * 0.9f - gx * round * 0.25f;
            float c[3];
            const float base = 0.26f + 0.17f * lit;
            c[0] = base, c[1] = base * 1.02f, c[2] = base * 1.07f;
            const float len = std::hypot(x, y), up = std::fabs(std::atan2(x, -y));
            // the mark at the top
            const float mark = std::clamp((0.075f - up) / 0.012f, 0.0f, 1.0f) * (len > 0.7f ? 1.0f : 0.0f);
            const float red[3] = {0.86f + 0.2f * lit, 0.12f + 0.1f * lit, 0.14f + 0.1f * lit};
            for (int k = 0; k < 3; ++k) c[k] = mix(c[k], red[k], mark);
            // the round plate in the middle, a groove and its own soft light
            const float plate = std::hypot(x, y - 0.01f) - 0.135f;
            const float groove = std::exp(-std::pow(plate / 0.012f, 2.0f));
            for (float& v : c) v = mix(v, 0.10f, 0.8f * groove);
            if (plate < 0) for (float& v : c) v = mix(v, 0.34f - 0.5f * y, 0.8f);
            // a light line along the edge, so that it is seen on a dark road too
            const float line = std::exp(-std::pow((d + 0.016f) / 0.011f, 2.0f));
            for (float& v : c) v = mix(v, 0.95f, 0.75f * line);
            const float a = std::clamp(0.5f - d / (1.6f * e), 0.0f, 1.0f) * (0.80f + 0.20f * std::max(line, mark));
            unsigned char* o = &px[(j * N + i) * 4];
            for (int k = 0; k < 3; ++k) o[k] = (unsigned char)(255 * std::clamp(c[k], 0.0f, 1.0f));
            o[3] = (unsigned char)(255 * a);
        }
    Image im{px.data(), N, N, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D t = LoadTextureFromImage(im);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    return t;
}
}  // namespace

void wheel(Vector2 c, float R, float deg, float alpha) {
    static const Texture2D t = wheelTexture();
    const float s = 2 * 1.04f * R;
    DrawTexturePro(t, {0, 0, (float)t.width, (float)t.height}, {c.x, c.y, s, s}, {0.5f * s, 0.5f * s}, deg, Fade(WHITE, alpha));
}
}  // namespace soft
