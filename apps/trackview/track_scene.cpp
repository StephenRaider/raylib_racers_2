#include "track_scene.hpp"

#ifdef _MSC_VER
#pragma warning(disable : 4996)  // sscanf
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <map>
#include <sstream>

#include "mini_json.hpp"
#include "parallel.hpp"

#include "raymath.h"
#include "rlgl.h"

using gfx::Vertex;
using rr::Vec2;

namespace {

float smoothstepf(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

uint32_t hash3(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float hashf(int x, int y, int seed) { return (hash3(x, y, seed) & 0xffffff) / 16777215.0f; }

float vnoise(float x, float y, int seed) {
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    float fx = x - x0, fy = y - y0;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = hashf(x0, y0, seed), b = hashf(x0 + 1, y0, seed);
    float c = hashf(x0, y0 + 1, seed), d = hashf(x0 + 1, y0 + 1, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

float fbm(float x, float y, int octaves, int seed) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * vnoise(x, y, seed + o * 31);
        norm += amp;
        amp *= 0.5f;
        x = x * 2.03f + 17.1f;
        y = y * 2.03f - 9.7f;
    }
    return sum / norm;  // 0..1
}

// Ridged noise for distant hills: sharp crests, rounded valleys.
float ridged(float x, float y, int seed) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int o = 0; o < 5; ++o) {
        float n = 1.0f - std::fabs(vnoise(x, y, seed + o * 13) * 2 - 1);
        sum += amp * n * n;
        norm += amp;
        amp *= 0.5f;
        x *= 2.1f;
        y *= 2.1f;
    }
    return sum / norm;
}

Vector3 W(Vec2 p, float h) { return {p.x, h, -p.y}; }

// A ribbon along the track: one ring of vertices per sample, quads between consecutive rings.
struct Strip {
    gfx::MeshBuilder* mb;
    std::vector<Vertex> prevV;
    std::vector<int> prev;
    int chunk = -1;
    void ring(const std::vector<Vertex>& vs) {
        mb->reserve((int)vs.size() * 2);
        if (mb->chunk() != chunk) prev.clear();  // a new chunk (here or by other geometry): re-add the previous ring
        chunk = mb->chunk();
        if (prev.empty() && !prevV.empty())
            for (const Vertex& v : prevV) prev.push_back(mb->add(v));
        std::vector<int> cur;
        for (const Vertex& v : vs) cur.push_back(mb->add(v));
        if (!prev.empty() && prev.size() == cur.size())
            for (size_t j = 0; j + 1 < cur.size(); ++j) {
                mb->tri(prev[j], cur[j], cur[j + 1]);
                mb->tri(prev[j], cur[j + 1], prev[j + 1]);
            }
        prev = cur;
        prevV = vs;
    }
    void cut() { prev.clear(); prevV.clear(); }
};

Vertex vert(Vector3 p, Vector3 n, Vector2 uv, unsigned char grass = 255, unsigned char dirt = 0, unsigned char gravel = 0) {
    Vertex v{};
    v.p = p;
    v.n = n;
    v.uv = uv;
    v.c[0] = grass;
    v.c[1] = dirt;
    v.c[2] = gravel;
    v.c[3] = 255;
    return v;
}

// A quad with its own vertices and a flat normal (kerbs, wall ends, lines).
void quad(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector2 ta, Vector2 tb, Vector2 tc, Vector2 td) {
    mb.reserve(4);
    Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
    int ia = mb.add(vert(a, n, ta)), ib = mb.add(vert(b, n, tb)), ic = mb.add(vert(c, n, tc)), id = mb.add(vert(d, n, td));
    mb.tri(ia, ib, ic);
    mb.tri(ia, ic, id);
}

// A box standing on `base`, half-extents ax and az across the ground and h tall: four sides and a top.
void box(gfx::MeshBuilder& mb, Vector3 base, Vector3 ax, Vector3 az, float h) {
    Vector3 up = {0, h, 0};
    Vector3 c[4] = {Vector3Subtract(Vector3Subtract(base, ax), az), Vector3Subtract(Vector3Add(base, ax), az),
                    Vector3Add(Vector3Add(base, ax), az), Vector3Add(Vector3Subtract(base, ax), az)};
    for (int k = 0; k < 4; ++k) {
        Vector3 a = c[k], b = c[(k + 1) % 4];
        Vector3 out = Vector3Subtract(Vector3Scale(Vector3Add(a, b), 0.5f), base);
        Vector3 at = Vector3Add(a, up), bt = Vector3Add(b, up);
        Vector3 nrm = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(bt, a));
        if (Vector3DotProduct(nrm, out) >= 0) quad(mb, a, b, bt, at, {0, 0}, {0.1f, 0}, {0.1f, h}, {0, h});
        else quad(mb, b, a, at, bt, {0, 0}, {0.1f, 0}, {0.1f, h}, {0, h});
    }
    Vector3 t[4];
    for (int k = 0; k < 4; ++k) t[k] = Vector3Add(c[k], up);
    Vector3 nrm = Vector3CrossProduct(Vector3Subtract(t[1], t[0]), Vector3Subtract(t[2], t[0]));
    if (nrm.y >= 0) quad(mb, t[0], t[1], t[2], t[3], {0, 0}, {0.1f, 0}, {0.1f, 0.1f}, {0, 0.1f});
    else quad(mb, t[0], t[3], t[2], t[1], {0, 0}, {0.1f, 0}, {0.1f, 0.1f}, {0, 0.1f});
}

}  // namespace

// ---------------------------------------------------------------- grids

bool TrackScene::Grid::inside(float x, float z) const {
    return x >= x0 && z >= z0 && x <= x0 + (nx - 1) * step && z <= z0 + (nz - 1) * step;
}

float TrackScene::Grid::at(float x, float z) const {
    float fx = std::clamp((x - x0) / step, 0.0f, nx - 1.001f), fz = std::clamp((z - z0) / step, 0.0f, nz - 1.001f);
    int ix = (int)fx, iz = (int)fz;
    fx -= ix;
    fz -= iz;
    const float* r0 = &h[(size_t)iz * nx + ix];
    const float* r1 = r0 + nx;
    return (r0[0] * (1 - fx) + r0[1] * fx) * (1 - fz) + (r1[0] * (1 - fx) + r1[1] * fx) * fz;
}

float TrackScene::groundHeight(float x, float z) const {
    if (nearGrid_.inside(x, z)) return nearGrid_.at(x, z);
    return farGrid_.at(x, z);
}

int TrackScene::nearest(Vec2 p, float maxDist, float* dist) const {
    int cx = (int)std::floor((p.x - hx0_) / cell_), cy = (int)std::floor((p.y - hy0_) / cell_);
    int best = -1;
    float bestD2 = maxDist * maxDist;
    int rings = (int)std::ceil(maxDist / cell_) + 1;
    for (int r = cx >= 0 && cy >= 0 && cx < hw_ && cy < hh_ ? hashGap_[(size_t)cy * hw_ + cx] : 0; r <= rings; ++r) {
        if (best >= 0 && (r - 1) * cell_ > std::sqrt(bestD2)) break;
        for (int y = cy - r; y <= cy + r; ++y)
            for (int x = cx - r; x <= cx + r; x += r > 0 && std::abs(y - cy) < r ? 2 * r : 1) {  // the ring only
                if (x < 0 || y < 0 || x >= hw_ || y >= hh_ || hashGap_[(size_t)y * hw_ + x]) continue;
                // (a cell that is all further off than the best so far)
                const float dx = std::max({hx0_ + x * cell_ - p.x, 0.0f, p.x - hx0_ - (x + 1) * cell_});
                const float dy = std::max({hy0_ + y * cell_ - p.y, 0.0f, p.y - hy0_ - (y + 1) * cell_});
                if (dx * dx + dy * dy > bestD2 * 1.001f + 0.1f) continue;
                for (int i : hash_[(size_t)y * hw_ + x]) {
                    Vec2 d = tr_->at(i).p - p;
                    float d2 = rr::dot(d, d);
                    if (d2 < bestD2) bestD2 = d2, best = i;
                }
            }
    }
    if (dist) *dist = std::sqrt(bestD2);
    return best;
}

Vector3 TrackScene::roadPoint(float s, float lateral, float up) const {
    Vec2 p = tr_->pointAt(s, lateral);
    return W(p, tr_->heightAt(s, lateral) + up);
}

// ---------------------------------------------------------------- build

bool TrackScene::build(const rr::Track& track, const std::string& assetsDir, unsigned seed, std::string* err, const std::function<void()>& placed) {
    own_ = track;
    tr_ = &own_;
    const std::string m = assetsDir + "/materials/";
    struct { gfx::TextureSet* set; const char* name; } sets[] = {
        {&tarmac_, "tarmac"}, {&asphaltWorn_, "asphalt_worn"}, {&concrete_, "concrete"}, {&turf_, "turf"},
        {&gravel_, "gravel_trap"}, {&earth_, "earth"}, {&metal_, "metal"}, {&rubber_, "rubber"}};
    std::vector<std::pair<std::string, gfx::TextureSet*>> files;
    for (auto& s : sets) files.push_back({m + s.name, s.set});
    gfx::tick("surfaces");
    if (!gfx::loadTextureSets(files, err)) return false;

    // spatial hash of the centreline samples
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    for (int i = 0; i < track.size(); ++i) {
        Vec2 p = track.at(i).p;
        minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
    }
    hx0_ = minX - 1000;
    hy0_ = minY - 1000;
    hw_ = (int)((maxX - hx0_ + 1000) / cell_) + 1;
    hh_ = (int)((maxY - hy0_ + 1000) / cell_) + 1;
    hash_.assign((size_t)hw_ * hh_, {});
    for (int i = 0; i < track.size(); ++i) {
        Vec2 p = track.at(i).p;
        hash_[(size_t)((int)((p.y - hy0_) / cell_)) * hw_ + (int)((p.x - hx0_) / cell_)].push_back(i);
    }
    // how many rings round each cell are empty
    hashGap_.assign(hash_.size(), 10000);
    for (size_t k = 0; k < hash_.size(); ++k)
        if (!hash_[k].empty()) hashGap_[k] = 0;
    for (int pass = 0; pass < 2; ++pass)  // (two sweeps give the exact distance in steps to any of the eight neighbours)
        for (int k = 0; k < hw_ * hh_; ++k) {
            const int c = pass ? hw_ * hh_ - 1 - k : k, x = c % hw_, y = c / hw_, d = pass ? 1 : -1;
            auto from = [&](int xx, int yy) {
                if (xx >= 0 && yy >= 0 && xx < hw_ && yy < hh_) hashGap_[c] = std::min(hashGap_[c], hashGap_[yy * hw_ + xx] + 1);
            };
            from(x + d, y), from(x - 1, y + d), from(x, y + d), from(x + 1, y + d);
        }
    centre_ = {(minX + maxX) / 2, 0, -(minY + maxY) / 2};
    extent_ = std::max(maxX - minX, maxY - minY);
    float zsum = 0;
    for (int i = 0; i < track.size(); ++i) zsum += track.at(i).z;
    centre_.y = zsum / track.size();

    // the paddock's reach: stop short of any other stretch of the track near it
    pitReach_.clear();
    if (track.hasPit()) {
        const int n = track.size();
        const float Lt = track.length();
        pitReach_.assign(n, 45.0f);
        for (int i = 0; i < n; ++i) {
            const auto& a = track.at(i);
            if (!track.inPitArea(a.s)) continue;
            // the paddock fades out beyond the garages, over 40 m
            float best = 45.0f;
            if (!track.inSpan(a.s, track.pit().lane_start_s - 10.0f, track.pit().lane_end_s + 10.0f)) {
                auto fwd = [&](float f, float t) { float d = std::fmod(t - f + 2 * Lt, Lt); return d; };
                const float dOut = std::min(fwd(track.pit().lane_end_s + 10.0f, a.s), fwd(a.s, track.pit().lane_start_s - 10.0f));
                best = 45.0f * std::clamp(1.0f - dOut / 40.0f, 0.0f, 1.0f);
            }
            for (int j = 0; j < n; j += 2) {
                const auto& b = track.at(j);
                float ds = std::fabs(b.s - a.s);
                ds = std::min(ds, Lt - ds);
                if (ds < 120.0f) continue;
                const float d = rr::length(b.p - a.p);
                if (d > 140.0f) continue;
                best = std::min(best, d - (b.halfWidth + track.runoff() + 10.0f) - (a.halfWidth + rr::Track::kPitBarrier));
            }
            pitReach_[i] = std::max(0.0f, best);
        }
        for (int pass = 0; pass < 3; ++pass) {  // smooth along the lap (the minimum of neighbours first, so it never grows back)
            std::vector<float> src = pitReach_;
            for (int i = 0; i < n; ++i) {
                float m = src[i];
                for (int o = -12; o <= 12; o += 4) m = std::min(m, src[track.wrap(i + o)]);
                pitReach_[i] = m;
            }
        }
    }
    seed_ = seed;
    loadVenue(assetsDir);
    findGroove();
    gfx::tick("landscape");
    buildTerrain(seed);
    gfx::tick("road");
    buildRoad(seed);
    gfx::tick("trees");
    buildTrees(assetsDir, seed);
    gfx::tick("barriers");
    buildProps(assetsDir);
    gfx::tick("buildings");
    buildFeatures(assetsDir);
    gfx::tick("stands");
    buildVenue(assetsDir);
    gfx::tick("shade");
    findOccluders();
    if (placed) placed();
#if defined(RR_ES3)
    findHidden(assetsDir + "/hidden/spa.hid");
#endif
    for (Part& p : parts_) gfx::tick("upload"), finishPart(p);
    return true;
}

// (while the meshes still have their vertices)
void TrackScene::findOccluders() {
    const float reach = 60.0f, half = extent_ * 0.5f + 100.0f;  // m beyond the centreline
    const auto ground = [this](float x, float z) { return groundHeight(x, z); };
    float ext = half;
    for (int i = 0; i < tr_->size(); i += 8) {
        const Vec2 p = tr_->at(i).p;
        ext = std::max({ext, std::fabs(p.x - centre_.x) + 100.0f, std::fabs(-p.y - centre_.z) + 100.0f});
    }
    occluders_.reset(centre_.x - ext, centre_.z - ext, centre_.x + ext, centre_.z + ext, [&](float x, float z) {
        float d;
        return nearest({x, -z}, reach + 24.0f, &d) >= 0;
    });
    for (const Part& p : parts_) {
        if (p.mat.decal && !p.cutout) continue;  // painted on the ground
        for (const Mesh& m : p.meshes) {
            if (!m.vertices) continue;
            const auto* v = (const Vector3*)m.vertices;
            const int n = m.triangleCount;
            if (p.mat.ground == 1 && m.vertexCount > 0 && &p - parts_.data() < 2) continue;
            for (int t = 0; t < n; ++t) {
                const Vector3 &a = v[m.indices ? m.indices[t * 3] : t * 3], &b = v[m.indices ? m.indices[t * 3 + 1] : t * 3 + 1],
                              &c = v[m.indices ? m.indices[t * 3 + 2] : t * 3 + 2];
                // the ground itself
                if (a.y - ground(a.x, a.z) < Occluders::kFloor && b.y - ground(b.x, b.z) < Occluders::kFloor && c.y - ground(c.x, c.z) < Occluders::kFloor) continue;
                occluders_.triangle(a, b, c, ground);
            }
        }
    }
    for (const TreeTile& t : treeTiles_)
        for (size_t k = 0; k < t.inst.size(); ++k)
            for (const Matrix& T : t.inst[k]) {
                const Matrix M = MatrixTranspose(T);
                const Vector3 at{M.m12, M.m13, M.m14};
                float d;
                if (nearest({at.x, -at.z}, reach + 30.0f, &d) < 0) continue;
                occluders_.tree(at, M.m5, treeTypes_[k].radius * M.m5, treeTypes_[k].bush, ground);
            }
#if defined(RR_ES3)
    packTrees();
#endif
}

#if defined(RR_ES3)
std::string TrackScene::bakeHiddenTo;

