#include "car_render.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <set>

#include "mini_json.hpp"
#include "parallel.hpp"
#include "raymath.h"
#include "rlgl.h"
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

#if defined(RR_ES3)
void recolourLetters(Image& img, Color to);
const Color kLetters[] = {{0, 0, 0, 0}, {222, 28, 36, 255}, {244, 244, 244, 255}, {30, 175, 75, 255}, {30, 110, 235, 255}};
// The names the packed pictures go by: the material of a model; a sidewall with its letters in a compound's colour.
std::string packedName(const std::string& model, int material) { return model + "#" + std::to_string(material); }
std::string packedSidewall(const std::string& model, int look) { return model + "#sidewall" + std::to_string(look); }
// (for the tool that packs them)
void dumpModelPicture(const std::string& model, int material, Texture2D tex, bool wheel) {
    Image img = LoadImageFromTexture(tex);
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    gfx::dumpPicture(packedName(model, material), img);
    for (int look = 1; wheel && tex.width == 1024 && tex.height == 1024 && look <= 4; ++look) {
        Image c = ImageCopy(img);
        recolourLetters(c, kLetters[look]);
        gfx::dumpPicture(packedSidewall(model, look), c);
        UnloadImage(c);
    }
    UnloadImage(img);
}
#endif

// UnloadModel leaves the pictures that came with the model behind; free them too (several materials can share one).
void unloadModelAndTextures(Model& m) {
    std::set<unsigned> ids = {0, rlGetTextureIdDefault()};
    for (int i = 0; i < m.materialCount; ++i)
        for (int k = 0; k <= MATERIAL_MAP_BRDF; ++k) {
            const Texture2D t = m.materials[i].maps[k].texture;
            if (ids.insert(t.id).second) UnloadTexture(t);
        }
    UnloadModel(m);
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
                    gfx::smoothFilter(liveryTex_, TEXTURE_FILTER_ANISOTROPIC_16X);
                }
                UnloadImage(img);
            }
            if (liveryTex_.id) tex = liveryTex_;
#if defined(RR_ES3)
        } else if (const std::string pack = gfx::packedFile(packedName(file, mi)); !pack.empty()) {
            Texture2D& t = packed_[pack];  // (the flap wears the body's paint, the wheels share theirs)
            if (!t.id) {
                t = gfx::loadPacked(pack);
                gfx::smoothFilter(t, TEXTURE_FILTER_ANISOTROPIC_16X);
            }
            if (t.id) tex = t;
#endif
        } else if (tex.id) {
#if defined(RR_ES3)
            if (gfx::dumping() && tex.id != rlGetTextureIdDefault()) dumpModelPicture(file, mi, tex, wheel);
#endif
            GenTextureMipmaps(&tex);
            gfx::smoothFilter(tex, TEXTURE_FILTER_ANISOTROPIC_16X);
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
                else rough = 0.28f, metal = 0.85f, cc = 0.01f;            // magnesium rims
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

void CarRender::makeCoarse(std::vector<Part>& parts, float kCell, Mesh Part::*copy) {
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
        if (kept) p.*copy = mb.build()[0];
    }
}

