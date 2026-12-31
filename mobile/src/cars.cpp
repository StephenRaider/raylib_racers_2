#include "cars.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "raymath.h"
#include "rlgl.h"

namespace {

std::string readText(const std::string& path) {
    char* d = LoadFileText(path.c_str());
    if (!d) return {};
    std::string s = d;
    UnloadFileText(d);
    return s;
}

bool readFloats(const std::string& js, size_t from, const char* key, float* out, int n) {
    size_t p = js.find(key, from);
    if (p == std::string::npos) return false;
    p = js.find('[', p);
    if (p == std::string::npos) return false;
    const char* c = js.c_str() + p + 1;
    for (int i = 0; i < n; ++i) {
        char* end;
        out[i] = std::strtof(c, &end);
        if (end == c) return false;
        c = end;
        while (*c == ',' || *c == ' ' || *c == '\n' || *c == '\r' || *c == '\t') ++c;
    }
    return true;
}

std::string readString(const std::string& js, const char* key) {
    size_t p = js.find(key);
    if (p == std::string::npos) return {};
    p = js.find(':', p);
    p = js.find('"', p);
    if (p == std::string::npos) return {};
    size_t q = js.find('"', p + 1);
    return js.substr(p + 1, q - p - 1);
}

}  // namespace

void CarLibrary::init(const std::string& assetsDir) {
    dir_ = assetsDir + "/cars";
    infos_.clear();
    for (int i = 1; i <= 11; ++i) {
        char id[32];
        std::snprintf(id, sizeof id, "f1_2013_%02d", i);
        CarInfo ci;
        ci.id = id;
        const std::string js = readText(dir_ + "/" + id + "/car.json");
        ci.present = !js.empty();
        ci.team = readString(js, "\"livery_of\"");
        if (ci.team.empty()) ci.team = id;
        float col[3];
        if (readFloats(js, 0, "\"team_colour\"", col, 3))
            ci.colour = {(unsigned char)col[0], (unsigned char)col[1], (unsigned char)col[2], 255};
        infos_.push_back(ci);
    }
}

CarLibrary::Slot* CarLibrary::get(int i) {
    if (i < 0 || i >= count() || !infos_[i].present) return nullptr;
    auto it = slots_.find(i);
    if (it != slots_.end()) return &it->second;
    if (!wheelsLoaded_) {
        wheelFront_ = LoadModel((dir_ + "/f1_2013_02/wheel_front.glb").c_str());
        wheelRear_ = LoadModel((dir_ + "/f1_2013_02/wheel_rear.glb").c_str());
        wheelsLoaded_ = true;
    }
    Slot s;
    const std::string d = dir_ + "/" + infos_[i].id;
    s.body = LoadModel((d + "/body.glb").c_str());
    s.flap = LoadModel((d + "/drs_flap.glb").c_str());
    s.hasFlap = s.flap.meshCount > 0;
    const std::string js = readText(d + "/car.json");
    const char* keys[4] = {"\"FL\"", "\"FR\"", "\"RL\"", "\"RR\""};
    for (int k = 0; k < 4; ++k) {
        float h[3] = {k % 2 ? -0.72f : 0.72f, 0.37f, k < 2 ? 1.72f : -1.72f};
        const size_t p = js.find(keys[k], js.find("\"wheels\""));
        if (p != std::string::npos) readFloats(js, p, "\"hub\"", h, 3);
        s.hubs[k] = {h[0], h[1], h[2], k < 2};
    }
    for (Model* m : {&s.body, &s.flap})
        for (int k = 0; k < m->materialCount; ++k) {
            Texture2D& t = m->materials[k].maps[MATERIAL_MAP_DIFFUSE].texture;
            if (t.id != rlGetTextureIdDefault() && t.mipmaps <= 1) {
                GenTextureMipmaps(&t);
                SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
            }
        }
    return &(slots_[i] = s);
}

void CarLibrary::trim(int keep) {
    for (auto it = slots_.begin(); it != slots_.end();) {
        if (it->first != keep) {
            if (it->second.body.meshCount) UnloadModel(it->second.body);
            if (it->second.hasFlap) UnloadModel(it->second.flap);
            it = slots_.erase(it);
        } else {
            ++it;
        }
    }
}

void CarLibrary::draw(int i, const Matrix& base, float steer, float wheelRot, LitShader& sh) {
    Slot* s = get(i);
    if (!s) return;
    auto part = [&](Model& m, Matrix t) {
        for (int k = 0; k < m.materialCount; ++k) m.materials[k].shader = sh.sh;
        m.transform = t;
        DrawModel(m, {0, 0, 0}, 1.0f, WHITE);
    };
    part(s->body, base);
    if (s->hasFlap) part(s->flap, base);
    for (const Hub& h : s->hubs) {
        const bool right = h.x < 0;
        Matrix m = right ? MatrixRotateY(PI) : MatrixIdentity();
        m = MatrixMultiply(m, MatrixRotateX(wheelRot));
        if (h.front) m = MatrixMultiply(m, MatrixRotateY(steer));
        m = MatrixMultiply(m, MatrixTranslate(h.x, h.y, h.z));
        part(h.front ? wheelFront_ : wheelRear_, MatrixMultiply(m, base));
    }
}

float CarLibrary::wheelbaseHalf(int) const { return 1.72f; }