// (while the meshes still have their vertices)
void TrackScene::findHidden(const std::string& file) {
    HiddenMap::Land& l = land_;
    l = {};
    const Grid* const grids[2] = {&nearGrid_, &farGrid_};
    for (int k = 0; k < 2; ++k) {
        const Grid& g = *grids[k];
        l.x0[k] = g.x0, l.z0[k] = g.z0, l.x1[k] = g.x0 + (g.nx - 1) * g.step, l.z1[k] = g.z0 + (g.nz - 1) * g.step;
    }
    l.ground = [this](float x, float z) { return groundHeight(x, z); };
    l.stretches = (int)std::ceil(own_.length() / HiddenMap::kStretch);
    l.stretch = [this](float x, float z) {
        float d;
        const int i = nearest({x, -z}, 60.0f, &d);
        if (i < 0) return -1;
        const auto& a = own_.at(i);
        const int side = rr::dot(Vec2{x, -z} - a.p, a.n) > 0 ? 1 : -1;
        return d < own_.barrierOffset(a.s, side, a.halfWidth) + HiddenMap::kBeyond ? (int)(a.s / HiddenMap::kStretch) : -1;
    };
    // (buildTerrain comes first: part 0 is the near land, 1 the far)
    auto each = [](const std::vector<Mesh>& meshes, const auto& f) {
        for (const Mesh& m : meshes)
            for (int t = 0; t < m.triangleCount * 3; t += 3) {
                const auto* v = (const Vector3*)m.vertices;
                const Vector3 a[3] = {v[m.indices[t]], v[m.indices[t + 1]], v[m.indices[t + 2]]};
                f(a);
            }
    };
    for (int k = 0; k < 2; ++k)
        for (const auto* meshes : {&parts_[k].meshes, &parts_[k].lod}) {
            int n = 0;
            for (const Mesh& m : *meshes) n += m.triangleCount;
            l.stable.push_back(n);
        }
    if (!bakeHiddenTo.empty()) {
        l.triangles = [&](const auto& put) {
            for (int k = 0; k < 2; ++k)
                for (const auto* meshes : {&parts_[k].meshes, &parts_[k].lod}) each(*meshes, [&](const Vector3* v) { put(k, v); });
        };
        l.flat = [&](const auto& put) {
            for (const Part& p : parts_)
                if (p.mat.ground) each(p.meshes, put), each(p.lod, put);
        };
        const bool ok = HiddenMap::bake(bakeHiddenTo, l);
        l.triangles = nullptr, l.flat = nullptr;
        TraceLog(LOG_INFO, "RRGO: hidden: %s %s", ok ? "baked" : "could not write", bakeHiddenTo.c_str());
        return;
    }
    std::string why;
    const bool ok = hidden_.load(file, l, &why);
    TraceLog(ok ? LOG_INFO : LOG_WARNING, "RRGO: hidden: %s%s", ok ? "" : "not used, all is drawn: ", why.c_str());
}
#endif

void TrackScene::finishPart(Part& p) {
    p.boxes.clear();
    for (Mesh& mesh : p.meshes) p.boxes.push_back(GetMeshBoundingBox(mesh));
    if (!p.cutout) {
        const bool blended = p.mat.decal || p.late || p.mat.alphaCut > 0;  // (cut-outs blend at their edges)
#if defined(RR_ES3)
        const int few = p.mat.ground == 1 ? 200 : 96;  // (smaller ones: more of them are wholly hidden)
#else
        const int few = p.mat.ground == 1 ? 600 : 96;  // (the land is an even grid)
#endif
        p.geo.build(p.meshes, blended, few, !p.mat.ground && !p.mat.decal && !p.late && p.mat.depthBias == 0);  // (what lies on the road keeps to it)
        if (!p.lod.empty()) p.geoLod.build(p.lod, blended, few);
        return;
    }
    for (Mesh& mesh : p.meshes) {
        for (float** a : {&mesh.vertices, &mesh.normals, &mesh.tangents, &mesh.texcoords, &mesh.texcoords2}) {
            MemFree(*a);
            *a = nullptr;
        }
        MemFree(mesh.colors);
        mesh.colors = nullptr;
    }
}

void TrackScene::unload() {
#if defined(RR_ES3)
    hidden_.clear(), hiding_ = false;
#endif
    for (Part& p : parts_) {
        for (Mesh& m : p.meshes) UnloadMesh(m);
        for (Mesh& m : p.lod) UnloadMesh(m);
        p.geo.unload();
        p.geoLod.unload();
    }
    parts_.clear();
    order_.clear();
    if (groundMap_.tex) rlUnloadTexture(groundMap_.tex);
    groundMap_ = GroundMap{};
    lampHeads_.clear();
    lightStrips_.clear();
    smallLamps_.clear();
    lampsOn_ = lampsBuilt_ = false;
    for (TreeType& tt : treeTypes_) {
        for (Mesh& m : tt.lod)
            if (m.vaoId) UnloadMesh(m);
        for (auto& pass : tt.vbo)
            for (unsigned v : pass)
                if (v) rlUnloadVertexBuffer(v);
#if defined(RR_ES3)
        for (auto& pass : tt.small)
            for (unsigned v : pass)
                if (v) rlUnloadVertexBuffer(v);
#endif
    }
    treeTypes_.clear();
    treeTiles_.clear();
    for (Texture2D* t : {&colorNear_, &colorFar_})
        if (t->id) UnloadTexture(*t), t->id = 0;
    for (gfx::TextureSet* s : {&tarmac_, &asphaltWorn_, &concrete_, &turf_, &gravel_, &earth_, &metal_, &rubber_, &foliage_, &skyline_, &venueAtlas_, &venueFence_, &wallBrick_, &wallPlaster_, &wallClad_, &wallStone_, &wallRibbed_, &roofTiles_})
        gfx::unloadTextureSet(*s);  // foliage_ owns the tree atlas
    treeAtlas_ = Texture2D{};
}

// Height of the ground at a lateral offset from the centreline: the banked road, then
// a gentle drainage fall beyond the tarmac.
static float edgeProfile(float z, float bank, float hw, float lat) {
    float l = std::clamp(lat, -hw, hw);
    float h = z + l * std::tan(bank);
    if (std::fabs(lat) > hw) h -= (std::fabs(lat) - hw) * 0.025f;
    return h;
}

namespace {
// 1 / the mean colour of a ground texture (squared, the shader's cheap linear): its grain without its colour.
Vector3 perMean(const gfx::TextureSet& s) {
#if defined(RR_ES3)
    if (Vector3 m; gfx::packedMean(s.albedo.id, &m)) return {1 / std::max(m.x, 1e-3f), 1 / std::max(m.y, 1e-3f), 1 / std::max(m.z, 1e-3f)};
#endif
    Image img = LoadImageFromTexture(s.albedo);
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    double acc[3] = {0, 0, 0};
    const unsigned char* px = (const unsigned char*)img.data;
    const int n = img.width * img.height;
    int samples = 0;
    for (int k = 0; k < n; k += 7, ++samples)
        for (int c = 0; c < 3; ++c) acc[c] += px[k * 4 + c] / 255.0 * (px[k * 4 + c] / 255.0);
    UnloadImage(img);
    auto inv = [&](int c) { return (float)(samples / std::max(acc[c], 1e-3)); };
    return {inv(0), inv(1), inv(2)};
}

gfx::Material groundMaterial(int kind, const gfx::TextureSet& set, float scale, Vector3 colour) {
    gfx::Material m;
    m.ground = kind;
    m.layer[0] = &set;
    m.scale[0] = scale;
    m.layerTint[0] = perMean(set);
    m.layerMean[0] = colour;
    return m;
}
}  // namespace

void TrackScene::findGroove() {
    const rr::Track& tr = *tr_;
    const int n = tr.size();
    const float L = tr.length();
    groove_.assign(n, Groove{});
    // The path that bends least: offsets from the centreline, relaxed on ever finer steps so that long corners
    // straighten as fast as short ones.
    std::vector<float> off;
    std::vector<Vec2> c, nn;
    std::vector<float> lim;
    float step = 0;
    for (float want : {32.0f, 16.0f, 8.0f, 4.0f}) {
        const int m = std::max(16, (int)std::lround(L / want));
        step = L / m;
        std::vector<float> o(m, 0.0f);
        c.resize(m); nn.resize(m); lim.resize(m);
        for (int i = 0; i < m; ++i) {
            const auto& a = tr.at(tr.indexAt(i * step));
            c[i] = a.p; nn[i] = a.n;
            lim[i] = std::max(0.5f, a.halfWidth - 1.35f);
            if (!off.empty()) {
                const float f = (float)i * off.size() / m;
                const int k = (int)f;
                o[i] = off[k % off.size()] + (off[(k + 1) % off.size()] - off[k % off.size()]) * (f - k);
            }
        }
        auto P = [&](int i) { i = (i % m + m) % m; return c[i] + nn[i] * o[i]; };
        for (int it = 0; it < 500; ++it)
            for (int i = 0; i < m; ++i) {
                const Vec2 r = P(i) * 6.0f - (P(i - 1) + P(i + 1)) * 4.0f + P(i - 2) + P(i + 2);
                o[i] = std::clamp(o[i] - 1.4f * rr::dot(r, nn[i]) / 6.0f, -lim[i], lim[i]);
            }
        off = o;
    }
    // how fast it can be driven: corner speed, then braking back from it and pulling away after it
    const int m = (int)off.size();
    auto P = [&](int i) { i = (i % m + m) % m; return c[i] + nn[i] * off[i]; };
    std::vector<float> k(m), v(m), top(m);
    for (int i = 0; i < m; ++i) {
        const Vec2 a = P(i + 2) - P(i), b = P(i) - P(i - 2);
        k[i] = (b.x * a.y - b.y * a.x) / std::max(rr::length(a) * rr::length(b) * 2.0f * step, 1e-3f);
    }
    for (int i = 0; i < m; ++i) {
        const float ks = (k[(i + m - 1) % m] + k[i] * 2 + k[(i + 1) % m]) * 0.25f;
        v[i] = std::min(90.0f, std::sqrt(32.0f / std::max(std::fabs(ks), 1e-4f)));
    }
    for (int i = 2 * m - 1; i >= 0; --i)
        v[i % m] = std::min(v[i % m], std::sqrt(v[(i + 1) % m] * v[(i + 1) % m] + 2 * 36.0f * step));
    top = v;
    for (int i = 0; i < 2 * m; ++i)
        v[(i + 1) % m] = std::min(v[(i + 1) % m], std::sqrt(v[i % m] * v[i % m] + 2 * 9.0f * step));
    std::vector<Groove> g(m);
    for (int i = 0; i < m; ++i) {
        const float acc = (v[(i + 1) % m] * v[(i + 1) % m] - v[(i + m - 1) % m] * v[(i + m - 1) % m]) / (4 * step);
        const float bend = std::clamp(std::fabs(k[i]) * 45.0f, 0.0f, 1.0f);
        g[i].lat = off[i];
        g[i].brake = smoothstepf(6.0f, 22.0f, -acc);
        g[i].rubber = std::clamp(0.42f + 0.35f * bend + 0.4f * g[i].brake + 0.2f * smoothstepf(3.0f, 8.0f, acc), 0.0f, 1.0f);
        // running wide: hard up against the outside with the power on, and cutting the inside of a tight bend
        const float room = lim[i] - std::fabs(off[i]);
        if (room < 0.4f && acc > 1.0f && off[i] * k[i] < 0) g[i].wide[off[i] > 0 ? 0 : 1] = 1.0f;
        if (room < 0.4f && std::fabs(k[i]) > 0.012f && off[i] * k[i] > 0) g[i].wide[off[i] > 0 ? 0 : 1] = 0.55f;
    }
    auto smooth = [&](auto get, int passes) {
        std::vector<float> a(m), b(m);
        for (int i = 0; i < m; ++i) a[i] = get(g[i]);
        for (int p = 0; p < passes; ++p) {
            for (int i = 0; i < m; ++i) b[i] = 0.25f * a[(i + m - 1) % m] + 0.5f * a[i] + 0.25f * a[(i + 1) % m];
            a.swap(b);
        }
        for (int i = 0; i < m; ++i) get(g[i]) = a[i];
    };
    smooth([](Groove& q) -> float& { return q.rubber; }, 12);
    smooth([](Groove& q) -> float& { return q.brake; }, 6);
    smooth([](Groove& q) -> float& { return q.wide[0]; }, 6);
    smooth([](Groove& q) -> float& { return q.wide[1]; }, 6);
    for (int i = 0; i < n; ++i) {
        const float f = tr.at(i).s / step;
        const Groove &a = g[(int)f % m], &b = g[((int)f + 1) % m];
        const float t = f - std::floor(f);
        auto mix = [&](float x, float y) { return x + (y - x) * t; };
        groove_[i] = {mix(a.lat, b.lat), mix(a.rubber, b.rubber), mix(a.brake, b.brake), {mix(a.wide[0], b.wide[0]), mix(a.wide[1], b.wide[1])}};
    }
}

