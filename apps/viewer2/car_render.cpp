#include "car_render.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "mini_json.hpp"
#include "raymath.h"
#include "track_scene.hpp"

namespace {

// The sidewalls in each compound's colour, by wheel model file and look; freed with the last car that has its own meshes.
std::map<std::pair<std::string, int>, Texture2D> sidewalls;
int sidewallUsers = 0;

Vector3 W2(rr::Vec2 v) { return {v.x, 0, -v.y}; }

// A basis (columns: x, y, z, origin) as a raylib matrix (which keeps them row by row).
Matrix basis(Vector3 x, Vector3 y, Vector3 z, Vector3 o) {
    Matrix m{};
    m.m0 = x.x; m.m1 = x.y; m.m2 = x.z;
    m.m4 = y.x; m.m5 = y.y; m.m6 = y.z;
    m.m8 = z.x; m.m9 = z.y; m.m10 = z.z;
    m.m12 = o.x; m.m13 = o.y; m.m14 = o.z;
    m.m15 = 1;
    return m;
}

}  // namespace

bool CarRender::loadPart(const std::string& file, const Finish& paint, int liveryMaterial, std::vector<Part>* out, bool wheel,
                         float wheelRadius, std::string* err, std::vector<Part>* steerOut, int steerMaterial) {
    Model m = LoadModel(file.c_str());
    if (m.meshCount == 0) {
        if (err) *err = "cannot load " + file;
        return false;
    }
    models_.push_back(m);
    for (int i = 0; i < m.meshCount; ++i) {
        const Mesh& src = m.meshes[i];
        const int mi = m.meshMaterial[i];
        Texture2D tex = m.materials[mi].maps[MATERIAL_MAP_ALBEDO].texture;
        if (mi == liveryMaterial && !liveryFile_.empty()) {
            // a repaint (livery.png next to car.json) in place of the embedded paint, shared by the body and the flap
            if (!liveryTex_.id) {
                Image img = LoadImage(liveryFile_.c_str());
                if (img.data) {
                    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8);  // paint is opaque
                    liveryTex_ = LoadTextureFromImage(img);
                    GenTextureMipmaps(&liveryTex_);
                    SetTextureFilter(liveryTex_, TEXTURE_FILTER_ANISOTROPIC_16X);
                }
                UnloadImage(img);
            }
            if (liveryTex_.id) tex = liveryTex_;
        } else if (tex.id) {
            GenTextureMipmaps(&tex);
            SetTextureFilter(tex, TEXTURE_FILTER_ANISOTROPIC_16X);
        }
        // the wheels split into tyre (outer) and rim (inner) by distance from the axle
        gfx::MeshBuilder mb[2];
        std::vector<int> made[2];  // the model's vertices in each, so that triangles share them
        const bool tread = wheel && tex.width == 1024 && tex.height == 256;  // the one part that may wear a normal map
        const int tris = src.indices ? src.triangleCount : src.vertexCount / 3;
        for (int t = 0; t < tris; ++t) {
            int id[3];
            for (int k = 0; k < 3; ++k) id[k] = src.indices ? src.indices[t * 3 + k] : t * 3 + k;
            int which = 0;
            if (wheel) {
                float r = 0;
                for (int k : id) r += std::hypot(src.vertices[k * 3 + 1], src.vertices[k * 3 + 2]) / 3;
                which = r > 0.74f * wheelRadius ? 0 : 1;
            }
            gfx::MeshBuilder& b = mb[which];
            if (b.reserve(3) || made[which].empty()) made[which].assign(src.vertexCount, -1);
            int at[3];
            for (int c = 0; c < 3; ++c) {
                const int k = id[c];
                int& n = made[which][k];
                if (n < 0 || tread) {
                    gfx::Vertex v{};
                    v.p = {src.vertices[k * 3], src.vertices[k * 3 + 1], src.vertices[k * 3 + 2]};
                    v.n = src.normals ? Vector3{src.normals[k * 3], src.normals[k * 3 + 1], src.normals[k * 3 + 2]} : Vector3{0, 1, 0};
                    v.uv = src.texcoords ? Vector2{src.texcoords[k * 2], src.texcoords[k * 2 + 1]} : Vector2{0, 0};
                    v.c[0] = v.c[1] = v.c[2] = v.c[3] = 255;
                    if (!tread) {  // (no normal map: any tangent across the normal will do)
                        const Vector3 t = std::fabs(v.n.x) < 0.9f ? Vector3CrossProduct(v.n, {1, 0, 0}) : Vector3Scale(Vector3CrossProduct({0, 0, 1}, v.n), v.n.x < 0 ? -1.0f : 1.0f);
                        const Vector3 u = Vector3Normalize(t);
                        v.t = {u.x, u.y, u.z, 1};
                    }
                    n = b.add(v);
                }
                at[c] = n;
            }
            b.tri(at[0], at[1], at[2]);
        }
        for (int which = 0; which < 2; ++which) {
            if (!wheel && which == 1) break;
            // the finish of this part
            float rough = 0.35f, metal = 0.1f, cc = 0.6f, ccRough = 0.05f;
            if (wheel) {
                if (which == 0) rough = 0.82f, metal = 0.0f, cc = 0.0f;   // rubber
                else rough = 0.28f, metal = 0.85f, cc = 0.0f;             // magnesium rims
            } else if (mi == liveryMaterial) {
                rough = paint.roughness, metal = paint.metalness, cc = paint.clearcoat, ccRough = paint.clearcoatRoughness;
            }
            // the paint's finish rides on the material's multipliers (setFinish), so the livery sets are neutral
            const bool paintPart = !wheel && mi == liveryMaterial;
            auto* set = new gfx::TextureSet(paintPart ? gfx::flatTextureSet(tex, 1.0f, 1.0f) : gfx::flatTextureSet(tex, rough, metal));
            sets_.push_back(set);
            for (Mesh& mesh : mb[which].build()) {
                Part p;
                p.mesh = mesh;
                p.set = set;
                p.livery = !wheel && mi == liveryMaterial;
                if (wheel) p.tyre = tex.width == 1024 && tex.height == 1024 ? 1 : tex.width == 1024 && tex.height == 256 ? 2 : 0;
                p.mat.layer[0] = set;
                if (paintPart) p.mat.roughness = rough, p.mat.metalness = metal;
                p.mat.clearcoat = cc;
                p.mat.clearcoatRoughness = ccRough;
                p.mat.normalStrength = 0.0f;
                (steerOut && mi == steerMaterial ? steerOut : out)->push_back(p);
            }
        }
    }
    return true;
}