std::vector<Mesh> CarRender::solidOf(const std::vector<Part>& parts, Mesh Part::*which) {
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
        const Mesh& from = p.*which;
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

Matrix CarRender::atRest(const Wheel& w) const {
    return MatrixMultiply(w.mirrored ? MatrixRotateY(PI) : MatrixIdentity(), MatrixTranslate(w.hub.x, w.hub.y, w.hub.z));
}

// Fewer draw calls for cars far off, where nobody sees a wheel turn: a shadow in one, the wheels two at a time.
void CarRender::makeWhole() {
#if defined(RR_ES3)
    std::vector<Vector3> v;
    std::vector<unsigned short> idx;
    bool fits = true;
    auto put = [&](int k, const Matrix& at) {
        for (const Mesh& m : solidRough_[k]) {
            const int base = (int)v.size();
            if (base + m.vertexCount > 65535) { fits = false; return; }
            for (int i = 0; i < m.vertexCount; ++i) v.push_back(Vector3Transform(((const Vector3*)m.vertices)[i], at));
            for (int i = 0; i < 3 * m.triangleCount; ++i) idx.push_back((unsigned short)(base + m.indices[i]));
        }
    };
    for (int k : {(int)kBody, (int)kSteer, (int)kDrs, (int)kHead}) put(k, MatrixIdentity());
    for (const Wheel& w : wheels_) put(w.front ? kWheelF : kWheelR, atRest(w));
    if (fits && !idx.empty()) {
        whole_.vertexCount = (int)v.size(), whole_.triangleCount = (int)idx.size() / 3;
        whole_.vertices = (float*)MemAlloc((unsigned)(v.size() * sizeof(Vector3)));
        whole_.indices = (unsigned short*)MemAlloc((unsigned)(idx.size() * 2));
        std::copy(v.begin(), v.end(), (Vector3*)whole_.vertices);
        std::copy(idx.begin(), idx.end(), whole_.indices);
        UploadMesh(&whole_, false);
    }
    for (int a = 0; a < 2; ++a)
        for (Part& p : wheel_parts_[a]) {
            const Mesh& m = p.rough;
            if (!m.vaoId || 2 * m.vertexCount > 65000) continue;
            gfx::MeshBuilder mb;
            for (const Wheel& w : wheels_) {
                if (w.front != (a == 0)) continue;
                const Matrix at = atRest(w);
                const Vector3 o = Vector3Transform({0, 0, 0}, at);
                int first = -1;
                for (int i = 0; i < m.vertexCount; ++i) {
                    gfx::Vertex x{};
                    x.p = Vector3Transform(((const Vector3*)m.vertices)[i], at);
                    x.n = Vector3Subtract(Vector3Transform(((const Vector3*)m.normals)[i], at), o);
                    x.uv = ((const Vector2*)m.texcoords)[i];
                    const Vector4 t = ((const Vector4*)m.tangents)[i];
                    const Vector3 u = Vector3Subtract(Vector3Transform({t.x, t.y, t.z}, at), o);
                    x.t = {u.x, u.y, u.z, t.w};
                    x.c[0] = x.c[1] = x.c[2] = x.c[3] = 255;
                    const int n = mb.add(x);
                    if (first < 0) first = n;
                }
                for (int t = 0; t < m.triangleCount; ++t) mb.tri(first + m.indices[3 * t], first + m.indices[3 * t + 1], first + m.indices[3 * t + 2]);
            }
            p.pair = mb.build()[0];
        }
#endif
}

static void loadSimpleShadow(const std::string& file);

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
    if (const mjson::Value& f = j["finish"]; f.type == mjson::Value::Object)
        hasFinish_ = true, finish_.metalness = (float)f["metalness"].num(0.1), finish_.roughness = (float)f["roughness"].num(0.3), finish_.clearcoat = (float)f["clearcoat"].num(1);
    liveryFile_ = FileExists((dir + "/livery.png").c_str()) ? dir + "/livery.png" : std::string();
    // every model of the pack has the same wheels, so only the Mercedes' folder carries them
    const auto wheelFile = [&](const char* name) {
        const std::string own = dir + "/" + name;
        // (without the "..", so that cars with the same wheels share their sidewalls' pictures)
        return FileExists(own.c_str()) ? own : dir.substr(0, dir.find_last_of('/')) + "/f1_2013_02/" + name;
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
    if (const mjson::Value& l = j["rain_light"]; l.type == mjson::Value::Object)
        rainLight_ = MatrixMultiply(MatrixMultiply(MatrixScale((float)l["width"].num(), (float)l["height"].num(), 1), MatrixRotateX((float)l["tilt_deg"].num() * DEG2RAD)),
                                    MatrixTranslate((float)l["centre"][0].num(), (float)l["centre"][1].num(), (float)l["centre"][2].num()));
    dir_ = dir;
    Vector3 lo = {1e9f, 1e9f, 1e9f}, hi = {-1e9f, -1e9f, -1e9f};
    for (const Part& p : steer_parts_)
        for (int i = 0; i < p.mesh.vertexCount; ++i) {
            const Vector3 v = ((const Vector3*)p.mesh.vertices)[i];
            lo = Vector3Min(lo, v), hi = Vector3Max(hi, v);
        }
    if (lo.x < hi.x) buildDriver(lo, hi);
    const std::vector<Part>* const from[kSolids] = {&body_parts_, &steer_parts_, &drs_parts_, &wheel_parts_[0], &wheel_parts_[1], &head_parts_};
    for (auto* list : {&body_parts_, &steer_parts_, &drs_parts_, &wheel_parts_[0], &wheel_parts_[1], &driver_parts_, &head_parts_}) {
        makeCoarse(*list, 0.02f, &Part::coarse);
#if defined(RR_ES3)
        makeCoarse(*list, 0.05f, &Part::rough);
#endif
    }
    for (int k = 0; k < kSolids; ++k) solidCoarse_[k] = solidOf(*from[k], &Part::coarse), solidRough_[k] = solidOf(*from[k], &Part::rough);
#if defined(RR_ES3)
    if (gfx::gLab)  // (else phones never draw it, see drawShadow)
#endif
    {
        for (int k = 0; k < kSolids; ++k) solid_[k] = solidOf(*from[k], &Part::mesh);
        for (Mesh& m : solidOf(driver_parts_, &Part::mesh)) solid_[kBody].push_back(m);
    }
    for (Mesh& m : solidOf(driver_parts_, &Part::coarse)) solidCoarse_[kBody].push_back(m);
    for (Mesh& m : solidOf(driver_parts_, &Part::rough)) solidRough_[kBody].push_back(m);
    makeWhole();
#if defined(RR_ES3)
    loadSimpleShadow(dir.substr(0, dir.find_last_of('/')) + "/shadow/simple.glb");
#endif
    ++sidewallUsers;
    return true;
}

void CarRender::shareFrom(const CarRender& src) {
    origin_ = const_cast<CarRender*>(src.origin_);
    body_parts_ = src.body_parts_;
    steer_parts_ = src.steer_parts_;
    drs_parts_ = src.drs_parts_;
    driver_parts_ = src.driver_parts_;
    head_parts_ = src.head_parts_;
    hand_parts_ = src.hand_parts_;
    for (int k = 0; k < 2; ++k) arm_parts_[k] = src.arm_parts_[k], elbow_[k] = src.elbow_[k], wrist_[k] = src.wrist_[k];
    drsPivot_ = src.drsPivot_;
    drsAxis_ = src.drsAxis_;
    drsMax_ = src.drsMax_;
    finish_ = src.finish_, hasFinish_ = src.hasFinish_;
    wheel_parts_[0] = src.wheel_parts_[0];
    wheel_parts_[1] = src.wheel_parts_[1];
    for (int k = 0; k < kSolids; ++k) solid_[k] = src.solid_[k], solidCoarse_[k] = src.solidCoarse_[k], solidRough_[k] = src.solidRough_[k];
    whole_ = src.whole_;
    for (int i = 0; i < 4; ++i) wheels_[i] = src.wheels_[i];
    wheelbase_ = src.wheelbase_;
    rainLight_ = src.rainLight_;
    track_ = src.track_;
    head_ = src.head_;
    steerHub_ = src.steerHub_;
    steerAxis_ = src.steerAxis_;
    owner_ = false;
}

Color CarRender::secondColour(Color c) {
    const Vector3 hsv = ColorToHSV(c);
    const float light = (0.30f * c.r + 0.59f * c.g + 0.11f * c.b) / 255.0f;
    if (hsv.y < 0.25f || hsv.z < 0.2f) return light > 0.5f ? Color{190, 25, 35, 255} : Color{185, 190, 196, 255};  // white, black
    if (hsv.x >= 18 && hsv.x < 42) return {18, 28, 62, 255};                                  // orange: navy
    if (hsv.x >= 42 && hsv.x < 75) return {24, 24, 26, 255};                                  // yellow: black
    if (hsv.x >= 75 && hsv.x < 160) return light < 0.5f ? Color{236, 206, 84, 255} : Color{24, 24, 26, 255};  // green: gold
    if (hsv.x >= 160 && hsv.x < 195) return {20, 25, 32, 255};                                // teal: near-black
    if (hsv.x >= 195 && hsv.x < 260 && light < 0.16f) return {204, 166, 78, 255};             // navy: gold
    return {240, 240, 240, 255};
}

Image CarRender::loadDesign(int scheme) const {
    char name[64];
    std::snprintf(name, sizeof name, "/livery_design_%02d.png", scheme);
    Image im{};
    if (FileExists((dir_ + name).c_str())) im = LoadImage((dir_ + name).c_str());
    if (im.data) ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    return im;
}

void CarRender::loadNumbers() {
    if (numberMap_.data) return;
    numberMap_ = LoadImage((dir_ + "/livery_number.png").c_str());
    digits_ = LoadImage((dir_ + "/livery_digits.png").c_str());
    if (numberMap_.data) ImageFormat(&numberMap_, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    if (digits_.data) ImageFormat(&digits_, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
}

// Fills the scheme in (see tools/make_liveries.py for its channels) over the whole sheet.
bool CarRender::bakeScheme(Image& onto, const Image& design, Color c, int number) const {
    if (!design.data || design.width != onto.width || design.height != onto.height) return false;
    const Color c2 = secondColour(c);
    const bool light = 0.30f * c.r + 0.59f * c.g + 0.11f * c.b > 140;
    const int first[3] = {c.r, c.g, c.b}, second[3] = {c2.r, c2.g, c2.b}, bare[3] = {20, 20, 22};
    const int ink = light ? 16 : 245, back = light ? 245 : 16;
    unsigned char* px = (unsigned char*)onto.data;
    const unsigned char* d = (const unsigned char*)design.data;
    const int n = onto.width * onto.height;
    for (int i = 0; i < n; ++i, d += 4, px += 3) {
        const int white = 255 - d[3], team = std::max(0, 255 - d[0] - d[1] - d[2] - white);
        for (int k = 0; k < 3; ++k)
            px[k] = (unsigned char)std::min(255, (team * first[k] + d[0] * second[k] + d[1] * ink + d[2] * bare[k] + white * 245 + 127) / 255);
    }
    if (number <= 0 || !digits_.data || !numberMap_.data || numberMap_.width != onto.width || numberMap_.height != onto.height) return true;
    // the number on its plate, one or two or three figures in the middle, then every plate's texels look it up
    const int W = 240, H = 160, cw = digits_.width / 10;
    const std::string text = std::to_string(number % 1000);
    std::vector<unsigned char> plate(W * H * 2, 0);
    const float squeeze = std::min(1.0f, (float)W / (cw * (int)text.size()));
    const float x0 = 0.5f * (W - squeeze * cw * (int)text.size());
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const float at = (x + 0.5f - x0) / (squeeze * cw);
            if (at < 0 || at >= (float)text.size()) continue;
            const int sx = (text[(int)at] - '0') * cw + (int)((at - (int)at) * cw), sy = y * digits_.height / H;
            const unsigned char* q = (const unsigned char*)digits_.data + 3 * (sy * digits_.width + sx);
            plate[2 * (y * W + x)] = q[0], plate[2 * (y * W + x) + 1] = q[1];
        }
    px = (unsigned char*)onto.data;
    const unsigned char* m = (const unsigned char*)numberMap_.data;
    for (int i = 0; i < n; ++i, m += 3, px += 3) {
        if (m[2] < 128) continue;
        const float fx = std::clamp(m[0] / 255.0f * W - 0.5f, 0.0f, W - 1.01f), fy = std::clamp(m[1] / 255.0f * H - 0.5f, 0.0f, H - 1.01f);
        const int x = (int)fx, y = (int)fy;
        const float a = fx - x, b = fy - y;
        float v[2];
        for (int k = 0; k < 2; ++k) {
            const auto g = [&](int xx, int yy) { return plate[2 * (yy * W + xx) + k] / 255.0f; };
            v[k] = (g(x, y) * (1 - a) + g(x + 1, y) * a) * (1 - b) + (g(x, y + 1) * (1 - a) + g(x + 1, y + 1) * a) * b;
        }
        for (int k = 0; k < 3; ++k) {
            const float under = px[k] + (back - px[k]) * std::max(v[1] - v[0], 0.0f);
            px[k] = (unsigned char)(under + (ink - under) * v[0]);
        }
    }
    return true;
}

Image CarRender::bakePaint(const Image& design, Color c, int number) const {
    Image img = ImageCopy(paintBase_);
    if (bakeScheme(img, design, c, number)) return img;
    unsigned char* px = (unsigned char*)img.data;
    const unsigned char* mk = (const unsigned char*)paintMask_.data;
    const unsigned char col[3] = {c.r, c.g, c.b};
    const unsigned char black[3] = {18, 18, 20};
    for (int i = 0, n = img.width * img.height; i < n; ++i) {
        const int team = mk[3 * i], plain = mk[3 * i + 1];   // red: the team colour; green: plain black
        if (!team && !plain) continue;
        for (int k = 0; k < 3; ++k) px[3 * i + k] = plain ? black[k] : col[k];
    }
    return img;
}

uint64_t CarRender::paintKey(Color c, int scheme, int number) {
    return (uint64_t)1 << 63 | (uint64_t)(scheme & 255) << 48 | (uint64_t)(number & 0xffff) << 24 | (uint64_t)c.r << 16 | (uint64_t)c.g << 8 | c.b;
}

void CarRender::prepare(const std::vector<Wish>& wishes) {
    // the pictures first (each scheme's and each model's once), then the work on them; textures are made in setPaint and setDriver
    struct Sheet { CarRender* from; int scheme; Image design; };
    struct Bake { CarRender* from; size_t sheet; uint64_t key; Color c; int number; Image out; };
    std::vector<Sheet> sheets;  // (scheme -1: the number's map and figures)
    std::vector<Bake> bakes;
    for (const Wish& w : wishes) {
        CarRender* o = w.car->origin_;
        const uint64_t key = paintKey(w.paint, w.scheme, w.number);
        if (!w.painted || !o->paintBase_.data || o->paintSets_.count(key) || o->baked_.count(key)) continue;
        if (std::any_of(bakes.begin(), bakes.end(), [&](const Bake& b) { return b.from == o && b.key == key; })) continue;
        size_t at = sheets.size();
        bool numbers = false;
        for (size_t i = 0; i < sheets.size(); ++i)
            if (sheets[i].from == o) {
                if (sheets[i].scheme == w.scheme) at = i;
                numbers |= sheets[i].scheme == -1;
            }
        if (at == sheets.size()) sheets.push_back({o, w.scheme, {}});
        if (!numbers) sheets.push_back({o, -1, {}});
        bakes.push_back({o, at, key, w.paint, w.number, {}});
    }
    parallelFor((int)sheets.size(), [&](int i) {
        if (sheets[i].scheme < 0) sheets[i].from->loadNumbers();
        else sheets[i].design = sheets[i].from->loadDesign(sheets[i].scheme);
    });
    const int n = (int)bakes.size();
    parallelFor(n + (int)wishes.size(), [&](int i) {
        if (i < n) bakes[i].out = bakes[i].from->bakePaint(sheets[bakes[i].sheet].design, bakes[i].c, bakes[i].number);
        else wishes[i - n].car->drawDriver(wishes[i - n].team, wishes[i - n].number);
    });
    for (Bake& b : bakes) b.from->baked_[b.key] = b.out;
    for (Sheet& s : sheets) UnloadImage(s.design);
}

gfx::TextureSet* CarRender::paintSet(uint64_t key, Color c, int scheme, int number) {
    if (!paintBase_.data) return nullptr;
    Paint& paint = paintSets_[key];
    ++paint.users;
    if (paint.set) return paint.set;
    Image img{};
    if (auto it = baked_.find(key); it != baked_.end()) {
        img = it->second;
        baked_.erase(it);
    } else {
        loadNumbers();
        if (designOf_ != scheme) {
            UnloadImage(design_);
            design_ = loadDesign(scheme);
            designOf_ = scheme;
        }
        img = bakePaint(design_, c, number);
    }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    gfx::smoothFilter(t, TEXTURE_FILTER_ANISOTROPIC_16X);
    return paint.set = new gfx::TextureSet(gfx::flatTextureSet(t, 1.0f, 1.0f));
}

// The car's old paint goes when nobody else wears it (a colour picker would leave dozens behind).
void CarRender::dropPaint() {
    if (!paintKey_) return;
    auto it = origin_->paintSets_.find(paintKey_);
    if (it != origin_->paintSets_.end() && --it->second.users <= 0) {
        gfx::unloadTextureSet(*it->second.set);
        delete it->second.set;
        origin_->paintSets_.erase(it);
    }
    paintKey_ = 0;
}

void CarRender::setPaint(Color c, int scheme, int number) {
    const uint64_t key = paintKey(c, scheme, number);
    if (key == paintKey_) return;
    gfx::TextureSet* s = origin_->paintSet(key, c, scheme, number);
    if (!s) return;
    dropPaint();
    paintKey_ = key;
    for (auto* list : {&body_parts_, &drs_parts_})
        for (Part& p : *list)
            if (p.livery) p.mat.layer[0] = s;
}

namespace {

// The driver's picture: the helmet in the upper half (across: round the head, the middle being the face; down: crown
// to neck), below it overalls, gloves and black cloth.
constexpr float kSuitU = 0.25f, kGloveU = 0.625f, kBlackU = 0.875f, kClothV = 0.75f;
// (gloves and black cloth keep to the bottom of their half, clear of what the modelled driver's picture has there)
float clothV(float u, float c) { return u < 0.5f ? kClothV + 0.1f * c : 0.9375f + 0.04f * c; }
constexpr const char* kDriverDir = "assets/cars/driver";

// Skins a grid of (nu + 1) x (nv + 1) points; the normals come from the grid too.
template <class F>
void skin(gfx::MeshBuilder& mb, int nu, int nv, F point) {
    mb.reserve((nu + 1) * (nv + 1));
    std::vector<int> id;
    for (int j = 0; j <= nv; ++j)
        for (int i = 0; i <= nu; ++i) {
            const float u = (float)i / nu, v = (float)j / nv, e = 0.01f;
            gfx::Vertex w{};
            Vector2 uv;
            w.p = point(u, v, &uv);
            w.uv = uv;
            Vector2 x;
            const Vector3 du = Vector3Subtract(point(u + e, v, &x), point(u - e, v, &x));
            // (at a pole the way round has no length: step off it)
            const float v2 = std::clamp(v, 0.02f, 0.98f);
            const Vector3 dv = Vector3Subtract(point(u, v2 + e, &x), point(u, v2 - e, &x));
            const Vector3 du2 = Vector3Length(du) > 1e-5f ? du : Vector3Subtract(point(u + e, v2, &x), point(u - e, v2, &x));
            w.n = Vector3Normalize(Vector3CrossProduct(dv, du2));
            const Vector3 t = Vector3Normalize(du2);
            w.t = {t.x, t.y, t.z, 1};
            w.c[0] = w.c[1] = w.c[2] = w.c[3] = 255;
            id.push_back(mb.add(w));
        }
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            const int a = id[j * (nu + 1) + i], b = a + 1, c = a + nu + 1, d = c + 1;
            mb.tri(a, c, b);
            mb.tri(b, c, d);
        }
}

// An ellipsoid of one cloth: centre, half sizes, turned about x by `tilt`.
void blob(gfx::MeshBuilder& mb, Vector3 at, Vector3 r, float u, int nu = 10, int nv = 7, float tilt = 0) {
    skin(mb, nu, nv, [&](float s, float t, Vector2* uv) {
        const float a = s * 2 * PI, b = t * PI;
        const Vector3 q = {r.x * std::sin(b) * std::sin(a), r.y * std::cos(b), r.z * std::sin(b) * std::cos(a)};
        *uv = {u + 0.05f * std::sin(a) * std::sin(b), clothV(u, std::cos(b))};
        return Vector3Add(at, {q.x, q.y * std::cos(tilt) - q.z * std::sin(tilt), q.y * std::sin(tilt) + q.z * std::cos(tilt)});
    });
}

// A sleeve from a to b.
void sleeve(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, float ra, float rb, float u) {
    const Vector3 d = Vector3Normalize(Vector3Subtract(b, a));
    const Vector3 x = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, d)), y = Vector3CrossProduct(d, x);
    skin(mb, 9, 3, [&](float s, float t, Vector2* uv) {
        const float w = s * 2 * PI, r = ra + (rb - ra) * t;
        *uv = {u + 0.08f * std::cos(w), kClothV + 0.15f * (t - 0.5f)};
        // (from b to a, so that the skin faces out)
        return Vector3Add(Vector3Add(Vector3Lerp(b, a, t), Vector3Scale(x, (rb + ra - r) * std::sin(w))), Vector3Scale(y, (rb + ra - r) * std::cos(w)));
    });
}