void TrackScene::buildRoad(unsigned seed) {
    const rr::Track& tr = *tr_;
    const int n = tr.size();
    const float L = tr.length();

    auto P = [&](int i, float lat, float dz) {
        const auto& a = tr.at(i);
        return W(a.p + a.n * lat, edgeProfile(a.z, a.bank, a.halfWidth, lat) + dz);
    };
    auto roadNormal = [&](int i) {
        const auto& a = tr.at(i);
        Vector3 t = Vector3Normalize({a.t.x, a.grade, -a.t.y});
        Vector3 l = Vector3Normalize({a.n.x, std::tan(a.bank), -a.n.y});
        return Vector3Normalize(Vector3CrossProduct(t, l));
    };
    auto sAt = [&](int i) { return i >= n ? L : tr.at(i).s; };

    std::vector<char> kerb(n, 0);
    for (int i = 0; i < n; ++i) kerb[i] = tr.kerbAt(i);

    const std::vector<Vector3> kerbCols = style_.kerbs.size() > 1 ? style_.kerbs : std::vector<Vector3>{{0.95f, 0.08f, 0.06f}, {1.1f, 1.1f, 1.1f}};
    std::vector<gfx::MeshBuilder> kerbs(kerbCols.size());  // one a colour (the venue file's "style kerbs")
    gfx::MeshBuilder road, paint, walls, armco, apron, skirt, startLine;

    // tarmac: five stations across, so the surface can carry camber later
    {
        Strip st{&road};
        for (int i = 0; i <= n; ++i) {
            const auto& a = tr.at(i);
            Vector3 nn = roadNormal(i);
            std::vector<Vertex> ring;
            for (float f : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
                float lat = f * a.halfWidth;
                Vertex v = vert(P(i, lat, 0), nn, {-lat, sAt(i)});
                const Groove& g = groove_[tr.wrap(i)];  // for the shader (groundTarmac)
                const float at = std::clamp(0.5f - g.lat / 20.0f, 0.0f, 1.0f) * 255;
                v.c[0] = (unsigned char)at;
                v.c[3] = (unsigned char)((at - std::floor(at)) * 255 + 0.5f);  // (8 bits alone make it wobble by 8 cm)
                v.c[1] = (unsigned char)(g.rubber * 255);
                v.c[2] = (unsigned char)(g.brake * 255);
                ring.push_back(v);
            }
            st.ring(ring);
        }
    }
    // painted edge lines, and a skirt below the road edge that hides any gap to the terrain
    for (float side : {1.0f, -1.0f}) {
        Strip line{&paint}, sk{&skirt};
        for (int i = 0; i <= n; ++i) {
            const auto& a = tr.at(i);
            Vector3 nn = roadNormal(i);
            float s = sAt(i);
            float in = side * (a.halfWidth - 0.45f), out = side * (a.halfWidth - 0.2f);
            std::vector<Vertex> r = {vert(P(i, in, 0.004f), nn, {in, s}), vert(P(i, out, 0.004f), nn, {out, s})};
            if (side < 0) std::swap(r[0], r[1]);
            line.ring(r);
            float e = side * a.halfWidth, e2 = side * (a.halfWidth + 0.5f);
            Vector3 up = {0, 1, 0};
            std::vector<Vertex> k2 = {vert(P(i, e, 0.0f), up, {0, -5}, 0), vert(P(i, e2, -0.35f), up, {0.5f, -5}, 0)};
            for (Vertex& v : k2) v.t = {1, 0, 0, 1};
            if (side < 0) std::swap(k2[0], k2[1]);  // keep the front face up
            sk.ring(k2);
        }
    }
    // kerbs: blocks of their colours in turn, a low ramp off the tarmac edge
    for (int i = 0; i < n; ++i) {
        if (!kerb[i]) continue;
        gfx::MeshBuilder& mb = kerbs[(size_t)std::floor(tr.at(i).s / 2.5f) % kerbs.size()];
        float sa = sAt(i), sb = sAt(i + 1);
        for (float side : {1.0f, -1.0f}) {
            const float st[4] = {0.0f, 0.25f, 1.0f, 1.25f};
            const float dz[4] = {0.0f, 0.05f, 0.05f, -0.06f};
            for (int j = 0; j < 3; ++j) {
                float la0 = side * (tr.at(i).halfWidth + st[j]), la1 = side * (tr.at(i).halfWidth + st[j + 1]);
                float lb0 = side * (tr.at(i + 1).halfWidth + st[j]), lb1 = side * (tr.at(i + 1).halfWidth + st[j + 1]);
                // P() applies the drainage fall beyond the edge: add it back so the kerb follows the bank plane
                Vector3 a0 = P(i, la0, dz[j] + st[j] * 0.025f), a1 = P(i, la1, dz[j + 1] + st[j + 1] * 0.025f);
                Vector3 b0 = P(i + 1, lb0, dz[j] + st[j] * 0.025f), b1 = P(i + 1, lb1, dz[j + 1] + st[j + 1] * 0.025f);
                // for the shader: how far out (g), and how much the cars run over it here (b)
                const int sd = side > 0 ? 0 : 1;
                const unsigned char o0 = (unsigned char)(st[j] / 1.25f * 255), o1 = (unsigned char)(st[j + 1] / 1.25f * 255);
                auto driven = [&](int at) {  // the line hugs this edge, or runs over it
                    const Groove& g = groove_[tr.wrap(at)];
                    const float gap = tr.at(at).halfWidth - side * g.lat;
                    return (unsigned char)(255 * std::clamp(std::max(g.wide[sd], 0.85f * (1 - smoothstepf(1.4f, 2.6f, gap))), 0.0f, 1.0f));
                };
                const unsigned char ra = driven(i), rb = driven(i + 1);
                mb.reserve(4);
                const Vector3 kn = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(side > 0 ? b0 : a1, a0), Vector3Subtract(b1, a0)));
                const int va0 = mb.add(vert(a0, kn, {la0, sa}, 255, o0, ra)), va1 = mb.add(vert(a1, kn, {la1, sa}, 255, o1, ra));
                const int vb0 = mb.add(vert(b0, kn, {lb0, sb}, 255, o0, rb)), vb1 = mb.add(vert(b1, kn, {lb1, sb}, 255, o1, rb));
                if (side > 0) mb.tri(va0, vb0, vb1), mb.tri(va0, vb1, va1);
                else mb.tri(va0, va1, vb1), mb.tri(va0, vb1, vb0);
            }
        }
    }
    // Barriers, set back by the runoff (further round the pit area): concrete walls (a
    // Jersey profile) along the pit straight, armco on posts everywhere else.
    {
        // (out from the barrier line, up), from the track side over the top
        const std::vector<std::array<float, 2>> jersey = {{0.0f, -0.15f}, {0.06f, 0.28f}, {0.16f, 0.95f}, {0.42f, 0.95f}, {0.52f, 0.28f}, {0.58f, -0.15f}};
        const std::vector<std::array<float, 2>> wbeam = {{0.0f, 0.45f}, {0.05f, 0.53f}, {0.01f, 0.61f}, {0.05f, 0.69f}, {0.0f, 0.77f}};
        auto concreteAt = [&](float s) {
            return tr.hasPit() && (tr.inPitArea(s) || tr.inPitArea(s + 60.0f) || tr.inPitArea(s - 60.0f));
        };
        for (float side : {1.0f, -1.0f}) {
            Strip wall{&walls}, rail{&armco};
            int sd = side > 0 ? 1 : -1;
            float prevOff = -1, nextPost = 0;
            for (int i = 0; i <= n; ++i) {
                const auto& a = tr.at(i);
                const float s = sAt(i);
                float off = tr.barrierOffset(s, sd, a.halfWidth);
                const bool concrete = concreteAt(s) || featureAt("concrete", s, sd) != nullptr;
                if (sd == tr.pit().side && garagesAt(s) && garagesAt(sAt(std::max(i - 1, 0)))) {
                    wall.cut();
                    rail.cut();
                    prevOff = -1;
                    continue;
                }
                if (concrete && prevOff >= 0 && std::fabs(off - prevOff) > 0.5f) {
                    // the barrier steps sideways (pit area): close the end and start a new run
                    wall.cut();
                    float lo = std::min(off, prevOff), hi = std::max(off, prevOff) + 0.58f;
                    float base = edgeProfile(a.z, a.bank, a.halfWidth, side * lo);
                    Vec2 p0 = a.p + a.n * (side * lo), p1 = a.p + a.n * (side * hi);
                    Vector3 q0 = W(p0, base - 0.15f), q1 = W(p1, base - 0.15f), q2 = W(p1, base + 0.95f), q3 = W(p0, base + 0.95f);
                    float facing = off > prevOff ? -1.0f : 1.0f;  // face the side the run continues from
                    if (facing * side > 0) quad(walls, q0, q1, q2, q3, {0, 0}, {hi - lo, 0}, {hi - lo, 1}, {0, 1});
                    else quad(walls, q1, q0, q3, q2, {0, 0}, {hi - lo, 0}, {hi - lo, 1}, {0, 1});
                }
                prevOff = off;
                const auto& prof = concrete ? jersey : wbeam;
                (concrete ? rail : wall).cut();
                float base = edgeProfile(a.z, a.bank, a.halfWidth, side * off);
                Vector3 lw = {a.n.x * side, 0, -a.n.y * side};
                std::vector<Vertex> ring;
                float u = 0;
                const int m = (int)prof.size();
                for (int j = 0; j < m; ++j) {
                    // profile normal from its neighbours
                    int j0 = std::max(j - 1, 0), j1 = std::min(j + 1, m - 1);
                    float dx = prof[j1][0] - prof[j0][0], dy = prof[j1][1] - prof[j0][1];
                    Vector3 nn = Vector3Normalize(Vector3Add(Vector3Scale(lw, -dy), Vector3{0, dx, 0}));
                    if (j > 0) u += std::hypot(prof[j][0] - prof[j - 1][0], prof[j][1] - prof[j - 1][1]);
                    Vec2 q = a.p + a.n * (side * (off + prof[j][0]));
                    ring.push_back(vert(W(q, base + prof[j][1]), nn, {u, s}));
                }
                if (side < 0) std::reverse(ring.begin(), ring.end());
                (concrete ? wall : rail).ring(ring);
                // armco posts every 4 m, just behind the rail
                if (!concrete && s >= nextPost) {
                    nextPost = s + 4.0f;
                    Vec2 c = a.p + a.n * (side * (off + 0.14f));
                    Vector3 ax = {a.t.x * 0.05f, 0, -a.t.y * 0.05f}, az = Vector3Scale(lw, 0.06f);
                    box(armco, W(c, base - 0.2f), ax, az, 1.0f);
                }
            }
        }
    }
    // pit area: apron out to the pit barrier, the pit wall along the lane
    if (tr.hasPit()) {
        const float side = (float)tr.pit().side;
        Strip ap{&apron};
        for (int i = 0; i <= n; ++i) {
            const auto& a = tr.at(i);
            if (!tr.inPitArea(sAt(i))) { ap.cut(); continue; }
            // joined to the tarmac edge, widening smoothly from the track at the pit entry to the
            // full lane, and narrowing back onto the track at the exit
            const float L = tr.length(), s = sAt(i);
            auto fwd = [&](float a0, float b0) { float d = std::fmod(b0 - a0 + 2 * L, L); return d; };
            const RRPitInfo& pi = tr.pit();
            float grow = std::min(fwd(pi.entry_s, s) / std::max(1.0f, fwd(pi.entry_s, pi.lane_start_s)),
                                  fwd(s, pi.exit_s) / std::max(1.0f, fwd(pi.lane_end_s, pi.exit_s)));
            grow = smoothstepf(0.0f, 1.0f, std::min(grow, 1.0f));
            float in = side * a.halfWidth, out = side * (a.halfWidth + 0.6f + (rr::Track::kPitBarrier - 0.6f) * grow);
            std::vector<Vertex> r = {vert(P(i, in, 0.0f), {0, 1, 0}, {in, sAt(i)}), vert(P(i, out, 0.0f), {0, 1, 0}, {out, sAt(i)})};
            if (side < 0) std::swap(r[0], r[1]);
            ap.ring(r);
        }
        Strip pw{&walls};
        for (float face : {1.0f, -1.0f}) {
            for (int i = 0; i <= n; ++i) {
                const auto& a = tr.at(i);
                if (!tr.inPitLane(sAt(i))) { pw.cut(); continue; }
                float lat = side * (a.halfWidth + (face > 0 ? rr::Track::kDividerIn : rr::Track::kDividerOut));
                float base = edgeProfile(a.z, a.bank, a.halfWidth, lat);
                Vector3 nn = {-a.n.x * side * face, 0, a.n.y * side * face};
                std::vector<Vertex> r = {vert(W(a.p + a.n * lat, base - 0.1f), nn, {sAt(i), 0}),
                                         vert(W(a.p + a.n * lat, base + 1.1f), nn, {sAt(i), 1.2f})};
                if (face * side < 0) std::swap(r[0], r[1]);
                pw.ring(r);
            }
            pw.cut();
            // the top
        }
        for (int i = 0; i < n; ++i) {
            if (!tr.inPitLane(sAt(i)) || !tr.inPitLane(sAt(i + 1))) continue;
            const auto& a = tr.at(i);
            const auto& b = tr.at(i + 1);
            float ia = side * (a.halfWidth + rr::Track::kDividerIn), oa = side * (a.halfWidth + rr::Track::kDividerOut);
            float ib = side * (b.halfWidth + rr::Track::kDividerIn), ob = side * (b.halfWidth + rr::Track::kDividerOut);
            float ha = edgeProfile(a.z, a.bank, a.halfWidth, ia) + 1.1f, hb = edgeProfile(b.z, b.bank, b.halfWidth, ib) + 1.1f;
            Vector3 a0 = W(a.p + a.n * ia, ha), a1 = W(a.p + a.n * oa, ha), b0 = W(b.p + b.n * ib, hb), b1 = W(b.p + b.n * ob, hb);
            if (side > 0) quad(walls, a0, b0, b1, a1, {0, sAt(i)}, {0, sAt(i + 1)}, {0.6f, sAt(i + 1)}, {0.6f, sAt(i)});
            else quad(walls, a0, a1, b1, b0, {0, sAt(i)}, {0.6f, sAt(i)}, {0.6f, sAt(i + 1)}, {0, sAt(i + 1)});
        }
        // pit lane speed-limit lines and the fast-lane line
        for (float s : {tr.pit().lane_start_s, tr.pit().lane_end_s}) {
            int i = tr.indexAt(s);
            const auto& a = tr.at(i);
            float lo = a.halfWidth + rr::Track::kDividerOut, hi = a.halfWidth + rr::Track::kPitBarrier;
            auto Q = [&](float along, float lat) {
                Vec2 q = a.p + a.t * along + a.n * (side * lat);
                return W(q, edgeProfile(a.z, a.bank, a.halfWidth, side * lat) + 0.006f);
            };
            if (side > 0) quad(paint, Q(-0.3f, lo), Q(0.3f, lo), Q(0.3f, hi), Q(-0.3f, hi), {0, 0}, {0, 0}, {0, 0}, {0, 0});
            else quad(paint, Q(-0.3f, lo), Q(-0.3f, hi), Q(0.3f, hi), Q(0.3f, lo), {0, 0}, {0, 0}, {0, 0}, {0, 0});
        }
    }
    // paved run-off: the track file's "surface tarmac|runoff" strips beyond the kerb, out to the barrier
    for (const auto& z : tr.surfaceZones()) {
        if (z.type != RR_SURF_TARMAC && z.type != RR_SURF_RUNOFF) continue;
        for (int sd : {1, -1}) {
            if (z.side != 0 && z.side != sd) continue;
            Strip st{&apron};
            for (int i = 0; i <= n; ++i) {
                const auto& a = tr.at(i);
                const float s = sAt(i);
                if (!tr.inSpan(s, z.s0, z.s1)) { st.cut(); continue; }
                // beyond the kerbs where there are any, else right up to the tarmac edge
                const float lo = a.halfWidth + std::max(z.from, tr.kerbAt(i) ? 1.25f : 0.3f);
                const float hi = std::min(a.halfWidth + z.to, tr.barrierOffset(s, sd, a.halfWidth) - 0.3f);
                if (hi <= lo + 0.3f) { st.cut(); continue; }
                const float in = sd * lo, out = sd * hi;
                std::vector<Vertex> r = {vert(P(i, in, 0.03f), {0, 1, 0}, {in, s}), vert(P(i, out, 0.03f), {0, 1, 0}, {out, s})};
                if (sd < 0) std::swap(r[0], r[1]);
                st.ring(r);
            }
        }
    }
    // start / finish line
    {
        const auto& a = tr.at(0);
        auto Q = [&](float along, float lat) { return W(a.p + a.t * along + a.n * lat, edgeProfile(a.z, a.bank, a.halfWidth, lat) + 0.006f); };
        for (int k = 0; k < 2; ++k)
            for (int j = 0; j < (int)(a.halfWidth * 2 / 0.5f); ++j) {
                if ((j + k) % 2) continue;
                float l0 = -a.halfWidth + j * 0.5f, l1 = l0 + 0.5f, f0 = -0.5f + k * 0.5f, f1 = f0 + 0.5f;
                quad(startLine, Q(f0, l0), Q(f1, l0), Q(f1, l1), Q(f0, l1), {0, 0}, {0, 0}, {0, 0}, {0, 0});
            }
        // white bars either side of the chequers
        for (float f0 : {-0.8f, 0.5f})
            quad(paint, Q(f0, -a.halfWidth), Q(f0 + 0.3f, -a.halfWidth), Q(f0 + 0.3f, a.halfWidth), Q(f0, a.halfWidth),
                 {0, 0}, {0, 0}, {0, 0}, {0, 0});
    }

    auto part = [&](gfx::MeshBuilder& mb, gfx::Material mat, bool shadows) {
        Part p;
        p.kind = kind_;
        p.meshes = mb.build();
        p.mat = mat;
        p.shadows = shadows;
        if (!p.meshes.empty()) parts_.push_back(std::move(p));
    };
    gfx::Material mRoad = groundMaterial(2, tarmac_, 1.9f, {0.106f, 0.101f, 0.095f});
    mRoad.depthBias = 1.0f;
    mRoad.normalStrength = 0.35f;
    kind_ = gfx::Lab::ROAD;
    part(road, mRoad, true);
    kind_ = gfx::Lab::PAINT;

    gfx::Material mPaint = groundMaterial(4, tarmac_, 2.5f, {0.56f, 0.56f, 0.545f});
    mPaint.depthBias = 3.0f;
    part(paint, mPaint, false);

    gfx::Material mStart = mPaint;
    mStart.tint = {0.05f, 0.05f, 0.05f};
    part(startLine, mStart, false);

    gfx::Material mKerb;
    mKerb.layer[0] = &concrete_;
    mKerb.scale[0] = 2.0f;
    mKerb.normalStrength = 0.3f;
    mKerb.depthBias = 2.0f;
    mKerb.roughness = 0.6f;
    mKerb.grime = 1.0f;  // worn: dust, rubber and grit
    kind_ = gfx::Lab::KERBS;
    for (size_t k = 0; k < kerbs.size(); ++k) {
        mKerb.tint = kerbCols[k];
        part(kerbs[k], mKerb, true);
    }

    gfx::Material mWall;
    mWall.layer[0] = &concrete_;
    mWall.scale[0] = 3.0f;
    mWall.tint = {0.9f, 0.9f, 0.88f};
    kind_ = gfx::Lab::BARRIERS;
    part(walls, mWall, true);

    gfx::Material mArmco;
    mArmco.layer[0] = &metal_;
    mArmco.scale[0] = 2.0f;
    mArmco.tint = {0.75f, 0.77f, 0.8f};
    mArmco.roughness = 0.7f;
    mArmco.doubleSided = true;
    part(armco, mArmco, true);

    gfx::Material mApron = groundMaterial(3, tarmac_, 2.9f, {0.142f, 0.133f, 0.120f});  // paler, older
    mApron.depthBias = 1.0f;
    mApron.normalStrength = 0.6f;
    kind_ = gfx::Lab::ROAD;
    part(apron, mApron, true);

    part(skirt, landMat_, false);
    (void)seed;
}

