#include "decals.hpp"

#include <algorithm>
#include <cmath>

#include "raymath.h"

namespace {
using gfx::Vertex;

Vertex vert(Vector3 p, Vector2 uv, Color c) {
    Vertex v{};
    v.p = p;
    v.n = {0, 1, 0};
    v.t = {1, 0, 0, 1};
    v.uv = uv;
    v.uv2 = uv;
    v.c[0] = c.r; v.c[1] = c.g; v.c[2] = c.b; v.c[3] = c.a;
    return v;
}

void quad(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) {
    mb.reserve(4);
    const int i0 = mb.add(vert(a, {0, 0}, col)), i1 = mb.add(vert(b, {1, 0}, col));
    const int i2 = mb.add(vert(c, {1, 1}, col)), i3 = mb.add(vert(d, {0, 1}, col));
    mb.tri(i0, i1, i2);
    mb.tri(i0, i2, i3);
    mb.tri(i0, i2, i1);  // both faces: the decals are seen from above whatever the winding
    mb.tri(i0, i3, i2);
}

constexpr int kRubberCols = 64;  // columns per rubber mesh (256 m)
}  // namespace

void Decals::release() {
    if (!ready_) return;
    ready_ = false;
    for (auto* list : {&skids_, &tracks_}) {
        for (Block& b : *list) unload(b.meshes);
        list->clear();
    }
    for (Chunk& c : rubber_) unload(c.meshes);
    gfx::unloadTextureSet(flat_);
    gfx::unloadTextureSet(puff_);
    rubber_.clear();
    skidVer_ = ~0u;
}

void Decals::unload(std::vector<Mesh>& m) {
    for (Mesh& x : m) UnloadMesh(x);
    m.clear();
}

void Decals::init() {
    ready_ = true;
    Image w = GenImageColor(1, 1, WHITE);
    flat_ = gfx::flatTextureSet(LoadTextureFromImage(w), 0.9f);
    UnloadImage(w);
    // a soft round puff: opaque in the middle, fading to nothing at the edge
    Image p = GenImageColor(64, 64, WHITE);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const float d = std::min(1.0f, std::hypot((x - 31.5f) / 32.0f, (y - 31.5f) / 32.0f));
            const float a = (1 - d) * (1 - d) * (3 - 2 * (1 - d));
            ImageDrawPixel(&p, x, y, Color{255, 255, 255, (unsigned char)(255 * a)});
        }
    puff_ = gfx::flatTextureSet(LoadTextureFromImage(p), 1.0f);
    UnloadImage(p);
    for (gfx::Material* m : {&matRubber_, &matMarks_, &matTracks_, &matDust_}) {
        m->layer[0] = &flat_;
        m->vertexTint = true;
        m->decal = true;
        m->doubleSided = true;
        m->roughness = 1.0f;
        m->metalness = 0.0f;
        m->normalStrength = 0.0f;
    }
    matRubber_.depthBias = 4.0f;
    matMarks_.depthBias = 6.0f;
    matTracks_.depthBias = 8.0f;
    matDust_.layer[0] = &puff_;
    matDust_.depthBias = 0.0f;
}

void Decals::buildMarks(const std::vector<Effects::Mark>& marks, std::vector<Block>& out) {
    const size_t n = (marks.size() + kBlock - 1) / kBlock;
    for (size_t i = n; i < out.size(); ++i) unload(out[i].meshes);
    out.resize(n);
    auto same = [](const Effects::Mark& a, const Effects::Mark& b) {
        return Vector3Equals(a.a, b.a) && Vector3Equals(a.b, b.b) && a.width == b.width && a.alpha == b.alpha && a.col.r == b.col.r && a.col.g == b.col.g && a.col.b == b.col.b;
    };
    for (size_t k = 0; k < n; ++k) {
        Block& bl = out[k];
        const auto first = marks.begin() + k * kBlock, last = marks.begin() + std::min(marks.size(), (k + 1) * kBlock);
        if (bl.of.size() == (size_t)(last - first) && std::equal(first, last, bl.of.begin(), same)) continue;
        bl.of.assign(first, last);
        unload(bl.meshes);
        gfx::MeshBuilder mb;
        Vector3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (const Effects::Mark& m : bl.of) {
            const Vector3 d = Vector3Subtract(m.b, m.a);
            const float len = std::sqrt(d.x * d.x + d.z * d.z);
            if (len < 1e-3f) continue;
            const Vector3 n = {-d.z / len * m.width * 0.5f, 0, d.x / len * m.width * 0.5f};
            const Color c = {m.col.r, m.col.g, m.col.b, m.alpha};
            quad(mb, Vector3Add(m.a, n), Vector3Add(m.b, n), Vector3Subtract(m.b, n), Vector3Subtract(m.a, n), c);
            lo = Vector3Min(lo, Vector3Min(m.a, m.b));
            hi = Vector3Max(hi, Vector3Max(m.a, m.b));
        }
        bl.box = {Vector3Subtract(lo, {1, 1, 1}), Vector3Add(hi, {1, 1, 1})};
        bl.meshes = mb.build();
    }
}