void CarRender::makeCoarse(std::vector<Part>& parts) {
    constexpr float kCell = 0.02f;
    typedef std::array<int, 3> Cell;
    std::map<Cell, Vector3> where;  // each cell's one vertex position, the same for all the parts, so that no cracks open
    for (Part& p : parts) {
        const Mesh& m = p.mesh;
        std::map<std::array<int, 8>, int> seen;  // cell, normal, uv
        std::vector<Cell> cell(m.vertexCount);
        std::vector<int> to(m.vertexCount);
        std::vector<gfx::Vertex> v;
        for (int i = 0; i < m.vertexCount; ++i) {
            const Vector3 q = ((const Vector3*)m.vertices)[i], n = ((const Vector3*)m.normals)[i];
            const Vector2 uv = ((const Vector2*)m.texcoords)[i];
            const auto r = [](float x) { return (int)std::lround(x); };
            const Cell c = cell[i] = {r(q.x / kCell), r(q.y / kCell), r(q.z / kCell)};
            const auto [it, isNew] = seen.try_emplace({c[0], c[1], c[2], r(n.x * 3), r(n.y * 3), r(n.z * 3), r(uv.x * 64), r(uv.y * 64)}, (int)v.size());
            if (isNew) {
                gfx::Vertex w{};
                w.p = where.try_emplace(c, q).first->second;
                w.n = n;
                w.uv = uv;
                w.t = ((const Vector4*)m.tangents)[i];
                w.c[0] = w.c[1] = w.c[2] = w.c[3] = 255;
                v.push_back(w);
            }
            to[i] = it->second;
        }
        gfx::MeshBuilder mb;
        for (const gfx::Vertex& w : v) mb.add(w);
        int kept = 0;
        for (int t = 0; t < m.triangleCount; ++t) {
            const unsigned short* i = m.indices + 3 * t;
            if (cell[i[0]] == cell[i[1]] || cell[i[1]] == cell[i[2]] || cell[i[0]] == cell[i[2]]) continue;
            mb.tri(to[i[0]], to[i[1]], to[i[2]]);
            ++kept;
        }
        if (kept) p.coarse = mb.build()[0];
    }
}