void TrackScene::buildTerrain(unsigned seed) {
    const rr::Track& tr = *tr_;
    const int n = tr.size();
    const int sd = (int)seed;

    // Coarse knots of the track for the natural ground's base height.
    struct Knot { Vec2 p; float z; };
    std::vector<Knot> knots;
    for (int i = 0; i < n; i += 10) knots.push_back({tr.at(i).p, tr.at(i).z});
    auto baseAndDist = [&](Vec2 p, float* dmin) {
        float sw = 0, sh = 0, best = 1e30f;
        for (const Knot& k : knots) {
            Vec2 d = k.p - p;
            float d2 = rr::dot(d, d);
            best = std::min(best, d2);
            float w = 1.0f / ((d2 + 1600.0f) * (d2 + 1600.0f));
            sw += w;
            sh += w * k.z;
        }
        *dmin = std::sqrt(best);
        return sh / sw;
    };
    // The land away from the track: rolling moorland rising to hills in the distance.
    auto natural = [&](Vec2 p, float base, float d) {
        float hills = (fbm(p.x / 700.0f, p.y / 700.0f, 5, sd + 3) - 0.42f) * 120.0f * smoothstepf(30.0f, 320.0f, d);
        float swell = (fbm(p.x / 160.0f, p.y / 160.0f, 3, sd + 7) - 0.5f) * 14.0f * smoothstepf(20.0f, 120.0f, d);
        float far = ridged(p.x / 2600.0f, p.y / 2600.0f, sd + 9) * 300.0f * smoothstepf(900.0f, 3600.0f, d);
        return base + hills + swell + far;
    };

    // --- far grid: 25 m, out to ~7 km from the middle of the track
    Grid& F = farGrid_;
    F.step = 25.0f;
    const float farHalf = std::max(7000.0f, extent_ * 2.5f);
    F.nx = F.nz = (int)(2 * farHalf / F.step) + 1;
    F.x0 = centre_.x - farHalf;
    F.z0 = centre_.z - farHalf;
    F.h.assign((size_t)F.nx * F.nz, 0.0f);
    parallelFor(F.nz, [&](int iz) {
        for (int ix = 0; ix < F.nx; ++ix) {
            Vec2 p{F.x0 + ix * F.step, -(F.z0 + iz * F.step)};
            float d;
            float b = baseAndDist(p, &d);
            F.h[(size_t)iz * F.nx + ix] = natural(p, b, d);
        }
    });

    // --- near grid: 2 m around the track
    Grid& G = nearGrid_;
    G.step = 2.0f;
    float minX = 1e30f, minZ = 1e30f, maxX = -1e30f, maxZ = -1e30f;
    for (int i = 0; i < n; ++i) {
        Vector3 w = W(tr.at(i).p, 0);
        minX = std::min(minX, w.x); maxX = std::max(maxX, w.x);
        minZ = std::min(minZ, w.z); maxZ = std::max(maxZ, w.z);
    }
    const float margin = 320.0f;
    G.x0 = std::floor((minX - margin) / F.step) * F.step;
    G.z0 = std::floor((minZ - margin) / F.step) * F.step;
    G.nx = (int)((maxX + margin - G.x0) / G.step) + 1;
    G.nz = (int)((maxZ + margin - G.z0) / G.step) + 1;
    G.h.assign((size_t)G.nx * G.nz, 0.0f);
    std::vector<unsigned char> wDirt(G.h.size(), 0), wGravel(G.h.size(), 0), wWide(G.h.size(), 0), cover(G.h.size(), 0);
    std::vector<Vector2> where(G.h.size(), Vector2{300, 300});  // metres beyond the tarmac's edge, and beyond the barrier
    // a natural field without the near-track blend, from the far grid's
    Grid natF = F;
    parallelFor(G.nz, [&](int iz) {
        for (int ix = 0; ix < G.nx; ++ix) {
            float x = G.x0 + ix * G.step, z = G.z0 + iz * G.step;
            Vec2 p{x, -z};
            float nat = natF.at(x, z);
            float d;
            int i = nearest(p, 360.0f, &d);
            float h = nat + (fbm(x / 23.0f, z / 23.0f, 3, sd + 21) - 0.5f) * 1.6f * smoothstepf(30.0f, 120.0f, d);
            float dirt = smoothstepf(0.62f, 0.78f, fbm(x / 60.0f, z / 60.0f, 4, sd + 5)) * 0.42f;
            float forest = plantation(p);
            float gravel = -4;  // metres inside the edge of a gravel bed
            if (i >= 0) {
                rr::TrackLoc loc = tr.locate(p, i, 4);
                const auto& a = tr.at(loc.idx);
                const auto& b = tr.at(loc.idx + 1);
                float f = std::clamp((loc.s - a.s) / tr.spacing(), 0.0f, 1.0f);
                float z0 = a.z + (b.z - a.z) * f, bank = a.bank + (b.bank - a.bank) * f;
                float lat = loc.lateral, al = std::fabs(lat);
                int side = lat > 0 ? 1 : -1;
                float barrier = tr.barrierOffset(loc.s, side, loc.halfWidth);
                float edge = edgeProfile(z0, bank, loc.halfWidth, lat);
                float flat = flatUntil(loc.s, side, loc.halfWidth);
                // a "bank" line of the track file raises the land beside the track (a cutting's wall)
                if (const rr::Track::Feature* bk = featureAt("bank", loc.s, side))
                    h += (bk->args.empty() ? 8.0f : bk->args[0]) * smoothstepf(flat + 2.0f, flat + 26.0f, al);
                // embankments and cuttings no steeper than about 1 in 2.5
                float band = 25.0f + 2.5f * std::fabs(h - edge);
                float w = smoothstepf(flat + 1.5f, flat + 1.5f + band, al);
                h = edge + (h - edge) * w;
                bool paved = al < loc.halfWidth + 1.3f || (tr.hasPit() && tr.inPitArea(loc.s) && side == tr.pit().side &&
                                                           al < loc.halfWidth + rr::Track::kPitBarrier + 0.5f);
                if (garagesAt(loc.s) && side == tr.pit().side && al < flat) paved = true;  // under the paddock slab
                if (paved) h -= 0.06f;
                const float out = al - loc.halfWidth;
                where[(size_t)iz * G.nx + ix] = {std::min(out, 300.0f), std::min(al - barrier, 300.0f)};
                const float gs = tr.gravelSide(loc.idx) + (tr.gravelSide(loc.idx + 1) - tr.gravelSide(loc.idx)) * f;
                if (gs * lat > 0) gravel = std::min({out - 2.0f, barrier - 1.1f - al, (std::fabs(gs) - 0.5f) * 24.0f});
                // strips the track file names ("surface gravel left 100 200"), as distances to their borders
                for (const auto& zn : tr.surfaceZones()) {
                    if (zn.side != 0 && zn.side != side) continue;
                    const float len = std::fmod(zn.s1 - zn.s0 + 2 * tr.length(), tr.length());
                    float q = std::fmod(loc.s - zn.s0 + 1.5f * tr.length() - 0.5f * len, tr.length()) - 0.5f * tr.length();
                    const float in = std::min({out - zn.from, zn.to - out, barrier - 0.6f - al, 0.5f * len - std::fabs(q)});
                    gravel = zn.type == RR_SURF_GRAVEL ? std::max(gravel, in) : std::min(gravel, -in);
                }
                wWide[(size_t)iz * G.nx + ix] = (unsigned char)(groove_[loc.idx].wide[side > 0 ? 0 : 1] * 255);
                const int zs = tr.zoneSurface(loc.s, lat, loc.halfWidth);
                dirt *= smoothstepf(barrier, barrier + 8.0f, al);  // none on the verge
                if (zs == RR_SURF_DIRT) dirt = 0.95f;
                // the track file's "forest" and "clearing" lines push the woodland up or away
                const float fb = forestBias(loc.s, side);
                if (fb >= 0) forest = fb <= 0 ? 0.0f : std::max(forest, fb * (0.6f + 0.4f * fbm(x / 41.0f, z / 41.0f, 3, (int)seed_ + 52)));
                float back = -1, park = 0;  // (a park's trees stand further back, on mown grass)
                forestStyle(loc.s, side, &back, &park);
                if (back < 0) back = fb > 0 ? 3.5f : 10.0f;
                forest *= smoothstepf(barrier + back, barrier + back + 5.0f, al) * (1.0f - 0.75f * park);
                if (tr.hasPit() && tr.inPitArea(loc.s)) forest *= smoothstepf(88.0f, 96.0f, al);  // as the trees
            }
            dirt = std::max(dirt, forest * 0.9f);  // needles and bare earth under the trees
            cover[(size_t)iz * G.nx + ix] = (unsigned char)(forest * 255);
            size_t k = (size_t)iz * G.nx + ix;
            G.h[k] = h;
            wDirt[k] = (unsigned char)(std::clamp(dirt, 0.0f, 1.0f) * 255);
            wGravel[k] = (unsigned char)(std::clamp(0.5f + gravel / 8.0f, 0.0f, 1.0f) * 255 + 0.5f);
        }
    });
    // Where two stretches of the track, or a corner's two sides, meet, the blend above leaves a step in the land:
    // smooth the ground there, away from the track (nothing within a few metres of a barrier moves).
    for (int pass = 0; pass < 24; ++pass) {
        std::vector<float> prev = G.h;
        parallelFor(G.nz - 2, [&](int row) {
            const int iz = row + 1;
            for (int ix = 1; ix < G.nx - 1; ++ix) {
                const size_t k = (size_t)iz * G.nx + ix;
                const float w = smoothstepf(4.0f, 14.0f, std::min(where[k].x - 6.0f, where[k].y));
                if (w <= 0) continue;
                const float mean = 0.25f * (prev[k - 1] + prev[k + 1] + prev[k - G.nx] + prev[k + G.nx]);
                G.h[k] = prev[k] + (mean - prev[k]) * w * 0.9f;
            }
        });
    }
    // Baked sky occlusion: how much of the sky each point sees past the hills around it
    // (horizon angles in 12 directions), and darker ground under the plantations.
    std::vector<unsigned char> aoNear(G.h.size(), 255);
    {
        const int dirs = 12;
        const float dist[] = {4, 8, 14, 24, 40, 64, 100, 160};
        parallelFor(G.nz, [&](int iz) {
            for (int ix = 0; ix < G.nx; ++ix) {
                float x = G.x0 + ix * G.step, z = G.z0 + iz * G.step;
                size_t k = (size_t)iz * G.nx + ix;
                float h0 = G.h[k], vis = 0;
                for (int d = 0; d < dirs; ++d) {
                    float a = d * 2 * PI / dirs, ca = std::cos(a), sa = std::sin(a), tmax = 0;
                    for (float r : dist) {
                        float px = x + ca * r, pz = z + sa * r;
                        float hh = G.inside(px, pz) ? G.at(px, pz) : F.at(px, pz);
                        tmax = std::max(tmax, (hh - h0) / r);
                    }
                    vis += 1.0f / (1.0f + tmax * tmax);  // cos^2 of the horizon angle
                }
                vis /= dirs;
                vis *= 1.0f - 0.45f * cover[k] / 255.0f;
                aoNear[k] = (unsigned char)(std::clamp(vis, 0.0f, 1.0f) * 255);
            }
        });
    }

    // the far grid hides under the near one
    for (int iz = 0; iz < F.nz; ++iz)
        for (int ix = 0; ix < F.nx; ++ix) {
            float x = F.x0 + ix * F.step, z = F.z0 + iz * F.step;
            if (!G.inside(x, z)) continue;
            bool border = x < G.x0 + F.step || z < G.z0 + F.step || x > G.x0 + (G.nx - 1) * G.step - F.step ||
                          z > G.z0 + (G.nz - 1) * G.step - F.step;
            F.h[(size_t)iz * F.nx + ix] = G.at(x, z) - (border ? 0.0f : 3.0f);
        }

    // Both grids are drawn with as few triangles as look the same: right triangles that halve (RTIN), as long as
    // leaving a vertex out would show. off(k, a, b): how wrong it is (1: just too much) to have the middle of vertices a and b
    // in the place of vertex k. The result holds for each vertex the most of that for itself and all that is only there when
    // it is, so that neighbours always agree and no cracks open. `chunk` > 0: every
    // vertex on the chunks' borders stays. whole: blocks that stay as they are, an even grid.
    const int kBlock = 16;  // cells: the largest triangles' sides
    auto errorsOf = [&](const Grid& g, int chunk, const std::vector<char>* whole, auto off) {
        const int nx = g.nx, nz = g.nz, bx = (nx - 1) / kBlock * kBlock, bz = (nz - 1) / kBlock * kBlock;
        std::vector<float> err(g.h.size(), 0.0f);
        for (int iz = 0; iz < nz; ++iz)
            for (int ix = 0; ix < nx; ++ix)
                // (beyond bx, bz: a strip narrower than a block, an even grid)
                if ((bx < nx - 1 && ix == bx) || (bz < nz - 1 && iz == bz) || (chunk && (ix % chunk == 0 || iz % chunk == 0 || ix == nx - 1 || iz == nz - 1)))
                    err[(size_t)iz * nx + ix] = 1e9f;
        if (whole)
            for (int bz0 = 0; bz0 < bz; bz0 += kBlock)
                for (int bx0 = 0; bx0 < bx; bx0 += kBlock)
                    if ((*whole)[(size_t)(bz0 / kBlock) * (nx / kBlock + 1) + bx0 / kBlock])
                        for (int iz = bz0; iz <= bz0 + kBlock; ++iz) std::fill_n(err.begin() + ((size_t)iz * nx + bx0), kBlock + 1, 1e9f);
        for (int q = 1; 2 * q <= kBlock; q *= 2) {
            for (int iz = 0; iz <= bz; iz += q)     // middles of sides 2q long
                for (int ix = 0; ix <= bx; ix += q) {
                    const bool ox = (ix / q) & 1, oz = (iz / q) & 1;
                    if (ox == oz) continue;
                    const int k = iz * nx + ix, d = ox ? q : q * nx;
                    float e = std::max(err[k], off(k, k - d, k + d));
                    if (const int h = q / 2)
                        for (int sx : {-h, h})
                            for (int sz : {-h, h})
                                if (ix + sx >= 0 && ix + sx <= bx && iz + sz >= 0 && iz + sz <= bz) e = std::max(e, err[k + sz * nx + sx]);
                    err[k] = e;
                }
            for (int iz = q; iz < bz; iz += 2 * q)  // middles of squares 2q wide
                for (int ix = q; ix < bx; ix += 2 * q) {
                    const int k = iz * nx + ix, d = q * nx;
                    err[k] = std::max({err[k], off(k, k - d - q, k + d + q), off(k, k - d + q, k + d - q), err[k - q], err[k + q], err[k - d], err[k + d]});
                }
        }
        return err;
    };
    // Chunks of chunk x chunk cells, each its own mesh; stride > 1 keeps every stride-th
    // vertex (a coarser level of detail), err (see above) those that count. Skirts hang 3 m down from the chunk edges to
    // hide the cracks where chunks of different detail meet. under: vertices out of sight, no triangles between them.
    auto emitGrid = [&](const Grid& g, int chunk, const std::vector<unsigned char>* dirtW,
                        const std::vector<unsigned char>* gravelW, const std::vector<unsigned char>* aoW,
                        int stride, bool skirts, const std::vector<float>* err = nullptr, const std::vector<char>* whole = nullptr,
                        const std::vector<char>* under = nullptr) {
        const int nx = g.nx, bx = (g.nx - 1) / kBlock * kBlock, bz = (g.nz - 1) / kBlock * kBlock;
        gfx::MeshBuilder mb;
        std::vector<int> idx(g.h.size(), -1), used;
        auto make = [&](int k) {
            const int ix = k % nx, iz = k / nx;
            auto H = [&](int xx, int zz) {
                xx = std::clamp(xx, 0, g.nx - 1);
                zz = std::clamp(zz, 0, g.nz - 1);
                return g.h[(size_t)zz * g.nx + xx];
            };
            Vector3 nn = Vector3Normalize({H(ix - stride, iz) - H(ix + stride, iz), 2 * g.step * stride,
                                           H(ix, iz - stride) - H(ix, iz + stride)});
            float dirt = dirtW ? (*dirtW)[k] / 255.0f : 0.0f;
            dirt = std::max(dirt, smoothstepf(0.93f, 0.80f, nn.y));  // steep ground is bare
            // what groundLand reads: how far from the track, wear, earth, distance into gravel
            Vertex v = vert({g.x0 + ix * g.step, g.h[k], g.z0 + iz * g.step}, nn, gravelW ? where[k] : Vector2{300, 300}, gravelW ? wWide[k] : 0,
                            (unsigned char)(dirt * 255), gravelW ? (*gravelW)[k] : 0);
            v.t = {nn.y, -nn.x, 0, 1};  // the ground's textures lie along world x and z
            if (aoW) v.c[3] = (*aoW)[k];
            return v;
        };
        auto vertex = [&](int k) {
            if (idx[k] < 0) idx[k] = mb.add(make(k)), used.push_back(k);
            return idx[k];
        };
        auto tri = [&](int a, int b, int c) {
            if (under && (*under)[a] && (*under)[b] && (*under)[c]) return;
            const int i = vertex(a), j = vertex(b);
            mb.tri(i, j, vertex(c));
        };
        // a triangle with its right angle at c
        auto split = [&](auto& self, int a, int b, int c) -> void {
            const int sx = a % nx + b % nx, sz = a / nx + b / nx, m = sz / 2 * nx + sx / 2;
            // (half a cell has no vertex in the middle of its long side)
            if (!(sx & 1) && !(sz & 1) && (*err)[m] > 1.0f) self(self, c, a, m), self(self, b, c, m);
            else tri(a, b, c);
        };
        for (int cz = 0; cz < g.nz - 1; cz += chunk)
            for (int cx = 0; cx < g.nx - 1; cx += chunk) {
                int ex = std::min(cx + chunk, g.nx - 1), ez = std::min(cz + chunk, g.nz - 1);
                mb.reserve(65535);  // one chunk per mesh, so whole meshes cull together later
                std::vector<int> xs, zs;
                for (int v = cx; v < ex; v += stride) xs.push_back(v);
                xs.push_back(ex);
                for (int v = cz; v < ez; v += stride) zs.push_back(v);
                zs.push_back(ez);
                auto cell = [&](int ix, int iz, int jx, int jz) {
                    const int v00 = iz * nx + ix, v10 = iz * nx + jx, v01 = jz * nx + ix, v11 = jz * nx + jx;
                    tri(v00, v01, v11);
                    tri(v00, v11, v10);
                };
                if (err) {
                    for (int iz = cz; iz < ez; iz += kBlock)
                        for (int ix = cx; ix < ex; ix += kBlock) {
                            if (ix < bx && iz < bz && !(whole && (*whole)[(size_t)(iz / kBlock) * (nx / kBlock + 1) + ix / kBlock])) {
                                const int v00 = iz * nx + ix, v11 = v00 + kBlock * nx + kBlock;
                                split(split, v11, v00, v00 + kBlock * nx);
                                split(split, v00, v11, v00 + kBlock);
                                continue;
                            }
                            for (int jz = iz; jz < std::min(iz + kBlock, ez); ++jz)
                                for (int jx = ix; jx < std::min(ix + kBlock, ex); ++jx) cell(jx, jz, jx + 1, jz + 1);
                        }
                } else {
                    for (size_t j = 0; j + 1 < zs.size(); ++j)
                        for (size_t i = 0; i + 1 < xs.size(); ++i) cell(xs[i], zs[j], xs[i + 1], zs[j + 1]);
                }
                if (skirts) {
                    if (err && stride > 1) {  // (a thinned edge: the skirt hangs from the very corners it has left, or there are slits)
                        xs.clear(), zs.clear();
                        for (int v = cx; v <= ex; ++v) xs.push_back(v);
                        for (int v = cz; v <= ez; ++v) zs.push_back(v);
                    }
                    auto edge = [&](const std::vector<int>& along, int fixed, bool alongX) {
                        int prevTop = -1, prevBot = -1;
                        for (int q : along) {
                            const int k = alongX ? fixed * nx + q : q * nx + fixed;
                            if (err && idx[k] < 0) continue;
                            Vertex low = make(k);
                            low.p.y -= 3.0f;
                            int top = vertex(k), bot = mb.add(low);
                            if (prevTop >= 0) {  // both windings: the skirt shows from either side
                                mb.tri(prevTop, prevBot, bot);
                                mb.tri(prevTop, bot, top);
                                mb.tri(prevTop, bot, prevBot);
                                mb.tri(prevTop, top, bot);
                            }
                            prevTop = top;
                            prevBot = bot;
                        }
                    };
                    edge(xs, cz, true);
                    edge(xs, ez, true);
                    edge(zs, cx, false);
                    edge(zs, ex, false);
                }
                for (int k : used) idx[k] = -1;
                used.clear();
            }
        return mb.build();
    };
    auto normals = [](const Grid& g) {
        std::vector<Vector2> n(g.h.size());  // x and z
        for (int iz = 0; iz < g.nz; ++iz)
            for (int ix = 0; ix < g.nx; ++ix) {
                auto H = [&](int xx, int zz) { return g.h[(size_t)std::clamp(zz, 0, g.nz - 1) * g.nx + std::clamp(xx, 0, g.nx - 1)]; };
                const Vector3 v = Vector3Normalize({H(ix - 1, iz) - H(ix + 1, iz), 2 * g.step, H(ix, iz - 1) - H(ix, iz + 1)});
                n[(size_t)iz * g.nx + ix] = {v.x, v.z};
            }
        return n;
    };
    auto slopeOff = [](const std::vector<Vector2>& n, int k, int a, int b) {
        return std::hypot(n[k].x - 0.5f * (n[a].x + n[b].x), n[k].y - 0.5f * (n[a].y + n[b].y));
    };
    std::vector<float> nearErr, farErr, lowErr;  // lowErr: for the coarse copy, seen from kLowLand on
#if defined(RR_ES3)
    const float kLowLand = 200.0f, kFarLand = 2.5f;
#else
    const float kFarLand = 1.0f;
#endif
    std::vector<char> farUnder(F.h.size());
    // (near the track the land keeps every vertex: its borders and wear are in them)
    std::vector<char> nearWhole((size_t)(G.nx / kBlock + 1) * (G.nz / kBlock + 1), 0);
    for (int iz = 0; iz < G.nz; ++iz)
        for (int ix = 0; ix < G.nx; ++ix)
            if (where[(size_t)iz * G.nx + ix].y < 20.0f) nearWhole[(size_t)(iz / kBlock) * (G.nx / kBlock + 1) + ix / kBlock] = 1;
    {
        const std::vector<Vector2> nn = normals(G);
        auto off = [&](float least, int k, int a, int b) {
            const auto mid = [&](const std::vector<unsigned char>& w) { return std::fabs(w[k] - 0.5f * (w[a] + w[b])); };
            const Vector2 w = where[k];
            const float away = std::max(std::min({w.y, where[a].y, where[b].y}), least);  // m from anywhere a camera stands or a car runs
            float e = std::max(std::fabs(G.h[k] - 0.5f * (G.h[a] + G.h[b])) / (0.015f + 2.5e-4f * away), slopeOff(nn, k, a, b) / (0.02f + 3e-4f * away));
            e = std::max({e, mid(wDirt) / (8.0f + 0.1f * away), mid(aoNear) / (6.0f + 0.05f * away), mid(wWide) / 6.0f, mid(wGravel) / 3.0f});
            // (the mown bands and the wear are drawn by these; far from the track they only say "far")
            if (std::min({w.x, where[a].x, where[b].x}) < 40.0f) e = std::max(e, std::fabs(w.x - 0.5f * (where[a].x + where[b].x)) / 0.12f);
            if (away < 90.0f) e = std::max(e, std::fabs(w.y - 0.5f * (where[a].y + where[b].y)) / (0.12f + 0.02f * away));
            return e;
        };
        nearErr = errorsOf(G, 128, &nearWhole, [&](int k, int a, int b) { return off(0.0f, k, a, b); });
#if defined(RR_ES3)
        lowErr = errorsOf(G, 0, nullptr, [&](int k, int a, int b) { return 0.1f * off(kLowLand, k, a, b); });
#endif
        // the far land: looser with the distance from the near grid, where the cameras are, and with the haze over it
        const std::vector<Vector2> fn = normals(F);
        const float x1 = G.x0 + (G.nx - 1) * G.step, z1 = G.z0 + (G.nz - 1) * G.step;
        std::vector<Vector2> tol(F.h.size());  // height (m), slope
        for (int iz = 0; iz < F.nz; ++iz)
            for (int ix = 0; ix < F.nx; ++ix) {
                const float x = F.x0 + ix * F.step, z = F.z0 + iz * F.step;
                const float d = std::hypot(std::max({G.x0 - x, 0.0f, x - x1}), std::max({G.z0 - z, 0.0f, z - z1}));
                const size_t k = (size_t)iz * F.nx + ix;
                tol[k] = {kFarLand * std::max(0.05f, 5e-4f * d), kFarLand * 0.08f * std::exp(3e-4f * d)};
                farUnder[k] = x >= G.x0 + F.step && z >= G.z0 + F.step && x <= x1 - F.step && z <= z1 - F.step;  // (lowered, see above)
            }
        farErr = errorsOf(F, 0, nullptr, [&](int k, int a, int b) {
            return std::max(std::fabs(F.h[k] - 0.5f * (F.h[a] + F.h[b])) / tol[k].x, slopeOff(fn, k, a, b) / tol[k].y);
        });
    }

    gfx::Material mTerrain = groundMaterial(1, turf_, 1.7f, {0.074f, 0.104f, 0.028f});
    mTerrain.layer[1] = &earth_;
    mTerrain.layer[2] = &gravel_;
    mTerrain.scale[1] = 2.5f;
    mTerrain.scale[2] = 2.0f;
    mTerrain.layerTint[1] = perMean(earth_);
    mTerrain.layerTint[2] = perMean(gravel_);
    mTerrain.layerMean[1] = {0.148f, 0.121f, 0.070f};
    mTerrain.layerMean[2] = {0.355f, 0.290f, 0.210f};
    mTerrain.normalStrength = 0.8f;
    {   // the climate: how dry, how much farmland beyond the fences, how long the grass
        const std::string& sc = tr.scenery();
        if (sc == "tropical") mTerrain.landParams = {-0.18f, 0.0f, 0.45f}, mTerrain.layerMean[0] = {0.064f, 0.108f, 0.027f};
        else if (sc == "airfield") mTerrain.landParams = {-0.05f, 1.0f, 0.55f};
        else if (sc == "forest") mTerrain.landParams = {-0.12f, 0.5f, 0.6f};
        else if (sc == "woodland") mTerrain.landParams = {-0.06f, 0.6f, 0.5f};
        else if (sc == "parkland") mTerrain.landParams = {0.02f, 0.7f, 0.45f};
        else if (sc == "dunes") mTerrain.landParams = {0.22f, 0.0f, 0.9f}, mTerrain.layerMean[1] = {0.255f, 0.208f, 0.125f};
        else if (sc == "hills") mTerrain.landParams = {0.06f, 0.35f, 0.8f};
        else mTerrain.landParams = {0.0f, 0.6f, 0.6f};
        if (style_.grass.size() == 3) mTerrain.landParams = {style_.grass[0], style_.grass[1], style_.grass[2]};
        if (style_.turf.size() == 3) mTerrain.layerMean[0] = {style_.turf[0], style_.turf[1], style_.turf[2]};
    }
    landMat_ = mTerrain;
    gfx::Material nearMat, farMat;
    // Baked maps for the distance: the ground cover at each vertex (g earth, b gravel), one texel per grid vertex.
    {
        auto bake = [&](const Grid& g, const std::vector<unsigned char>* dirtW, const std::vector<unsigned char>* gravelW,
                        Texture2D* out, gfx::Material* m) {
            Image img = GenImageColor(g.nx, g.nz, BLACK);
            Color* px = (Color*)img.data;
            for (int iz = 0; iz < g.nz; ++iz)
                for (int ix = 0; ix < g.nx; ++ix) {
                    size_t k = (size_t)iz * g.nx + ix;
                    auto H = [&](int xx, int zz) {
                        return g.h[(size_t)std::clamp(zz, 0, g.nz - 1) * g.nx + std::clamp(xx, 0, g.nx - 1)];
                    };
                    float ny = 2 * g.step / std::sqrt(std::pow(H(ix - 1, iz) - H(ix + 1, iz), 2.0f) +
                                                       std::pow(H(ix, iz - 1) - H(ix, iz + 1), 2.0f) + 4 * g.step * g.step);
                    float dirt = dirtW ? (*dirtW)[k] / 255.0f : 0.0f;
                    dirt = std::max(dirt, smoothstepf(0.93f, 0.80f, ny));
                    const float gravel = gravelW ? std::clamp(((*gravelW)[k] / 255.0f - 0.5f) * 4.0f + 0.5f, 0.0f, 1.0f) : 0.0f;
                    px[iz * g.nx + ix] = Color{0, (unsigned char)(dirt * 255), (unsigned char)(gravel * 255), 255};
                }
            *out = LoadTextureFromImage(img);
            UnloadImage(img);
            GenTextureMipmaps(out);
            SetTextureFilter(*out, TEXTURE_FILTER_TRILINEAR);
            SetTextureWrap(*out, TEXTURE_WRAP_CLAMP);
            m->colorMap = out->id;
            // texel centres on the grid vertices
            m->colorMapRect = {g.x0 - 0.5f * g.step, g.z0 - 0.5f * g.step, 1.0f / (g.nx * g.step), 1.0f / (g.nz * g.step)};
        };
        gfx::Material near = mTerrain, far = mTerrain;
        bake(G, &wDirt, &wGravel, &colorNear_, &near);
        bake(F, nullptr, nullptr, &colorFar_, &far);
        far.colorMapRange = {0, 1};  // the far grid is all distance
        nearMat = near;
        farMat = far;
    }
    Part nearP;
    nearP.meshes = emitGrid(G, 128, &wDirt, &wGravel, &aoNear, 1, true, &nearErr, &nearWhole);
#if defined(RR_ES3)
    nearP.lod = emitGrid(G, 128, &wDirt, &wGravel, &aoNear, 4, true, &lowErr);
    nearP.lodDist = 1.2f * kLowLand;
#else
    nearP.lod = emitGrid(G, 128, &wDirt, &wGravel, &aoNear, 4, true);
    nearP.lodDist = 300.0f;
#endif
    nearP.mat = nearMat;
    nearP.shadows = true;
    nearP.kind = gfx::Lab::GROUND;
    parts_.push_back(std::move(nearP));
    Part farP;
    farP.meshes = emitGrid(F, 128, nullptr, nullptr, nullptr, 1, false, &farErr, nullptr, &farUnder);
    farP.mat = farMat;
    farP.shadows = false;
    farP.kind = gfx::Lab::FARLAND;
    parts_.push_back(std::move(farP));
}