void Decals::drawMarks(gfx::Renderer& gr, const std::vector<Block>& blocks, const gfx::Material& mat) {
    for (const Block& b : blocks)
        if (!b.meshes.empty() && gr.inView(b.box))
            for (const Mesh& m : b.meshes) gr.draw(m, mat, MatrixIdentity());
}

// One 256 m stretch of the rubber map, as a mesh with shared corners: each corner's opacity is the mean of
// the cells round it, so the line fades at its edges instead of showing the cells.
void Decals::buildRubber(Chunk& ch, int c0, const rr::Race& race, const rr::TrackRubber& rub) {
    constexpr int kL = rr::TrackRubber::kLanes;
    const rr::Track& tr = race.track();
    const float cs = rr::TrackRubber::kCellS, cl = rr::TrackRubber::kCellL;
    const int cols = std::min(rub.cols() - c0, kRubberCols);
    auto alphaOf = [&](int col, int lane) {
        if (lane < 0 || lane >= kL) return 0.0f;
        const float r = rub.cell((c0 + col + rub.cols()) % rub.cols(), lane);
        return r < 0.03f ? 0.0f : 140.0f * std::pow(r, 0.6f);
    };
    std::vector<float> cell((size_t)(cols + 2) * kL);  // with a column either side
    for (int c = -1; c <= cols; ++c)
        for (int l = 0; l < kL; ++l) cell[(size_t)(c + 1) * kL + l] = alphaOf(c, l);
    // unchanged to the eye since it was built: keep the mesh
    if (ch.cell.size() == cell.size()) {
        float most = 0;
        for (size_t i = 0; i < cell.size(); ++i) most = std::max(most, std::fabs(cell[i] - ch.cell[i]));
        if (most < 4.0f) return;
    }
    ch.cell = cell;
    auto at = [&](int c, int l) { return l < 0 || l >= kL ? 0.0f : cell[(size_t)(c + 1) * kL + l]; };
    if (ch.pos.empty()) {
        ch.pos.reserve((size_t)(cols + 1) * (kL + 1));
        Vector3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (int c = 0; c <= cols; ++c)
            for (int l = 0; l <= kL; ++l) {
                const float s = (c0 + c) * cs, lat = (l - kL / 2) * cl;
                const rr::Vec2 p = tr.pointAt(s, lat);
                const Vector3 v{p.x, tr.heightAt(s, lat) + 0.004f, -p.y};
                ch.pos.push_back(v);
                lo = Vector3Min(lo, v);
                hi = Vector3Max(hi, v);
            }
        ch.box = {Vector3Subtract(lo, {2, 2, 2}), Vector3Add(hi, {2, 2, 2})};
    }
    unload(ch.meshes);
    gfx::MeshBuilder mb;
    std::vector<int> idx((size_t)(cols + 1) * (kL + 1), -1);  // one chunk of the builder holds them all (65 x 33)
    auto corner = [&](int c, int l) {
        int& i = idx[(size_t)c * (kL + 1) + l];
        if (i < 0) {
            const float a = 0.25f * (at(c - 1, l - 1) + at(c - 1, l) + at(c, l - 1) + at(c, l));
            i = mb.add(vert(ch.pos[(size_t)c * (kL + 1) + l], {0.5f, 0.5f}, Color{14, 14, 16, (unsigned char)a}));
        }
        return i;
    };
    for (int c = 0; c < cols; ++c)
        for (int l = 0; l < kL; ++l) {
            bool any = false;  // a corner of this cell touches rubber
            for (int dc = -1; dc <= 1 && !any; ++dc)
                for (int dl = -1; dl <= 1; ++dl) any |= at(c + dc, l + dl) > 0;
            if (!any) continue;
            const int i0 = corner(c, l), i1 = corner(c + 1, l), i2 = corner(c + 1, l + 1), i3 = corner(c, l + 1);
            mb.tri(i0, i1, i2);  // (the material is double sided)
            mb.tri(i0, i2, i3);
        }
    ch.meshes = mb.build();
}