// The helmet's shape: how far out the shell is in the direction (x left, y up, z forward).
Vector3 helmetAt(float round, float down) {
    const float a = (round - 0.5f) * 2 * PI, b = down * 2.42f;   // down to the neck's opening
    const Vector3 d = {std::sin(b) * std::sin(a), std::cos(b), std::sin(b) * std::cos(a)};
    Vector3 r = {0.119f, d.y > 0 ? 0.130f : 0.150f, d.z > 0 ? 0.138f : 0.142f};
    // the chin bar stands forward, the back tapers to the neck, and a small lip at the back of the crown splits the air
    const float front = std::max(d.z, 0.0f), back = std::max(-d.z, 0.0f), low = std::clamp(-d.y * 1.6f, 0.0f, 1.0f);
    r.z *= 1 + 0.10f * front * low - 0.10f * back * low;
    r.x *= 1 - 0.10f * low;
    const float lip = std::exp(-(d.y - 0.42f) * (d.y - 0.42f) / 0.006f) * back * back;
    r.z += 0.016f * lip;
    return {d.x * r.x, d.y * r.y, d.z * r.z};
}

}  // namespace

// The driver: assets/cars/driver (tools/make_driver.py), or a home-made one when that is missing. Placed by the steering wheel (lo, hi: its corners), which every model has in the same place
// in front of the seat.
void CarRender::buildDriver(Vector3 lo, Vector3 hi) {
    const Vector3 wheel = {0.5f * (lo.x + hi.x), 0.5f * (lo.y + hi.y), lo.z};
    const Vector3 head = {wheel.x, wheel.y + 0.215f, wheel.z - 0.37f};
    head_ = head;
    const auto finish = [&](gfx::MeshBuilder& mb, std::vector<Part>& to) {
        for (Mesh& m : mb.build()) {
            Part p;
            p.mesh = m;
            p.mat.clearcoat = 0.01f;       // (enough to count as part of a car; the picture says how glossy each thing is)
            p.mat.normalStrength = 0.0f;
            to.push_back(p);
        }
    };
    gfx::MeshBuilder mb;
    // the model's three meshes: the driver about the middle of the helmet, a left and a right forearm of unit length
    const std::string file = std::string(kDriverDir) + "/driver.glb", mask = std::string(kDriverDir) + "/driver_mask.png";
    if (FileExists(file.c_str()) && FileExists(mask.c_str())) {
        Model model = LoadModel(file.c_str());
        driverMask_ = LoadImage(mask.c_str());
        bool good = model.meshCount == 3 && driverMask_.data && driverMask_.width == driverMask_.height;
        for (int i = 0; good && i < 3; ++i) good = model.meshes[i].indices && model.meshes[i].normals && model.meshes[i].texcoords;
        if (good) {
            ImageFormat(&driverMask_, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            auto vertexOf = [&](const Mesh& m, int i, int k) {
                gfx::Vertex w{};
                w.p = ((const Vector3*)m.vertices)[k];
                if (i == 0) w.p = Vector3Add(w.p, head);
                w.n = ((const Vector3*)m.normals)[k];
                w.uv = ((const Vector2*)m.texcoords)[k];
                const Vector3 t = Vector3Normalize(Vector3CrossProduct(w.n, std::fabs(w.n.x) < 0.9f ? Vector3{1, 0, 0} : Vector3{0, 0, 1}));
                w.t = {t.x, t.y, t.z, 1};
                w.c[0] = w.c[1] = w.c[2] = w.c[3] = 255;
                return w;
            };
            for (int i = 0; i < 3; ++i) {
                const Mesh& m = model.meshes[i];
                // (the helmet with its visor has the upper half of the picture, the face a corner of its own: they are the head)
                const Vector2* uv = (const Vector2*)m.texcoords;
                auto ofHead = [&](int t) {
                    const Vector2 a = uv[m.indices[3 * t]], b = uv[m.indices[3 * t + 1]], c = uv[m.indices[3 * t + 2]];
                    return (a.y + b.y + c.y) / 3 < 0.5f || (a.x + b.x + c.x) / 3 > 0.8f;
                };
                std::vector<gfx::Vertex> all;
                for (int k = 0; i == 0 && k < m.vertexCount; ++k) all.push_back(vertexOf(m, i, k));
                for (int k = 0; i != 0 && k < m.vertexCount; ++k) mb.add(vertexOf(m, i, k));
                for (int t = 0; i != 0 && t < m.triangleCount; ++t) mb.tri(m.indices[3 * t], m.indices[3 * t + 1], m.indices[3 * t + 2]);
                for (int half = 0; i == 0 && half < 2; ++half) {
                    std::vector<int> at(all.size(), -1);
                    for (int t = 0; t < m.triangleCount; ++t) {
                        if (ofHead(t) != (half == 1)) continue;
                        int v[3];
                        for (int k = 0; k < 3; ++k) {
                            int& to = at[m.indices[3 * t + k]];
                            if (to < 0) to = mb.add(all[m.indices[3 * t + k]]);
                            v[k] = to;
                        }
                        mb.tri(v[0], v[1], v[2]);
                    }
                    finish(mb, half ? head_parts_ : driver_parts_);
                }
                if (i != 0) finish(mb, arm_parts_[i - 1]);
            }
        } else {
            TraceLog(LOG_WARNING, "DRIVER: %s is not what tools/make_driver.py writes; using the home-made driver", file.c_str());
            UnloadImage(driverMask_);
            driverMask_ = {};
        }
        unloadModelAndTextures(model);
    }
    const bool modelled = driverMask_.data != nullptr;
    if (!modelled) {
        skin(mb, 32, 20, [&](float u, float v, Vector2* uv) {
            *uv = {u, 0.5f * std::clamp(v, 0.004f, 0.996f)};
            return Vector3Add(head, helmetAt(u, v));
        });
        blob(mb, Vector3Add(head, {0, -0.125f, 0}), {0.075f, 0.06f, 0.08f}, kBlackU);                    // balaclava
        finish(mb, head_parts_);
        blob(mb, Vector3Add(head, {0, -0.165f, -0.01f}), {0.125f, 0.035f, 0.125f}, kBlackU, 14, 6);        // the neck restraint's yoke
        // chest and shoulders; the straps are painted on, seen from above
        const Vector3 chest = Vector3Add(head, {0, -0.29f, 0.01f});
        skin(mb, 18, 9, [&](float s, float t, Vector2* uv) {
            const float a = s * 2 * PI, b = t * PI;
            const float sx = std::sin(b) * std::sin(a), sz = std::sin(b) * std::cos(a);
            // (squarer than an ellipsoid across the shoulders)
            const Vector3 q = {0.205f * sx * (1.12f - 0.12f * std::fabs(sx)), 0.135f * std::cos(b), 0.135f * sz};
            *uv = {0.25f + 0.24f * sx, kClothV - 0.24f * sz};
            return Vector3Add(chest, q);
        });
    }
    Vector3 grip[2];
    for (int k = 0; k < 2; ++k) {
        const float side = k ? -1.0f : 1.0f;
        const Vector3 shoulder = Vector3Add(head, {0.165f * side, -0.25f, 0.03f});
        elbow_[k] = {wheel.x + 0.215f * side, wheel.y - 0.085f, wheel.z - 0.20f};
        if (!modelled) {
            blob(mb, shoulder, {0.055f, 0.055f, 0.06f}, kSuitU);
            sleeve(mb, shoulder, elbow_[k], 0.052f, 0.044f, kSuitU);
            blob(mb, elbow_[k], {0.044f, 0.044f, 0.046f}, kSuitU);
        }
        grip[k] = {wheel.x + (0.5f * (hi.x - lo.x) - 0.012f) * side, wheel.y + 0.02f, wheel.z + 0.030f};
        wrist_[k] = Vector3Add(grip[k], {0.012f * side, -0.022f, -0.045f});
    }
    if (!modelled) finish(mb, driver_parts_);
    // gloves: the back of the hand, four fingers round the grip, the thumb on the wheel's face
    for (int k = 0; k < 2; ++k) {
        const float side = k ? -1.0f : 1.0f;
        const Vector3 g = grip[k];
        blob(mb, Vector3Add(g, {0.014f * side, -0.005f, -0.016f}), {0.024f, 0.045f, 0.034f}, kGloveU, 10, 7, 0.3f);
        for (int f = 0; f < 4; ++f)
            blob(mb, Vector3Add(g, {0.012f * side, 0.032f - 0.021f * f, 0.016f}), {0.024f, 0.0115f, 0.026f}, kGloveU, 7, 5);
        blob(mb, Vector3Add(g, {-0.014f * side, 0.030f, -0.022f}), {0.026f, 0.012f, 0.014f}, kGloveU, 7, 5);
        blob(mb, wrist_[k], {0.031f, 0.031f, 0.034f}, kGloveU, 9, 6);
    }
    finish(mb, hand_parts_);
    // a forearm of unit length along z, thinner at the wrist
    for (int k = 0; k < 2 && !modelled; ++k) {
        sleeve(mb, {0, 0, 0}, {0, 0, 1}, 0.043f, 0.031f, kSuitU);
        finish(mb, arm_parts_[k]);
    }
}

void CarRender::drawDriver(Color team, int number) {
    if (driver_parts_.empty() || driverPic_.data) return;
    const Color second = secondColour(team);
    const auto rgb = [](Color c) { return Vector3{(float)c.r, (float)c.g, (float)c.b}; };
    const Vector3 white = {238, 238, 236}, black = {17, 17, 19}, accents[4] = {{240, 240, 238}, {214, 236, 40}, {238, 70, 30}, {60, 190, 235}};
    // every other driver has the colours the other way about
    const bool swap = number % 2 == 0;
    const Vector3 a = swap ? rgb(second) : rgb(team), b = swap ? rgb(team) : rgb(second), accent = accents[(number / 5) % 4];
    const int pattern = number % 5;
    const Vector3 suit = Vector3Lerp(rgb(team), {60, 60, 62}, 0.12f), glove = Vector3Lerp(rgb(second), black, 0.25f);
    if (const Image& mask = origin_->driverMask_; mask.data) {
        // the modelled driver: the mask says how much of each colour a texel has (tools/make_driver.py); the helmet in
        // the upper half, then overalls, the neck restraint, the visor (black) and its strip, gloves, black cloth
        const int n = mask.width, small = n / 4;
        driverPic_ = GenImageColor(n, n, BLACK);
        const unsigned char* from = (const unsigned char*)mask.data;
        unsigned char* to = (unsigned char*)driverPic_.data;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x, from += 4, to += 4) {
                const bool shell = 2 * y < n || 2 * x >= n;
                const Vector3 one = shell ? a : suit, two = shell ? b : rgb(second);
                const float w[4] = {from[0] / 255.0f, from[1] / 255.0f, from[2] / 255.0f, from[3] / 255.0f};
                const float rest = std::max(0.0f, 1 - w[0] - w[1] - w[2] - w[3]);
                Vector3 c = Vector3Add(Vector3Scale(one, w[0]), Vector3Scale(two, w[1]));
                c = Vector3Add(Vector3Add(c, Vector3Scale(accent, w[2])), Vector3Add(Vector3Scale(white, w[3]), Vector3Scale(black, rest)));
                if (16 * y >= 14 * n && 2 * x >= n) c = 4 * x < 3 * n ? glove : black;
                to[0] = (unsigned char)std::min(c.x, 255.0f), to[1] = (unsigned char)std::min(c.y, 255.0f), to[2] = (unsigned char)std::min(c.z, 255.0f);
            }
        driverOrm_ = GenImageColor(small, small, BLACK);
        unsigned char* o = (unsigned char*)driverOrm_.data;
        for (int y = 0; y < small; ++y)
            for (int x = 0; x < small; ++x, o += 4) {
                const float u = (x + 0.5f) / small, v = (y + 0.5f) / small;
                const float rough = v < 0.5f ? 0.13f : u < 0.5f || v > 0.75f ? 0.85f : u < 0.75f ? 0.40f : 0.07f;
                o[0] = 255, o[1] = (unsigned char)(255 * rough), o[2] = 0;
            }
        return;
    }
    const auto shell = [&](float round, float down) -> Vector3 {
        const Vector3 p = helmetAt(round, down);
        const float x = p.x / 0.119f, y = p.y / 0.13f, z = p.z / 0.14f, ax = std::fabs(x), ang = std::fabs(round - 0.5f) * 2;  // 0 front, 1 back
        if (y < -0.72f) return black;                                                   // the rubber at the neck
        if (ang < 0.47f && y > -0.12f && y < 0.40f - 0.10f * ang) return y > 0.29f - 0.10f * ang ? b : black;   // the visor and its strip
        if (ang < 0.50f && y > -0.17f && y < 0.44f - 0.10f * ang) return black;         // its frame
        if (z > 0.85f && y < -0.42f && y > -0.54f && ax < 0.28f) return black;          // the chin's air slot
        switch (pattern) {
            case 0: return ax < 0.15f ? b : ax < 0.21f ? accent : y < -0.35f ? b : a;   // a crest from brow to neck
            case 1: return y > 0.80f ? b : y > 0.73f ? accent : (y > -0.05f && y < 0.18f) ? b : a;   // rings
            case 2: {                                                                    // arrowheads towards the brow
                const float d = ax * 0.9f + z * 0.8f;
                return d < -0.25f ? b : d < -0.13f ? accent : (d > 0.12f && d < 0.24f && y > 0.4f) ? b : a;
            }
            case 3: {                                                                    // a sunburst from the crown
                if (y > 0.90f) return accent;
                const float f = round * 10 - std::floor(round * 10);
                return y > 0.05f && std::fabs(f - 0.5f) < 0.24f ? b : a;
            }
            default: {                                                                   // two halves on the slant
                const float d = x * 0.8f + z * 0.35f + 0.1f;
                return std::fabs(d) < 0.055f ? accent : d > 0 ? b : a;
            }
        }
    };
    const int W = 512, H = 512;
    Image img = GenImageColor(W, H, BLACK), orm = GenImageColor(W, H, BLACK);
    unsigned char* px = (unsigned char*)img.data;
    unsigned char* ox = (unsigned char*)orm.data;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const float u = (x + 0.5f) / W, v = (y + 0.5f) / H;
            Vector3 c = {0, 0, 0};
            float rough = 0.85f;
            if (v < 0.5f) {
                for (int s = 0; s < 4; ++s) c = Vector3Add(c, Vector3Scale(shell((x + 0.25f + 0.5f * (s & 1)) / W, (y + 0.25f + 0.5f * (s >> 1)) / (H / 2)), 0.25f));
                rough = 0.13f;
            } else if (u < 0.5f) {
                const float sx = std::fabs(u - 0.25f) / 0.24f, sz = (kClothV - v) / 0.24f;    // the chest from above
                c = suit;
                if (sx > 0.80f) c = rgb(second);
                if (std::fabs(sx - 0.42f) < 0.12f) c = black;                                  // shoulder straps
                if (sx < 0.24f && sz > 0.15f && sz < 0.4f) c = white;
            } else {
                c = u < 0.75f ? glove : black;
            }
            unsigned char* p = px + 4 * (y * W + x);
            p[0] = (unsigned char)c.x, p[1] = (unsigned char)c.y, p[2] = (unsigned char)c.z;
            unsigned char* o = ox + 4 * (y * W + x);
            o[0] = 255, o[1] = (unsigned char)(255 * rough), o[2] = 0;
        }
    driverPic_ = img;
    driverOrm_ = orm;
}