// ---------------------------------------------------------------- trees

float TrackScene::plantation(Vec2 p) const {
    float m = fbm(p.x / 420.0f + 31.0f, p.y / 420.0f - 7.0f, 4, (int)seed_ + 40);
    // a forest track (the Ardennes) is mostly woodland, with the meadows as the clearings
    return tr_ && tr_->scenery() == "forest" ? smoothstepf(0.45f, 0.53f, m) : smoothstepf(0.57f, 0.63f, m);
}

namespace {

// One tree of assets/scenery/species (tools/bake_trees.py): sprays of leaves up close, a few lumps of foliage further off,
// both turned to the camera by the vertex shader, and plain polygons for the shadow passes. 1 m tall, foot at the origin.
struct TreeMesh {
    struct Part { std::vector<Vertex> v; std::vector<int> f; } part[3];  // near, far, shadow
};

bool loadTreeMesh(const std::string& path, TreeMesh* out) {
    char* text = LoadFileText(path.c_str());
    if (!text) return false;
    TreeMesh::Part* part = nullptr;
    for (char* line = text; *line;) {
        char* end = line;
        while (*end && *end != '\n') ++end;
        if (!std::strncmp(line, "mesh near", 9)) part = &out->part[0];
        else if (!std::strncmp(line, "mesh far", 8)) part = &out->part[1];
        else if (!std::strncmp(line, "mesh shadow", 11)) part = &out->part[2];
        else if (part && line[0] == 'v') {
            Vertex v{};
            float shade = 1, ao = 1;
            if (std::sscanf(line + 1, "%f %f %f %f %f %f %f %f %f %f %f %f %f %f", &v.p.x, &v.p.y, &v.p.z, &v.n.x, &v.n.y, &v.n.z, &v.uv.x, &v.uv.y, &shade, &ao,
                            &v.t.x, &v.t.y, &v.t.z, &v.t.w) >= 10) {
                v.c[0] = v.c[1] = v.c[2] = (unsigned char)(std::clamp(shade, 0.0f, 1.0f) * 255);
                v.c[3] = (unsigned char)(std::clamp(ao, 0.0f, 1.0f) * 255);
                part->v.push_back(v);
            }
        } else if (part && line[0] == 'f') {
            int a = 0, b = 0, c = 0;
            const int n = (int)part->v.size();
            if (std::sscanf(line + 1, "%d %d %d", &a, &b, &c) == 3 && std::min({a, b, c}) >= 0 && std::max({a, b, c}) < n) part->f.insert(part->f.end(), {a, b, c});
        }
        line = *end ? end + 1 : end;
    }
    UnloadFileText(text);
    return !out->part[0].f.empty() && !out->part[1].f.empty() && !out->part[2].f.empty();
}

#if defined(RR_ES3)
constexpr float kTreeHalf = 0.55f, kTreeFew = 0.30f;  // the leaf cards of the second and third level
// A tree with only this share of its leaf cards (0: only the upright picture), each somewhat larger. How much a card grows
// or shrinks on the way to the next level, which has the share `next`, is in its colour's green (128: stays as it is), so the
// shader can make the one into the other little by little (the colour itself is a grey, in red).
Mesh treeLevel(const TreeMesh::Part& q, float share, float next) {
    auto grown = [](float part, bool branch) { return part > 0 ? std::pow(part, branch ? -0.5f : -0.32f) : 1.0f; };  // (a branch only gets wider)
    std::vector<int> set(q.v.size());
    for (size_t i = 0; i < set.size(); ++i) set[i] = (int)i;
    auto root = [&](int i) { while (set[i] != i) i = set[i] = set[set[i]]; return i; };
    for (size_t f = 0; f + 2 < q.f.size(); f += 3) set[root(q.f[f + 1])] = root(q.f[f]), set[root(q.f[f + 2])] = root(q.f[f]);
    std::vector<int> number(q.v.size(), -1);  // of the card, at its root (-1: bark, or the upright picture)
    int cards = 0;
    for (size_t i = 0; i < q.v.size(); ++i)
        if (const float w = q.v[i].t.w; root((int)i) == (int)i && w > 1.5f && !(w > 2.5f && w < 3.5f)) number[i] = cards++;
    // the order they are left out in, the last first: each is the one furthest from all before it, from the top down, so
    // that the first few already have the outline of the crown
    std::vector<Vector3> mid(cards, Vector3{});
    std::vector<int> of(cards, 0), rank(cards, -1);
    for (size_t i = 0; i < q.v.size(); ++i)
        if (const int n = number[root((int)i)]; n >= 0) mid[n] = Vector3Add(mid[n], q.v[i].p), ++of[n];
    std::vector<float> gap(cards, 1e9f);
    int pick = 0;
    for (int n = 0; n < cards; ++n)
        if (mid[n] = Vector3Scale(mid[n], 1.0f / of[n]); mid[n].y > mid[pick].y) pick = n;
    for (int k = 0; k < cards; ++k) {
        rank[pick] = k, gap[pick] = -1;
        const Vector3 at = mid[pick];
        for (int n = 0; n < cards; ++n) {
            if (rank[n] < 0) gap[n] = std::min(gap[n], Vector3Distance(mid[n], at));
            if (gap[n] > gap[pick]) pick = n;
        }
    }
    gfx::MeshBuilder mb;
    std::vector<int> to(q.v.size(), -1);
    for (size_t f = 0; f + 2 < q.f.size(); f += 3) {
        const int n = number[root(q.f[f])];
        if (n >= 0 && rank[n] >= share * cards) continue;
        int c[3];
        for (int j = 0; j < 3; ++j) {
            const int i = q.f[f + j];
            if (to[i] < 0) {
                Vertex v = q.v[i];
                v.c[1] = v.c[2] = 128;
                if (n >= 0) {
                    const bool branch = v.t.w > 3.5f;
                    const float grow = grown(share, branch);
                    v.t.x *= grow, v.t.y *= grow, v.t.z *= grow;
                    v.c[1] = rank[n] >= next * cards ? 0 : (unsigned char)(128 * grown(next, branch) / grow + 0.5f);
                }
                to[i] = mb.add(v);
            }
            c[j] = to[i];
        }
        mb.tri(c[0], c[1], c[2]);
    }
    std::vector<Mesh> built = mb.build();
    return built.empty() ? Mesh{} : built[0];
}
#endif

// The leaf atlas with mip levels made for cut-out foliage: colours averaged by their alpha, and the alpha of every
// 64-texel block scaled so that as much of it passes the alpha test as in the full picture. Plain averaging
// makes distant trees thin, dark and noisy.
Texture2D loadFoliageAtlas(const std::string& path, float cut) {
#if defined(RR_ES3)
    if (const Texture2D t = gfx::packedTexture(path); t.id) return t;  // (with these very levels)
#endif
    Image im = LoadImage(path.c_str());
    if (!im.data) return Texture2D{};
    ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const int W = im.width, H = im.height, block = 64;
    const int bw = (W + block - 1) / block, bh = (H + block - 1) / block, c0 = (int)(cut * 255);
    std::vector<float> share((size_t)bw * bh, 0.0f);
    const Color* base = (const Color*)im.data;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) share[(size_t)(y / block) * bw + x / block] += base[(size_t)y * W + x].a > c0;
    std::vector<Color> all(base, base + (size_t)W * H);
    std::vector<unsigned char> alpha((size_t)W * H);  // the unscaled alpha of the level being shrunk
    for (size_t i = 0; i < alpha.size(); ++i) alpha[i] = base[i].a;
    size_t from = 0;
    int w = W, h = H, levels = 1;
    while (w > 1 || h > 1) {
        const int nw = std::max(1, w / 2), nh = std::max(1, h / 2), b = std::max(1, block * nw / W);
        const size_t to = all.size();
        all.resize(to + (size_t)nw * nh);
        std::vector<unsigned char> a2((size_t)nw * nh);
        for (int y = 0; y < nh; ++y)
            for (int x = 0; x < nw; ++x) {
                int r = 0, g = 0, bl = 0, a = 0, ws = 0;
                for (int k = 0; k < 4; ++k) {
                    const size_t i = (size_t)std::min(h - 1, 2 * y + k / 2) * w + std::min(w - 1, 2 * x + (k & 1));
                    const Color& q = all[from + i];
                    const int wt = alpha[i] + 1;
                    r += q.r * wt, g += q.g * wt, bl += q.b * wt, a += alpha[i], ws += wt;
                }
                a2[(size_t)y * nw + x] = (unsigned char)((a + 2) / 4);
                all[to + (size_t)y * nw + x] = Color{(unsigned char)(r / ws), (unsigned char)(g / ws), (unsigned char)(bl / ws), 0};
            }
        for (int by = 0; by * b < nh; ++by)
            for (int bx = 0; bx * b < nw; ++bx) {
                int hist[256] = {}, n = 0;
                const int x1 = std::min(nw, (bx + 1) * b), y1 = std::min(nh, (by + 1) * b);
                for (int y = by * b; y < y1; ++y)
                    for (int x = bx * b; x < x1; ++x) hist[a2[(size_t)y * nw + x]]++, ++n;
                // the alpha that as large a share lies above as passed the test in the full picture
                const float want = share[(size_t)std::min(by, bh - 1) * bw + std::min(bx, bw - 1)] / (float)(block * block) * n;
                int t = 255, above = hist[255];
                while (t > 1 && above < want) above += hist[--t];
                const float k = b >= 4 ? std::clamp(c0 / (float)std::max(t, 1), 0.8f, 2.2f) : 1.0f;
                for (int y = by * b; y < y1; ++y)
                    for (int x = bx * b; x < x1; ++x)
                        all[to + (size_t)y * nw + x].a = (unsigned char)std::min(255.0f, a2[(size_t)y * nw + x] * k);
            }
        alpha.swap(a2);
        from = to, w = nw, h = nh, ++levels;
    }
    Image chain = im;
    chain.data = all.data();
    chain.mipmaps = levels;
#if defined(RR_ES3)
    if (gfx::dumping()) gfx::dumpPicture(path, chain);
#endif
    Texture2D tex = LoadTextureFromImage(chain);  // (copies)
    UnloadImage(im);
    return tex;
}