std::vector<Mesh> CarRender::solidOf(const std::vector<Part>& parts, bool coarse) {
    std::vector<Mesh> out;
    std::vector<Vector3> v;
    std::vector<unsigned short> idx;
    std::map<std::array<float, 3>, int> seen;
    auto flush = [&]() {
        if (idx.empty()) return;
        Mesh m{};
        m.vertexCount = (int)v.size();
        m.triangleCount = (int)idx.size() / 3;
        m.vertices = (float*)MemAlloc((unsigned)(v.size() * sizeof(Vector3)));
        m.indices = (unsigned short*)MemAlloc((unsigned)(idx.size() * 2));
        std::copy(v.begin(), v.end(), (Vector3*)m.vertices);
        std::copy(idx.begin(), idx.end(), m.indices);
        UploadMesh(&m, false);
        out.push_back(m);
        v.clear(), idx.clear(), seen.clear();
    };
    for (const Part& p : parts) {
        const Mesh& from = coarse ? p.coarse : p.mesh;
        for (int t = 0; t < from.triangleCount; ++t) {
            if (v.size() + 3 > 65535) flush();
            for (int k = 0; k < 3; ++k) {
                const float* q = from.vertices + 3 * from.indices[t * 3 + k];
                const auto [it, isNew] = seen.try_emplace({q[0], q[1], q[2]}, (int)v.size());
                if (isNew) v.push_back({q[0], q[1], q[2]});
                idx.push_back((unsigned short)it->second);
            }
        }
    }
    flush();
    return out;
}