void CarRender::setDriver(Color team, int number) {
    if (driver_parts_.empty()) return;
    drawDriver(team, number);  // (unless prepare() has)
    gfx::unloadTextureSet(driverSet_);
    Image flat = GenImageColor(1, 1, Color{128, 128, 255, 255});
    driverSet_.normal = LoadTextureFromImage(flat);
    UnloadImage(flat);
    driverSet_.albedo = LoadTextureFromImage(driverPic_);
    driverSet_.orm = LoadTextureFromImage(driverOrm_);
    UnloadImage(driverPic_);
    UnloadImage(driverOrm_);
    driverPic_ = driverOrm_ = {};
    for (Texture2D* t : {&driverSet_.albedo, &driverSet_.orm}) {
        GenTextureMipmaps(t);
        gfx::smoothFilter(*t, TEXTURE_FILTER_ANISOTROPIC_8X);
    }
    for (auto* list : {&driver_parts_, &head_parts_, &hand_parts_, &arm_parts_[0], &arm_parts_[1]})
        for (Part& p : *list) p.mat.layer[0] = &driverSet_;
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
    dropPaint();
}

namespace {

// The sidewall's yellow (the arcs and the maker's name) in another colour, keeping its shading and edges.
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
#if defined(RR_ES3)
        if (!t.id) {
            t = gfx::packedTexture(packedSidewall(wheelFile_[kind], look));
            if (t.id) gfx::smoothFilter(t, TEXTURE_FILTER_ANISOTROPIC_16X);
        }
#endif
        if (!t.id) {
            Image img = LoadImageFromTexture(base->albedo);
            ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            recolourLetters(img, letters[look]);
            t = LoadTextureFromImage(img);
            UnloadImage(img);
            GenTextureMipmaps(&t);
            gfx::smoothFilter(t, TEXTURE_FILTER_ANISOTROPIC_16X);
        }
        set->albedo = t;
    } else if (role == 2 && look >= 3) {
        Image n, o;
        treadMaps(look, &n, &o);
        set->normal = LoadTextureFromImage(n);
        set->orm = LoadTextureFromImage(o);
        set->flat = false;
        UnloadImage(n);
        UnloadImage(o);
        for (Texture2D* t : {&set->normal, &set->orm}) {
            GenTextureMipmaps(t);
            gfx::smoothFilter(*t, TEXTURE_FILTER_ANISOTROPIC_16X);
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
    gfx::unloadTextureSet(driverSet_);
    if (!owner_) {
        body_parts_.clear();
        for (auto* list : {&driver_parts_, &head_parts_, &hand_parts_, &arm_parts_[0], &arm_parts_[1]}) list->clear();
        steer_parts_.clear();
        drs_parts_.clear();
        wheel_parts_[0].clear();
        wheel_parts_[1].clear();
        for (auto& s : solid_) s.clear();
        for (auto& s : solidCoarse_) s.clear();
        for (auto& s : solidRough_) s.clear();
        whole_ = Mesh{};
        return;
    }
    for (auto* list : {&body_parts_, &steer_parts_, &drs_parts_, &wheel_parts_[0], &wheel_parts_[1], &driver_parts_, &head_parts_, &hand_parts_, &arm_parts_[0], &arm_parts_[1]}) {
        for (Part& p : *list) {
            UnloadMesh(p.mesh);
            if (p.coarse.vaoId) UnloadMesh(p.coarse);
            if (p.rough.vaoId) UnloadMesh(p.rough);
            if (p.pair.vaoId) UnloadMesh(p.pair);
        }
        list->clear();
    }
    for (auto& kv : tyreSets_) delete kv.second;
    tyreSets_.clear();
    for (Texture2D& t : tyreTex_) UnloadTexture(t);
    tyreTex_.clear();
    if (whole_.vaoId) UnloadMesh(whole_);
    whole_ = Mesh{};
    for (auto* set : {&solid_, &solidCoarse_, &solidRough_})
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
        gfx::unloadTextureSet(*kv.second.set);
        delete kv.second.set;
    }
    paintSets_.clear();
    for (Image* im : {&design_, &numberMap_, &digits_, &driverPic_, &driverOrm_, &driverMask_}) UnloadImage(*im), *im = {};
    designOf_ = -1;
    for (auto& kv : baked_) UnloadImage(kv.second);
    baked_.clear();
    UnloadImage(paintBase_);
    UnloadImage(paintMask_);
    paintBase_ = paintMask_ = {};
    if (liveryTex_.id) UnloadTexture(liveryTex_);
    liveryTex_ = {};
#if defined(RR_ES3)
    for (auto& kv : packed_) UnloadTexture(kv.second);
    packed_.clear();
#endif
    for (gfx::TextureSet* s : sets_) {
        UnloadTexture(s->normal);
        UnloadTexture(s->orm);
        delete s;
    }
    sets_.clear();
    for (Model& m : models_) unloadModelAndTextures(m);
    models_.clear();
}