enum TreeGroup { TG_FOREST, TG_PARK, TG_SINGLE, TG_SCRUB, TG_COUNT };
const char* const kTreeGroups[TG_COUNT] = {"forest", "park", "single", "scrub"};

}  // namespace

// Which trees stand where: the mixes of assets/scenery/species/mixes.json for this track (by its name, else by its
// "scenery" word, else "default"), then the "trees" lines of the venue file, the last one that covers a spot winning
// (docs/visual_overhaul/VENUES.md).
void TrackScene::buildTrees(const std::string& assetsDir, unsigned seed) {
    const std::string dir = assetsDir + "/scenery/species/";
    char* text = LoadFileText((dir + "trees.json").c_str());
    if (!text) return;
    const mjson::Value root = mjson::parse(text);
    UnloadFileText(text);
    struct Species { std::string name; float lo, hi, radius; bool bush; TreeMesh mesh; };
    std::vector<Species> kinds;
    const mjson::Value& list = root["species"];
    for (size_t i = 0; i < list.size(); ++i) {
        const mjson::Value& j = list[i];
        Species sp{j["name"].str(), (float)j["height"][0].num(), (float)j["height"][1].num(), (float)j["radius"].num(), j["kind"].str() == "bush", {}};
        if (loadTreeMesh(dir + j["file"].str(), &sp.mesh)) kinds.push_back(std::move(sp));
        else std::fprintf(stderr, "cannot read the tree %s%s\n", dir.c_str(), j["file"].str().c_str());
    }
    if (kinds.empty()) return;
    auto kindOf = [&](const std::string& name) {
        for (size_t k = 0; k < kinds.size(); ++k)
            if (kinds[k].name == name) return (int)k;
        return -1;
    };

    const rr::Track& tr = *tr_;
    struct Mix { int group = 0, side = 0; bool all = true; float s0 = 0, s1 = 0, total = 0; std::vector<std::pair<int, float>> of; };
    std::vector<Mix> mixes;
    struct Hedge { int side; float s0, s1, setback; };
    std::vector<Hedge> hedges;
    if (char* mt = LoadFileText((dir + "mixes.json").c_str())) {
        const mjson::Value mj = mjson::parse(mt);
        UnloadFileText(mt);
        // (the default first, so that what a theme or a track leaves out is still there)
        for (const std::string& key : {std::string("default"), tr.scenery(), tr.name()})
            for (int g = 0; g < TG_COUNT; ++g) {
                const mjson::Value& m = mj[key.c_str()][kTreeGroups[g]];
                Mix mix;
                mix.group = g;
                for (size_t i = 0; i + 1 < m.size(); i += 2) {
                    const int k = kindOf(m[i].str());
                    if (k >= 0 && m[i + 1].num() > 0) mix.of.push_back({k, (float)m[i + 1].num()}), mix.total += (float)m[i + 1].num();
                }
                if (!mix.of.empty()) mixes.push_back(mix);
            }
    }
    for (const std::string& line : treeLines_) {
        // trees GROUP [left|right|both S0 S1] SPECIES WEIGHT ...      trees hedge left|right|both S0 S1 [SETBACK]
        std::istringstream ss(line);
        std::string group, tok;
        ss >> group;
        std::vector<std::string> words;
        while (ss >> tok) words.push_back(tok);
        Mix mix;
        size_t at = 0;
        bool ok = true;
        if (words.size() >= 3 && (words[0] == "left" || words[0] == "right" || words[0] == "both")) {
            mix.side = words[0] == "left" ? 1 : words[0] == "right" ? -1 : 0;
            mix.s0 = (float)std::atof(words[1].c_str()), mix.s1 = (float)std::atof(words[2].c_str());
            mix.all = mix.s0 == 0 && mix.s1 == 0;
            at = 3;
        }
        if (group == "hedge" && at == 3) {
            const float back = words.size() > 3 ? (float)std::atof(words[3].c_str()) : 8.0f;
            for (int side : {1, -1})
                if (mix.side == 0 || mix.side == side) hedges.push_back({side, mix.s0, mix.all ? tr.length() : mix.s1, back});
            continue;
        }
        mix.group = (int)(std::find(std::begin(kTreeGroups), std::end(kTreeGroups), group) - std::begin(kTreeGroups));
        ok = mix.group < TG_COUNT && at < words.size();
        for (; ok && at < words.size(); at += 2) {
            const int k = kindOf(words[at]);
            const float w = at + 1 < words.size() ? (float)std::atof(words[at + 1].c_str()) : 1.0f;
            ok = k >= 0 && w > 0;
            if (ok) mix.of.push_back({k, w}), mix.total += w;
        }
        if (ok) mixes.push_back(mix);
        else std::fprintf(stderr, "venue file: cannot read 'trees%s' (line ignored)\n", line.c_str());
    }
    // u: 0..1. The spot is `near` a track distance and side, or far from the road altogether.
    auto pickKind = [&](int group, bool near, float s, int side, float u) {
        const Mix* m = nullptr;
        for (const Mix& x : mixes)
            if (x.group == group && (x.all || (near && (x.side == 0 || x.side == side) && tr.inSpan(s, x.s0, x.s1)))) m = &x;
        if (!m) return -1;
        u *= m->total;
        for (const auto& [k, w] : m->of)
            if ((u -= w) <= 0) return k;
        return m->of.back().first;
    };

    treeAtlas_ = loadFoliageAtlas(dir + "atlas.png", 0.45f);
    SetTextureFilter(treeAtlas_, TEXTURE_FILTER_TRILINEAR);
    foliage_ = gfx::flatTextureSet(treeAtlas_, 0.85f);

    const Grid& G = nearGrid_;
    const int sd = (int)seed + 77;
    const float cellSize = 5.5f, tile = 48.0f;
    struct Inst { int m; Vector3 base; float yaw, scale; Vector3 tint; float wide = 1; };  // wide: how much stouter than its kind
    std::map<std::pair<int, int>, std::vector<Inst>> tiles;
    int count = 0;
    auto put = [&](const Inst& in) {
        tiles[{(int)std::floor(in.base.x / tile), (int)std::floor(in.base.z / tile)}].push_back(in);
        ++count;
    };
    std::vector<float> rowY;
    for (float y = G.z0 + 10; y < G.z0 + (G.nz - 1) * G.step - 10; y += cellSize) rowY.push_back(y);
    std::vector<std::vector<Inst>> rows(rowY.size());
    parallelFor((int)rowY.size(), [&](int row) {
        const float y = rowY[row];
        for (float x = G.x0 + 10; x < G.x0 + (G.nx - 1) * G.step - 10; x += cellSize) {
            int cx = (int)std::floor(x / cellSize), cy = (int)std::floor(y / cellSize);
            float wx = x + (hashf(cx, cy, sd) - 0.5f) * cellSize * 0.9f;
            float wz = y + (hashf(cx, cy, sd + 1) - 0.5f) * cellSize * 0.9f;
            Vec2 p{wx, -wz};
            float forest = plantation(p);
            float dist;
            bool verge = false, forestLine = false;
            float park = 0;
            float vergeP = 0.5f;
            float spotS = 0;
            int spotSide = 0;
            int i = nearest(p, 400.0f, &dist);
            if (i >= 0) {
                rr::TrackLoc loc = tr.locate(p, i, 4);
                float al = std::fabs(loc.lateral);
                const int sideT = loc.lateral > 0 ? 1 : -1;
                spotS = loc.s, spotSide = sideT;
                float barrier = tr.barrierOffset(loc.s, sideT, loc.halfWidth);
                // the "forest" lines of the track file bring the trees up to the fence, with undergrowth in front
                const float fb = forestBias(loc.s, sideT);
                forestLine = fb > 0;
                float back = -1;
                forestStyle(loc.s, sideT, &back, &park);
                if (builtUpon(loc.s, sideT, al - barrier)) continue;
                if (back >= 0 && al < barrier + back) continue;
                if (al < barrier + (fb > 0 ? 5.0f : 14.0f)) {  // keep the runoff and the view clear
                    // (scrub along the fence: on a woodland track in the forest lines, a little less in the meadows)
                    if ((fb > 0.3f || (tr.scenery() == "forest" && fb != 0)) && al > barrier + 2.0f) verge = true;
                    else continue;
                    vergeP = fb > 0.3f ? 0.5f : 0.2f;
                }
                if (tr.hasPit() && tr.inPitArea(loc.s) && al < 90.0f) continue;  // the paddock
                if (fb >= 0) forest = fb <= 0 ? 0.0f : std::max(forest, fb * (0.6f + 0.4f * fbm(wx / 41.0f, wz / 41.0f, 3, (int)seed_ + 52)));
                forest *= smoothstepf(barrier + (fb > 0 ? 3.5f : 10.0f), barrier + (fb > 0 ? 8.0f : 16.0f), al);
                if (tr.hasPit() && tr.inPitArea(loc.s)) forest *= smoothstepf(88.0f, 96.0f, al);  // as the trees
                // an authored wood is thinner behind its front hundred metres, which hide the rest
                if (back >= 0) forest *= 1.0f - 0.65f * smoothstepf(barrier + back + 50.0f, barrier + back + 120.0f, al);
            }
            const float r = hashf(cx, cy, sd + 2), u = hashf(cx, cy, sd + 3), wood = forest * (forestLine ? 0.84f : 0.92f);
            int group = -1;
            if (verge) {
                if (hashf(cx, cy, sd + 60) > vergeP) continue;
                group = TG_SCRUB;
            } else if (r < wood) {
                group = hashf(cx, cy, sd + 9) < park ? TG_PARK : TG_FOREST;
            } else if (r < wood + (forestLine ? 0.16f : 0.08f) * smoothstepf(0.05f, 0.4f, forest) + 0.012f) {
                group = hashf(cx, cy, sd + 5) < (forestLine ? 0.45f : 0.55f) ? TG_SCRUB : TG_SINGLE;
            }
            if (group < 0) continue;
            const int m = pickKind(group, i >= 0, spotS, spotSide, u);
            if (m < 0) continue;
            const Species& sp = kinds[m];
            const float height = (sp.lo + (sp.hi - sp.lo) * hashf(cx, cy, sd + 4)) * (0.88f + 0.24f * hashf(cx, cy, sd + 12)), crown = sp.radius * height;
            // wide crowns: fewer of them
            if (group <= TG_PARK && crown > cellSize && hashf(cx, cy, sd + 10) > cellSize * cellSize / (crown * crown) * 1.15f) continue;
            // and none reaching over the fence
            if (i >= 0 && !verge && !clearOf(p, std::min(0.75f * crown, 7.0f))) continue;
            // not on steep banks
            float h0 = groundHeight(wx - 2, wz), h1 = groundHeight(wx + 2, wz);
            float h2 = groundHeight(wx, wz - 2), h3 = groundHeight(wx, wz + 2);
            if (std::max(std::fabs(h1 - h0), std::fabs(h3 - h2)) > 2.4f) continue;
            // no two trees the same green: lighter and darker, yellower and bluer; neighbours resemble each other
            const float stand = fbm(wx / 60.0f + 9.0f, wz / 60.0f, 3, sd + 11) - 0.5f;
            const float hue = 0.8f * (hashf(cx, cy, sd + 6) - 0.5f) + 0.9f * stand + (hashf(cx, cy, sd + 13) < 0.07f ? 0.6f : 0.0f);
            const float light = 0.72f + 0.42f * hashf(cx, cy, sd + 7) + 0.25f * stand;
            const Vector3 tint = {light * (1.0f + 0.42f * hue), light * (1.0f + 0.06f * hue), light * (1.0f - 0.34f * hue)};
            rows[row].push_back({m, {wx, std::min({h0, h1, h2, h3}) - 0.1f, wz}, hashf(cx, cy, sd + 8) * 2 * PI, height, tint, 0.86f + 0.30f * hashf(cx, cy, sd + 14)});
        }
    });
    for (const auto& row : rows)
        for (const Inst& in : row) put(in);
    if (const int hk = kindOf("hedge"); hk >= 0)
        for (const Hedge& h : hedges) {
            const float len = h.s1 >= h.s0 ? h.s1 - h.s0 : h.s1 - h.s0 + tr.length();
            for (float d = 0; d < len; d += 3.7f) {
                const float s = std::fmod(h.s0 + d + 2 * tr.length(), tr.length());
                const rr::TrackSample& q = tr.at(tr.indexAt(s));
                const float lat = h.side * (tr.barrierOffset(s, h.side, q.halfWidth) + h.setback);
                const Vec2 p{q.p.x + q.n.x * lat, q.p.y + q.n.y * lat};
                if (!clearOf(p, std::min(h.setback, 3.0f) - 0.5f) || builtUpon(s, h.side, h.setback)) continue;
                const float light = 0.88f + 0.2f * hashf((int)d, h.side, sd + 71);
                put({hk, {p.x, groundHeight(p.x, -p.y) - 0.12f, -p.y}, std::atan2(q.t.y, q.t.x), 1.9f, {light, light, light}});
            }
        }

    // palms SIDE s0 s1 setback depth spacing: an oil-palm plantation in rows
    if (const int pk = kindOf("palm"); pk >= 0)
        for (const rr::Track::Feature& f : features_) {
            if (f.kind != "palms") continue;
            const auto arg = [&](size_t i, float d) { return i < f.args.size() ? f.args[i] : d; };
            const float L = tr.length(), back = arg(0, 14), depth = arg(1, 30), sp = std::max(5.0f, arg(2, 9));
            const float len = f.s1 - f.s0 >= L - 1 ? L : std::fmod(f.s1 - f.s0 + L, L);
            for (int side : {1, -1}) {
                if (f.side != 0 && f.side != side) continue;
                const int ps = (int)f.s0 * 13 + side;
                int row = 0;
                for (float z = back; z <= back + depth; z += sp * 0.87f, ++row)
                    for (float d = (row & 1) * sp * 0.5f; d < len; d += sp) {
                        const int i = (int)(d / sp);
                        const float s = f.s0 + d + (hashf(i, row, ps) - 0.5f) * 2.0f;
                        const rr::TrackSample& q = tr.at(tr.indexAt(s));
                        const float beyond = z + (hashf(i, row, ps + 1) - 0.5f) * 2.0f, lat = tr.barrierOffset(s, side, q.halfWidth) + beyond;
                        const Vec2 p = tr.pointAt(s, side * lat);
                        if (hashf(i, row, ps + 2) < 0.07f || !clearOf(p, 7.0f)) continue;
                        bool stands = false;
                        for (const rr::Track::Feature& g : features_) {
                            float from = 0, to = 0;
                            if (g.kind == "grandstand" && (g.side == 0 || g.side == side) && tr.inSpan(s, g.s0 - 5, g.s1 + 5) && featureFootprint(g, &from, &to))
                                stands |= beyond > from - 3 && beyond < to + 3;
                        }
                        // on the inside of a bend the rows of a long span fold over each other
                        if (stands || (std::fabs(q.curvature) * lat > 0.9f && q.curvature * side > 0)) continue;
                        const float light = 0.72f + 0.4f * hashf(i, row, ps + 5), hue = hashf(i, row, ps + 6) - 0.5f;
                        put({pk, {p.x, groundHeight(p.x, -p.y) - 0.15f, -p.y}, 6.28f * hashf(i, row, ps + 4), 8.0f + 5.5f * hashf(i, row, ps + 3),
                             {light * (1 + 0.25f * hue), light, light * (1 - 0.2f * hue)}, 1.05f + 0.3f * hashf(i, row, ps + 7)});
                    }
            }
        }

    treeTypes_.assign(kinds.size(), TreeType{});
    for (size_t k = 0; k < kinds.size(); ++k) {
        treeTypes_[k].bush = kinds[k].bush;
        treeTypes_[k].radius = std::min(kinds[k].radius, 0.45f);
        for (int part = 0; part < 3; ++part) {
            const TreeMesh::Part& q = kinds[k].mesh.part[part];
            gfx::MeshBuilder mb;
            for (const Vertex& v : q.v) mb.add(v);
            for (size_t f = 0; f + 2 < q.f.size(); f += 3) mb.tri(q.f[f], q.f[f + 1], q.f[f + 2]);
            std::vector<Mesh> built = mb.build();
            treeTypes_[k].lod[part] = built.empty() ? Mesh{} : built[0];
        }
#if defined(RR_ES3)
        for (int i : {0, 1})
            if (treeTypes_[k].lod[i].vaoId) UnloadMesh(treeTypes_[k].lod[i]);
        const TreeMesh::Part &near = kinds[k].mesh.part[0], &far = kinds[k].mesh.part[1];
        treeTypes_[k].lod[0] = treeLevel(near, 1, kTreeHalf);
        treeTypes_[k].lod[3] = treeLevel(near, kTreeHalf, kTreeFew);
        treeTypes_[k].lod[5] = treeLevel(near, kTreeFew, kTreeFew);
        treeTypes_[k].lod[1] = treeLevel(far, 1, 0);
        treeTypes_[k].lod[4] = treeLevel(far, 0, 0);
#endif
    }
    // tiles: instance matrices (yaw, uniform scale, position; the tint in the bottom row)
    for (auto& [key, insts] : tiles) {
        TreeTile t;
        t.inst.assign(kinds.size(), {});
        t.box = {{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}};
        for (const Inst& in : insts) {
            float c = std::cos(in.yaw) * in.scale * in.wide, s = std::sin(in.yaw) * in.scale * in.wide;
            Matrix M{};
            M.m0 = c; M.m1 = 0; M.m2 = -s; M.m3 = in.tint.x;
            M.m4 = 0; M.m5 = in.scale; M.m6 = 0; M.m7 = in.tint.y;
            M.m8 = s; M.m9 = 0; M.m10 = c; M.m11 = in.tint.z;
            M.m12 = in.base.x; M.m13 = in.base.y; M.m14 = in.base.z; M.m15 = 1;
            // raylib's Matrix is stored row by row; the shader reads columns
            t.inst[in.m].push_back(MatrixTranspose(M));
            treeTypes_[in.m].total++;
            float h = in.scale, r = std::max(0.2f, kinds[in.m].radius) * in.scale * in.wide;
            t.box.min = Vector3Min(t.box.min, {in.base.x - r, in.base.y, in.base.z - r});
            t.box.max = Vector3Max(t.box.max, {in.base.x + r, in.base.y + h, in.base.z + r});
        }
        treeTiles_.push_back(std::move(t));
    }
    {   // the boxes of the 96 m tiles
        std::map<std::pair<int, int>, BoundingBox> whole;
        auto parent = [](std::pair<int, int> k) { return std::pair<int, int>{(int)std::floor(k.first / 2.0f), (int)std::floor(k.second / 2.0f)}; };
        size_t i = 0;
        for (const auto& kv : tiles) {
            const BoundingBox& b = treeTiles_[i++].box;
            const auto [it, isNew] = whole.try_emplace(parent(kv.first), b);
            if (!isNew) it->second = {Vector3Min(it->second.min, b.min), Vector3Max(it->second.max, b.max)};
        }
        i = 0;
        std::vector<std::pair<std::pair<int, int>, int>> order;
        for (const auto& kv : tiles) {
            order.push_back({parent(kv.first), (int)i});
            treeTiles_[i++].lodBox = whole[parent(kv.first)];
        }
        std::stable_sort(order.begin(), order.end());
        std::vector<TreeTile> sorted;
        for (const auto& o : order) sorted.push_back(std::move(treeTiles_[o.second]));
        treeTiles_ = std::move(sorted);
    }
#if !defined(RR_ES3)
    for (TreeType& tt : treeTypes_)
        for (auto& pass : tt.vbo)
            for (unsigned& v : pass) v = tt.total ? rlLoadVertexBuffer(nullptr, tt.total * (int)sizeof(Matrix), true) : 0;
#endif
    treeMat_.layer[0] = &foliage_;
    treeMat_.alphaCut = 0.45f;
    treeMat_.doubleSided = true;
    treeMat_.translucency = 0.85f;
    treeMat_.vertexTint = true;
    treeMat_.roughness = 1.0f;
    std::printf("trees: %d\n", count);
}