void Decals::draw(gfx::Renderer& gr, const Effects& fx, const rr::Race& race, Vector3 camPos) {
    if (fx.level() <= 0) return;
    if (!ready_) init();
    if (race_ != &race) {
        race_ = &race;
        for (Chunk& c : rubber_) unload(c.meshes);
        rubber_.clear();
        skidVer_ = ~0u;
    }
    const Matrix id = MatrixIdentity();

    // the rubber on the racing line: the sim's own map, rebuilt a couple of times a second while cars lay it
    if (const rr::TrackRubber* rub = race.rubber()) {
        // one stretch a frame, in turn: rebuilding the whole lap's map at once dropped a frame every time
        const int n = (rub->cols() + kRubberCols - 1) / kRubberCols;
        if ((int)rubber_.size() != n) {
            for (Chunk& c : rubber_) unload(c.meshes);
            rubber_.assign(n, Chunk{});
            for (int i = 0; i < n; ++i) buildRubber(rubber_[i], i * kRubberCols, race, *rub);
        } else {
            rubberNext_ = (rubberNext_ + 1) % n;
            buildRubber(rubber_[rubberNext_], rubberNext_ * kRubberCols, race, *rub);
        }
        for (const Chunk& c : rubber_)
            if (gr.inView(c.box))
                for (const Mesh& m : c.meshes) gr.draw(m, matRubber_, id);
    }
    // skid marks and tyre tracks: rebuilt when one was added (at most a few times a second)
    if (fx.marksVersion() != skidVer_ && ++skidAge_ >= 6) {
        skidVer_ = fx.marksVersion();
        skidAge_ = 0;
        buildMarks(fx.tyreTracks(), tracks_);
        buildMarks(fx.skidMarks(), skids_);
    }
    drawMarks(gr, tracks_, matTracks_);
    drawMarks(gr, skids_, matMarks_);

    // dust, clods and sparks: camera-facing puffs near the camera
    if (fx.level() >= 2 && !fx.particles().empty()) {
        const Vector3 up = {0, 1, 0};
        const Vector3 f = Vector3Normalize(Vector3Subtract(gr.cameraTarget(), camPos));
        Vector3 right = Vector3CrossProduct(f, up);
        if (Vector3Length(right) < 1e-3f) right = {1, 0, 0};
        right = Vector3Normalize(right);
        const Vector3 upv = Vector3CrossProduct(right, f);
        gfx::MeshBuilder mb;
        int n = 0;
        for (const Effects::Particle& q : fx.particles()) {
            if (Vector3Distance(q.p, camPos) > 200 || n >= 700) continue;
            const float t = q.age / q.life;
            const float size = q.kind == 2 ? q.size * 3.0f : q.size;
            Color c = q.col;
            c.a = (unsigned char)(c.a * (1.0f - t));
            const Vector3 r = Vector3Scale(right, size), u = Vector3Scale(upv, size);
            quad(mb, Vector3Subtract(Vector3Subtract(q.p, r), u), Vector3Subtract(Vector3Add(q.p, r), u),
                 Vector3Add(Vector3Add(q.p, r), u), Vector3Add(Vector3Subtract(q.p, r), u), c);
            ++n;
        }
        std::vector<Mesh> meshes = mb.build();
        for (Mesh& m : meshes) {
            gr.draw(m, matDust_, id);
            UnloadMesh(m);
        }
    }
}