void CarRender::update(const rr::Car& car, const rr::Track& track, const TrackScene& scene, float dt) {
    const rr::CarState& st = car.state;
    const rr::Vec2 f2 = rr::fromAngle(st.yaw), l2 = rr::perpLeft(f2);
    // the road (or ground) under each tyre. The search starts where the car was, so it has to begin anew on the first
    // frame and after a jump in time (a seek, a scrubbed replay, another race): 40 samples are not enough for that.
    const rr::Vec2 moved = st.pos - lastPos_;
    const bool jumped = hint_ < 0 || rr::dot(moved, moved) > 20.0f * 20.0f;
    lastPos_ = st.pos;
    if (jumped) {
        hint_ = track.locateGlobal(st.pos).idx;
        first_ = true;   // (and the springs start at rest)
    }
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
    roadTilt_ = {-U.x / U.y, -U.z / U.y};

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
        vp_ = vr_ = vh_ = 0;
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

    moveHead(car, track, dt);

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
    // the forearms, from an elbow at rest to wherever the wheel has taken the hand
    for (int k = 0; k < 2; ++k) {
        const Vector3 d = Vector3Subtract(Vector3Transform(wrist_[k], steerM_), elbow_[k]);
        const Vector3 dir = Vector3Normalize(d), side = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, dir));
        armM_[k] = basis(side, Vector3CrossProduct(dir, side), d, elbow_[k]);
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