// ---------------------------------------------------------------- paddock and trackside

bool TrackScene::garagesAt(float s) const {
    const rr::Track& tr = *tr_;
    return tr.hasPit() && tr.inSpan(s, tr.pit().lane_start_s + 10.0f, tr.pit().lane_end_s - 10.0f);
}

float TrackScene::flatUntil(float s, int side, float hw) const {
    const rr::Track& tr = *tr_;
    if (tr.hasPit() && side == tr.pit().side && tr.inPitArea(s)) return hw + rr::Track::kPitBarrier + pitReach(s);
    float flat = tr.barrierOffset(s, side, hw);
    // the ground stays level under the stands and buildings the feature lines put beside the track
    for (const rr::Track::Feature& f : features_) {
        if ((f.side != 0 && f.side != side) || (f.kind != "grandstand" && f.kind != "building") || !tr.inSpan(s, f.s0, f.s1))
            continue;
        float from = 0, to = 0;
        featureFootprint(f, &from, &to);
        flat = std::max(flat, tr.barrierOffset(s, side, hw) + to + 3.0f);
    }
    return flat;
}

// The paddock's ground: worn asphalt behind the garages, out to where the land begins. (What stands on it, and the
// rest of the trackside, is venue.cpp's.)
void TrackScene::buildProps(const std::string&) {
    const rr::Track& tr = *tr_;
    if (!tr.hasPit()) return;
    const int ps = tr.pit().side;
    gfx::MeshBuilder slab;
    Strip st{&slab};
    for (int i = 0; i <= tr.size(); ++i) {
        const float s = i >= tr.size() ? tr.length() : tr.at(i).s;
        if (!tr.inPitArea(s)) { st.cut(); continue; }
        const auto& sm = tr.at(i);
        const float in = ps * (sm.halfWidth + rr::Track::kPitBarrier + (garagesAt(s) ? 0.3f + 14.0f : 0.3f));
        const float out = ps * (sm.halfWidth + rr::Track::kPitBarrier + pitReach(s));
        auto g = [&](float lat) { return edgeProfile(sm.z, sm.bank, sm.halfWidth, lat); };
        std::vector<Vertex> r = {vert(W(sm.p + sm.n * in, g(in)), {0, 1, 0}, {in, s}), vert(W(sm.p + sm.n * out, g(out)), {0, 1, 0}, {out, s})};
        for (Vertex& v : r) v.c[0] = v.c[1] = v.c[2] = 255;
        if (ps < 0) std::swap(r[0], r[1]);
        st.ring(r);
    }
    gfx::Material mSlab;
    mSlab.layer[0] = &asphaltWorn_;
    mSlab.scale[0] = 4.0f;
    mSlab.depthBias = 1.0f;
    mSlab.detile = true;
    Part p;
    p.kind = kind_;
    p.meshes = slab.build();
    p.mat = mSlab;
    p.kind = gfx::Lab::ROAD;
    p.shadows = false;
    if (!p.meshes.empty()) parts_.push_back(std::move(p));
}

// ---------------------------------------------------------------- draw

namespace {
float boxDistance(const BoundingBox& b, Vector3 p) {
    float dx = std::max({b.min.x - p.x, 0.0f, p.x - b.max.x});
    float dz = std::max({b.min.z - p.z, 0.0f, p.z - b.max.z});
    return std::sqrt(dx * dx + dz * dz);
}
}  // namespace

float TrackScene::lowestGround(Vector3 at, float reach) const {
    float low = 1e9f;
    const float step = std::max(reach / 8.0f, 4.0f);
    for (float z = -reach; z <= reach; z += step)
        for (float x = -reach; x <= reach; x += step) low = std::min(low, groundHeight(at.x + x, at.z + z));
    return low - 6.0f;  // (between the samples)
}

// The clusters of a part that pass in(centre, half size), into ranges_[0] (as built) and [1] (coarser copies). byDistance:
// the nearer ones first, in bands, so that they hide the others.
template <class In>
void TrackScene::gather(const Part& p, float maxDist, Vector3 cam, bool coarse, bool byDistance, int slice, int slices, In in) const {
    for (gfx::Ranges& r : ranges_) r.clear();
    for (gfx::Ranges& r : band_) r.clear();
#if defined(RR_ES3)
    // where the last cluster went and at what detail; none once one is passed over that others will draw
    gfx::Ranges* last = nullptr;
    int lastDetail = -1;
    auto known = [&](gfx::Ranges& to, int detail) { to.bridge = last == &to && lastDetail == detail, last = &to, lastDetail = detail; };
    auto forget = [&] { last = nullptr; };
#else
    auto known = [](gfx::Ranges&, int) {};
    auto forget = [] {};
#endif
    bool wasLow = false;
    for (size_t g = 0; g < p.boxes.size(); ++g) {
        const float d = boxDistance(p.boxes[g], cam);
        if (maxDist > 0 && d >= maxDist) { forget(); continue; }
        const bool low = !p.geoLod.groups.empty() && (coarse || d > p.lodDist * nearReach_);
        const gfx::StaticMesh& m = low ? p.geoLod : p.geo;
        if (low != wasLow) forget(), wasLow = low;  // (the other copy's boxes say nothing about this one's)
        const auto& grp = m.groups[g];
        if (!in(grp.c, grp.h)) continue;
        for (int k = grp.first; k < grp.first + grp.count; ++k) {
            const auto& c = m.clusters[k];
            if (slices > 1 && (int)((long long)k * slices / (long long)m.clusters.size()) != slice) { forget(); continue; }
            if (!in(c.c, c.h)) continue;
            const float dx = std::max(std::fabs(c.c.x - cam.x) - c.h.x, 0.0f), dz = std::max(std::fabs(c.c.z - cam.z) - c.h.z, 0.0f), d2 = dx * dx + dz * dz;
#if defined(RR_ES3)
            const int band = d2 < 150.0f * 150 ? 0 : 1;  // (each band breaks up runs that one draw call could take)
#else
            const int band = d2 < 40.0f * 40 ? 0 : d2 < 120.0f * 120 ? 1 : d2 < 350.0f * 350 ? 2 : 3;
#endif
            gfx::Ranges& to = !byDistance || low ? ranges_[low] : band_[band];
            if (c.count2[0] >= 0) {  // (only made for phones)
                const float d = std::sqrt(d2) / std::max(nearReach_, 0.5f);
                int k = coarse ? 1 : -1;
                while (!coarse && k + 1 < gfx::StaticMesh::kCoarser && d > gfx::StaticMesh::kFrom[k + 1]) ++k;
                if (k >= 0) { known(to, k), to.addCoarser(c, k); continue; }
            }
            known(to, -1), to.add(c);
        }
    }
    if (byDistance)
        for (const gfx::Ranges& b : band_) ranges_[0].append(b);
}

std::vector<BoundingBox> TrackScene::casterBoxes() const {
    std::vector<BoundingBox> out;
    for (const Part& p : parts_)
        if (p.shadows && !p.cutout)
            for (const auto& c : p.geo.clusters) out.push_back({Vector3Subtract(c.c, c.h), Vector3Add(c.c, c.h)});
    for (const TreeTile& t : treeTiles_) out.push_back(t.box);
    return out;
}