bool CarRender::load(const std::string& dir, const Finish& paint, std::string* err) {
    char* text = LoadFileText((dir + "/car.json").c_str());
    if (!text) {
        if (err) *err = "cannot read " + dir + "/car.json";
        return false;
    }
    mjson::Value j = mjson::parse(text);
    UnloadFileText(text);
    const char* names[4] = {"FL", "FR", "RL", "RR"};
    for (int i = 0; i < 4; ++i) {
        const mjson::Value& w = j["wheels"][names[i]];
        wheels_[i].hub = {(float)w["hub"][0].num(), (float)w["hub"][1].num(), (float)w["hub"][2].num()};
        wheels_[i].radius = (float)w["radius"].num(0.36);
        wheels_[i].front = i < 2;
        wheels_[i].mirrored = w["mirrored"].type == mjson::Value::Bool && w["mirrored"].b;
    }
    wheelbase_ = wheels_[0].hub.z - wheels_[2].hub.z;
    track_ = wheels_[0].hub.x - wheels_[1].hub.x;
    // the livery: the source material named in car.json, after raylib's default material 0
    int livery = -1;
    const mjson::Value& mats = j["materials"];
    for (size_t k = 0; k < mats.size(); ++k)
        if (mats[k].str() == j["source_material"].str()) livery = (int)k + 1;
    // the steering wheel is the body's "Wheel1" material (the cockpit's own texture)
    int steerMat = -1;
    for (size_t k = 0; k < mats.size(); ++k)
        if (mats[k].str().rfind("Wheel1Mtl", 0) == 0) steerMat = (int)k + 1;
    liveryFile_ = FileExists((dir + "/livery.png").c_str()) ? dir + "/livery.png" : std::string();
    // every model of the pack has the same wheels, so only the Mercedes' folder carries them
    const auto wheelFile = [&](const char* name) {
        const std::string own = dir + "/" + name;
        return FileExists(own.c_str()) ? own : dir + "/../f1_2013_02/" + name;
    };
    if (!loadPart(dir + "/body.glb", paint, livery, &body_parts_, false, 0, err, &steer_parts_, steerMat) ||
        !loadPart(wheelFile_[0] = wheelFile("wheel_front.glb"), paint, -1, &wheel_parts_[0], true, wheels_[0].radius, err) ||
        !loadPart(wheelFile_[1] = wheelFile("wheel_rear.glb"), paint, -1, &wheel_parts_[1], true, wheels_[2].radius, err))
        return false;
    if (liveryFile_.empty() && FileExists((dir + "/livery_default.png").c_str()) && FileExists((dir + "/livery_mask.png").c_str())) {
        paintBase_ = LoadImage((dir + "/livery_default.png").c_str());
        paintMask_ = LoadImage((dir + "/livery_mask.png").c_str());
        if (paintBase_.data && paintMask_.data && paintBase_.width == paintMask_.width && paintBase_.height == paintMask_.height) {
            ImageFormat(&paintBase_, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
            ImageFormat(&paintMask_, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        } else {
            UnloadImage(paintBase_);
            UnloadImage(paintMask_);
            paintBase_ = paintMask_ = {};
        }
    }
    // the DRS flap: its own file, whose node sits at the hinge (raylib bakes that into the
    // vertices, so the flap loads closed, in the body's frame)
    const mjson::Value& drs = j["drs"];
    if (drs.type == mjson::Value::Object) {
        drsPivot_ = {(float)drs["pivot"][0].num(), (float)drs["pivot"][1].num(), (float)drs["pivot"][2].num()};
        drsAxis_ = {(float)drs["axis"][0].num(1), (float)drs["axis"][1].num(), (float)drs["axis"][2].num()};
        drsMax_ = (float)drs["max_angle_deg"].num() * DEG2RAD;
        int drsLivery = -1;
        for (size_t k = 0; k < drs["materials"].size(); ++k)
            if (drs["materials"][k].str() == j["source_material"].str()) drsLivery = (int)k + 1;
        if (!loadPart(dir + "/" + drs["file"].str(), paint, drsLivery, &drs_parts_, false, 0, err)) return false;
    }
    const std::vector<Part>* const from[kSolids] = {&body_parts_, &steer_parts_, &drs_parts_, &wheel_parts_[0], &wheel_parts_[1]};
    for (auto* list : {&body_parts_, &steer_parts_, &drs_parts_, &wheel_parts_[0], &wheel_parts_[1]}) makeCoarse(*list);
    for (int k = 0; k < kSolids; ++k) solid_[k] = solidOf(*from[k], false), solidCoarse_[k] = solidOf(*from[k], true);
    ++sidewallUsers;
    return true;
}

void CarRender::shareFrom(const CarRender& src) {
    origin_ = const_cast<CarRender*>(src.origin_);
    body_parts_ = src.body_parts_;
    steer_parts_ = src.steer_parts_;
    drs_parts_ = src.drs_parts_;
    drsPivot_ = src.drsPivot_;
    drsAxis_ = src.drsAxis_;
    drsMax_ = src.drsMax_;
    wheel_parts_[0] = src.wheel_parts_[0];
    wheel_parts_[1] = src.wheel_parts_[1];
    for (int k = 0; k < kSolids; ++k) solid_[k] = src.solid_[k], solidCoarse_[k] = src.solidCoarse_[k];
    for (int i = 0; i < 4; ++i) wheels_[i] = src.wheels_[i];
    wheelbase_ = src.wheelbase_;
    track_ = src.track_;
    steerHub_ = src.steerHub_;
    steerAxis_ = src.steerAxis_;
    owner_ = false;
}

gfx::TextureSet* CarRender::paintSet(Color c) {
    if (!paintBase_.data) return nullptr;
    const uint32_t key = (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b;
    auto it = paintSets_.find(key);
    if (it != paintSets_.end()) return it->second;
    Image img = ImageCopy(paintBase_);
    unsigned char* px = (unsigned char*)img.data;
    const unsigned char* mk = (const unsigned char*)paintMask_.data;
    const unsigned char col[3] = {c.r, c.g, c.b};
    const unsigned char black[3] = {18, 18, 20};
    for (int i = 0, n = img.width * img.height; i < n; ++i) {
        const int team = mk[3 * i], plain = mk[3 * i + 1];   // red: the team colour; green: plain black
        if (!team && !plain) continue;
        for (int k = 0; k < 3; ++k) {
            const int to = plain ? black[k] : col[k];
            px[3 * i + k] = (unsigned char)(to);
        }
    }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_16X);
    auto* set = new gfx::TextureSet(gfx::flatTextureSet(t, 1.0f, 1.0f));
    paintSets_[key] = set;
    return set;
}

void CarRender::setPaint(Color c) {
    gfx::TextureSet* s = origin_->paintSet(c);
    if (!s) return;
    for (auto* list : {&body_parts_, &drs_parts_})
        for (Part& p : *list)
            if (p.livery) p.mat.layer[0] = s;
}

void CarRender::setFinish(const Finish& f) {
    for (auto* list : {&body_parts_, &drs_parts_})
        for (Part& p : *list)
            if (p.livery) {
                p.mat.roughness = f.roughness, p.mat.metalness = f.metalness;
                p.mat.clearcoat = f.clearcoat, p.mat.clearcoatRoughness = f.clearcoatRoughness;
            }
}

void CarRender::clearPaint() {
    for (auto* list : {&body_parts_, &drs_parts_})
        for (Part& p : *list)
            if (p.livery) p.mat.layer[0] = p.set;
}

namespace {

// The sidewall's yellow (the ring, PIRELLI, P ZERO) in another colour, keeping its shading and edges.
void recolourLetters(Image& img, Color to) {
    unsigned char* px = (unsigned char*)img.data;
    for (int i = 0, n = img.width * img.height; i < n; ++i) {
        unsigned char* p = px + 4 * i;
        const int mx = std::max({(int)p[0], (int)p[1], (int)p[2]});
        if (mx < 40) continue;
        const int yellow = std::min((int)p[0], (int)p[1]) - p[2];        // r and g high, b low
        const float w = std::clamp((yellow - 40) / 120.0f, 0.0f, 1.0f);
        if (w <= 0 || std::abs((int)p[0] - (int)p[1]) > 0.35f * mx) continue;
        const float k = mx / 255.0f;
        p[0] = (unsigned char)(p[0] + (to.r * k - p[0]) * w);
        p[1] = (unsigned char)(p[1] + (to.g * k - p[1]) * w);
        p[2] = (unsigned char)(p[2] + (to.b * k - p[2]) * w);
    }
}

// A grooved tread, one tile = a quarter turn of the tyre by its width: height -> normal map and AO.
// Wet: five grooves round the tyre cut across by slanted channels; intermediate: three, shallower.
void treadMaps(int look, Image* normal, Image* orm) {
    const int N = 1024;
    const bool wet = look == 4;
    const int rounds = wet ? 5 : 3;
    const float depth = wet ? 1.0f : 0.55f;
    std::vector<float> h(N * N);
    auto smooth = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float u = (x + 0.5f) / N, v = (y + 0.5f) / N;   // u round the tyre, v across it
            const float k = v * (rounds + 1);
            const float d1 = std::abs(k - std::round(k)) / (rounds + 1);   // across-distance to a round groove
            const float g1 = (k > 0.5f && k < rounds + 0.5f) ? 1 - smooth(0.010f, 0.026f, d1) : 0.0f;
            // slanted channels, alternating direction either side of the middle
            const float slant = v < 0.5f ? 1.0f : -1.0f;
            float t = u * (wet ? 4.0f : 3.0f) + slant * v * 1.6f;
            t -= std::floor(t);
            const float d2 = std::min(t, 1 - t) / (wet ? 4.0f : 3.0f);
            const float g2 = (v > 0.07f && v < 0.93f) ? 1 - smooth(0.006f, 0.017f, d2) : 0.0f;
            h[y * N + x] = 1.0f - depth * std::max(g1, g2);
        }
    *normal = GenImageColor(N, N, Color{128, 128, 255, 255});
    *orm = GenImageColor(N, N, Color{255, 217, 0, 255});
    unsigned char* np = (unsigned char*)normal->data;
    unsigned char* op = (unsigned char*)orm->data;
    const float strength = 7.0f;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const auto H = [&](int xx, int yy) { return h[((yy + N) % N) * N + ((xx + N) % N)]; };
            const float dx = (H(x + 1, y) - H(x - 1, y)) * strength, dy = (H(x, y + 1) - H(x, y - 1)) * strength;
            Vector3 n = Vector3Normalize({-dx, -dy, 1});
            unsigned char* q = np + 4 * (y * N + x);
            q[0] = (unsigned char)((n.x * 0.5f + 0.5f) * 255);
            q[1] = (unsigned char)((n.y * 0.5f + 0.5f) * 255);
            q[2] = (unsigned char)((n.z * 0.5f + 0.5f) * 255);
            unsigned char* o = op + 4 * (y * N + x);
            o[0] = (unsigned char)(255 * (0.35f + 0.65f * h[y * N + x]));   // ambient occlusion: dark in the grooves
        }
}

}  // namespace