// Where the driver looks and how the head is thrown about. By race time, so a paused race holds it still.
void CarRender::moveHead(const rr::Car& car, const rr::Track& track, float dt) {
    const rr::CarState& st = car.state;
    const float speed = rr::length(st.velWorld()), g = 9.81f;
    // the eyes are on the road some way ahead, further off the faster the car: into the apex, then to the exit
    const rr::TrackLoc loc = track.locate(st.pos, hint_, 40);
    const float ahead = std::clamp(speed * 0.75f, 10.0f, 52.0f);
    const rr::Vec2 to = track.pointAt(std::fmod(loc.s + ahead, track.length()), loc.lateral * 0.4f) - st.pos;
    const rr::Vec2 f = {std::cos(st.yaw), std::sin(st.yaw)}, l = {-f.y, f.x};
    float look = std::atan2(rr::dot(to, l), rr::dot(to, f));
    if (std::fabs(look) > 1.4f) look = 0;  // (going the wrong way, or in the pits)
    const float calm = std::clamp((speed - 3.0f) / 12.0f, 0.0f, 1.0f);
    const float wantYaw = std::clamp(look * 1.7f, -0.6f, 0.6f) * calm;  // (the neck restraint lets it turn about 35 degrees)
    const float wantPitch = std::clamp(-st.ax / g * 0.024f, -0.05f, 0.12f), wantRoll = std::clamp(st.ay / g * 0.030f, -0.13f, 0.13f);
    // buffeting that grows with speed, and hard knocks off the road and on the kerbs
    const float edge = std::fabs(loc.lateral) - loc.halfWidth;
    const float bumps = !car.onTrack ? 2.6f : edge > -1.2f ? 1.5f : 0.0f;
    const bool still = dt <= 0;
    auto chase = [&](float& v, float want, float rate) { v = still && headTime_ == 0 ? want : v + (want - v) * (1.0f - std::exp(-rate * dt)); };
    chase(headYaw_, wantYaw, 6.5f);
    chase(headPitch_, wantPitch, 9.0f);
    chase(headRoll_, wantRoll, 8.0f);
    chase(rough_, bumps, 12.0f);
    headTime_ += dt;
    const float t = headTime_ + 0.37f * (float)(std::hash<std::string>{}(car.name) % 251);  // (no two heads in step)
    const float k = calm * (0.25f + 0.75f * std::clamp(speed / 85.0f, 0.0f, 1.1f)) * (1.0f + rough_);
    auto shake = [&](float a, float b, float c, float p) { return 0.5f * std::sin(a * t + p) + 0.32f * std::sin(b * t + 1.7f * p) + 0.26f * std::sin(c * t + 2.9f * p); };
    const float sp = shake(41.0f, 67.3f, 23.1f, 0.4f) * k, sr = shake(36.7f, 58.9f, 19.3f, 2.1f) * k, sy = shake(47.9f, 73.1f, 27.7f, 4.4f) * k;
    const Vector3 neck = Vector3Add(head_, {0, -0.15f, -0.015f});
    const Matrix turn = MatrixMultiply(MatrixMultiply(MatrixRotateY(headYaw_ + 0.010f * sr), MatrixRotateX(headPitch_ + 0.017f * sp)), MatrixRotateZ(headRoll_ + 0.014f * sr));
    headM_ = MatrixMultiply(MatrixMultiply(MatrixTranslate(-neck.x, -neck.y, -neck.z), turn),
                            MatrixTranslate(neck.x + 0.0015f * sr, neck.y + 0.0028f * sy, neck.z));
}

