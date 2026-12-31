#pragma once
// Mesh building and the one lit shader everything is drawn with.
#include <vector>

#include "env.hpp"
#include "raylib.h"
#include "raymath.h"

struct MeshBuilder {
    std::vector<float> pos, nrm, uv;
    std::vector<unsigned char> col;
    int vertexCount() const { return (int)pos.size() / 3; }
    void vert(Vector3 p, Vector3 n, Color c, float u = 0, float v = 0);
    // A triangle with a flat normal, counter-clockwise seen from the front.
    void tri(Vector3 a, Vector3 b, Vector3 c, Color ca, Color cb, Color cc);
    void tri(Vector3 a, Vector3 b, Vector3 c, Color col) { tri(a, b, c, col, col, col); }
    // A quad a-b-c-d (counter-clockwise from the front).
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color ca, Color cb, Color cc, Color cd);
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) { quad(a, b, c, d, col, col, col, col); }
    // A quad with the normal given (smooth ground and road).
    void quadN(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 n, Color ca, Color cb, Color cc, Color cd);
    Mesh build();  // uploads to the GPU; the builder can be reused afterwards
    void clear();
};

struct LitShader {
    Shader sh{};
    int locSunDir = -1, locSunCol = -1, locSkyAmb = -1, locGndAmb = -1, locFogCol = -1, locFog = -1, locCam = -1,
        locUnlit = -1, locSpec = -1, locHeadPos = -1, locHeadDir = -1, locHeadOn = -1, locExposure = -1;
    bool load();
    void setEnv(const EnvLook& e);
    void setCamera(Vector3 p);
    void setUnlit(bool u);
    void setSpecular(float amount);  // wet-road shine
    void setHeadlights(Vector3 pos, Vector3 dir, float on);
};

Color colorMul(Color c, float k);
Color colorMix(Color a, Color b, float t);