int CarRender::tyreLook(int compound) {
    switch (compound) {
        case RR_TIRE_SOFT: return 1;
        case RR_TIRE_HARD: return 2;
        case 4: return 3;   // intermediate
        case 5: return 4;   // wet
        default: return 0;  // medium
    }
}

gfx::TextureSet* CarRender::tyreSet(int kind, int role, int look, const gfx::TextureSet* base) {
    const int key = (kind << 12) | (role << 8) | look;
    auto it = tyreSets_.find(key);
    if (it != tyreSets_.end()) return it->second;
    auto* set = new gfx::TextureSet(*base);   // shares the base's other textures
    if (role == 1) {
        static const Color letters[] = {{0, 0, 0, 0}, {222, 28, 36, 255}, {244, 244, 244, 255}, {30, 175, 75, 255}, {30, 110, 235, 255}};
        Texture2D& t = sidewalls[{wheelFile_[kind], look}];
        if (!t.id) {
            Image img = LoadImageFromTexture(base->albedo);
            recolourLetters(img, letters[look]);
            t = LoadTextureFromImage(img);
            UnloadImage(img);
            GenTextureMipmaps(&t);
            SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_16X);
        }
        set->albedo = t;
    } else if (role == 2 && look >= 3) {
        Image n, o;
        treadMaps(look, &n, &o);
        set->normal = LoadTextureFromImage(n);
        set->orm = LoadTextureFromImage(o);
        UnloadImage(n);
        UnloadImage(o);
        for (Texture2D* t : {&set->normal, &set->orm}) {
            GenTextureMipmaps(t);
            SetTextureFilter(*t, TEXTURE_FILTER_ANISOTROPIC_16X);
            tyreTex_.push_back(*t);
        }
    }
    tyreSets_[key] = set;
    return set;
}