void CarRender::draw(gfx::Renderer& r) const {
    const float pixel = r.pixelSize(origin());
    const bool far = pixel > 0.05f;
#if defined(RR_ES3)
    // (a copy serves from where its cells are no larger than a pixel)
    const bool rough = far && !gfx::lab.carLodOld, coarse = far || (pixel > 0.02f && !gfx::lab.carLodOld);
#else
    const bool rough = false, coarse = far;
#endif
    auto part = [&](const Part& p, const Matrix& at) {
        if (!coarse) r.draw(p.mesh, p.mat, at);
        else if (rough) { if (p.rough.vaoId) r.draw(p.rough, p.mat, at); }
        else if (p.coarse.vaoId) r.draw(p.coarse, p.mat, at);
    };
    const int out = gfx::lab.carParts;
    if (!(out & 4))
        for (const Part& p : body_parts_) part(p, body_);
    if (!(out & 2)) {
        if (!rough)
            for (const Part& p : steer_parts_) part(p, MatrixMultiply(steerM_, body_));
        for (const Part& p : driver_parts_) part(p, body_);
        for (const Part& p : head_parts_) part(p, MatrixMultiply(headM_, body_));
    }
    if (!far && !(out & 2)) {
        for (const Part& p : hand_parts_) part(p, MatrixMultiply(steerM_, body_));
        for (int k = 0; k < 2; ++k)
            for (const Part& p : arm_parts_[k]) part(p, MatrixMultiply(armM_[k], body_));
    }
    if (!(out & 4))
        for (const Part& p : drs_parts_) part(p, MatrixMultiply(drsM_, body_));
    if (rough) {
        for (int a = 0; a < 2 && !(out & 1); ++a)
            for (const Part& p : wheel_parts_[a])
                if (p.pair.vaoId) r.draw(p.pair, p.mat, body_);
        return;
    }
    for (int i = 0; i < 4 && !(out & 1); ++i)
        for (const Part& p : wheel_parts_[wheels_[i].front ? 0 : 1]) part(p, wheel_[i]);
}

