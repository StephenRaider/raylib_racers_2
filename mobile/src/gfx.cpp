#include "gfx.hpp"

#include <cmath>
#include <cstring>

#include "rlgl.h"

void MeshBuilder::vert(Vector3 p, Vector3 n, Color c, float u, float v) {
    pos.insert(pos.end(), {p.x, p.y, p.z});
    nrm.insert(nrm.end(), {n.x, n.y, n.z});
    uv.insert(uv.end(), {u, v});
    col.insert(col.end(), {c.r, c.g, c.b, c.a});
}

void MeshBuilder::tri(Vector3 a, Vector3 b, Vector3 c, Color ca, Color cb, Color cc) {
    Vector3 n = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
    const float l = Vector3Length(n);
    if (l < 1e-9f) return;
    n = Vector3Scale(n, 1.0f / l);
    vert(a, n, ca); vert(b, n, cb); vert(c, n, cc);
}

void MeshBuilder::quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color ca, Color cb, Color cc, Color cd) {
    tri(a, b, c, ca, cb, cc);
    tri(a, c, d, ca, cc, cd);
}

void MeshBuilder::quadN(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 n, Color ca, Color cb, Color cc, Color cd) {
    vert(a, n, ca); vert(b, n, cb); vert(c, n, cc);
    vert(a, n, ca); vert(c, n, cc); vert(d, n, cd);
}

Mesh MeshBuilder::build() {
    Mesh m{};
    m.vertexCount = vertexCount();
    m.triangleCount = m.vertexCount / 3;
    if (m.vertexCount == 0) return m;
    m.vertices = (float*)MemAlloc(pos.size() * sizeof(float));
    m.normals = (float*)MemAlloc(nrm.size() * sizeof(float));
    m.texcoords = (float*)MemAlloc(uv.size() * sizeof(float));
    m.colors = (unsigned char*)MemAlloc(col.size());
    std::memcpy(m.vertices, pos.data(), pos.size() * sizeof(float));
    std::memcpy(m.normals, nrm.data(), nrm.size() * sizeof(float));
    std::memcpy(m.texcoords, uv.data(), uv.size() * sizeof(float));
    std::memcpy(m.colors, col.data(), col.size());
    UploadMesh(&m, false);
    return m;
}

void MeshBuilder::clear() { pos.clear(); nrm.clear(); uv.clear(); col.clear(); }

Color colorMul(Color c, float k) {
    auto f = [k](int v) { return (unsigned char)std::fmin(255.0f, std::fmax(0.0f, v * k)); };
    return {f(c.r), f(c.g), f(c.b), c.a};
}
Color colorMix(Color a, Color b, float t) {
    auto f = [t](int x, int y) { return (unsigned char)(x + (y - x) * t); };
    return {f(a.r, b.r), f(a.g, b.g), f(a.b, b.b), f(a.a, b.a)};
}

// ------------------------------------------------------------------ the shader
// One lit shader: a sun, hemisphere ambient light, fog, a wet-road shine, and the car's headlights.
// Desktop GL 3.3 and GLES 2 (Android) versions.
#if defined(RR_ANDROID)
#define SH_VER_VS "#version 100\nprecision highp float;\n"
#define SH_VER_FS "#version 100\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
#define SH_VS_IN "attribute"
#define SH_VS_OUT "varying"
#define SH_FS_IN "varying"
#define SH_TEX "texture2D"
#define SH_FRAG_OUT ""
#define SH_FRAG_COL "gl_FragColor"
#else
#define SH_VER_VS "#version 330\n"
#define SH_VER_FS "#version 330\n"
#define SH_VS_IN "in"
#define SH_VS_OUT "out"
#define SH_FS_IN "in"
#define SH_TEX "texture"
#define SH_FRAG_OUT "out vec4 finalColor;\n"
#define SH_FRAG_COL "finalColor"
#endif

static const char* kVS = SH_VER_VS
    SH_VS_IN " vec3 vertexPosition;\n"
    SH_VS_IN " vec2 vertexTexCoord;\n"
    SH_VS_IN " vec3 vertexNormal;\n"
    SH_VS_IN " vec4 vertexColor;\n"
    "uniform mat4 mvp;\nuniform mat4 matModel;\n"
    SH_VS_OUT " vec3 fragPos;\n" SH_VS_OUT " vec2 fragUV;\n" SH_VS_OUT " vec3 fragN;\n" SH_VS_OUT " vec4 fragCol;\n"
    "void main(){\n"
    "  fragPos = vec3(matModel*vec4(vertexPosition,1.0));\n"
    "  fragN = normalize(mat3(matModel[0].xyz, matModel[1].xyz, matModel[2].xyz)*vertexNormal);\n"
    "  fragUV = vertexTexCoord; fragCol = vertexColor;\n"
    "  gl_Position = mvp*vec4(vertexPosition,1.0);\n}\n";