void CarRender::prepareTyres() {
    for (int kind = 0; kind < 2; ++kind)
        for (const Part& p : wheel_parts_[kind])
            if (p.tyre == 1)
                for (int look : {1, 2}) origin_->tyreSet(kind, 1, look, p.set);
}

void CarRender::setLook(int look) {
    if (look == look_) return;
    look_ = look;
    for (int kind = 0; kind < 2; ++kind)
        for (Part& p : wheel_parts_[kind]) {
            if (!p.tyre) continue;
            const gfx::TextureSet* s = p.set;
            if (look != 0 && (p.tyre == 1 || look >= 3)) s = origin_->tyreSet(kind, p.tyre, look, p.set);
            p.mat.layer[0] = s;
            p.mat.normalStrength = p.tyre == 2 && look >= 3 ? 1.0f : 0.0f;
        }
}

void CarRender::unload() {
    if (!owner_) {
        body_parts_.clear();
        steer_parts_.clear();
        drs_parts_.clear();
        wheel_parts_[0].clear();
        wheel_parts_[1].clear();
        for (auto& s : solid_) s.clear();
        for (auto& s : solidCoarse_) s.clear();
        return;
    }
    for (auto* list : {&body_parts_, &steer_parts_, &drs_parts_, &wheel_parts_[0], &wheel_parts_[1]}) {
        for (Part& p : *list) {
            UnloadMesh(p.mesh);
            if (p.coarse.vaoId) UnloadMesh(p.coarse);
        }
        list->clear();
    }
    for (auto& kv : tyreSets_) delete kv.second;
    tyreSets_.clear();
    for (Texture2D& t : tyreTex_) UnloadTexture(t);
    tyreTex_.clear();
    for (auto* set : {&solid_, &solidCoarse_})
        for (auto& s : *set) {
            for (Mesh& m : s) UnloadMesh(m);
            s.clear();
        }
    if (!wheelFile_[0].empty() && --sidewallUsers == 0) {
        for (auto& kv : sidewalls) UnloadTexture(kv.second);
        sidewalls.clear();
    }
    wheelFile_[0].clear();
    for (auto& kv : paintSets_) {
        gfx::unloadTextureSet(*kv.second);
        delete kv.second;
    }
    paintSets_.clear();
    UnloadImage(paintBase_);
    UnloadImage(paintMask_);
    paintBase_ = paintMask_ = {};
    if (liveryTex_.id) UnloadTexture(liveryTex_);
    liveryTex_ = {};
    for (gfx::TextureSet* s : sets_) {
        UnloadTexture(s->normal);
        UnloadTexture(s->orm);
        delete s;
    }
    sets_.clear();
    for (Model& m : models_) UnloadModel(m);
    models_.clear();
}