// One shadow mesh of some 1,000 triangles for every car (tools/shadowlab, made from one team's car): at speed nobody
// tells the teams' shadows apart. Kept for the whole run; empty where the file is missing.
static Mesh simpleShadow;
static void loadSimpleShadow(const std::string& file) {
    static bool tried = false;
    if (tried) return;
    tried = true;
    if (!FileExists(file.c_str())) return;
    Model m = LoadModel(file.c_str());
    if (m.meshCount == 1) simpleShadow = m.meshes[0], m.meshCount = 0;
    UnloadModel(m);
}

void CarRender::drawShadow(gfx::Renderer& r) const {
    if (simpleShadow.vaoId && (gfx::lab.carShadow == 3 || (gfx::lab.carShadow == 4 && r.cascade() != gfx::Renderer::kCarCascade))) {
        rlDisableBackfaceCulling();  // (its panels are single sheets)
        r.drawShadow(simpleShadow, body_);
        rlEnableBackfaceCulling();
        return;
    }
    if (gfx::lab.carShadow == 2) {  // (to measure: a box in place of the car)
        static const Mesh box = GenMeshCube(1.5f, 0.5f, 4.6f);
        r.drawShadow(box, MatrixMultiply(MatrixTranslate(0, 0.35f, 0), body_));
        return;
    }
#if defined(RR_ES3)
    // (texels of 5 cm or more: LOW's map of the car, and the near map of all levels)
    const bool rough = !gfx::lab.carLodOld && (r.cascade() != gfx::Renderer::kCarCascade || r.shadowSize() <= 512);
#else
    const bool rough = false;
#endif
    if (rough && r.cascade() != gfx::Renderer::kCarCascade && whole_.vaoId) { r.drawShadow(whole_, body_); return; }
    auto all = [&](int k, const Matrix& at) {
#if defined(RR_ES3)
        const bool fine = gfx::lab.carShadow == 1;  // (a phone's map of the car has 2.3 cm texels, and the coarse copy 2 cm cells)
#else
        const bool fine = r.cascade() == gfx::Renderer::kCarCascade;  // (cascade 0 has 5 cm texels)
#endif
        for (const Mesh& m : (fine ? solid_ : rough ? solidRough_ : solidCoarse_)[k]) r.drawShadow(m, at);
    };
    all(kBody, body_);
    all(kHead, MatrixMultiply(headM_, body_));
    all(kSteer, MatrixMultiply(steerM_, body_));
    all(kDrs, MatrixMultiply(drsM_, body_));
    for (int i = 0; i < 4; ++i) all(wheels_[i].front ? kWheelF : kWheelR, wheel_[i]);
}