void TrackScene::drawShadows(gfx::Renderer& r, int slice, int slices) const {
    const Vector3 cam = r.cameraPosition();
    const bool far = r.cascade() == 1;
    for (const Part& p : parts_) {
        if (!p.shadows || p.cutout || (p.night && !lampsOn_) || (p.maxDist > 0 && far) || leftOut(p)) continue;
        // the ground casts from a little below itself: its gentle slopes would otherwise shade themselves in stripes
        const Matrix at = p.mat.ground ? MatrixTranslate(0, far ? -1.5f : -0.35f, 0) : MatrixIdentity();
        gather(p, 0, cam, far, false, slice, slices, [&](Vector3 c, Vector3 h) { return r.inShadowView(c, h); });
        r.drawShadow(p.geo, ranges_[0], at, p.alphaTex, p.mat.alphaCut, p.mat.scale[0]);
        r.drawShadow(p.geoLod, ranges_[1], at, p.alphaTex, p.mat.alphaCut, p.mat.scale[0]);
    }
    drawTrees(r, 1 + r.cascade(), slice, slices);
}

void TrackScene::draw(gfx::Renderer& r) const {
    const Vector3 cam = r.cameraPosition();
    if (order_.size() != parts_.size()) {
        // solid things first (they hide the ground, whose shading costs the most), then the road, then the land; then the
        // cut-outs, whose edges blend with what is behind them
        order_.resize(parts_.size());
        for (size_t i = 0; i < order_.size(); ++i) order_[i] = (int)i;
        auto rank = [&](int i) {
            const gfx::Material& m = parts_[i].mat;
            if (m.decal) return 9;
            return m.alphaCut > 0 ? 5 : m.ground == 1 ? 4 : m.ground ? 3 : m.depthBias != 0 ? 2 : 0;
        };
        std::stable_sort(order_.begin(), order_.end(), [&](int a, int b) { return rank(a) < rank(b); });
    }
#if defined(RR_ES3)
    stretch_ = useHidden_ ? hidden_.stretchAt(cam, land_) : -1;
    hiding_ = stretch_ >= 0;
    if (hiding_) hidden_.use(stretch_);
#endif
    for (int late = 0; late < 2; ++late) {
        for (int i : order_) {
            const Part& p = parts_[i];
            if (p.late != (late == 1) || p.cutout || (p.night && !lampsOn_) || leftOut(p)) continue;
            gather(p, p.maxDist, cam, false, !p.mat.decal && p.mat.alphaCut <= 0, 0, 1, [&](Vector3 c, Vector3 h) { return r.inView(c, h) && !hides(c, h, p.mat.ground > 0); });
            r.draw(p.geo, ranges_[0], p.mat);
            r.draw(p.geoLod, ranges_[1], p.mat);
        }
        if (!late) gfx::prof::mark("trees"), drawTrees(r, 0), gfx::prof::mark("scene");
    }
}

#if defined(RR_ES3)
// The instance buffers of the phone game. Each tree has its level of detail by its own distance: all the leaf cards, about
// half, a third, a few lumps, one flat picture. The shader turns each into the next by degrees, but for the step from the third
// to the lumps, which are other cards.
namespace {
constexpr float kNearMove = 4.0f, kNearTurn = 0.06f;    // m and radians the camera may move and turn before the trees up close are gathered again
constexpr float kWideMove = 24.0f, kWideTurn = 0.14f;   // ... and the flat ones, which are most of them
}  // namespace

void TrackScene::packTrees() {
    auto small = [](float v) { return (short)std::lround(std::clamp(v * 512.0f, -32767.0f, 32767.0f)); };
    auto byte = [](float v) { return (unsigned char)std::lround(std::clamp(v * 102.0f, 0.0f, 255.0f)); };
    for (TreeTile& t : treeTiles_) {
        t.small.resize(t.inst.size());
        for (size_t k = 0; k < t.inst.size(); ++k)
            for (const Matrix& T : t.inst[k]) {
                const Matrix M = MatrixTranspose(T);  // (see buildTrees)
                t.small[k].push_back({{M.m12, M.m13, M.m14}, small(M.m0), small(M.m8), small(M.m5), 0, {byte(M.m3), byte(M.m7), byte(M.m11), 255}});
            }
        t.inst = {};
    }
}

void TrackScene::fillTrees(const TreeType& tt, int pass, int level, const std::vector<gfx::SmallInstance>& v) const {
    const int n = tt.count[pass][level] = (int)v.size(), size = (int)sizeof(gfx::SmallInstance);
    if (!n) return;
    unsigned& vbo = tt.small[pass][level];
    int& room = tt.room[pass][level];
    if (n > room) room = std::min(n + n / 4 + 64, std::max(tt.total, n));
    if (!vbo) vbo = rlLoadVertexBuffer(nullptr, room * size, true);
    gfx::streamBuffer(vbo, v.data(), n * size, room * size);
}

void TrackScene::drawTreesNear(gfx::Renderer& r) const {
    const float f = std::pow(nearReach_, 0.6f) * treeReach_, kEnd[4] = {98.0f * f, 164.0f * f, 253.0f * f, 365.0f * f}, kZone = kEnd[3] + kWideMove;
    const float kFar = 3200.0f * farReach_, kBush = 500.0f * std::sqrt(nearReach_);
    TreeType::Look now{true, r.cameraPosition(), r.viewMatrix(), r.viewAngles(), nearReach_ * treeReach_, farReach_, stretch_};
    // how much of its margin a gathering has used up (1: all)
    auto used = [&](const TreeType::Look& l, float move, float turn) {
        if (!l.valid || l.near != now.near || l.far != now.far) return 1e9f;
        float gone = 0;  // stretches since: what it left out is hidden from one either side
        if (l.stretch >= 0) {
            if (now.stretch < 0) return 1e9f;
            const int n = hidden_.count(), d = std::abs(l.stretch - now.stretch);
            if (std::min(d, n - d) > 1) return 1e9f;
            gone = d ? 0.6f : 0;
        }
        const Matrix &a = l.view, &b = now.view;
        const float trace = a.m0 * b.m0 + a.m1 * b.m1 + a.m2 * b.m2 + a.m4 * b.m4 + a.m5 * b.m5 + a.m6 * b.m6 + a.m8 * b.m8 + a.m9 * b.m9 + a.m10 * b.m10;
        const float angle = std::acos(std::clamp(0.5f * (trace - 1), -1.0f, 1.0f)) + std::max(std::fabs(l.angles.x - now.angles.x), std::fabs(l.angles.y - now.angles.y));
        return std::max({gone, Vector3Distance(l.at, now.at) / move, angle / turn});
    };
    // the tiles in view, with the margin round it, nearest first (they hide the others)
    auto look = [&](std::vector<std::pair<float, int>>& out, float move, float turn, float from, float to) {
        out.clear();
        for (size_t i = 0; i < treeTiles_.size(); ++i) {
            const BoundingBox& b = treeTiles_[i].box;
            const float d = boxDistance(b, now.at);
            if (d < from || d > to) continue;
            const Vector3 c = Vector3Scale(Vector3Add(b.min, b.max), 0.5f), h = Vector3Scale(Vector3Subtract(b.max, b.min), 0.5f);
            const float m = move + turn * Vector3Distance(c, now.at);
            if (r.inView(c, {h.x + m, h.y + m, h.z + m}) && !treeHidden(c, h)) out.push_back({d, (int)i});
        }
        std::sort(out.begin(), out.end());
    };
    bool haveClose = false, haveWide = false;
    // the wide gatherings are spread over the frames: besides those that must be, the one most in need of it
    int next = -1;
    float most = 0.5f;
    for (size_t k = 0; k < treeTypes_.size(); ++k)
        if (treeTypes_[k].total)
            if (const float u = used(treeTypes_[k].look[1], kWideMove, kWideTurn); u > most && u < 1) most = u, next = (int)k;
    for (size_t k = 0; k < treeTypes_.size(); ++k) {
        const TreeType& tt = treeTypes_[k];
        if (!tt.total) continue;
        const bool wide = (int)k == next || used(tt.look[1], kWideMove, kWideTurn) >= 1;
        if (wide) {
            if (!haveWide) haveWide = true, look(wide_, kWideMove, kWideTurn, kZone, kFar);
            tt.look[1] = now;
            pick_[4].clear();
            for (const auto& [d, i] : wide_) {
                const auto& list = treeTiles_[i].small[k];
                if (d > kZone && !(tt.bush && d > kBush)) pick_[4].insert(pick_[4].end(), list.begin(), list.end());
            }
            fillTrees(tt, 0, 4, pick_[4]);
        }
        if (wide || used(tt.look[0], kNearMove, kNearTurn) >= 1) {
            if (!haveClose) haveClose = true, look(close_, kNearMove, kNearTurn, 0, kZone + kWideMove);
            tt.look[0] = now;
            for (int l = 0; l < 4; ++l) pick_[l].clear();
            for (const auto& [d, i] : close_) {
                const TreeTile& t = treeTiles_[i];
                if (t.small[k].empty() || boxDistance(t.box, tt.look[1].at) > kZone) continue;  // (that tile is among the flat ones)
                for (const gfx::SmallInstance& in : t.small[k]) {
                    const float away = std::hypot(in.at.x - now.at.x, in.at.z - now.at.z), h = in.h / 1024.0f, m = kNearMove + kNearTurn * away;
                    if (!r.inView({in.at.x, in.at.y + h, in.at.z}, {1.3f * h + m, h + m, 1.3f * h + m})) continue;
                    if (treeHidden({in.at.x, in.at.y + h, in.at.z}, {1.3f * h, h, 1.3f * h})) continue;
                    // (the third step can be seen: not all of a wood at once)
                    const float jitter = 0.9f + 0.2f / 31 * (in.tint[0] & 31);
                    pick_[away < kEnd[0] ? 0 : away < kEnd[1] ? 1 : away < kEnd[2] * jitter ? 2 : 3].push_back(in);
                }
            }
            for (int l = 0; l < 4; ++l) fillTrees(tt, 0, l, pick_[l]);
        }
    }
    // level by level, so that the near ones hide the others
    static const int kMesh[5] = {0, 3, 5, 1, 4};
    for (int l = 0; l < 5; ++l) {
        // (a level must have become the next before the first tree can go over to that)
        const float end = l < 2 ? kEnd[l] - kNearMove : kEnd[3], start = l == 3 ? kEnd[2] * 1.1f + kNearMove : 0.62f * end;
        const Vector2 morph = l == 2 || l == 4 ? Vector2{1e6f, 1.0f} : Vector2{start, 1.0f / std::max(end - start, 1.0f)};
        for (const TreeType& tt : treeTypes_)
            if (tt.count[0][l]) r.drawInstanced(tt.lod[kMesh[l]], treeMat_, tt.small[0][l], tt.count[0][l], morph);
    }
}

// pass 0: the camera's view; 1: the near shadow cascade; 2: the far one.
void TrackScene::drawTrees(gfx::Renderer& r, int pass, int slice, int slices) const {
    if (noTrees_) return;
    if (!pass) return drawTreesNear(r);
    const Vector3 cam = r.cameraPosition(), sun = r.sun().dir;
    const float kFar = 3200.0f * farReach_, kBush = 160.0f * std::sqrt(nearReach_);
    seen_.clear();
    for (size_t i = 0; i < treeTiles_.size(); ++i) {
        const TreeTile& t = treeTiles_[i];
        if (!r.inShadowView(t.box)) continue;
        const float d = boxDistance(t.box, cam);
        if (pass == 2 || d <= kFar) seen_.push_back({pass == 2 || d > kBush ? 2 : 0, (int)i});  // 2: no bushes
    }
    for (size_t k = 0; k < treeTypes_.size(); ++k) {
        const TreeType& tt = treeTypes_[k];
        if (!tt.total || (int)(k % slices) != slice) continue;
        unsigned long long key = 1469598103934665603ull;
        auto has = [&](const std::pair<int, int>& s) { return !treeTiles_[s.second].small[k].empty() && !(tt.bush && s.first); };
        for (const auto& s : seen_)
            if (has(s)) key = (key ^ (unsigned long long)(s.second + 1)) * 1099511628211ull;
        if (tt.key[pass] != key) {
            tt.key[pass] = key;
            pick_[0].clear();
            for (const auto& s : seen_)
                if (has(s)) pick_[0].insert(pick_[0].end(), treeTiles_[s.second].small[k].begin(), treeTiles_[s.second].small[k].end());
            fillTrees(tt, pass, 0, pick_[0]);
        }
        // the caster is pushed back along the light by most of the crown's radius: its shadow on the ground stays where it
        // is, but the crossed cards no longer stripe the very tree they stand for
        r.drawShadowInstanced(tt.lod[2], tt.small[pass][0], tt.count[pass][0], treeAtlas_.id, treeMat_.alphaCut, Vector3Scale(sun, (tt.bush ? -0.4f : -0.75f) * tt.radius));
    }
}
#else
// pass 0: the camera's view; 1: the near shadow cascade; 2: the far one.
void TrackScene::drawTrees(gfx::Renderer& r, int pass, int slice, int slices) const {
    if (noTrees_) return;
    const Vector3 cam = r.cameraPosition();
    const float kFull = 105.0f * nearReach_, kMid = 0, kFlat = 1e9f;
    const float kFar = 3200.0f * farReach_, kBush = (pass ? 160.0f : 500.0f) * std::sqrt(nearReach_);
    // the tiles that matter
    seen_.clear();
    for (size_t i = 0; i < treeTiles_.size(); ++i) {
        const TreeTile& t = treeTiles_[i];
        if (pass == 0 ? !r.inView(t.box) : !r.inShadowView(t.box)) continue;
        const float d = boxDistance(kMid > 0 ? t.box : t.lodBox, cam);  // (0 inside it)
        if (d > kFar && pass != 2) continue;
        int flags = pass == 2 ? 3 : (d > kFlat ? 8 : d > std::max(kFull, kMid) ? 1 : d > kFull ? 4 : 0) | (d > kBush ? 2 : 0);  // 1: coarse, 4: between, 8: flat, 2: no bushes
        seen_.push_back({flags, (int)i});
    }
    bool sorted = false;
    const Vector3 sun = r.sun().dir;
    unsigned long long key = 1469598103934665603ull;
    auto mix = [&](unsigned long long v) { key = (key ^ v) * 1099511628211ull; };
    for (const auto& [flags, i] : seen_) mix((unsigned long long)i << 8 | (unsigned)flags);
    if (pass)
        for (float v : {sun.x, sun.y, sun.z}) mix((unsigned long long)(long long)(v * 1e6f));
    for (size_t k = 0; k < treeTypes_.size(); ++k) {
        const TreeType& tt = treeTypes_[k];
        if (!tt.total || (int)(k % slices) != slice) continue;
        if (tt.key[pass] != key) {
            tt.key[pass] = key;
            gather_[0].clear();
            gather_[1].clear();
            gather_[2].clear();
            gather_[3].clear();
            if (pass == 0 && !sorted) {  // the nearer ones hide the others
                sorted = true;
                std::sort(seen_.begin(), seen_.end(), [&](const auto& a, const auto& b) { return boxDistance(treeTiles_[a.second].box, cam) < boxDistance(treeTiles_[b.second].box, cam); });
            }
            for (const auto& [flags, i] : seen_) {
                const auto& list = treeTiles_[i].inst[k];
                if (list.empty() || (tt.bush && (flags & 2))) continue;
                // (the shadows have one simple mesh of their own)
                auto& out = gather_[pass || (flags & 1) ? 1 : flags & 4 ? 2 : flags & 8 ? 3 : 0];
                out.insert(out.end(), list.begin(), list.end());
            }
            if (pass) {
                // the caster is pushed back along the light by most of the crown's radius: its shadow on the ground stays where it
                // is, but the crossed cards no longer stripe the very tree they stand for
                const Vector3 away = Vector3Scale(sun, tt.bush ? -0.4f * tt.radius : -0.75f * tt.radius);
                for (Matrix& m : gather_[1]) {  // (transposed: column 3 is the position, m5 the height)
                    m.m3 += away.x * m.m5;
                    m.m7 += away.y * m.m5;
                    m.m11 += away.z * m.m5;
                }
            }
            for (int lod = 0; lod < 4; ++lod) {
                const int n = tt.held[pass][lod] = (int)gather_[lod].size();
                if (n) gfx::streamBuffer(tt.vbo[pass][lod], gather_[lod].data(), n * (int)sizeof(Matrix), tt.total * (int)sizeof(Matrix));
            }
        }
        for (int lod : {0, 2, 1, 3}) {
            const int n = tt.held[pass][lod];
            if (!n) continue;
            if (pass == 0) r.drawInstanced(tt.lod[lod > 1 ? lod + 1 : lod], treeMat_, tt.vbo[pass][lod], n);
            else r.drawShadowInstanced(tt.lod[2], tt.vbo[pass][lod], n, treeAtlas_.id, treeMat_.alphaCut);
        }
    }
}
#endif