void CarRender::update(const rr::Car& car, const rr::Track& track, const TrackScene& scene, float dt) {
    const rr::CarState& st = car.state;
    const rr::Vec2 f2 = rr::fromAngle(st.yaw), l2 = rr::perpLeft(f2);
    // the road (or ground) under each tyre
    auto groundAt = [&](rr::Vec2 p) {
        rr::TrackLoc loc = track.locate(p, hint_, 40);
        hint_ = loc.idx;
        if (std::fabs(loc.lateral) <= loc.halfWidth + 1.3f) return track.heightAt(loc.s, loc.lateral);
        return scene.groundHeight(p.x, -p.y);
    };
    float h[4];
    for (int i = 0; i < 4; ++i) h[i] = groundAt(st.pos + f2 * wheels_[i].hub.z + l2 * wheels_[i].hub.x);
    const float hf = 0.5f * (h[0] + h[1]), hr = 0.5f * (h[2] + h[3]);
    const float hl = 0.5f * (h[0] + h[2]), hri = 0.5f * (h[1] + h[3]);
    const Vector3 up0 = {0, 1, 0};
    Vector3 F = Vector3Normalize(Vector3Add(Vector3Scale(W2(f2), wheelbase_), Vector3Scale(up0, hf - hr)));
    Vector3 L = Vector3Normalize(Vector3Add(Vector3Scale(W2(l2), track_), Vector3Scale(up0, hl - hri)));
    Vector3 U = Vector3Normalize(Vector3CrossProduct(F, L));
    L = Vector3CrossProduct(U, F);
    Vector3 o = W2(st.pos);
    o.y = 0.25f * (h[0] + h[1] + h[2] + h[3]);
    const Matrix road = basis(L, U, F, o);

    // Suspension: the body chases what the loads ask for on stiff, lightly damped springs.
    const float g = 9.81f;
    const float kPitch = 0.6f * DEG2RAD, kRoll = 0.75f * DEG2RAD;  // per g of braking / cornering
    const float mass = car.phys.mass + std::max(0.0f, st.fuel) * car.phys.fuelDensity;
    float load = 0;
    for (float w : st.wheelLoad) load += w;
    const float tPitch = std::clamp(-st.ax / g * kPitch, -0.06f, 0.06f);
    const float tRoll = std::clamp(st.ay / g * kRoll, -0.08f, 0.08f);
    // downforce and compressions squat the car, crests let it rise (about 1.5 cm per g)
    const float tHeave = load > 0 ? std::clamp(-0.015f * (load / (mass * g) - 1.0f), -0.05f, 0.03f) : 0.0f;
    if (first_) {
        pitch_ = tPitch, roll_ = tRoll, heave_ = tHeave;
        first_ = false;
    }
    const float w = 2 * PI * 2.6f, zeta = 0.45f;
    for (float left = std::min(dt, 0.1f); left > 0; left -= 1.0f / 480) {
        const float h1 = std::min(left, 1.0f / 480);
        vp_ += (w * w * (tPitch - pitch_) - 2 * zeta * w * vp_) * h1;
        vr_ += (w * w * (tRoll - roll_) - 2 * zeta * w * vr_) * h1;
        vh_ += (w * w * (tHeave - heave_) - 2 * zeta * w * vh_) * h1;
        pitch_ += vp_ * h1;
        roll_ += vr_ * h1;
        heave_ += vh_ * h1;
    }
    // body: pitch and roll about a point 0.25 m up, then heave, then onto the road
    const float pivot = 0.25f;
    Matrix susp = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -pivot, 0), MatrixMultiply(MatrixRotateX(pitch_), MatrixRotateZ(roll_))),
                                 MatrixTranslate(0, pivot + heave_, 0));
    body_ = MatrixMultiply(susp, road);

    // The road-wheel angle is small at racing speeds (a couple of degrees in a fast bend),
    // which reads as the car turning more than its wheels do; show it 2.5 times larger, up
    // to about 24 degrees.
    const float visualSteer = std::clamp(st.steerAngle * 2.5f, -0.42f, 0.42f);
    // the steering wheel turns with the road wheels, about 6 times as far: 17 degrees of lock
    // is about 100 degrees at the wheel. A left turn is counter-clockwise for the driver.
    {
        const float a = -std::clamp(st.steerAngle * 6.0f, -1.9f, 1.9f);
        const Vector3 hub = steerHub_, ax = Vector3Normalize(steerAxis_);
        steerM_ = MatrixMultiply(MatrixMultiply(MatrixTranslate(-hub.x, -hub.y, -hub.z), MatrixRotate(ax, a)),
                                 MatrixTranslate(hub.x, hub.y, hub.z));
    }
    // the DRS flap: about its hinge, as far open as the simulated flap is (car.state.drsFlap, 0..1;
    // the race opens it in a zone on request and it closes on the brakes)
    drsOpen_ = std::clamp(car.state.drsFlap, 0.0f, 1.0f);
    {
        const Vector3 p = drsPivot_;
        drsM_ = MatrixMultiply(MatrixMultiply(MatrixTranslate(-p.x, -p.y, -p.z), MatrixRotate(Vector3Normalize(drsAxis_), drsOpen_ * drsMax_)),
                               MatrixTranslate(p.x, p.y, p.z));
    }
    setLook(tyreLook(car.state.compound));
    // wheels: on the road, front ones steered, all spinning with the car's speed
    for (int i = 0; i < 4; ++i) {
        const Wheel& wh = wheels_[i];
        const float spin = wh.mirrored ? -st.wheelRot : st.wheelRot;
        Matrix m = MatrixRotateX(spin);
        if (wh.mirrored) m = MatrixMultiply(m, MatrixRotateY(PI));
        if (wh.front) m = MatrixMultiply(m, MatrixRotateY(visualSteer));
        m = MatrixMultiply(m, MatrixTranslate(wh.hub.x, wh.hub.y, wh.hub.z));
        wheel_[i] = MatrixMultiply(m, road);
    }
}