static const char* kFS = SH_VER_FS
    SH_FS_IN " vec3 fragPos;\n" SH_FS_IN " vec2 fragUV;\n" SH_FS_IN " vec3 fragN;\n" SH_FS_IN " vec4 fragCol;\n"
    "uniform sampler2D texture0;\nuniform vec4 colDiffuse;\n"
    "uniform vec3 sunDir;\nuniform vec3 sunCol;\nuniform vec3 skyAmb;\nuniform vec3 gndAmb;\n"
    "uniform vec3 fogCol;\nuniform vec2 fogRange;\nuniform vec3 camPos;\n"
    "uniform float unlit;\nuniform float spec;\nuniform float exposure;\n"
    "uniform vec3 headPos;\nuniform vec3 headDir;\nuniform float headOn;\n"
    SH_FRAG_OUT
    "void main(){\n"
    "  vec4 tex = " SH_TEX "(texture0, fragUV);\n"
    "  vec4 alb = tex*colDiffuse*fragCol;\n"
    "  if (unlit > 0.5) { " SH_FRAG_COL " = vec4(alb.rgb, alb.a); return; }\n"
    "  vec3 N = normalize(fragN);\n"
    "  vec3 V = normalize(camPos - fragPos);\n"
    "  float lam = max(dot(N, sunDir), 0.0);\n"
    "  vec3 amb = mix(gndAmb, skyAmb, N.y*0.5+0.5);\n"
    "  vec3 light = sunCol*lam + amb;\n"
    "  vec3 col = alb.rgb*light;\n"
    "  vec3 H = normalize(sunDir + V);\n"
    "  float sp = pow(max(dot(N,H),0.0), 40.0)*spec*step(0.0, dot(N,sunDir));\n"
    "  col += sunCol*sp*0.6;\n"
    "  float fres = pow(1.0 - max(dot(N,V),0.0), 4.0)*spec;\n"
    "  col += (skyAmb*0.9 + sunCol*0.1)*fres*0.6;\n"
    "  if (headOn > 0.0) {\n"
    "    vec3 L = fragPos - headPos; float d = length(L); L /= max(d, 0.001);\n"
    "    float cone = smoothstep(0.78, 0.93, dot(L, headDir));\n"
    "    float att = cone/(1.0 + d*d*0.0016);\n"
    "    float diff = 0.45 + 0.55*max(dot(N, -L), 0.0);\n"
    "    vec3 hl = vec3(1.0, 0.92, 0.78)*att*diff*headOn*2.6;\n"
    "    col += alb.rgb*hl;\n"
    "    float hs = pow(max(dot(reflect(L,N), V), 0.0), 18.0)*att*spec*headOn;\n"
    "    col += vec3(1.0,0.92,0.78)*hs*1.2;\n"
    "  }\n"
    "  col *= exposure;\n"
    "  float dist = length(camPos - fragPos);\n"
    "  float f = clamp((dist - fogRange.x)/(fogRange.y - fogRange.x), 0.0, 1.0);\n"
    "  f = f*f*(3.0 - 2.0*f);\n"
    "  col = mix(col, fogCol, f);\n"
    "  " SH_FRAG_COL " = vec4(col, alb.a);\n}\n";

bool LitShader::load() {
    sh = LoadShaderFromMemory(kVS, kFS);
    if (sh.id == 0 || sh.id == rlGetShaderIdDefault()) return false;
    sh.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(sh, "matModel");
    sh.locs[SHADER_LOC_MATRIX_MVP] = GetShaderLocation(sh, "mvp");
    locSunDir = GetShaderLocation(sh, "sunDir");
    locSunCol = GetShaderLocation(sh, "sunCol");
    locSkyAmb = GetShaderLocation(sh, "skyAmb");
    locGndAmb = GetShaderLocation(sh, "gndAmb");
    locFogCol = GetShaderLocation(sh, "fogCol");
    locFog = GetShaderLocation(sh, "fogRange");
    locCam = GetShaderLocation(sh, "camPos");
    locUnlit = GetShaderLocation(sh, "unlit");
    locSpec = GetShaderLocation(sh, "spec");
    locHeadPos = GetShaderLocation(sh, "headPos");
    locHeadDir = GetShaderLocation(sh, "headDir");
    locHeadOn = GetShaderLocation(sh, "headOn");
    locExposure = GetShaderLocation(sh, "exposure");
    setUnlit(false);
    setSpecular(0);
    setHeadlights({0, 0, 0}, {0, 0, 1}, 0);
    return true;
}

void LitShader::setEnv(const EnvLook& e) {
    SetShaderValue(sh, locSunDir, &e.sunDir, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, locSunCol, &e.sunColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, locSkyAmb, &e.skyAmbient, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, locGndAmb, &e.groundAmbient, SHADER_UNIFORM_VEC3);
    const float fc[3] = {e.fog.r / 255.0f, e.fog.g / 255.0f, e.fog.b / 255.0f};
    SetShaderValue(sh, locFogCol, fc, SHADER_UNIFORM_VEC3);
    const float fr[2] = {e.fogStart, e.fogEnd};
    SetShaderValue(sh, locFog, fr, SHADER_UNIFORM_VEC2);
    SetShaderValue(sh, locExposure, &e.exposure, SHADER_UNIFORM_FLOAT);
}
void LitShader::setCamera(Vector3 p) { SetShaderValue(sh, locCam, &p, SHADER_UNIFORM_VEC3); }
void LitShader::setUnlit(bool u) { const float f = u ? 1.0f : 0.0f; SetShaderValue(sh, locUnlit, &f, SHADER_UNIFORM_FLOAT); }
void LitShader::setSpecular(float a) { SetShaderValue(sh, locSpec, &a, SHADER_UNIFORM_FLOAT); }
void LitShader::setHeadlights(Vector3 p, Vector3 d, float on) {
    SetShaderValue(sh, locHeadPos, &p, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, locHeadDir, &d, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, locHeadOn, &on, SHADER_UNIFORM_FLOAT);
}