void CarRender::draw(gfx::Renderer& r) const {
    const bool far = r.pixelSize(origin()) > 0.05f;
    auto part = [&](const Part& p, const Matrix& at) {
        if (!far) r.draw(p.mesh, p.mat, at);
        else if (p.coarse.vaoId) r.draw(p.coarse, p.mat, at);
    };
    for (const Part& p : body_parts_) part(p, body_);
    for (const Part& p : steer_parts_) part(p, MatrixMultiply(steerM_, body_));
    for (const Part& p : drs_parts_) part(p, MatrixMultiply(drsM_, body_));
    for (int i = 0; i < 4; ++i)
        for (const Part& p : wheel_parts_[wheels_[i].front ? 0 : 1]) part(p, wheel_[i]);
}

void CarRender::drawShadow(gfx::Renderer& r) const {
    auto all = [&](int k, const Matrix& at) {
        // (cascade 0 has 5 cm texels)
        for (const Mesh& m : (r.cascade() == gfx::Renderer::kCarCascade ? solid_ : solidCoarse_)[k]) r.drawShadow(m, at);
    };
    all(kBody, body_);
    all(kSteer, MatrixMultiply(steerM_, body_));
    all(kDrs, MatrixMultiply(drsM_, body_));
    for (int i = 0; i < 4; ++i) all(wheels_[i].front ? kWheelF : kWheelR, wheel_[i]);
}
