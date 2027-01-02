#include "gfx.hpp"

#include <cstdarg>
#include <unordered_map>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

#include "mini_json.hpp"
#include "parallel.hpp"
#include "raymath.h"
#include "rlgl.h"

// A few OpenGL calls rlgl does not wrap (multisampled targets), from the GLFW
// that raylib links.
// (RR_ES3: OpenGL ES 3, the phones; the Android game in mobile/ builds this file with it)
#if defined(__ANDROID__)
#include <dlfcn.h>
#include <EGL/egl.h>
static void* glfwGetProcAddress(const char* name) {
    static void* lib = dlopen("libGLESv3.so", RTLD_NOW);
    void* f = lib ? dlsym(lib, name) : nullptr;
    return f ? f : (void*)eglGetProcAddress(name);
}
static int glfwExtensionSupported(const char*) { return 0; }
#else
extern "C" void* glfwGetProcAddress(const char* name);
extern "C" int glfwExtensionSupported(const char* name);
#endif

#if defined(RR_ES3)
// raylib asks for the OpenGL ES 2 extension by this name; it is core in ES 3.
extern "C" void glDrawBuffersEXT(int n, const unsigned* bufs) {
    static auto f = (void (*)(int, const unsigned*))glfwGetProcAddress("glDrawBuffers");
    if (f) f(n, bufs);
}
#endif

namespace gfx {

bool gSmokeTest = false;
#if defined(RR_ES3)
int gDetail = 2;
bool gHalf = true, gKinds = true, gSafe = false, gCloudTex = true, gSmokeHalf = true;
bool gLite = true, gSoftShadows = false;
std::string gTrouble;
int gTroubles = 0;
bool gLab = false;
#endif
std::function<void(const char*)> loadTick;


namespace {

namespace gl {
typedef void (*GenFn)(int, unsigned*);
typedef void (*BindFn)(unsigned, unsigned);
typedef void (*StorageMsFn)(unsigned, int, unsigned, int, int);
typedef void (*FbRbFn)(unsigned, unsigned, unsigned, unsigned);
typedef void (*BlitFn)(int, int, int, int, int, int, int, int, unsigned, unsigned);
typedef void (*CapFn)(unsigned);
typedef void (*DelFn)(int, const unsigned*);
typedef void (*TexImageFn)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*);
TexImageFn texImage2D;
#if defined(RR_ES3)
typedef void (*CompressedFn)(unsigned, int, unsigned, int, int, int, int, const void*);
CompressedFn compressedTexImage2D;
bool astc = false, astcDecodeMode = false;  // (can read ASTC; can be told to unpack it to 8 bits)
#endif
GenFn genTextures;
BindFn bindTexture;
GenFn genRenderbuffers;
BindFn bindRenderbuffer, bindFramebuffer;
StorageMsFn renderbufferStorageMultisample;
FbRbFn framebufferRenderbuffer;
BlitFn blitFramebuffer;
CapFn enable, disable;
typedef void (*TexParamFn)(unsigned, unsigned, int);
TexParamFn texParameteri;
DelFn deleteRenderbuffers;
typedef void (*QueryCounterFn)(unsigned, unsigned);
typedef void (*GetQueryFn)(unsigned, unsigned, unsigned long long*);
GenFn genQueries;                 // (timer queries: core in OpenGL 3.3; only the profiler uses them)
QueryCounterFn queryCounter;
GetQueryFn getQueryObjectui64v;
BindFn beginQuery;
CapFn endQuery;
typedef void (*MultiDrawFn)(unsigned, const int*, unsigned, const void* const*, int, const int*);
MultiDrawFn multiDrawElementsBaseVertex;  // (core in 3.2)
#if defined(RR_ES3)
typedef void (*DrawElementsFn)(unsigned, int, unsigned, const void*);
DrawElementsFn drawElements;
typedef void (*InvalidateFn)(unsigned, int, const unsigned*);
typedef void (*TexMsFn)(unsigned, unsigned, unsigned, unsigned, int, int);
TexMsFn framebufferTexture2DMultisample;  // (EXT_multisampled_render_to_texture; null without it)
InvalidateFn invalidateFramebuffer;  // (a tile renderer need not write out what nobody reads)
bool timers = false;                  // (EXT_disjoint_timer_query)
bool clearInstead = false;            // (what will be drawn over is cleared, not invalidated)
#endif
typedef void (*BufferDataFn)(unsigned, ptrdiff_t, const void*, unsigned);
typedef void (*BufferSubDataFn)(unsigned, ptrdiff_t, ptrdiff_t, const void*);
BufferDataFn bufferData;
BufferSubDataFn bufferSubData;
BindFn bindBuffer;
const unsigned RENDERBUFFER = 0x8D41, FRAMEBUFFER = 0x8D40, READ_FRAMEBUFFER = 0x8CA8, DRAW_FRAMEBUFFER = 0x8CA9;
const unsigned COLOR_ATTACHMENT0 = 0x8CE0, DEPTH_ATTACHMENT = 0x8D00, RGBA16F = 0x881A, DEPTH_COMPONENT24 = 0x81A6;
const unsigned COLOR_BUFFER_BIT = 0x4000, DEPTH_BUFFER_BIT = 0x100, NEAREST = 0x2600, SAMPLE_ALPHA_TO_COVERAGE = 0x809E;
const unsigned TEXTURE_2D = 0x0DE1, DEPTH_COMPONENT = 0x1902, UNSIGNED_INT = 0x1405;
bool load() {
    genRenderbuffers = (GenFn)glfwGetProcAddress("glGenRenderbuffers");
    deleteRenderbuffers = (DelFn)glfwGetProcAddress("glDeleteRenderbuffers");
    bindRenderbuffer = (BindFn)glfwGetProcAddress("glBindRenderbuffer");
    bindFramebuffer = (BindFn)glfwGetProcAddress("glBindFramebuffer");
    renderbufferStorageMultisample = (StorageMsFn)glfwGetProcAddress("glRenderbufferStorageMultisample");
    framebufferRenderbuffer = (FbRbFn)glfwGetProcAddress("glFramebufferRenderbuffer");
    blitFramebuffer = (BlitFn)glfwGetProcAddress("glBlitFramebuffer");
    enable = (CapFn)glfwGetProcAddress("glEnable");
    disable = (CapFn)glfwGetProcAddress("glDisable");
    texParameteri = (TexParamFn)glfwGetProcAddress("glTexParameteri");
    texImage2D = (TexImageFn)glfwGetProcAddress("glTexImage2D");
    genTextures = (GenFn)glfwGetProcAddress("glGenTextures");
    bindTexture = (BindFn)glfwGetProcAddress("glBindTexture");
    multiDrawElementsBaseVertex = (MultiDrawFn)glfwGetProcAddress("glMultiDrawElementsBaseVertex");
    bufferData = (BufferDataFn)glfwGetProcAddress("glBufferData");
    bufferSubData = (BufferSubDataFn)glfwGetProcAddress("glBufferSubData");
    bindBuffer = (BindFn)glfwGetProcAddress("glBindBuffer");
#if defined(RR_ES3)
    drawElements = (DrawElementsFn)glfwGetProcAddress("glDrawElements");
    invalidateFramebuffer = (InvalidateFn)glfwGetProcAddress("glInvalidateFramebuffer");
    typedef const unsigned char* (*GetStringFn)(unsigned, unsigned);
    typedef void (*GetIntFn)(unsigned, int*);
    const GetStringFn getStringi = (GetStringFn)glfwGetProcAddress("glGetStringi");
    const GetIntFn getInteger = (GetIntFn)glfwGetProcAddress("glGetIntegerv");
    compressedTexImage2D = (CompressedFn)glfwGetProcAddress("glCompressedTexImage2D");
    int n = 0;
    bool one = false, two = false;
    if (getStringi && getInteger) getInteger(0x821D /* NUM_EXTENSIONS */, &n);
    for (int i = 0; i < n; ++i) {
        const char* e = (const char*)getStringi(0x1F03 /* EXTENSIONS */, (unsigned)i);
        if (e && !std::strcmp(e, "GL_EXT_multisampled_render_to_texture")) one = true;
        if (e && !std::strcmp(e, "GL_EXT_multisampled_render_to_texture2")) two = true;  // (depth textures too)
        if (e && !std::strcmp(e, "GL_EXT_disjoint_timer_query")) timers = true;
        if (e && !std::strcmp(e, "GL_KHR_texture_compression_astc_ldr")) astc = compressedTexImage2D != nullptr;
        if (e && !std::strcmp(e, "GL_EXT_texture_compression_astc_decode_mode")) astcDecodeMode = true;
    }
    // (Adreno, in Snapdragon phones: a clear is as cheap there and better trodden than telling it to forget)
    const char* chip = (const char*)((const unsigned char* (*)(unsigned))glfwGetProcAddress("glGetString"))(0x1F01 /* RENDERER */);
    TraceLog(LOG_INFO, "RRGO graphics chip: %s%s", chip ? chip : "?", gSafe ? ", safe graphics" : "");
    clearInstead = gSafe || (chip && std::strstr(chip, "Adreno"));
    framebufferTexture2DMultisample = one && two && !gSafe ? (TexMsFn)glfwGetProcAddress("glFramebufferTexture2DMultisampleEXT") : nullptr;
    if (!drawElements || !invalidateFramebuffer || !bufferData || !bufferSubData || !bindBuffer) return false;
#else
    if (!multiDrawElementsBaseVertex || !bufferData || !bufferSubData || !bindBuffer) return false;
#endif
    return texImage2D && genTextures && bindTexture && genRenderbuffers && deleteRenderbuffers && bindRenderbuffer && bindFramebuffer && renderbufferStorageMultisample &&
           framebufferRenderbuffer && blitFramebuffer && enable && disable && texParameteri;
}
}  // namespace gl

// ---------------------------------------------------------------- shaders

// Cards that turn to the camera: people (kPbrVS) and foliage (kPbrInstVS). Told by the tangent's w, which is 1 or -1 on
// anything else; nothing on them needs a tangent.
const char* kCardVS = R"(#version 330
uniform vec3 viewPos;
// the way "up" on an upright card at p: it leans back a little when seen from above
vec3 cardUp(vec3 p, vec3 across, float lean) {
    vec3 d = normalize(viewPos - p), h = d - across * dot(d, across);
    h.y = 0.0;
    float l = length(h);
    return l < 1e-3 ? vec3(0.0, 1.0, 0.0) : normalize(vec3(0.0, 1.0, 0.0) - h / l * lean * max(d.y, 0.0));
}
vec3 anyTangent(vec3 n) { return normalize(cross(n, vec3(0.31, 0.17, 0.93))); }
)";

const char* kPbrVS = R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec4 vertexTangent;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
uniform float depthBias;
out vec3 fragPos;
out vec3 fragNormal;
out vec4 fragTangent;
out vec2 fragUV;
out vec4 fragColor;
void main() {
    if (vertexTangent.w > 1.5) {
        // a spectator (2) or a stretch of a row of them (3), see Kit::person: p is where the corner stands when the card is
        // upright, the tangent (across, up, how much further down in the picture the same people are seen from behind)
        vec3 look = vec3(vertexNormal.x, 0.0, vertexNormal.z), side = normalize(cross(vec3(0.0, 1.0, 0.0), look));
        vec3 foot = vertexPosition - side * vertexTangent.x - vec3(0.0, vertexTangent.y, 0.0);
        vec3 d = viewPos - foot;
        bool behind = dot(d, look) < 0.0, row = vertexTangent.w > 2.5;
        vec3 across = row ? side : normalize(cross(vec3(0.0, 1.0, 0.0), normalize(vec3(d.x, 1e-4, d.z) + look * 0.35 * length(d.xz))));
        fragPos = foot + across * vertexTangent.x + cardUp(foot, across, 0.75) * vertexTangent.y;
        vec3 flat_ = cross(across, vec3(0.0, 1.0, 0.0));
        fragNormal = normalize((row && behind ? -flat_ : flat_) * 0.6 + vec3(0.0, 0.75, 0.0));
        if (row && behind) fragNormal = -fragNormal;  // (its other face: turned over again in the pixel shader)
        fragTangent = vec4(anyTangent(fragNormal), 1.0);
        fragUV = vertexTexCoord + vec2(0.0, behind ? vertexTangent.z : 0.0);
        fragColor = vertexColor;
        gl_Position = mvp * vec4(fragPos, 1.0);
        return;
    }
    fragPos = vec3(matModel * vec4(vertexPosition, 1.0));
    vec3 n = mat3(matNormal) * vertexNormal, t = mat3(matModel) * vertexTangent.xyz;
    fragNormal = n / max(length(n), 1e-9);  // (some models have a few normals of no length)
    fragTangent = vec4(t / max(length(t), 1e-9), vertexTangent.w);
    fragUV = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
    gl_Position.z -= depthBias * 1e-6 * gl_Position.w;
}
)";

const char* kPbrInstVS = R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec4 vertexTangent;
#ifdef PHONE
layout(location = 10) in vec3 treeAt;  // (gfx::SmallInstance)
layout(location = 11) in vec4 treeSize;
layout(location = 12) in vec4 treeTint;
uniform vec2 lodMorph;  // from this distance on, over 1 / so many metres, the tree turns into its next level of detail
#else
layout(location = 10) in mat4 instanceTransform;  // clear of the mesh attributes (0-7)
#endif
uniform mat4 mvp;  // view * projection: the model matrix comes per instance
uniform float depthBias;
out vec3 fragPos;
out vec3 fragNormal;
out vec4 fragTangent;
out vec2 fragUV;
out vec4 fragColor;
void main() {
#ifdef PHONE
    vec3 size = treeSize.xyz / 512.0, tint = treeTint.rgb * 2.5;
    mat4 M = mat4(size.x, 0.0, -size.y, 0.0, 0.0, size.z, 0.0, 0.0, size.y, 0.0, size.x, 0.0, treeAt, 1.0);
#else
    mat4 M = instanceTransform;
    vec3 tint = vec3(M[0][3], M[1][3], M[2][3]);
    M[0][3] = 0.0; M[1][3] = 0.0; M[2][3] = 0.0;
#endif
    vec4 wp = M * vec4(vertexPosition, 1.0);
    fragNormal = normalize(mat3(M) * vertexNormal);
    if (vertexTangent.w > 1.5) {
        // foliage (tools/bake_trees.py, facing_meshes)
        vec3 t = vertexTangent.xyz, d = viewPos - wp.xyz, o;
        float wide = length(M[0].xyz), tall = length(M[1].xyz);
#ifdef PHONE
        // the cards the next level leaves out shrink away, the others grow to its size (green: how much; see treeLevel())
        if (vertexTangent.w < 2.5 || vertexTangent.w > 3.5)
            t *= max(mix(1.0, vertexColor.g * (255.0 / 128.0), clamp((distance(treeAt.xz, viewPos.xz) - lodMorph.x) * lodMorph.y, 0.0, 1.0)), 1e-3);
#endif
        vec3 V = normalize(d), across = normalize(cross(vec3(0.0, 1.0, 0.0), vec3(d.x, 1e-4, d.z)));
        if (vertexTangent.w < 2.5) {  // a lump
            t *= smoothstep(1.5, 5.0, length(d));  // (none right before the lens)
            o = across * t.x * wide + cross(V, across) * t.y * mix(wide, tall, 0.5);
            fragNormal = normalize(fragNormal * 0.85 + normalize(o + V * 1e-3) * 0.40 + V * 0.25);
        } else if (vertexTangent.w < 3.5) {  // the upright picture
            wp.xyz -= vec3(0.0, vertexPosition.y * tall, 0.0);
            o = across * t.x * wide + cardUp(wp.xyz, across, 0.55) * vertexPosition.y * tall;
            fragNormal = normalize(across * t.x * 1.6 + vec3(0.0, 0.25 + 0.5 * vertexPosition.y, 0.0) + V * 0.45);
        } else {  // a branch, turned about its own axis
            vec3 a = mat3(M) * t;
            float hw = length(a);
            o = cross(V, a / hw);
            o = normalize(o + vec3(0.0, 1e-3, 0.0)) * (o.y < 0.0 ? -hw : hw) * (vertexTangent.w < 4.5 ? 1.0 : -1.0);
            fragNormal = normalize(fragNormal * 0.9 + o / hw * 0.35 + V * 0.3);
        }
        wp.xyz += o;
        // the crown's upper side catches the sky, so a wood at a distance is not one dark lump
        fragNormal = normalize(fragNormal + vec3(0.0, 0.25, 0.0));
        tint *= mix(1.06, 1.42, smoothstep(0.35, 1.0, vertexPosition.y + 0.15 * t.y));
    }
    fragPos = wp.xyz;
    fragTangent = vec4(anyTangent(fragNormal), 1.0);
    fragUV = vertexTexCoord;
#ifdef PHONE
    fragColor = vertexColor.rrra * vec4(tint, 1.0);
#else
    fragColor = vertexColor * vec4(tint, 1.0);
#endif
    gl_Position = mvp * wp;
    gl_Position.z -= depthBias * 1e-6 * gl_Position.w;
}
)";

const char* kDepthInstVS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
#ifdef PHONE
layout(location = 10) in vec3 treeAt;
layout(location = 11) in vec4 treeSize;
uniform vec3 away;  // moved by so much, for a tree 1 m tall
#else
layout(location = 10) in mat4 instanceTransform;
#endif
uniform mat4 mvp;
out vec2 uv;
void main() {
#ifdef PHONE
    vec3 size = treeSize.xyz / 512.0;
    mat4 M = mat4(size.x, 0.0, -size.y, 0.0, 0.0, size.z, 0.0, 0.0, size.y, 0.0, size.x, 0.0, treeAt + away * size.z, 1.0);
#else
    mat4 M = instanceTransform;
    M[0][3] = 0.0; M[1][3] = 0.0; M[2][3] = 0.0;
#endif
    uv = vertexTexCoord;
    gl_Position = mvp * (M * vec4(vertexPosition, 1.0));
}
)";

// Shared sky lookups: equirectangular, row 0 at the zenith, u = 0.5 + atan(x, -z) / 2pi.
const char* kSkyCommon = R"(
// LEAN: the phones' medium and low levels, which leave out what is hardly seen on a small screen
#ifdef PHONE
#if PHONE >= 2
#define LEAN 1
#endif
// LITE: plain matt light for whatever is not the road or a car: no highlights, mirrors or fine normals, one look at the shadow map
#if defined(LITE_KIND) // (Renderer::setBudget, by level)
#define LITE 1
#endif
// FOUR_TAPS: shadows with four looks for each map
#if !defined(SOFT_SHADOWS) // (gfx::gSoftShadows)
#define FOUR_TAPS 1
#endif
#endif
// NORMAL: the precision of directions. Half floats do for them, but not for the mirror finish of a car, whose highlights would
// show the steps. (On the desktop "mediump" means nothing.)
#if defined(PHONE) && !defined(CAR)
#define NORMAL mediump
#define LEAST(x) max(x, 1e-4)  // (smaller squares are lost in half floats)
#else
#define NORMAL
#define LEAST(x) x
#endif
const float PI = 3.14159265;
uniform float skyYaw;
vec3 skyRotate(vec3 d) {
    float c = cos(skyYaw), s = sin(skyYaw);
    return vec3(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);
}
vec2 equirect(vec3 d) {
    d = skyRotate(normalize(d));
    return vec2(0.5 + atan(d.x, -d.z) / (2.0 * PI), acos(clamp(d.y, -1.0, 1.0)) / PI);
}
)";

const char* kPbrFS = R"(
in vec3 fragPos;
in NORMAL vec3 fragNormal;
#ifndef FLAT
in NORMAL vec4 fragTangent;
#endif
in vec2 fragUV;
#ifdef ROAD
in vec4 fragColor;  // (one number is spread over two of its channels: grooveAt)
#else
in mediump vec4 fragColor;
#endif
uniform mediump sampler2D albedo0, normal0, orm0, albedo1, normal1, orm1, albedo2, normal2;
uniform sampler2DShadow shadowMap0, shadowMap1, shadowMap2;
uniform int carShadow;     // shadowMap2 (the cars round the one in view) was drawn this frame
uniform mediump sampler2D specAtlas;
uniform mediump sampler2D skyMap;  // the full-resolution sky, for mirror-like reflections (car paint)
uniform int layers;
uniform vec3 layerScale;
uniform mediump vec3 tint;
uniform mediump vec3 layerTint[3];
uniform mediump float roughMul, metalMul, normalStrength, ccRough;
uniform mediump float clearcoat;
uniform float alphaCut;
uniform mediump float translucency;
uniform int vertexTint;
uniform int alphaToCoverage;
uniform int decal;
uniform int detile;
uniform int ground;           // 1 land, 2 track tarmac, 3 other tarmac, 4 painted lines (0: anything else)
uniform mediump vec3 layerMean[3];    // the ground's own colours
uniform mediump vec3 landParams;      // how dry it is, how much farmland, how long the grass
uniform mediump sampler2D noiseMap;
uniform mediump float grime;
uniform mediump float weathering;
uniform mediump float shadowDeepen;
uniform mediump vec3 shadeColour;
#ifdef FLAT
uniform int ormMap;           // 0: roughness and metalness are the same all over, and in roughMul and metalMul
#endif
uniform vec3 viewPos;
uniform mat4 lightVP[3];
uniform vec3 sunDir;      // towards the sun
uniform mediump vec3 sunColor;    // irradiance
uniform mediump vec3 sh[9];       // sky irradiance, spherical harmonics (already scaled)
uniform mediump float specScale;  // sky intensity for reflections
uniform float fogDensity;
uniform mediump vec3 fogColor;    // the sky's mean radiance at the horizon
uniform mediump sampler2D colorMap;
uniform vec4 colorMapRect;
uniform vec2 colorMapRange;
uniform int useColorMap;
uniform vec4 blob[12];   // car footprints: x, z, yaw, ground height
uniform vec2 blobTilt[12];  // how the road under each climbs, per metre of x and of z
uniform int blobCount;
// Height above the road plane a car stands on: level ground would cut its shadow off on a slope.
float overRoad(int i, vec2 d) { return fragPos.y - blob[i].w - dot(blobTilt[i], d); }

// Ambient occlusion round the cars, from their footprints (an F1 car sits 3 cm off the road):
// the ground under and around a car loses most of its sky, and the car's own underside and
// lower body lose some. x: on the sky light, y: on the sun (under the car, where the shadow
// map's bias lets some through).
mediump vec2 carOcclusion(NORMAL vec3 N) {
    mediump vec2 occ = vec2(1.0);
    for (int i = 0; i < blobCount; ++i) {
        vec4 b = blob[i];
        vec2 d = fragPos.xz - b.xy;
        if (dot(d, d) > 40.0) continue;
        mediump float h = overRoad(i, d);
        if (h > 1.4) continue;
        float c = cos(b.z), s = sin(b.z);
        // into the car's frame: x along the car, y across (world x/z -> sim x/-y)
        mediump vec2 l = vec2(c * d.x - s * d.y, -s * d.x - c * d.y);
        mediump vec2 q = abs(l) - vec2(2.35, 0.8);
        mediump float dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
        if (dist > 1.25) continue;
        if (h < 0.15 && N.y > 0.7) {
            // the ground: dark right under the car, a soft halo round it
            mediump float core = 1.0 - smoothstep(-0.45, 0.05, dist);
            mediump float halo = 1.0 - smoothstep(-0.4, 1.2, dist);
            occ.x *= 1.0 - 0.6 * halo - 0.32 * core;
            occ.y *= 1.0 - 0.9 * core;
            // and a patch at each tyre
            mediump vec2 w = vec2((abs(l.x) - 1.72) / 0.6, (abs(l.y) - 0.72) / 0.42);
            occ.x *= 1.0 - 0.5 * (1.0 - smoothstep(0.0, 1.0, length(w)));
        } else {
            // the car (or anything over the footprint): the low parts and the underside see the dark road
            mediump float near = 1.0 - smoothstep(0.0, 0.45, dist);
            mediump float low = 1.0 - smoothstep(0.03, 0.75, h);
            mediump float down = max(-N.y, 0.0) * (1.0 - smoothstep(0.15, 1.0, h));
            occ.x *= 1.0 - near * clamp(0.5 * low + 0.45 * down, 0.0, 0.8);
        }
    }
    return occ;
}
out vec4 finalColor;

mediump vec3 irradianceSH(mediump vec3 n) {
    n = skyRotate(n);
    mediump float x = n.x, y = n.y, z = n.z;
    mediump vec3 e = sh[0] * 0.282095 + sh[1] * 0.488603 * y + sh[2] * 0.488603 * z + sh[3] * 0.488603 * x
           + sh[4] * 1.092548 * x * y + sh[5] * 1.092548 * y * z + sh[6] * 0.315392 * (3.0 * z * z - 1.0)
           + sh[7] * 1.092548 * x * z + sh[8] * 0.546274 * (x * x - y * y);
    return max(e, vec3(0.0));
}

mediump vec3 specLevel(vec2 uv, int k) {
    float w = float(512 >> k), h = float(256 >> k), y0 = float(512 - (512 >> k));
    vec2 px = vec2(clamp(uv.x * w, 0.5, w - 0.5), y0 + clamp(uv.y * h, 0.5, h - 0.5));
    return textureLod(specAtlas, px / 512.0, 0.0).rgb;
}
mediump vec3 prefiltered(vec3 r, mediump float rough) {
    vec2 uv = equirect(r);
    if (rough < 0.06) {
        // clear coat and chrome: the sky itself, sharp, blending into the first blurred level
        mediump vec3 sharp = textureLod(skyMap, uv, 0.0).rgb;
        return mix(sharp, specLevel(uv, 0), rough / 0.06) * specScale;
    }
    mediump float l = clamp(rough, 0.0, 1.0) * 5.0;
    int k = int(floor(l));
    return mix(specLevel(uv, k), specLevel(uv, min(k + 1, 5)), l - float(k)) * specScale;
}

)"  // (split: MSVC caps a single string literal at 16 KB)
R"(
// What a car's paint mirrors: the sky, darker just over the horizon where stands and trees are in its way, and
// under it the road (road: the light it sends up, times pi).
mediump vec3 carMirror(vec3 r, mediump float rough, mediump vec3 road) {
    float soft = 0.05 + 0.4 * rough;
    mediump vec3 sky = prefiltered(vec3(r.x, max(r.y, 0.03), r.z), rough) * mix(0.55, 1.0, smoothstep(0.0, 0.28 + soft, r.y));
    return mix(road / PI, sky, smoothstep(-soft, soft, r.y));
}

// Karis' analytic fit of the split-sum environment BRDF.
mediump vec2 envBRDF(mediump float rough, mediump float NoV) {
    const mediump vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const mediump vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    mediump vec4 r = rough * c0 + c1;
    mediump float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    return vec2(-1.04, 1.04) * a004 + r.zw;
}

#if defined(PHONE) && !defined(CAR)
// In half floats 1 - NoH * NoH is mostly rounding error near a highlight; the cross product gives it without the subtraction.
// (The form of Filament's surface_brdf.fs, github.com/google/filament, Apache License 2.0.)
mediump float D_GGX(mediump vec3 n, mediump vec3 h, mediump float NoH, mediump float a) {
    mediump vec3 c = cross(n, h);
    // (NoH is cut off at 0: the crown of a tree may have its normal turned right away from the light, where c is short as well)
    highp float b = NoH * a, k = a / max((NoH > 0.0 ? dot(c, c) : 1.0) + b * b, 1e-6);
    return min(k * k * (1.0 / PI), 65504.0);
}
#else
float D_GGX(vec3 n, vec3 h, float NoH, float a) {
    float a2 = a * a;
    float d = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-9);  // (d can round to 0 on a mirror finish, and infinity times no light is NaN)
}
#endif
// (in full precision everywhere: the divisor gets smaller than half floats go)
float V_Smith(float NoV, float NoL, float a) {
    float k = a * 0.5;
    return 0.25 / ((NoV * (1.0 - k) + k) * (NoL * (1.0 - k) + k));
}
// (with the sun right behind the camera VoH rounds to more than 1; without the clamp that is NaN: black squares on cars)
mediump vec3 F_Schlick(mediump vec3 f0, mediump float VoH) { return f0 + (1.0 - f0) * pow(clamp(1.0 - VoH, 0.0, 1.0), 5.0); }

// Each tap is a hardware 2x2 comparison (linear-filtered depth compare), so a 3x3
// pattern of them is a soft 4x4 filter.
// r: taps each way, spread: texels between them (up to 2 without gaps). rim: 0 inside, 1 at the map's border and beyond.
mediump float shadowIn(sampler2DShadow map, mat4 vp, vec3 n, float offset, float bias, int r, float spread, out mediump float rim) {
    vec4 lp = vp * vec4(fragPos + n * offset, 1.0);
    vec3 p = lp.xyz / lp.w * 0.5 + 0.5;
    vec2 m = abs(p.xy - 0.5);
    rim = p.z < 1.0 ? smoothstep(0.42, 0.48, max(m.x, m.y)) : 1.0;
    if (rim >= 1.0) return 1.0;
    vec2 texel = 1.0 / vec2(textureSize(map, 0));
#ifdef LITE
    if (r == 1) return texture(map, vec3(p.xy, p.z - bias));
#endif
#ifdef PHONE
#ifdef FOUR_TAPS
    // (four taps on the corners of the 3x3 tent: under half the reads, nearly the same edge)
    if (r == 1) {
        vec2 o = texel * spread * 0.62;
        float z = p.z - bias;
        return 0.25 * (texture(map, vec3(p.xy + o, z)) + texture(map, vec3(p.xy - o, z))
                     + texture(map, vec3(p.xy + vec2(o.x, -o.y), z)) + texture(map, vec3(p.xy + vec2(-o.x, o.y), z)));
    }
#endif
#endif
    mediump float lit = 0.0, count = 0.0;
    for (int x = -r; x <= r; ++x)
        for (int y = -r; y <= r; ++y) {
            mediump float w = float((r + 1 - abs(x)) * (r + 1 - abs(y)));  // (a tent, so that the edge fades evenly)
            lit += w * texture(map, vec3(p.xy + vec2(x, y) * texel * spread, p.z - bias));
            count += w;
        }
    return lit / count;
}

// Two cascades: the sharp one near the camera, then the coarse one out to ~1 km, one fading into the other; and over
// them the cars near the one in view, from their own fine map (about 1 cm a texel, a tight
// bias so the shadow reaches in under the floor, and a wide filter for a soft edge).
mediump float shadow(vec3 n) {
    mediump float rim, sc = 1.0;
    if (carShadow != 0) {
        float up = clamp(dot(n, normalize(sunDir)), 0.0, 1.0);
        // (the car's own skin needs the whole width of the filter, or it shades itself in fine stripes)
#ifdef FOUR_TAPS
        // (four taps each)
        if (clearcoat > 0.0) sc = shadowIn(shadowMap2, lightVP[2], n, 0.016 + 0.06 * sqrt(1.0 - up * up), 0.00006, 1, 1.9, rim);
        else sc = shadowIn(shadowMap2, lightVP[2], n, 0.012 + 0.03 * (1.0 - up), 0.00004, 1, 1.9, rim);
#else
        if (clearcoat > 0.0) sc = shadowIn(shadowMap2, lightVP[2], n, 0.012 + 0.05 * sqrt(1.0 - up * up), 0.00004, 2, 1.5, rim);
#ifdef PHONE
        else sc = shadowIn(shadowMap2, lightVP[2], n, 0.012 + 0.03 * (1.0 - up), 0.00004, 2, 2.0, rim);
#else
        else sc = shadowIn(shadowMap2, lightVP[2], n, 0.012 + 0.03 * (1.0 - up), 0.00004, 3, 2.0, rim);
#endif
#endif
        sc = mix(sc, 1.0, rim);
    }
    mediump float s = shadowIn(shadowMap0, lightVP[0], n, 0.08, 0.00008, 1, 1.9, rim);
    if (rim > 0.0) {
        mediump float none;
        s = mix(s, shadowIn(shadowMap1, lightVP[1], n, 0.5, 0.00006, 0, 1.0, none), rim);
    }
    return min(sc, s);
}

// a cheap arithmetic hash (no sin)
float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
// Tiling noise (512 x 512, made in init): R and G broad fractal noise, evenly spread over 0..1; B plain value
// noise, 64 cells a tile; A tyre marks. One fetch replaces a dozen arithmetic hashes.
mediump float vnoise(vec2 p) { return texture(noiseMap, p * (1.0 / 64.0)).b; }
// Tyre marks along the road, 0..1: metres from the line they follow, metres along.
mediump float tyreMarks(vec2 p) { return texture(noiseMap, vec2(p.x / 10.24 + 0.5, p.y / 96.0)).a; }
// How far the racing line is from the middle of the track, m: 20 m in red, the last 8 bits of it in alpha.
float grooveAt() { return (fragColor.r + fragColor.a / 255.0 - 0.5) * 20.0; }

#ifdef WEATHER
WEATHER_FUNCTIONS
#else
#define sunC sunColor
#endif
const float kMipBias = 0.0;  // (phones, gMips 2: one level finer than asked for)
struct Surface { mediump vec3 albedo; mediump vec3 n; mediump vec3 orm; };

// one texture layer; the normal map only where it is large enough to see
void sampleLayer(mediump sampler2D a, mediump sampler2D nm, mediump sampler2D o, float scale, mediump vec3 lt, mediump float w, bool detail, inout Surface s) {
    if (w <= 0.001) return;
    vec2 uv = fragUV / scale;
    mediump vec3 al = texture(a, uv, kMipBias).rgb;
    if (detile != 0) al *= 0.84 + 0.26 * texture(noiseMap, fragPos.xz * 0.0045).r;
    s.albedo += pow(al, vec3(2.2)) * lt * w;
#ifdef FLAT
    // (no normal map; the other one often is a single colour)
    mediump vec3 finish = vec3(1.0);
    if (ormMap != 0) finish = texture(o, uv, kMipBias).rgb;
    s.n.z += w;
    s.orm += finish * w;
#else
    s.n += (detail ? texture(nm, uv, kMipBias).rgb * 2.0 - 1.0 : vec3(0.0, 0.0, 1.0)) * w;
    s.orm += texture(o, uv, kMipBias).rgb * w;
#endif
}

// ---- the ground. Its textures only give the grain, divided by their mean colour (layerTint); the colour itself
// is layerMean, varied here. Far off the grain is not fetched at all.
mediump vec3 grain(mediump sampler2D t, vec2 uv, mediump vec3 norm, mediump float amount) {
    mediump vec3 c = texture(t, uv, kMipBias).rgb;
    return mix(vec3(1.0), c * c * norm, amount);
}
// a stripe of half-width w metres at distance d, faded out as it gets thinner than a pixel (px metres)
mediump float stripe(float d, float w, float px) {
    return clamp((w - abs(d)) / px + 0.5, 0.0, 1.0) * min(1.0, 2.0 * w / px);
}

// The land. fragUV: metres beyond the tarmac's edge, metres beyond the barrier. fragColor: r wear where cars run
// wide, g bare earth, b gravel as a distance to its border (0.5 on it, 8 m the full range).
void groundLand(float dist, inout Surface s) {
    vec2 p = fragPos.xz;
    float edge = fragUV.x, beyond = fragUV.y;
    float px = clamp(fwidth(edge), 1e-3, 50.0);
    mediump vec4 a = texture(noiseMap, p * 0.00239), b = texture(noiseMap, p.yx * 0.0189 + 0.3);
    vec2 pw = fwidth(p);
    b = mix(b, vec4(0.5), 0.8 * smoothstep(0.2, 1.0, max(pw.x, pw.y)));  // (from high up its 53 m tile would show)
    mediump float wear = fragColor.r, earth = fragColor.g;
    mediump float sd = (fragColor.b - 0.5) * 8.0 + (b.g - 0.5) * 0.4 + (b.b - 0.5) * 0.25;
    mediump float e = max(0.05, 0.7 * px);
    mediump float gravel = smoothstep(-e, e, sd);
    mediump float cmix = useColorMap != 0 ? smoothstep(colorMapRange.x, colorMapRange.y, dist) : 0.0;
    if (cmix > 0.0) {
        // the distant mesh is too coarse for these: a baked map of them takes over
        mediump vec3 c = texture(colorMap, (p - colorMapRect.xy) * colorMapRect.zw).rgb;
        wear *= 1.0 - cmix;
        earth = mix(earth, c.g, cmix);
        gravel = mix(gravel, c.b, cmix);
    }

    // grass: green, with drier and clover patches; mown in bands along the track, long and dull behind the barrier
    mediump float wild = smoothstep(-0.4, 2.5, beyond + (b.b - 0.5) * 3.0);
    // (broad and soft: small strong patches look like camouflage from the air)
    mediump vec4 m = texture(noiseMap, p.yx * 0.0053 + 0.71);
    mediump float dry = smoothstep(0.35, 1.10, a.r * 0.62 + m.g * 0.28 + b.g * 0.10 + landParams.x);
    mediump vec3 g = mix(layerMean[0], vec3(0.094, 0.098, 0.036) * (0.90 + 0.12 * m.b + 0.08 * b.g), wild * landParams.z);
    g = mix(g, vec3(0.122, 0.112, 0.045), 0.62 * dry);
    g *= mix(vec3(1.0), vec3(0.88, 0.94, 0.90), smoothstep(0.45, 0.95, m.r) * (1.0 - dry));
    // (the mower's stripes lean one way, then the other: one paler and yellower, one darker and bluer)
    mediump float band = smoothstep(0.47, 0.53, abs(fract(edge * 0.19) - 0.5) * 2.0) - 0.5;
    g *= 1.0 + vec3(0.32, 0.26, 0.15) * band * (1.0 - wild) * (1.0 - smoothstep(0.5, 2.0, px));
    g *= (0.91 + 0.18 * a.g) * (1.0 + (0.07 + 0.07 * wild) * (b.b - 0.5));
    if (landParams.y > 0.0 && beyond > 45.0) {
        // farmland: fields of their own colour with dark hedges between them
        vec2 q = mat2(0.93, 0.37, -0.37, 0.93) * p / vec2(210.0, 140.0)
               + 0.20 * sin(p.yx * vec2(0.0071, 0.0083) + 1.6 * sin(p * 0.0037 + 1.0));
        q.x += 5.0 * hash(vec2(floor(q.y), 2.0));  // (rows of fields, each row shifted)
        vec2 cell = floor(q), f = 0.5 - abs(fract(q) - 0.5);
        float h = hash(cell), k = landParams.y * smoothstep(45.0, 80.0, beyond);
        mediump vec3 crop = h < 0.35 ? g : h < 0.55 ? vec3(0.185, 0.150, 0.070) : h < 0.78 ? vec3(0.050, 0.082, 0.028) : vec3(0.125, 0.125, 0.052);
        g = mix(g, crop * (0.85 + 0.3 * b.r), k * 0.8);
        g = mix(g, vec3(0.030, 0.042, 0.018), k * 0.85 * step(0.4, fract(h * 7.3)) * (1.0 - smoothstep(0.7, 2.6, min(f.x * 210.0, f.y * 140.0) + b.b)));
    }

    // earth: worn along the tarmac, in ruts where cars run wide, and the dark floor of the woods
    mediump float bare = smoothstep(0.3, 0.7, earth + ((b.b - 0.5) * 0.5 + (b.g - 0.5) * 0.5) * smoothstep(0.0, 0.3, earth));
    // (the foot of the barrier, where nobody mows)
    bare = max(bare, 0.75 * (1.0 - smoothstep(0.1, 0.9, abs(beyond + 0.1) + (b.r - 0.5) * 0.9)) * smoothstep(0.35, 0.7, b.g + 0.4 * (a.r - 0.5)));
    if (edge < 6.0) {
        float wob = edge + (b.r - 0.5) * 0.7;
        mediump float rut = max(stripe(wob - 1.9, 0.2, max(px, 0.12)), stripe(wob - 3.6, 0.2, max(px, 0.12)));
        bare = max(bare, wear * max(0.75 * rut, 0.8 * (1.0 - smoothstep(1.4, 4.2, edge + (b.g - 0.5) * 2.4))));
        bare = max(bare, 0.6 * (1.0 - smoothstep(0.2, 1.5, edge + (b.g - 0.5) * 1.3)));
    }
    mediump vec3 d = mix(layerMean[1], vec3(0.066, 0.052, 0.034), smoothstep(3.0, 14.0, beyond) * smoothstep(0.45, 0.85, earth)) * (0.8 + 0.4 * b.r);

    // gravel: raked along the track, dirtier at its border
    float along = edge + (b.r - 0.5) * 1.2;
    mediump float rake = sin(along * 12.6) * (1.0 - smoothstep(0.06, 0.2, px)) * 0.10
               + (abs(fract(along * 0.4) - 0.5) - 0.25) * 0.22 * (1.0 - smoothstep(0.6, 2.0, px));
    mediump vec3 v = layerMean[2] * (0.88 + 0.24 * b.g) * (1.0 + rake) * mix(0.72, 1.0, smoothstep(0.0, 1.2, sd + 4.0 * cmix));

    mediump float wg = (1.0 - bare) * (1.0 - gravel), wd = bare * (1.0 - gravel);
    s.n = vec3(0.0, 0.0, 1.0);
    if (dist < 130.0) {
        mediump float k = 1.0 - smoothstep(70.0, 130.0, dist);
#ifdef LITE
        bool near = false;
#else
        bool near = dist < 40.0;
#endif
        mediump float kn = 1.0 - smoothstep(20.0, 40.0, dist);
        vec2 u0 = p / (layerScale.x * (beyond > 0.7 ? 1.7 : 1.0)), u1 = p / layerScale.y, u2 = p / layerScale.z;
        if (wg > 0.01) {
            g *= grain(albedo0, u0, layerTint[0], k * (1.0 - 0.45 * smoothstep(12.0, 70.0, dist)));
            // tufts and clippings, a hand to a stride across; coarser where nobody mows
            mediump vec4 t = texture(noiseMap, p * mix(0.19, 0.13, step(0.7, beyond)) + 0.17);
            g *= 1.0 + k * mix(0.38, 0.60, wild) * vec3(1.05, 1.0, 0.8) * (0.55 * t.g + 0.45 * t.b - 0.5);
            if (near) s.n.xy += (texture(normal0, u0).xy * 2.0 - 1.0) * wg * kn;
        }
        if (wd > 0.01) {
            d *= grain(albedo1, u1, layerTint[1], k);
            if (near) s.n.xy += (texture(normal1, u1).xy * 2.0 - 1.0) * wd * kn;
        }
        if (gravel > 0.01) {
            v *= grain(albedo2, u2, layerTint[2], k);
            if (near) s.n.xy += (texture(normal2, u2).xy * 2.0 - 1.0) * gravel * kn;
        }
    }
    s.albedo = g * wg + d * wd + v * gravel;
    s.orm = vec3(1.0, 0.95, 0.0);
}
)"
R"(
// Tarmac. fragUV: metres across, metres along the lap. On the track (ground 2) fragColor.rgb: where the racing
// line runs (0.5 in the middle, 20 m the full range), how much rubber lies on it, and how hard cars brake there.
void groundTarmac(float dist, inout Surface s) {
    vec2 uv = fragUV, p = fragPos.xz;
    float px = max(fwidth(uv.x), 1e-3), py = max(fwidth(uv.y), 1e-3);
    mediump vec4 b = texture(noiseMap, p * 0.0151);
    mediump vec3 c = layerMean[0] * (0.89 + 0.22 * b.r);
    mediump float rough = 0.92;
    bool track = ground == 2;

    // laid in lanes, resurfaced in lengths: each its own grey, with a seam between
    float laneW = track ? 3.9 : 4.6;
    vec2 q = vec2(uv.x / laneW + 0.5, uv.y / 173.0);
    q.y += 0.31 * hash(vec2(floor(q.x), 7.0)) * float(!track);
    vec2 cell = floor(q);
    c *= 0.96 + 0.055 * hash(cell) + 0.045 * hash(vec2(cell.y, 3.0));
    float seamX = (fract(q.x + 0.5) - 0.5) * laneW, seamY = (fract(q.y + 0.5) - 0.5) * 173.0;
    c *= 1.0 - max(0.20 * stripe(seamX, 0.013, px), 0.10 * stripe(seamY, 0.03, py));

    if (track) {
        // the racing line: a dark band where the cars run, two wheel tracks in it, streaked along the road
        float x = uv.x - grooveAt();
        mediump vec4 r = texture(noiseMap, vec2(x * 0.105, uv.y * 0.0023));
        float ax = abs(x) - 0.78;
        mediump float core = exp(-x * x * 0.17), wheels = exp(-ax * ax * 5.0);
        mediump float rub = fragColor.g * (0.72 * core + 0.28 * wheels) * (0.62 + 0.76 * r.r);
        c *= 1.0 - 0.60 * clamp(rub, 0.0, 1.0);
        // tyre marks: long smooth bands, most of them into the corners
        c *= 1.0 - 0.62 * (0.10 + 0.90 * fragColor.b) * tyreMarks(vec2(x, uv.y));
        // off the line: dust and marbles, paler and browner towards the edges
        mediump float dust = smoothstep(2.2, 6.5, abs(x)) * (0.45 + 0.55 * b.g);
        c = mix(c, vec3(0.185, 0.168, 0.142), 0.34 * dust);
        rough -= 0.10 * clamp(rub, 0.0, 1.0);
    } else {
        // run-off and pit lane: a few old marks, swinging out across it
        c *= 1.0 - 0.30 * tyreMarks(vec2(uv.x + 7.0 * sin(uv.y * 0.019), uv.y * 0.8)) * smoothstep(0.35, 0.65, b.g);
    }

    if (dist < 110.0) {
        mediump float k = 1.0 - smoothstep(55.0, 110.0, dist);
        // the aggregate, and close by the single stones in it (no cracks or square repairs: a racing road has
        // neither, and under a car a repair reads as a broken shadow)
        vec2 u = uv / layerScale.x;
        c *= grain(albedo0, u, layerTint[0], 0.45 * k);
        if (dist < 24.0) c *= grain(albedo0, u.yx * 3.1, layerTint[0], 0.30 * (1.0 - smoothstep(8.0, 24.0, dist)));
        if (dist < 30.0) s.n.xy = (texture(normal0, u).xy * 2.0 - 1.0) * (1.0 - smoothstep(10.0, 30.0, dist));
    }
    s.albedo = c;
    s.n.z = 1.0;
    s.orm = vec3(1.0, rough, 0.0);
}

// White lines: thermoplastic gone grey, worn through where wheels cross it.
void groundPaint(float dist, inout Surface s) {
    mediump vec4 b = texture(noiseMap, fragPos.xz * 0.043);
    mediump vec4 r = texture(noiseMap, vec2(fragUV.x * 0.21, fragUV.y * 0.011));
    mediump vec3 c = layerMean[0] * (0.74 + 0.30 * b.r);
    c = mix(c, vec3(0.15, 0.147, 0.14), 0.65 * smoothstep(0.66, 0.92, b.b * 0.5 + r.r * 0.5));
    if (dist < 60.0) c *= grain(albedo0, fragUV / layerScale.x, layerTint[0], 0.6 * (1.0 - smoothstep(30.0, 60.0, dist)));
    s.albedo = c;
    s.n = vec3(0.0, 0.0, 1.0);
    s.orm = vec3(1.0, 0.82, 0.0);
}

void main() {
    float outAlpha = 1.0;
#ifdef CUT
    if (alphaCut > 0.0) {
        // mipmaps average thin leaves and wires away: boost alpha with the mip level
        vec2 uv0 = fragUV / layerScale.x;
        vec2 dx = dFdx(uv0 * vec2(textureSize(albedo0, 0))), dy = dFdy(uv0 * vec2(textureSize(albedo0, 0)));
        float lod = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-8));
        float a = texture(albedo0, uv0).a * (1.0 + 0.12 * max(lod, 0.0));
        if (alphaToCoverage != 0) {
            // a sharp edge one pixel wide, which the multisampling turns into coverage
            // (leaves keep a soft one: their edges are not cut with scissors)
            outAlpha = clamp((a - alphaCut) / max(fwidth(a), translucency > 0.0 ? 0.22 : 1e-4) + 0.5, 0.0, 1.0);
            if (outAlpha <= 0.0) discard;
        } else if (a < alphaCut) discard;
    }
#endif
    mediump vec3 wts = layers > 1 ? fragColor.rgb : vec3(1.0, 0.0, 0.0);
    wts /= max(wts.r + wts.g + wts.b, 1e-4);
    Surface s = Surface(vec3(0.0), vec3(0.0), vec3(0.0));
    float camDist = length(viewPos - fragPos);
#ifdef LITE
    bool detail = false;
#else
    bool detail = camDist < 90.0;
#endif
#ifdef ROAD
    if (ground == 4) groundPaint(camDist, s);
    else groundTarmac(camDist, s);
#else
    if (ground == 1) groundLand(camDist, s);
    else if (ground == 4) groundPaint(camDist, s);
    else if (ground != 0) groundTarmac(camDist, s);
    else {
        sampleLayer(albedo0, normal0, orm0, layerScale.x, layerTint[0], wts.r, detail, s);
        if (layers > 1) sampleLayer(albedo1, normal1, orm1, layerScale.y, layerTint[1], wts.g, detail, s);
        if (layers > 2) sampleLayer(albedo2, normal2, orm1, layerScale.z, layerTint[2], wts.b, detail, s);
    }
#endif
    mediump vec3 albedo = s.albedo * tint;
    if (weathering > 0.0) {  // far off, tiles and ribs finer than a few pixels would shimmer: only their mean is left
        vec2 px = fwidth(fragUV);
        albedo = mix(albedo, vec3(1.0), 0.85 * smoothstep(0.022, 0.075, max(px.x, px.y)));
    }
    if (vertexTint != 0) albedo *= fragColor.rgb;
    mediump float grimeDust = 0.0;
    if (grime > 0.0) {
        // kerbs: fresh paint, a little dusty in patches; tyre rubber only where the racing line runs over them.
        // fragColor: g how far out from the road (1.25 m the full range), b how much they are driven on here
        float out_ = fragColor.g * 1.25;
        mediump vec4 k = texture(noiseMap, vec2(out_ * 0.31, fragUV.y * 0.0041));  // long streaks along the road
        mediump float dusty = grime * smoothstep(0.45, 1.0, texture(noiseMap, fragPos.xz * 0.021).g);
        albedo = mix(albedo, vec3(0.30, 0.28, 0.25), 0.16 * dusty);
        float d = (out_ - 0.42) / 0.42;
        mediump float rubber = grime * fragColor.b * exp(-d * d) * (0.5 + 0.5 * smoothstep(0.25, 0.75, k.r));
        albedo = mix(albedo, vec3(0.030, 0.029, 0.028), 0.88 * rubber);
        grimeDust = 0.5 + 0.3 * rubber;  // (paint is matt: no sheen of sky over the colours)
    }
    if (weathering > 0.0) {
        mediump float lie = clamp(normalize(fragNormal).y, 0.0, 1.0), foot = 1.0 - fragColor.a;
        mediump vec4 big = texture(noiseMap, fragUV * 0.017), mid = texture(noiseMap, fragUV.yx * 0.083 + 0.4);
        mediump float run = texture(noiseMap, vec2(fragUV.x * 0.29, fragUV.y * 0.0105)).r;  // where the rain runs down
        mediump float w = weathering;
        albedo *= mix(1.0, (0.70 + 0.52 * big.r) * (0.84 + 0.30 * mid.g), w);
        mediump float streak = smoothstep(0.52, 0.90, run) * (0.35 + 0.65 * smoothstep(0.30, 0.75, big.g)) * (1.0 - lie);
        albedo *= mix(vec3(1.0), vec3(0.50, 0.475, 0.43), 0.75 * w * streak);
        mediump float splash = clamp(foot * 2.4 * (0.45 + 0.9 * mid.r), 0.0, 1.0) * (1.0 - lie);
        albedo = mix(albedo, albedo * vec3(0.46, 0.43, 0.36) + vec3(0.008, 0.009, 0.004), 0.85 * w * splash);
        mediump float moss = lie * smoothstep(0.50, 0.85, 0.55 * big.g + 0.45 * mid.r);
        albedo = mix(albedo, vec3(0.060, 0.062, 0.036), 0.62 * w * moss);
        grimeDust = max(grimeDust, 0.7 * w * max(streak, splash));
    }
    mediump float ao = s.orm.r * (decal != 0 || ground == 2 ? 1.0 : fragColor.a);
    mediump float rough = clamp(mix(s.orm.g * roughMul, 0.95, grimeDust * 0.6), 0.04, 1.0);
    mediump float metal = clamp(s.orm.b * metalMul, 0.0, 1.0);
#ifdef WEATHER
    // ---- wet ground and floodlights: works on the surface sampled above, whatever it is
    mediump vec3 glowCol = glowOf(albedo);
    mediump float flood = 0.0, film = 0.0;
    wetSurface(camDist, albedo, s.n, rough, metal, flood, film);
    mediump vec3 sunC = sunColor * mix(1.0, flood, floodFill.a);
    mediump float fan = (ground > 0 || grime > 0.0) && floodFill.a > 0.0 && blobCount > 0 && camDist < 160.0 ? lampShade() : 1.0;
#endif

    // (interpolated normals and tangents may cancel out or line up: no division by zero then)
    NORMAL vec3 Ng = dot(fragNormal, fragNormal) > LEAST(1e-12) ? normalize(fragNormal) : vec3(0.0, 1.0, 0.0);
    NORMAL vec3 N = !gl_FrontFacing && translucency <= 0.0 ? -Ng : Ng;  // (leaves carry the crown\'s normal on both faces)
    mediump vec2 carOcc = blobCount > 0 ? carOcclusion(N) : vec2(1.0);
    ao *= carOcc.x;
#if defined(FLAT) || defined(LITE)
    NORMAL vec3 n = N;
#else
    NORMAL vec3 T = fragTangent.xyz - N * dot(N, fragTangent.xyz);
    if (!(dot(T, T) > LEAST(1e-8))) T = cross(N, abs(N.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0));
    T = normalize(T);
    NORMAL vec3 B = cross(N, T) * fragTangent.w;
    mediump vec3 tn = s.n;
    tn.xy *= normalStrength;
    NORMAL vec3 n = normalize(mat3(T, B, N) * tn);
#endif

    vec3 V = normalize(viewPos - fragPos);
    NORMAL float NoV = clamp(dot(n, V), 1e-4, 1.0);  // (a dot product of unit vectors can round to more than 1, and pow() of less than 0 is NaN)
#ifdef LITE
    mediump vec3 f0 = mix(vec3(0.04), albedo, metal);
    mediump vec3 diffuseColor = albedo * (1.0 - metal);
    vec3 L = normalize(sunDir);
    float NoL = clamp(dot(n, L), 0.0, 1.0);
    mediump float shRaw = (NoL > 0.0 || translucency > 0.0) ? shadow(Ng) : 0.0;
    if (translucency > 0.0) shRaw = 0.22 + 0.78 * shRaw;
#ifdef WEATHER
    if (ground > 0 || grime > 0.0) shRaw = mix(shRaw, mix(shRaw, 1.0, 0.6) * fan, floodFill.a);
#endif
    mediump float sh = (NoL > 0.0 ? shRaw : 0.0) * carOcc.y;
    vec3 col = diffuseColor / PI * sunC * NoL * sh;
    if (translucency > 0.0) {
        mediump float back = max(dot(-n, L), 0.0) * (0.5 + 0.5 * pow(max(dot(-V, L), 0.0), 4.0));
        col += diffuseColor / PI * sunC * back * translucency * shRaw * fragColor.a;
    }
    mediump vec3 E = irradianceSH(n);
#ifdef WEATHER
    E += floodFill.rgb * flood * (0.7 + 0.3 * n.y) * (0.35 + 0.65 * fan);
#endif
    mediump float sunStrength = clamp((sunColor.g - 0.8) / 2.5, 0.0, 1.0);
    mediump float inShade = clamp(1.0 - sh, 0.0, 1.0) * sunStrength;
    mediump vec3 amb = E / PI * ao * (diffuseColor * (1.0 - shadowDeepen * inShade) * mix(vec3(1.0), shadeColour, inShade) + f0);
#ifdef WEATHER
    amb += glowCol;
#endif
#else
    // paint under lacquer hardly reflects by itself: there is next to no step in the refractive index
    mediump vec3 f0 = mix(vec3(0.04 - 0.034 * clearcoat), albedo, metal);
    mediump vec3 diffuseColor = albedo * (1.0 - metal);
    mediump float a = rough * rough;

    // sun
    vec3 L = normalize(sunDir);
    vec3 H = L + V;
    H = dot(H, H) > 1e-8 ? normalize(H) : n;
    float NoL = clamp(dot(n, L), 0.0, 1.0);
    float NoH = clamp(dot(n, H), 0.0, 1.0), VoH = clamp(dot(V, H), 0.0, 1.0);
    vec3 col = vec3(0.0);
    mediump float shRaw = (NoL > 0.0 || translucency > 0.0) ? shadow(Ng) : 0.0;
    if (translucency > 0.0) shRaw = 0.22 + 0.78 * shRaw;  // light finds its way through a crown
#ifdef WEATHER
    if (ground > 0 || grime > 0.0) shRaw = mix(shRaw, mix(shRaw, 1.0, 0.6) * fan, floodFill.a);
#endif
    mediump float sh = (NoL > 0.0 ? shRaw : 0.0) * carOcc.y;
    // the shading normal can face the sun when the surface does not: no light there
    sh *= smoothstep(-0.05, 0.05, dot(Ng, L));
    mediump vec3 F = F_Schlick(f0, VoH);
    vec3 spec = D_GGX(n, H, NoH, a) * V_Smith(NoV, NoL, a) * F;
    mediump vec3 kd = (1.0 - F) * diffuseColor / PI;
    mediump float Fc = 0.04 + 0.96 * pow(1.0 - VoH, 5.0);
    float ac = ccRough * ccRough;
    float cc = clearcoat * D_GGX(n, H, NoH, ac) * V_Smith(NoV, NoL, ac) * Fc;
    col += (kd + spec) * (1.0 - clearcoat * Fc) * sunC * NoL * sh + cc * sunC * NoL * sh;
    if (translucency > 0.0) {
        // light through the leaves: the shady side of a tree glows a little towards the sun
        mediump float back = max(dot(-n, L), 0.0) * (0.5 + 0.5 * pow(max(dot(-V, L), 0.0), 4.0));
        col += diffuseColor / PI * sunC * back * translucency * shRaw * fragColor.a;
    }

    // sky: diffuse from the SH, reflections from the prefiltered atlas
    mediump vec3 E = irradianceSH(n);
#ifdef LEAN
    mediump vec3 blurred = E;  // (next to nothing is lost by taking the light from the normal's side for a rough reflection)
#else
    mediump vec3 blurred = rough > 0.8 ? irradianceSH(reflect(-V, n)) : vec3(0.0);
#endif
    // a car stands on tarmac, not on the ground of the sky picture (a meadow, which turned its lower parts olive)
    mediump vec3 road = vec3(0.0);
    if (clearcoat > 0.0) {
        road = 0.13 * (irradianceSH(vec3(0.0, 1.0, 0.0)) + sunC * max(L.y, 0.0));
        E = mix(E, road, 0.85 * smoothstep(0.1, -0.8, n.y));
    }
#ifdef WEATHER
    mediump vec3 fillE = floodFill.rgb * flood * (0.7 + 0.3 * n.y) * (0.35 + 0.65 * fan) * (clearcoat > 0.0 ? 1.0 + 0.9 * floodFill.a : 1.0);  // (a car stands among the lamps: they light all its sides)
    E += fillE;
#endif
    mediump vec2 ab = envBRDF(rough, NoV);
    vec3 R = reflect(-V, n);
    // reflections of the ground below the horizon are darker than the sky there
    mediump float horizon = clamp(1.0 + dot(R, Ng) * 1.5, 0.0, 1.0);
    // rough surfaces reflect a blur of the whole sky: the SH irradiance is close enough
    // and saves the reflection lookup
    mediump vec3 envSpec = (rough > 0.8 ? blurred / PI * specScale : clearcoat > 0.0 ? carMirror(R, rough, road) : prefiltered(R, rough)) * (f0 * ab.x + ab.y) * horizon * horizon;
#ifdef WEATHER
    envSpec += fillE * 0.10 * (f0 * ab.x + ab.y);
    if (film > 0.0) envSpec = wetMirror(envSpec, R, f0 * ab.x + ab.y, rough, film, fillE);
#endif
    mediump float specAO = clamp(pow(NoV + ao, exp2(-16.0 * a - 1.0)) - 1.0 + ao, 0.0, 1.0);
    // deeper, cooler shade: inside a shadow only the sky lights a surface, so on a sunny sky pull that
    // light down a bit and towards blue (an overcast sky has no sun to contrast with)
    mediump float sunStrength = clamp((sunColor.g - 0.8) / 2.5, 0.0, 1.0);
    mediump float inShade = clamp(1.0 - sh, 0.0, 1.0) * sunStrength;
    mediump vec3 shadeTint = mix(vec3(1.0), shadeColour, inShade);
    mediump vec3 amb = diffuseColor * E / PI * ao * (1.0 - shadowDeepen * inShade) * shadeTint + envSpec * specAO;
    if (clearcoat > 0.0) {
        // (never quite a mirror at a glancing angle, and not as blue as the sky: the team colour has to stay itself)
        mediump float FcV = 0.04 + 0.50 * pow(1.0 - NoV, 5.0);
        mediump vec3 c = carMirror(reflect(-V, Ng), ccRough, road);
        c = mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, 0.55);
        c *= mix(vec3(1.0), albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.02), 0.6);
        amb = amb * (1.0 - clearcoat * FcV) + clearcoat * FcV * c * specAO;
    }
#ifdef WEATHER
    if (clearcoat > 0.0) {
        // under floodlights lacquer mirrors the lit surroundings: a bright band of barriers and stands, less road, dark sky
        vec3 Rf = reflect(-V, N);
        mediump float band = 0.14 * smoothstep(0.5, 0.02, abs(Rf.y - 0.06)) + 0.05 * step(Rf.y, 0.0);
        amb += clearcoat * fillE * band * (0.05 + 0.95 * pow(max(1.0 - NoV, 0.0), 4.0)) * specAO;
    }
    // (a dry road worn smooth shines a little under the lamps too, looking towards them)
    if (lightCount > 0 && film <= 0.05 && ground >= 2 && camDist < 300.0)
        amb += lampGlints(n, V, 0.46, 0.16) * carOcc.y * fan;
    if (lightCount > 0 && (film > 0.05 || clearcoat > 0.0))
        amb += lampGlints(clearcoat > 0.0 ? N : n, V, clearcoat > 0.0 ? 0.13 : max(rough, 0.16), clearcoat > 0.0 ? clearcoat : film) * carOcc.y;
    amb += glowCol;
#endif
#endif
    col += amb;
    // the one gate before the blurs and the bloom, which would make a disc of a single bad pixel; the target holds 65504
    col = dot(col, vec3(1.0)) < 1e6 ? clamp(col, vec3(0.0), vec3(2000.0)) : vec3(0.0);

    // aerial perspective: fade to the blurred sky along the view ray, warmer towards the sun
    float dist = length(viewPos - fragPos);
    float fogDepth = dist * fogDensity;
#ifdef WEATHER
    fogDepth *= fogDepth / (fogDepth + 0.35);  // thin nearby, closing in further off
    fogDepth *= mix(1.0, 0.05 + 0.95 * smoothstep(100.0, 480.0, dist), wet.w);  // in rain it is depth that hides things: the cars close by stay clear
#endif
    mediump float fog = 1.0 - exp(-fogDepth);
    mediump vec3 fogCol = fogColor + sunC * 0.03 * pow(max(dot(-V, L), 0.0), 8.0);
    col = mix(col, fogCol, fog);
    if (decal != 0) outAlpha = fragColor.a * texture(albedo0, fragUV / layerScale.x).a;
    finalColor = vec4(col, outAlpha);
}
)";

// What rain and floodlights add to the scene shader (Renderer::Weather): only in the second pair of programs.
const char* kWeatherFS = R"(
uniform mediump sampler2D trackMap;   // r floodlight, g racing line, b where water collects, a the road's height
uniform vec4 trackMapRect;
uniform vec2 trackMapY;       // lowest height, range
uniform mediump vec4 wet;             // wetness, dried line, puddles, rain
uniform float weatherTime;
uniform mediump vec4 floodFill;       // rgb: light from all round; a: how much of the directional light is a floodlight
uniform mediump float glow;
uniform vec4 glowRect[3];
uniform mediump vec3 glowGain;
uniform int lightCount;
uniform vec3 lightPos[24];
uniform vec3 lightCol[24];
uniform mediump vec3 blobTint[12];

mediump vec3 glowOf(mediump vec3 albedo) {
    if (glow <= 0.0) return vec3(0.0);
    mediump float g = glow;
    for (int i = 0; i < 3; ++i) {
        vec4 r = glowRect[i];
        if (fragUV.x > r.x && fragUV.x < r.z && fragUV.y > r.y && fragUV.y < r.w) g = glowGain[i];
    }
    return albedo * g;
}

// Water on the surface: it fills the pores (darker), then lies on top as a film (smooth) and stands in the low
// spots (puddles). The racing line dries first. Cars, crowds and leaves are left alone.
void wetSurface(float camDist, inout mediump vec3 albedo, inout mediump vec3 tn, inout mediump float rough, inout mediump float metal, out mediump float flood, out mediump float film) {
    mediump vec4 m = texture(trackMap, (fragPos.xz - trackMapRect.xy) * trackMapRect.zw);
    flood = m.r * (1.0 - 0.85 * smoothstep(7.0, 24.0, fragPos.y - trackMapY.x - m.a * trackMapY.y));
    if (ground == 1) flood *= 0.48;  // the lamps are aimed at the road, not the grass
    if (floodFill.a > 0.0 && clearcoat <= 0.0 && ground == 0 && translucency <= 0.0) {
        // stands, fences and buildings: they face the lamps, which reach them well behind the barrier and high up
        mediump float high = 1.0 - 0.8 * smoothstep(14.0, 40.0, fragPos.y - trackMapY.x - m.a * trackMapY.y);
        flood = mix(flood, max(flood, 1.12 * pow(m.r, 0.30) * high), floodFill.a);
    }
    if (floodFill.a > 0.0 && ground == 2) {
        // tarmac at night: dark, darker still where the cars run, with its grain and patches drawn harder; paint stays
        mediump float l = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
        mediump float paint = smoothstep(0.24, 0.42, l);
        mediump float k = 0.50 * clamp(pow(l / 0.12, 0.30), 0.7, 1.4) * (1.0 - 0.32 * m.g) * (0.86 + 0.28 * vnoise(fragPos.xz * 0.06));
        albedo *= mix(vec3(1.0), mix(k * vec3(1.05, 1.0, 0.92), vec3(0.9), paint), floodFill.a);
    }
    film = 0.0;
    if (wet.x <= 0.0 || clearcoat > 0.0 || alphaCut > 0.0) return;
    mediump float up = abs(normalize(fragNormal).y);
    mediump float w = wet.x * smoothstep(0.35, 0.85, up);
    // patches that drain well or badly, and the drier line with a ragged edge
#ifdef LEAN
    mediump vec4 wn = texture(noiseMap, fragPos.xz * 0.0033);
    mediump float broad = wn.r, mid = wn.b, small = wn.g;
#else
    mediump float broad = vnoise(fragPos.xz * 0.045), mid = vnoise(fragPos.xz * 0.21), small = vnoise(fragPos.xz * 0.9);
#endif
    w *= 1.0 - wet.y * smoothstep(0.2, 0.75, m.g + 0.35 * (mid - 0.5));
    w = clamp(w * (0.8 + 0.4 * broad), 0.0, 1.0);
    if (w <= 0.01) return;
    mediump float soft = ground == 1 ? 1.0 : 0.0;  // grass, earth and gravel take the water in
    mediump float pores = clamp((rough - 0.4) / 0.45, 0.0, 1.0) * (1.0 - metal);
    mediump float dark = mix(1.0, mix(0.40, 0.60, soft), min(w * 1.4, 1.0) * pores);
    // on tarmac the water lies in streaks along the road, thin where the tyres have just pushed it away
    mediump float thick = 0.6;
    if (ground == 2 || ground == 3) {
        thick = texture(noiseMap, vec2(fragUV.x * 0.085, fragUV.y * 0.0031)).r;
        thick = clamp(thick * 1.1 - 0.15 + 0.40 * wet.z, 0.0, 1.0);
        if (ground == 2) {
            float ax = abs(fragUV.x - grooveAt()) - 0.78;
            thick *= 1.0 - 0.75 * exp(-ax * ax * 4.0);
        }
    }
    mediump float grey = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
    albedo = max(mix(vec3(grey), albedo, 1.0 - 0.22 * w * soft), 0.0) * dark;
    // standing water: broad shapes where the road holds it, broken up by finer noise
    mediump float hold = m.b * 0.6 + broad * 0.25 + mid * 0.17 + thick * 0.20 + small * 0.06;
    mediump float level = mix(0.90, 0.52, wet.z);
    mediump float pool = wet.z > 0.0 ? smoothstep(level, level + 0.07, hold) * smoothstep(0.5, 0.9, w) * (1.0 - 0.75 * soft) : 0.0;
    pool *= smoothstep(0.93, 0.99, up);
    rough = mix(rough, mix(mix(0.52, 0.17, thick), 0.62, soft), w);
    rough = mix(rough, 0.05, pool);
    albedo *= 1.0 - 0.35 * pool;
    tn = mix(tn, vec3(0.0, 0.0, 1.0), max(w * mix(0.86, 0.98, smoothstep(5.0, 32.0, camDist)) * (1.0 - soft), pool));
#ifndef LEAN
    if (wet.w > 0.0 && camDist < 26.0) {
        // drops keep the water moving
        vec2 q = fragPos.xz * 7.0;
        vec2 d = vec2(vnoise(q + vec2(weatherTime * 5.0, 3.0)), vnoise(q + vec2(11.0, -weatherTime * 5.6))) - 0.5;
        tn.xy += d * 0.08 * wet.w * w * (1.0 - smoothstep(8.0, 26.0, camDist)) * (1.0 - soft);
    }
#endif
    film = max(w * (1.0 - 0.6 * soft), pool);
}

// What the wet road mirrors: less sky low down, where walls and trees stand in front of it, and the cars, from
// the same footprints as their contact shadows (a box per car, in the car's colour).
mediump vec3 wetMirror(mediump vec3 sky, vec3 R, mediump vec3 spec, mediump float rough, mediump float film, mediump vec3 light) {
    // the skyline: noise at the point the ray reaches some way off, so that it keeps its place beside the road
    mediump float line = 0.015 + 0.13 * texture(noiseMap, (fragPos.xz + R.xz * 70.0) * 0.0047).g;
    mediump float blur = 0.012 + 0.16 * rough;
    mediump vec3 c = sky * mix(1.0, mix(0.26, 1.0, smoothstep(line - blur, line + blur, R.y)), film) * (1.0 - 0.35 * wet.w * film);
    for (int i = 0; i < blobCount; ++i) {
        vec4 b = blob[i];
        vec2 d = fragPos.xz - b.xy;
        if (dot(d, d) > 400.0) continue;
        float cs = cos(b.z), sn = sin(b.z);
        vec3 o = vec3(cs * d.x - sn * d.y, overRoad(i, d), -sn * d.x - cs * d.y);
        vec3 r = vec3(cs * R.x - sn * R.z, R.y - dot(blobTilt[i], R.xz), -sn * R.x - cs * R.z);
        r = mix(r, vec3(1e-4), lessThan(abs(r), vec3(1e-4)));
        vec3 t0 = (vec3(-2.45, 0.06, -0.85) - o) / r, t1 = (vec3(2.3, 0.80, 0.85) - o) / r;
        vec3 a = min(t0, t1), e = max(t0, t1);
        float tn = max(max(a.x, a.y), a.z), tf = min(min(e.x, e.y), e.z);
        // (soft at the edges, the more so the further the ray went: the film is not a mirror)
        float go = max(tn, 0.0);
        float k = 0.35 + (0.12 + 0.6 * rough) * go;
        float hit = smoothstep(-k, k, tf - go) * step(0.0, tf);
        // the flanks: how near the ray passes to the middle of the car, seen along the ray, with a wide soft edge
        vec2 q = o.xz + r.xz * 0.5 * (go + max(tf, go)), rd = normalize(r.xz);
        float side = abs(dot(q, vec2(-rd.y, rd.x))), wide = 0.85 * abs(rd.x) + 2.3 * abs(rd.y);
        hit *= 1.0 - smoothstep(0.35 * wide, wide + 0.25 + 0.12 * go, side);
        // gone a few metres from the car, and torn into flecks where the water is thin
        float up = o.y + r.y * go;
        hit *= exp(-0.17 * go) * (1.0 - smoothstep(0.25, 0.85, up));
        vec2 along = normalize(R.xz);  // (measured from the car: far from the origin the turning of R would tear it into dots)
        mediump float torn = 0.65 * vnoise(vec2(dot(d, vec2(-along.y, along.x)) * 2.6, dot(d, along) * 0.45))
#ifdef LEAN
                   + 0.175;
#else
                   + 0.35 * vnoise(fragPos.xz * 1.7);
#endif
        hit *= mix(0.40, 1.0, smoothstep(0.30, 0.66, torn));
        // tyres and floor are what stands lowest, the paint comes above them
        mediump vec3 body = mix(vec3(0.025), blobTint[i], 0.25 + 0.75 * smoothstep(0.05, 0.38, up));
        c = mix(c, body * (irradianceSH(vec3(0.0, 1.0, 0.0)) * 0.5 + light) / PI * spec, hit * film * 0.85);
    }
    return c;
}

// How much of the floodlight gets past the cars to the ground here: every mast near by throws a shadow of its own, each as
// faint as its share of the light, so that a car stands in a fan of them.
mediump float lampShade() {
    float all = 0.0, kept = 0.0;
    for (int i = 0; i < blobCount; ++i) {
        vec4 b = blob[i];
        vec2 d = fragPos.xz - b.xy;
        if (dot(d, d) > 90.0 || abs(overRoad(i, d)) > 0.6) continue;
        float cs = cos(b.z), sn = sin(b.z);
        vec2 o = vec2(cs * d.x - sn * d.y, -sn * d.x - cs * d.y);
        for (int k = 0; k < lightCount; ++k) {
            vec3 l = lightPos[k] - fragPos;
            float q = dot(l.xz, l.xz) / max(l.y * l.y, 1.0);
            if (l.y < 4.0 || q > 14.0) continue;
            float w = 1.0 / ((1.0 + q) * (1.0 + q));
            vec2 s = vec2(cs * l.x - sn * l.z, -sn * l.x - cs * l.z) / l.y;
            float hit = 0.0;
            for (int j = 0; j < 3; ++j) {   // the floor and sidepods, the body, the wing and the airbox
                float h = 0.22 + 0.30 * float(j);
                vec2 e = abs(o + s * h - vec2(j == 2 ? -1.1 : 0.0, 0.0)) - (j == 0 ? vec2(2.25, 0.80) : j == 1 ? vec2(1.75, 0.55) : vec2(1.05, 0.38));
                float away = length(max(e, 0.0)) + min(max(e.x, e.y), 0.0), soft = 0.13 + 0.30 * h;
                hit = max(hit, 1.0 - smoothstep(-soft, soft, away));
            }
            all += w;
            kept += w * (1.0 - hit);
        }
    }
    return all > 0.0 ? kept / all : 1.0;
}

// Highlights of the lamps and rear lights: a plain GGX lobe each, which wet road draws out into streaks.
mediump vec3 lampGlints(NORMAL vec3 n, vec3 V, mediump float rough, mediump float amount) {
    mediump float a = rough * rough, NoV = max(dot(n, V), 0.02);
    vec3 sum = vec3(0.0);
    for (int i = 0; i < lightCount; ++i) {
        vec3 d = lightPos[i] - fragPos;
        float d2 = dot(d, d) + 0.25;
        vec3 l = d * inversesqrt(d2);
        float nl = dot(n, l);
        if (nl <= 0.0) continue;
        vec3 h = normalize(l + V);
        float s = D_GGX(n, h, max(dot(n, h), 0.0), a) * V_Smith(NoV, nl, a) * (0.03 + 0.97 * pow(1.0 - clamp(dot(V, h), 0.0, 1.0), 5.0));
        sum += lightCol[i] * (min(s, 40.0) * nl / d2);
    }
    return min(sum, vec3(12.0)) * amount;
}
)";

const char* kDepthVS = R"(#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
void main() { gl_Position = mvp * vec4(vertexPosition, 1.0); }
)";
const char* kDepthFS = R"(#version 330
out vec4 finalColor;
void main() { finalColor = vec4(1.0); }
)";

const char* kDepthCutVS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
uniform mat4 mvp;
out vec2 uv;
void main() { uv = vertexTexCoord; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)";
const char* kDepthCutFS = R"(#version 330
in vec2 uv;
uniform sampler2D tex;
uniform float alphaCut;
uniform float uvScale;
out vec4 finalColor;
void main() {
    vec2 dx = dFdx(uv / uvScale * vec2(textureSize(tex, 0))), dy = dFdy(uv / uvScale * vec2(textureSize(tex, 0)));
    float lod = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-8));
    if (texture(tex, uv / uvScale).a * (1.0 + 0.12 * max(lod, 0.0)) < alphaCut) discard;
    finalColor = vec4(1.0);
}
)";

const char* kSkyVS = R"(#version 330
in vec3 vertexPosition;
uniform mat4 mvp;   // projection * rotation-only view
out vec3 dir;
void main() {
    dir = vertexPosition;
    vec4 p = mvp * vec4(vertexPosition, 1.0);
    gl_Position = p.xyww;  // on the far plane
}
)";
const char* kSkyFS = R"(
in vec3 dir;
uniform mediump sampler2D skyTex;
uniform float skyScale;
uniform vec3 sunDir;
uniform vec3 sunColor;
uniform float halo;
uniform float mist;
uniform vec3 mistColor;
out vec4 finalColor;
void main() {
    vec3 d = normalize(dir);
    vec3 c = texture(skyTex, equirect(d)).rgb * skyScale;
    // the sun disc (it was taken out of the image), about 0.53 degrees across
    float cosA = dot(d, normalize(sunDir));
    float disc = smoothstep(0.99996, 0.99999, cosA);
    c += sunColor * disc * 20000.0 + sunColor * pow(max(cosA, 0.0), 600.0) * 2.0;
    c += sunColor * (pow(max(cosA, 0.0), 14.0) * 0.05 + pow(max(cosA, 0.0), 3.0) * 0.012) * halo;  // a bright, hazy glow round the sun
    if (mist > 0.0) c = mix(c, mistColor, clamp(mist * 1.3 * exp(-max(d.y, 0.0) * mix(9.0, 1.6, mist)), 0.0, 1.0));
    finalColor = vec4(c, 1.0);
}
)";

const char* kTonemapFS = R"(#version 330
in vec2 fragTexCoord;
uniform mediump sampler2D texture0;
uniform mediump sampler2D bloomTex;
uniform mediump float exposure;
uniform mediump float bloomAmt;
uniform mediump float grade;
uniform mediump float glare;
uniform mediump float vignette;  // 0.35 default
uniform mediump float neutral;   // 0..1: broadcast grade, no S-curve or warm/cool split, natural saturation
uniform mediump float saturation;  // 1: as it is
uniform mediump float contrast;    // 0: as it is; about a mid grey
uniform mediump float tv;        // 0..1: on top of that, the contrast, colour and warm highlights of a TV broadcast
uniform sampler2D depthTex;
uniform vec3 camFwd;      // the camera's axes, right and up scaled by the tan of the half field of view
uniform vec3 camRightT;
uniform vec3 camUpT;
uniform vec3 sunDirW;
uniform mediump vec3 sunTint;     // the sun's colour, normalised
uniform vec3 sunUV;       // where the sun is on screen (uv, 1 when in front of the camera)
uniform float aspect;
out vec4 finalColor;
mediump vec3 aces(mediump vec3 x) {
#ifdef PHONE
    x = min(x, vec3(64.0));  // (white long before that; the square of much more does not fit in half floats)
#endif
    const mediump float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}
void main() {
    mediump vec3 hdr = texture(texture0, fragTexCoord).rgb * exposure;
    if (bloomAmt > 0.0) hdr += texture(bloomTex, fragTexCoord).rgb * bloomAmt;  // (the bloom is already in exposed units)
    hdr *= 1.0 - 0.22 * glare;  // the haze look is a stop or so darker, so the sunlit side does not blow out
    if (glare > 0.0) {
        vec2 ndc = fragTexCoord * 2.0 - 1.0;
        vec3 ray = normalize(camFwd + camRightT * ndc.x + camUpT * ndc.y);
        float cs = max(dot(ray, normalize(sunDirW)), 0.0);
        // looking towards the sun: a warm veil over everything (light scattered inside the lens)
        hdr += sunTint * (pow(cs, 5.0) * 0.09 + pow(cs, 40.0) * 0.18) * glare;
        if (sunUV.z > 0.5) {
            // the sun itself, if it is not behind something: a bright core, a bloom and ghosts across the frame
            mediump float vis = 0.0;
            for (int i = 0; i < 8; ++i) {
                float a = float(i) * 0.785398, r = 0.012 + 0.012 * float(i & 1);
                vec2 u = sunUV.xy + vec2(cos(a) / aspect, sin(a)) * r;
                vis += (u.x > 0.0 && u.x < 1.0 && u.y > 0.0 && u.y < 1.0 && texture(depthTex, u).r > 0.99999) ? 0.125 : 0.0;
            }
            vec2 dv = (fragTexCoord - sunUV.xy) * vec2(aspect, 1.0);
            float r = length(dv);
            mediump vec3 g = sunTint * (exp(-r * 9.0) * 0.9 + exp(-r * 2.5) * 0.18);
            vec2 axis = (vec2(0.5) - sunUV.xy);
            for (int k = 0; k < 3; ++k) {
                vec2 gp = sunUV.xy + axis * (0.7 + 0.55 * float(k));
                float gr = length((fragTexCoord - gp) * vec2(aspect, 1.0));
                float rad = 0.05 + 0.03 * float(k);
                g += mix(vec3(1.0, 0.8, 0.5), vec3(0.6, 0.8, 1.0), float(k) / 2.0) * (smoothstep(rad, rad * 0.55, gr) * 0.05 + smoothstep(0.012, 0.0, abs(gr - rad)) * 0.05);
            }
            hdr += g * vis * glare;
        }
    }
    mediump vec3 c = aces(hdr);
    c = pow(c, vec3(1.0 / 2.2));
    if (glare > 0.0) c = mix(c, c * 0.9 + vec3(0.045, 0.04, 0.033), 0.7 * glare);  // lifted, hazy blacks
    if (grade > 0.0) {
        // a little contrast and colour, cool shade and warm light
        mediump vec3 g = mix(c, c * c * (3.0 - 2.0 * c), 0.35 * (1.0 - neutral));
        mediump float luma = dot(g, vec3(0.2126, 0.7152, 0.0722));
        g = mix(vec3(luma), g, mix(mix(1.12, 0.74, glare), 1.0, neutral));  // (muted in the sunny haze look)
        g *= mix(mix(vec3(0.95, 0.98, 1.05), vec3(1.05, 1.01, 0.94), smoothstep(0.12, 0.75, luma)), vec3(1.0), neutral);
        c = mix(c, clamp(g, 0.0, 1.0), grade);
    }
    if (tv > 0.0) {
        // deep shadows and bright lights about a mid grey, more colour in what is only half coloured, and the
        // light a touch warm, but white left white
        mediump vec3 g = mix(c, c * c * (3.0 - 2.0 * c), 0.52);
        mediump float hi = max(g.r, max(g.g, g.b)), lo = min(g.r, min(g.g, g.b));
        mediump float luma = dot(g, vec3(0.2126, 0.7152, 0.0722));
        g = mix(vec3(luma), g, 1.18 - 0.14 * (hi - lo));
        mediump float light = smoothstep(0.52, 0.78, luma) * (1.0 - smoothstep(0.86, 0.98, luma)) * smoothstep(-0.12, 0.0, g.r - g.b);  // (not the sky)
        g *= mix(vec3(0.990, 0.994, 1.022), vec3(1.030, 1.004, 0.960), light);
        c = mix(c, clamp(g, 0.0, 1.0), tv);
    }
    if (contrast > 0.0) c = mix(c, c * c * (3.0 - 2.0 * c), contrast);
    if (saturation != 1.0) c = clamp(mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, saturation), 0.0, 1.0);
    mediump vec2 q = fragTexCoord - 0.5;
    c *= 1.0 - dot(q, q) * vignette;  // a gentle vignette
    finalColor = vec4(c, 1.0);
}
)";

// From a small picture to a larger screen, in one go of seven looks: along an edge the steps are smoothed, across it the
// picture is sharpened, never past what is there already (no halos). Works on the finished colours, as the eye sees them.
const char* kUpscaleFS = R"(#version 330
in vec2 fragTexCoord;
uniform mediump sampler2D texture0;
uniform vec2 texel;    // of the small picture
uniform mediump float sharp;
out vec4 finalColor;
mediump float lum(mediump vec3 c) { return dot(c, vec3(0.30, 0.59, 0.11)); }
void main() {
    vec2 p = fragTexCoord;
    mediump vec3 m = texture(texture0, p).rgb;
    mediump vec3 a = texture(texture0, p + texel * vec2(-0.9, -0.9)).rgb, b = texture(texture0, p + texel * vec2(0.9, -0.9)).rgb;
    mediump vec3 c = texture(texture0, p + texel * vec2(-0.9, 0.9)).rgb, d = texture(texture0, p + texel * vec2(0.9, 0.9)).rgb;
    mediump float la = lum(a), lb = lum(b), lc = lum(c), ld = lum(d);
    mediump vec2 g = vec2(lb + ld - la - lc, lc + ld - la - lb);
    mediump float len = length(g);
    mediump vec2 t = len > 0.001 ? vec2(-g.y, g.x) / len : vec2(0.0);
    mediump vec3 along = 0.5 * (texture(texture0, p + t * texel * 0.8).rgb + texture(texture0, p - t * texel * 0.8).rgb);
    mediump vec3 base = mix(m, along, 0.5 * smoothstep(0.15, 0.6, len));
    mediump vec3 lo = min(m, min(min(a, b), min(c, d))), hi = max(m, max(max(a, b), max(c, d)));
    finalColor = vec4(clamp(base + (base - 0.25 * (a + b + c + d)) * sharp, lo, hi), 1.0);
}
)";

// Edge smoothing on the finished picture, in place of multisampling (phones). Written for this game after the published ideas of
// FXAA (T. Lottes, NVIDIA white paper, 2011); no code taken from it. Both kinds leave at once where nothing has contrast.
// Quick: five looks tell which way an edge runs, four more along it are averaged. FINE: finds the two ends of the edge and moves
// the look across it by as much as the staircase is off there, so that long shallow steps go too; thin lines are softened a little.
const char* kEdgeFS = R"(#version 330
in vec2 fragTexCoord;
uniform mediump sampler2D texture0;
uniform vec2 texel;
uniform vec2 edge;     // the last place that belongs to the picture
out vec4 finalColor;
mediump float lum(mediump vec3 c) { return dot(c, vec3(0.30, 0.59, 0.11)); }
mediump vec3 at(vec2 p) { return texture(texture0, min(p, edge)).rgb; }
void main() {
    vec2 p = fragTexCoord;
    mediump vec3 m = texture(texture0, p).rgb;
    mediump float lm = lum(m);
#ifndef FINE
    mediump float a = lum(at(p + texel * vec2(-0.5, -0.5))), b = lum(at(p + texel * vec2(0.5, -0.5)));
    mediump float c = lum(at(p + texel * vec2(-0.5, 0.5))), d = lum(at(p + texel * vec2(0.5, 0.5)));
    mediump float lo = min(lm, min(min(a, b), min(c, d))), hi = max(lm, max(max(a, b), max(c, d)));
    if (hi - lo < max(0.035, hi * 0.11)) { finalColor = vec4(m, 1.0); return; }
    mediump vec2 dir = vec2(c + d - a - b, a + c - b - d);  // along the edge
    mediump float small = 1.0 / (min(abs(dir.x), abs(dir.y)) + max((a + b + c + d) * 0.03, 0.008));
    vec2 o = clamp(dir * small, -6.0, 6.0) * texel;
    mediump vec3 near = 0.5 * (at(p - o * 0.1667) + at(p + o * 0.1667));
    mediump vec3 wide = 0.5 * near + 0.25 * (at(p - o * 0.5) + at(p + o * 0.5));
    mediump float lw = lum(wide);
    finalColor = vec4(lw < lo || lw > hi ? near : wide, 1.0);
#else
    mediump float n = lum(at(p + vec2(0.0, -texel.y))), s = lum(at(p + vec2(0.0, texel.y)));
    mediump float w = lum(at(p + vec2(-texel.x, 0.0))), e = lum(at(p + vec2(texel.x, 0.0)));
    mediump float lo = min(lm, min(min(n, s), min(w, e))), hi = max(lm, max(max(n, s), max(w, e)));
    mediump float range = hi - lo;
    if (range < max(0.030, hi * 0.10)) { finalColor = vec4(m, 1.0); return; }
    mediump float nw = lum(at(p - texel)), se = lum(at(p + texel));
    mediump float ne = lum(at(p + vec2(texel.x, -texel.y))), sw = lum(at(p + vec2(-texel.x, texel.y)));
    mediump float gh = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * lm) + abs(ne + se - 2.0 * e);
    mediump float gv = abs(nw + ne - 2.0 * n) + 2.0 * abs(w + e - 2.0 * lm) + abs(sw + se - 2.0 * s);
    bool level = gh >= gv;
    mediump float l1 = level ? n : w, l2 = level ? s : e;
    mediump float g1 = abs(l1 - lm), g2 = abs(l2 - lm);
    vec2 across = level ? vec2(0.0, texel.y) : vec2(texel.x, 0.0), along = level ? vec2(texel.x, 0.0) : vec2(0.0, texel.y);
    if (g1 >= g2) across = -across;
    mediump float mean = 0.5 * (lm + (g1 >= g2 ? l1 : l2)), limit = 0.25 * max(g1, g2);
    vec2 q = p + 0.5 * across;
    float dn = 0.0, dp = 0.0, stepOf = 1.0;
    mediump float en = 0.0, ep = 0.0;
    bool doneN = false, doneP = false;
    for (int i = 0; i < 6; ++i) {   // 1, 2, 3.5, 5.5, 8.5, 12.5 texels
        if (!doneN) dn += stepOf, en = lum(at(q - along * dn)) - mean, doneN = abs(en) >= limit;
        if (!doneP) dp += stepOf, ep = lum(at(q + along * dp)) - mean, doneP = abs(ep) >= limit;
        if (doneN && doneP) break;
        stepOf = i == 0 ? 1.0 : i == 1 ? 1.5 : i == 2 ? 2.0 : i == 3 ? 3.0 : 4.0;
    }
    mediump float endAt = dn < dp ? en : ep;
    mediump float shift = (endAt < 0.0) != (lm - mean < 0.0) ? 0.5 - min(dn, dp) / (dn + dp) : 0.0;
    mediump float thin = clamp(abs((2.0 * (n + s + w + e) + nw + ne + sw + se) / 12.0 - lm) / range, 0.0, 1.0);
    thin = thin * thin * (3.0 - 2.0 * thin);
    shift = max(shift, thin * thin * 0.6);
    finalColor = vec4(at(p + across * shift), 1.0);
#endif
}
)";

// The way from the camera to the living room: a picture a little softer than the screen, colour at half its sharpness,
// faint texture wiped away by the encoder where nothing has an edge, edges drawn again with a thin halo, a shorter range
// from black to white, a glow round what is bright, and a trace of sensor noise.
const char* kTvFS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 texel;     // of a line of the broadcast: the picture has 640 of them
uniform float amount;
uniform float seed;
out vec4 finalColor;
const vec3 W = vec3(0.2126, 0.7152, 0.0722);
float rand(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
void main() {
    vec3 mid = texture(texture0, fragTexCoord).rgb;
    float y0 = dot(mid, W), soft = 0.0, softW = 0.0, flat_ = 0.0, flatW = 0.0;
    vec3 chroma = vec3(0.0);
    float chromaW = 0.0;
    for (int j = -2; j <= 2; ++j)
        for (int i = -2; i <= 2; ++i) {
            vec2 o = vec2(i, j);
            vec3 c = texture(texture0, fragTexCoord + o * texel * vec2(0.9, 0.8)).rgb;
            float y = dot(c, W), d2 = dot(o, o), near = exp(-d2 * 0.62), wide = exp(-d2 * 0.28), e = (y - y0) * 16.0;
            soft += y * near, softW += near;
            flat_ += y * wide * exp(-e * e), flatW += wide * exp(-e * e);
            chroma += (c - y) * wide, chromaW += wide;
        }
    soft /= softW, flat_ /= flatW, chroma /= chromaW;
    // texture within a few hundredths of its surroundings is what the encoder drops first
    float y = mix(soft, flat_, 0.62);
    vec2 hx = vec2(texel.x * 2.1, 0.0), hy = vec2(0.0, texel.y * 2.1);
    float round_ = 0.25 * (dot(texture(texture0, fragTexCoord + hx).rgb + texture(texture0, fragTexCoord - hx).rgb
                             + texture(texture0, fragTexCoord + hy).rgb + texture(texture0, fragTexCoord - hy).rgb, W));
    float edge = soft - round_;
    y += clamp(sign(edge) * max(abs(edge) - 0.02, 0.0) * 0.85, -0.09, 0.09);
    // light that spills in the lens and the sensor
    vec3 glow = vec3(0.0);
    for (int k = 0; k < 8; ++k) {
        float a = float(k) * 0.7854 + 0.39;
        glow += max(texture(texture0, fragTexCoord + vec2(cos(a), sin(a)) * texel * (k % 2 == 0 ? 7.0 : 13.0)).rgb - 0.72, 0.0);
    }
    vec3 c = vec3(y) + chroma * 0.92 + glow * 0.09;
    // blacks lifted, highlights rolled off, the slightly cool, flat colour of a race feed
    c = 0.042 + 0.925 * c;
    c = mix(c, 1.0 - exp(-c * 2.2), 0.10);
    c *= vec3(0.992, 1.0, 1.006);
    vec2 cell = floor(fragTexCoord / texel);
    float n = rand(cell + seed * 17.0) + rand(cell + seed * 31.0 + 7.0) - 1.0;
    float block = rand(floor(cell / 8.0) + seed) - 0.5;
    c += n * 0.022 * (1.0 - 0.6 * clamp(y, 0.0, 1.0)) + block * 0.006;
    finalColor = vec4(clamp(mix(mid, c, amount), 0.0, 1.0), 1.0);
}
)";

// Shared by the post passes: the depth buffer's depth in metres (the projection is 0.5 .. 15000 m).
const char* kPostCommon = R"(
uniform sampler2D depthTex;
uniform float zNear;
uniform float zFar;
float linZ(float d) { return 2.0 * zNear * zFar / (zFar + zNear - (d * 2.0 - 1.0) * (zFar - zNear)); }
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }  // interleaved gradient noise
)";

// Screen-space ambient occlusion at half size: for each pixel, taps round it in the depth buffer count
// how much nearby geometry rises above its surface (angle based, so a flat surface scores nothing).
// The result is (occlusion, depth in metres) so that applying it can ignore taps from another surface.
const char* kSsaoFS = R"(#version 330
in vec2 fragTexCoord;
uniform vec2 size;      // full-size px
uniform vec2 tanFov;    // tan of the half field of view across and up
uniform float radius;   // m
out vec4 finalColor;
vec3 viewPos(vec2 uv, float z) { return vec3((uv * 2.0 - 1.0) * tanFov * z, z); }
void main() {
    // The middle of a half-size pixel is the corner where four depth texels meet: which of them a fetch there
    // returned was down to rounding, and on the rows where it changed the slope of a flat road came out wrong
    // and the road went dark (lines across the screen at fixed heights). So look at the middle of texels only.
    vec2 uv = (floor(fragTexCoord * size - 0.25) + 0.5) / size;
    float d0 = texture(depthTex, uv).r;
    if (d0 >= 0.99999) { finalColor = vec4(1.0, zFar, 0.0, 1.0); return; }
    float z = linZ(d0);
    vec3 P = viewPos(uv, z);
    vec2 px = 1.0 / size;
    vec3 Pr = viewPos(uv + vec2(px.x, 0.0), linZ(texture(depthTex, uv + vec2(px.x, 0.0)).r));
    vec3 Pl = viewPos(uv - vec2(px.x, 0.0), linZ(texture(depthTex, uv - vec2(px.x, 0.0)).r));
    vec3 Pu = viewPos(uv + vec2(0.0, px.y), linZ(texture(depthTex, uv + vec2(0.0, px.y)).r));
    vec3 Pd = viewPos(uv - vec2(0.0, px.y), linZ(texture(depthTex, uv - vec2(0.0, px.y)).r));
    vec3 dx = abs(Pr.z - P.z) < abs(P.z - Pl.z) ? Pr - P : P - Pl;
    vec3 dy = abs(Pu.z - P.z) < abs(P.z - Pd.z) ? Pu - P : P - Pd;
    vec3 N = normalize(cross(dx, dy));
    if (dot(N, P) > 0.0) N = -N;
    float focalPx = 0.5 * size.y / tanFov.y;
    float rPx = clamp(radius * focalPx / z, 4.0, 60.0);
    float rot = ign(gl_FragCoord.xy * 2.0) * 6.2831853;
    float occ = 0.0;
    const int N_TAPS = 14;
    for (int i = 0; i < N_TAPS; ++i) {
        float r = (float(i) + 0.5) / float(N_TAPS);
        float a = float(i) * 2.3999632 + rot;
        vec2 suv = uv + vec2(cos(a), sin(a)) * (r * r * 0.7 + 0.3) * rPx * px;
        suv = (floor(suv * size) + 0.5) / size;
        float zs = linZ(texture(depthTex, suv).r);
        vec3 v = viewPos(suv, zs) - P;
        float len = length(v);
        float cosA = dot(v, N) / max(len, 1e-4);
        occ += max(cosA - 0.12, 0.0) * (1.0 - smoothstep(radius * 0.8, radius * 2.0, len));
    }
    finalColor = vec4(clamp(1.0 - 1.9 * occ / float(N_TAPS), 0.0, 1.0), z, 0.0, 1.0);
}
)";

// Applies the occlusion to the picture: a depth-aware blur of the half-size result (so it does not
// bleed over silhouettes), fading out with distance.
const char* kAoApplyFS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;   // the picture
uniform sampler2D aoTex;      // (occlusion, depth)
uniform vec2 aoTexel;
uniform float strength;
out vec4 finalColor;
void main() {
    vec2 uv = fragTexCoord;
    vec3 c = texture(texture0, uv).rgb;
    float z = linZ(texture(depthTex, uv).r);
    float fade = (1.0 - smoothstep(50.0, 160.0, z)) * strength;
    if (fade <= 0.0) { finalColor = vec4(c, 1.0); return; }
    float sum = 0.0, ws = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            vec2 t = texture(aoTex, uv + vec2(x, y) * aoTexel).rg;
            float w = exp(-abs(t.y - z) / (0.04 * z + 0.05)) * (x == 0 && y == 0 ? 2.0 : 1.0);
            sum += t.x * w;
            ws += w;
        }
    float ao = ws > 0.0 ? sum / ws : 1.0;
    finalColor = vec4(c * mix(1.0, ao, fade), 1.0);
}
)";

// Depth of field: a gather over a disc of taps, each weighted by whether its own blur circle reaches
// this pixel. A sharp thing in front is never smeared onto what is behind it, and a sharp thing
// behind is not let leak over a blurred foreground.
const char* kDofFS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 texel;
uniform float pxScale;
uniform float focus;      // m; 0 = no lens blur
uniform float focusTol;   // 1/m
uniform float lensK;      // px per 1/m
uniform float maxCoc;     // px
uniform float hazeCoc;    // px
uniform float hazeStart;
uniform float hazeEnd;
uniform int taps;
out vec4 finalColor;
float coc(float z) {
    float c = 0.0;
    if (focus > 0.0) c = max(abs(1.0 / focus - 1.0 / z) - focusTol, 0.0) * lensK;
    if (hazeCoc > 0.0) c = max(c, hazeCoc * smoothstep(hazeStart, hazeEnd, z));
    return min(c, maxCoc) * pxScale;
}
void main() {
    vec2 uv = fragTexCoord;
    vec3 c0 = texture(texture0, uv).rgb;
    float R = maxCoc * pxScale;
    if (R < 0.5) { finalColor = vec4(c0, 1.0); return; }
    float zc = linZ(texture(depthTex, uv).r);
    float cc = coc(zc);
    // (a glint of the sun on a car is one pixel many times brighter than white: weighted by brightness, it does not
    // turn up as a white dot in every circle that happens to hit it)
    float ws = 1.0 / (1.0 + 0.6 * dot(c0, vec3(0.333)));
    vec3 acc = c0 * ws;
    float rot = ign(gl_FragCoord.xy) * 6.2831853;
    for (int i = 0; i < taps; ++i) {
        float r = sqrt((float(i) + 0.5) / float(taps)) * R;
        float a = float(i) * 2.3999632 + rot;
        vec2 suv = uv + vec2(cos(a), sin(a)) * r * texel;
        float zs = linZ(texture(depthTex, suv).r);
        float cs = coc(zs);
        float cu = zs > zc ? min(cs, cc) : cs;  // what is behind cannot blur over what is sharper in front
        float w = smoothstep(r - 1.0, r + 1.0, cu) * step(0.6, cu);
        if (w <= 0.0) continue;
        vec3 cs3 = min(texture(texture0, suv).rgb, vec3(6.0));
        w /= 1.0 + 0.6 * dot(cs3, vec3(0.333));
        acc += cs3 * w;
        ws += w;
    }
    finalColor = vec4(acc / ws, 1.0);
}
)";

// Camera motion blur: every pixel is reprojected into the previous frame's view from its depth, and
// smeared along the way it came. The cars do not stand still like the rest: inside an ellipse round each one the smear is
// the car's own movement across the picture. Anything nearer than keepDepth (the car's own nose) is left sharp.
const char* kMotionFS = R"(#version 330
in vec2 fragTexCoord;
uniform mediump sampler2D texture0;
uniform mat4 invVP;
uniform mat4 prevVP;
uniform float shutter;
uniform float maxBlur;     // uv
uniform vec2 size;         // px
uniform int movers;
uniform vec4 mover[12];     // centre uv, radii uv
uniform vec4 moverBlur[12];
uniform float keepDepth;
out vec4 finalColor;
void main() {
    vec2 uv = fragTexCoord;
    mediump vec3 c0 = texture(texture0, uv).rgb;
    float d = texture(depthTex, uv).r;
    float z = linZ(d);
    if (z < keepDepth) { finalColor = vec4(c0, 1.0); return; }
    float most = 0.0, sum = 0.0;
    vec2 own = vec2(0.0);
    for (int i = 0; i < movers; ++i) {
        float a = 1.0 - smoothstep(1.0, 1.5, length((uv - mover[i].xy) / mover[i].zw));
        most = max(most, a), sum += a, own += a * moverBlur[i].xy;
    }
    if (sum > 0.0) own /= sum;
    vec4 w = invVP * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    w /= w.w;
    vec4 pc = prevVP * w;
    if (pc.w < 0.05) { finalColor = vec4(c0, 1.0); return; }
    vec2 v = (uv - (pc.xy / pc.w * 0.5 + 0.5)) * shutter * (1.0 - most) + own * most;
    float len = length(v);
    if (len * max(size.x, size.y) < 0.75) { finalColor = vec4(c0, 1.0); return; }
    if (len > maxBlur) v *= maxBlur / len;
    float jitter = ign(gl_FragCoord.xy);
    mediump vec3 acc = vec3(0.0);
    const int N = 14;
    for (int i = 0; i < N; ++i) {
        float t = (float(i) + jitter) / float(N) - 0.5;
        acc += min(texture(texture0, uv + v * t).rgb, vec3(24.0));
    }
    finalColor = vec4(acc / float(N), 1.0);
}
)";

// Bloom: a chain of half-size targets. The first level keeps only what is brighter than the
// threshold (after exposure); each next one halves again with a 13-tap filter; the way back up
// adds each level to the blurred ones below it.
const char* kBloomDownFS = R"(#version 330
in vec2 fragTexCoord;
uniform mediump sampler2D texture0;
uniform vec2 texel;   // of the source
uniform int first;
uniform mediump float exposure;
uniform mediump float threshold;
uniform mediump float cap;    // the most any one pixel may feed the bloom (a blinding glint should not flare)
out vec4 finalColor;
mediump vec3 fetch(vec2 uv) {
    mediump vec3 c = texture(texture0, uv).rgb;
    if (first == 0) return c;
    // (NaN or infinite: smoke, sky and spray do not pass the scene shader's gate)
#ifdef PHONE
    if (!all(lessThan(c, vec3(65504.0)))) return vec3(0.0);  // (the most a half float holds)
#else
    if (!(dot(c, vec3(1.0)) < 1e6)) return vec3(0.0);
#endif
    c = min(c * exposure, vec3(cap));
    mediump float br = max(c.r, max(c.g, c.b));
    mediump float knee = 0.5 * threshold;
    mediump float soft = clamp(br - threshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 1e-4);
    return c * (max(soft, br - threshold) / max(br, 1e-4));
}
void main() {
    vec2 uv = fragTexCoord;
    mediump vec3 a = fetch(uv + texel * vec2(-2, 2)), b = fetch(uv + texel * vec2(0, 2)), c = fetch(uv + texel * vec2(2, 2));
    mediump vec3 d = fetch(uv + texel * vec2(-2, 0)), e = fetch(uv), f = fetch(uv + texel * vec2(2, 0));
    mediump vec3 g = fetch(uv + texel * vec2(-2, -2)), h = fetch(uv + texel * vec2(0, -2)), i = fetch(uv + texel * vec2(2, -2));
    mediump vec3 j = fetch(uv + texel * vec2(-1, 1)), k = fetch(uv + texel * vec2(1, 1));
    mediump vec3 l = fetch(uv + texel * vec2(-1, -1)), m = fetch(uv + texel * vec2(1, -1));
    mediump vec3 r = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    finalColor = vec4(r, 1.0);
}
)";

const char* kBloomUpFS = R"(#version 330
in vec2 fragTexCoord;
uniform mediump sampler2D texture0;  // the smaller level
uniform mediump sampler2D highTex;   // this level, going down
uniform vec2 texel;          // of the smaller level
uniform mediump float weight;
out vec4 finalColor;
void main() {
    vec2 uv = fragTexCoord;
    mediump vec3 s = texture(texture0, uv + texel * vec2(-1, 1)).rgb + 2.0 * texture(texture0, uv + texel * vec2(0, 1)).rgb + texture(texture0, uv + texel * vec2(1, 1)).rgb
           + 2.0 * texture(texture0, uv + texel * vec2(-1, 0)).rgb + 4.0 * texture(texture0, uv).rgb + 2.0 * texture(texture0, uv + texel * vec2(1, 0)).rgb
           + texture(texture0, uv + texel * vec2(-1, -1)).rgb + 2.0 * texture(texture0, uv + texel * vec2(0, -1)).rgb + texture(texture0, uv + texel * vec2(1, -1)).rgb;
    finalColor = vec4(texture(highTex, uv).rgb + s * (weight / 16.0), 1.0);
}
)";

// Smoke puffs: textured billboards through raylib's batch, tinted by a (HDR) light colour.
const char* kPuffVS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 fragTexCoord;
out vec4 fragColor;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";
const char* kPuffFS = R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec3 tint;
out vec4 finalColor;
void main() {
    vec4 t = texture(texture0, fragTexCoord);
    finalColor = vec4(tint * fragColor.rgb, t.a * fragColor.a);
}
)";

// Spray and halos: like the puffs, but drawn after the resolve with the depth buffer as a texture.
// Soft particles. Halos are flat glows; spray is a ball of water in the air: the view ray is followed through it from
// where it enters to where it leaves or meets something solid, gathering a cloud of noise that hangs in the world (so
// neighbouring balls join up into one body, and it shifts as the camera moves), and the ball is lit as a round thing.
const char* kSoftVS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 at;
out vec2 ball;     // its radius, m; the angle its long axis is turned by
out vec3 pos;
out vec4 fragColor;
out float viewZ;
void main() {
    at = vertexTexCoord;
    ball = vertexNormal.xz / max(vertexNormal.y, 1e-6);
    pos = vertexPosition;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
    viewZ = gl_Position.w;
}
)";
const char* kSoftFS = R"(#version 330
in vec2 at;
in vec2 ball;
in vec3 pos;
in vec4 fragColor;
in float viewZ;
uniform vec3 tint;         // halos: the light; spray: the sky's light on it
uniform vec3 sunTint;      // the sun's, or the floodlights'
uniform vec3 sunDir;
uniform vec3 eye, axR, axU, axF;
uniform vec3 drift;        // how far the wind has carried the cloud
uniform vec2 texelSize;
uniform float halos;
out vec4 finalColor;
#ifdef CLOUD_TEXTURE
// (phones: the same noise, its random numbers read from a small block of them, which repeats, instead of worked out eight at a time)
uniform mediump sampler3D cloudTex;
float vn(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    return textureLod(cloudTex, fract((i + f * f * (3.0 - 2.0 * f) + 0.5) / 64.0), 0.0).r;
}
#else
float h1(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
float vn(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec2 o = vec2(0.0, 1.0);
    return mix(mix(mix(h1(i), h1(i + o.yxx), f.x), mix(h1(i + o.xyx), h1(i + o.yyx), f.x), f.y),
               mix(mix(h1(i + o.xxy), h1(i + o.yxy), f.x), mix(h1(i + o.xyy), h1(i + o.yyy), f.x), f.y), f.z);
}
#endif
void main() {
    float zs = linZ(texture(depthTex, gl_FragCoord.xy * texelSize).r);
    float d2 = dot(at, at);
    if (d2 >= 1.0) discard;
    if (halos > 0.5) {
        float a = 1.0 - sqrt(d2);
        a = (a * a * 0.25 + pow(a, 8.0)) * clamp((zs - viewZ) * 2.0 + 0.5, 0.0, 1.0) * fragColor.a;
        if (a < 0.002) discard;
        finalColor = vec4(tint * fragColor.rgb, a);
        return;
    }
    // red: how much sky it sees, green: how streaky, blue: how much sun gets to it, alpha: how thick it is through the middle
    float r = ball.x, st = fragColor.g, bulge = sqrt(1.0 - d2);
    float z0 = max(viewZ - r * bulge, 0.6), z1 = min(viewZ + r * bulge, zs);
    if (z1 <= z0) discard;
    float cs = cos(ball.y), sn = sin(ball.y);
    vec3 axis = axR * cs + axU * sn, ray = (pos - eye) / viewZ;
    // (small balls hold finer billows)
    float fine = exp2(clamp(floor(log2(3.0 / r)), 0.0, 2.0)), body = 0.0, relief = 0.0, seen = 0.0;
    vec3 from = normalize(sunDir * 0.6 + vec3(0.0, 1.0, 0.0));
#ifdef PHONE
#if PHONE >= 2
    const int steps = 1;
#else
    const int steps = 2;
#endif
#else
    const int steps = 3;
#endif
    for (int i = 0; i < steps; ++i) {
        float z = mix(z0, z1, (float(i) + (steps == 1 ? 0.45 : 0.4)) / float(steps)), dz = (z - viewZ) / r;
        vec3 q = eye + ray * z - drift;
        q -= axis * dot(q, axis) * 0.88 * st;                      // jets: drawn out along the way they fly
        q *= mix(0.40 * fine, 2.6, st);
        float big = vn(q), n = 0.52 * big + 0.30 * vn(q * 2.7 + 7.0) + (steps == 1 ? 0.09 : 0.18 * vn(q * 7.1 + 19.0));
        float in_ = max(1.0 - d2 - dz * dz, 0.0);
        float d = in_ * smoothstep(0.49, 0.67, n + 0.22 * in_);     // wisps at the rim, billows further in
        // each billow is bright where it faces the light and dark behind (how much thinner the cloud is towards the light)
        float w = d * exp(-3.0 * body);
        relief += w * clamp(0.5 + 1.5 * (n - 0.52 * vn(q + from * 0.55) - 0.24) + 0.5 * (n - 0.5), 0.0, 1.0);
        seen += w;
        body += d;
    }
    float a = 1.0 - exp(-fragColor.a * 8.5 * body / float(steps) * (z1 - z0) / (2.0 * r));
    if (a < 0.003) discard;
    relief /= max(seen, 1e-4);
    vec2 c = vec2(cs * at.x - sn * at.y, sn * at.x + cs * at.y);
    vec3 n = normalize(axR * c.x + axU * c.y - axF * bulge);
    // water scatters light forward: bright against the light, and the side turned to it brighter than the other
    float phase = 0.30 + 0.45 * max(dot(n, sunDir) * 0.6 + 0.4, 0.0) + 1.1 * pow(max(dot(normalize(ray), sunDir), 0.0), 8.0);
    vec3 col = tint * fragColor.r * mix(0.60, 1.10, n.y * 0.5 + 0.5) + sunTint * fragColor.b * phase;
    finalColor = vec4(col * mix(0.42, 1.38, relief), a);
}
)";

// Falling rain: streaks of real size at real places, behind whatever stands in front of them.
const char* kRainFS = R"(#version 330
in vec2 at;                // along the streak, across it
in vec4 fragColor;
in float viewZ;
uniform vec2 texelSize;
out vec4 finalColor;
void main() {
    float zs = linZ(texture(depthTex, gl_FragCoord.xy * texelSize).r);
    float a = fragColor.a * (1.0 - at.y * at.y) * (1.0 - at.x * at.x) * clamp((zs - viewZ) * 4.0, 0.0, 1.0);
    if (a < 0.003) discard;
    finalColor = vec4(fragColor.rgb * 2.7, a);
}
)";
const char* kSoftMixFS = R"(#version 330
in vec2 fragTexCoord;
uniform mediump sampler2D texture0;
uniform mediump sampler2D softTex;
out vec4 finalColor;
void main() {
    mediump vec4 s = texture(softTex, fragTexCoord);
    finalColor = vec4(texture(texture0, fragTexCoord).rgb * (1.0 - clamp(s.a, 0.0, 1.0)) + s.rgb, 1.0);
}
)";

#if defined(RR_ES3)
// The shaders are written for desktop OpenGL 3.3, which is close to OpenGL ES 3: another first line and default precisions.
std::string forPhone(const char* src, bool fragment) {
    std::string s = src;
    const size_t eol = s.find('\n');
    s.replace(0, eol + 1, std::string("#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler2DShadow;\n") +
                              "#define PHONE " + std::to_string(3 - gDetail) + "\n");
    if (!gHalf || !gKinds || gSafe)
        for (size_t at = 0; (at = s.find("mediump", at)) != std::string::npos;) s.replace(at, 7, "highp");
    // The passes after the scene read targets of which only a part may be in use (Renderer::resize). They go on thinking in
    // 0..1 of the picture: every look at a texture is moved into its part here, and kept from what lies beside it.
    // (NamePart is 0 for a texture used whole, which is also what a uniform is before it is set.)
    if (fragment && (s.find("sampler2D texture0;") != std::string::npos || s.find("sampler2D depthTex;") != std::string::npos)) {
        const std::string mark = "sampler2D ";
        for (size_t at = 0; (at = s.find(mark, at)) != std::string::npos;) {
            const size_t end = s.find(';', at);
            if (s.compare(s.rfind('\n', at) + 1, 8, "uniform ")) { at = end; continue; }  // (only declarations of textures)
            const std::string name = s.substr(at + mark.size(), end - at - mark.size());
            s.insert(end + 1, " uniform vec4 " + name + "Part;");
            const std::string look = "texture(" + name + ",", part = "partOf(" + name + ", " + name + "Part,";
            for (size_t k = 0; (k = s.find(look, k)) != std::string::npos; k += part.size()) s.replace(k, look.size(), part);
            at = end;
        }
        // (not a function: textures of two precisions are looked at with it, and not every compiler lets one be handed over as the other)
        s.insert(s.find("#define PHONE"), "#define partOf(s, part, uv) texture(s, min((uv) - (uv) * (part).xy, 1.0 - (part).zw))\n");
    }
    return s;
}
const char* kPassVS = R"(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
out vec2 fragTexCoord;
out vec4 fragColor;
uniform mat4 mvp;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";
// What the compiler says against a shader.
std::string whyNot(const std::string& vs, const std::string& fs) {
    const auto create = (unsigned (*)(unsigned))glfwGetProcAddress("glCreateShader");
    const auto source = (void (*)(unsigned, int, const char* const*, const int*))glfwGetProcAddress("glShaderSource");
    const auto compile = (void (*)(unsigned))glfwGetProcAddress("glCompileShader");
    const auto log = (void (*)(unsigned, int, int*, char*))glfwGetProcAddress("glGetShaderInfoLog");
    const auto drop = (void (*)(unsigned))glfwGetProcAddress("glDeleteShader");
    if (!create || !source || !compile || !log || !drop) return "";
    std::string out;
    for (const auto& [kind, text] : {std::pair<unsigned, const std::string*>{0x8B31, &vs}, {0x8B30, &fs}}) {
        const unsigned id = create(kind);
        const char* p = text->c_str();
        char said[600] = "";
        source(id, 1, &p, nullptr), compile(id), log(id, sizeof said, nullptr, said), drop(id);
        out += said;
    }
    return out.empty() ? "does not link" : out;
}
Shader loadProgram(const char* vs, const char* fs) {
    gfx::tick("graphics");
#if !defined(__ANDROID__)
    if (const char* dir = std::getenv("RR_DUMP_SHADERS")) {  // for an offline check with glslangValidator, stricter than most drivers
        static int n = 0;
        std::ofstream(std::string(dir) + "/" + std::to_string(n) + ".vert") << forPhone(vs ? vs : kPassVS, false);
        std::ofstream(std::string(dir) + "/" + std::to_string(n++) + ".frag") << forPhone(fs, true);
    }
#endif
    std::string v = forPhone(vs ? vs : kPassVS, false), f = forPhone(fs, true);
#if !defined(__ANDROID__)
    static const bool spoil = std::getenv("RR_SPOIL_SHADERS") != nullptr;  // for trying what follows
    if (spoil && f.find("mediump") != std::string::npos) f += "mediump float a = b;\n";
#endif
    Shader s = LoadShaderFromMemory(v.c_str(), f.c_str());
    if (s.id && s.id != rlGetShaderIdDefault()) return s;
    // This chip's compiler does not take it. raylib leaves program 0, with which nothing is drawn at all. Once more in full
    // precision, and then raylib's own, which shows at least a plain picture.
    static int n = 0;
    const std::string why = whyNot(v, f);
    for (std::string* t : {&v, &f})
        for (size_t at = 0; (at = t->find("mediump", at)) != std::string::npos;) t->replace(at, 7, "highp");
#if !defined(__ANDROID__)
    if (spoil) f = f.substr(0, f.rfind("highp float a = b;"));
#endif
    s = LoadShaderFromMemory(v.c_str(), f.c_str());
    const bool ok = s.id && s.id != rlGetShaderIdDefault();
    if (!ok) s = LoadShaderFromMemory(nullptr, nullptr);
    TraceLog(LOG_WARNING, "RRGO: shader trouble %d, %s: %s", ++n, ok ? "full precision works" : "FAILED", why.c_str());
    gTroubles = n;
    if (n <= 6) gTrouble += std::string(ok ? "(full precision works) " : "(failed) ") + why.substr(0, 300) + "\n";
    return s;
}
#else
Shader loadProgram(const char* vs, const char* fs) { return LoadShaderFromMemory(vs, fs); }
#endif

// Uniform locations by name, asked for once: a driver that runs on a thread of its own must stop for each question.
// (names are string literals, compared by address)
std::map<std::pair<unsigned, const char*>, int> locCache;
int uloc(const Shader& s, const char* name) {
    const auto [it, isNew] = locCache.try_emplace({s.id, name}, -1);
    if (isNew) it->second = GetShaderLocation(s, name);
    return it->second;
}

std::string withSkyCommon(const char* body) { return std::string("#version 330\n") + kSkyCommon + body; }
// The scene shader, plain or with rain and floodlights in it.
std::string sceneShader(bool weather, bool cut) {
    std::string b = kPbrFS;
    const std::string mark = "WEATHER_FUNCTIONS";
    b.replace(b.find(mark), mark.size(), weather ? kWeatherFS : "");
#if defined(RR_ES3)
    if (gMips == 2 || gMips == 4) b.replace(b.find("kMipBias = 0.0"), 14, "kMipBias = -1.0");
#endif
    return std::string("#version 330\n") + (weather ? "#define WEATHER 1\n" : "") + (cut ? "#define CUT 1\n" : "") + kSkyCommon + b;
}

#if defined(RR_ES3)
// Phones: the scene shader compiled once for each kind of material, with what that kind never has fixed at nothing, so that
// the chip neither tests for it nor keeps registers for it. (On the desktop one program asks its uniforms.)
struct Kind { const char* name; const char* defines; const char* fixed; };
const Kind kKinds[] = {  // by Renderer::Prog
    {"scene", "", "ground clearcoat alphaCut translucency"},
    {"scene, instanced", "#define CUT 1\n#define FLAT 1\n#define TREES 1\n", "ground clearcoat grime weathering decal detile"},
    {"scene, cut out", "#define CUT 1\n#define FLAT 1\n", "ground clearcoat grime weathering detile"},
    {"scene, land", "", "clearcoat alphaCut translucency grime weathering decal detile vertexTint"},
    {"scene, road", "#define ROAD 1\n", "clearcoat alphaCut translucency grime weathering decal detile vertexTint"},
    {"scene, car", "#define CAR 1\n#define FLAT 1\n", "ground alphaCut translucency grime weathering decal detile"},
    {"scene, plain", "#define FLAT 1\n", "ground clearcoat alphaCut translucency grime weathering detile"}};
void swapIn(std::string& s, const std::string& from, const std::string& to) {
    const size_t at = s.find(from);
    if (at == std::string::npos) TraceLog(LOG_ERROR, "RRGO: the scene shader has no \"%s\"", from.c_str());
    else s.replace(at, from.size(), to);
}
// gfx::lab.shader: words, each of which takes something out of the scene's shader (or puts something simpler in), so that what it
// costs is gone altogether, tests and texture reads too.
struct LabEdit { const char* word; const char* from; const char* to; };
const LabEdit kLabEdits[] = {
    {"UNLIT", "    mediump float grimeDust = 0.0;", "    finalColor = vec4(albedo, decal != 0 ? fragColor.a * texture(albedo0, fragUV / layerScale.x).a : outAlpha); if (albedo.r > -1.0) return;\n    mediump float grimeDust = 0.0;"},
    {"SIMPLE", "    mediump float grimeDust = 0.0;", "    finalColor = vec4(albedo * (sh[0] * 0.282095 * 3.14 + sunColor * max(dot(normalize(fragNormal), sunDir), 0.0)) / 3.14159, decal != 0 ? fragColor.a * texture(albedo0, fragUV / layerScale.x).a : outAlpha); if (albedo.r > -1.0) return;\n    mediump float grimeDust = 0.0;"},
    {"SIMPLE_SHADOW", "    mediump float grimeDust = 0.0;", "    finalColor = vec4(albedo * (sh[0] * 0.282095 * 3.14 + sunColor * max(dot(normalize(fragNormal), sunDir), 0.0) * shadow(normalize(fragNormal))) / 3.14159, decal != 0 ? fragColor.a * texture(albedo0, fragUV / layerScale.x).a : outAlpha); if (albedo.r > -1.0) return;\n    mediump float grimeDust = 0.0;"},
    {"FLATCOL", "    bool detail = camDist < 90.0;\n#endif\n#ifdef ROAD", "    bool detail = false;\n#endif\n    s.n = vec3(0.0, 0.0, 1.0), s.orm = vec3(1.0, 0.8, 0.0), s.albedo = ground != 0 ? layerMean[0] : vec3(0.22);\n#if 1\n#elif defined(ROAD)"},
    {"PLAINROAD", "    if (ground == 4) groundPaint(camDist, s);\n    else groundTarmac(camDist, s);", "    s.n = vec3(0.0, 0.0, 1.0), s.orm = vec3(1.0, 0.9, 0.0), s.albedo = layerMean[0] * grain(albedo0, fragUV / layerScale.x, layerTint[0], 0.45);"},
    {"PLAINLAND", "    if (ground == 1) groundLand(camDist, s);", "    if (ground == 1) s.n = vec3(0.0, 0.0, 1.0), s.orm = vec3(1.0, 0.95, 0.0), s.albedo = layerMean[0] * grain(albedo0, fragPos.xz / layerScale.x, layerTint[0], 1.0);"},
    {"NO_NORMALMAP", "s.n += (detail ? texture(nm, uv, kMipBias).rgb * 2.0 - 1.0 : vec3(0.0, 0.0, 1.0)) * w;", "s.n.z += w;"},
    {"NO_NORMALMAP", "        bool near = dist < 40.0;", "        bool near = false;"},
    {"NO_NORMALMAP", "        if (dist < 30.0) s.n.xy =", "        if (false) s.n.xy ="},
    {"NO_FINISHMAP", "    s.orm += texture(o, uv, kMipBias).rgb * w;", "    s.orm += vec3(1.0, 0.8, 0.0) * w;"},
    {"NO_FINISHMAP", "    if (ormMap != 0) finish = texture(o, uv, kMipBias).rgb;", "    finish = vec3(1.0, 0.8, 0.0);"},
    {"NO_SHADOW", "? shadow(Ng) : 0.0;", "? 1.0 : 0.0;"},
    {"NO_CARMAP", "    if (carShadow != 0) {", "    if (false) {"},
    {"ONE_TAP", "    if (rim >= 1.0) return 1.0;", "    if (rim >= 0.0) return rim >= 1.0 ? 1.0 : texture(map, vec3(p.xy, p.z - bias));"},
    {"NO_CONTACT", "blobCount > 0 ? carOcclusion(N) : vec2(1.0);", "vec2(1.0);"},
    {"NO_SUNSPEC", "    vec3 spec = D_GGX(n, H, NoH, a) * V_Smith(NoV, NoL, a) * F;", "    vec3 spec = vec3(0.0);"},
    {"NO_SUNSPEC", "    float cc = clearcoat * D_GGX(n, H, NoH, ac) * V_Smith(NoV, NoL, ac) * Fc;", "    float cc = 0.0;"},
    {"NO_SUN", "    col += (kd + spec) * (1.0 - clearcoat * Fc) * sunC * NoL * sh + cc * sunC * NoL * sh;", ""},
    {"NO_REFLECTION", "(rough > 0.8 ? blurred / PI * specScale : clearcoat > 0.0 ? carMirror(R, rough, road) : prefiltered(R, rough))", "(E / PI)"},
    {"NO_REFLECTION", "        mediump vec3 c = carMirror(reflect(-V, Ng), ccRough, road);", "        mediump vec3 c = E / PI;"},
    {"FLAT_AMBIENT", "    n = skyRotate(n);\n    mediump float x = n.x, y = n.y, z = n.z;", "    return sh[0] * 0.282095;\n    mediump float x = n.x, y = n.y, z = n.z;"},
    {"NO_AMBIENT", "    col += amb;", ""},
    {"NO_FOG", "    col = mix(col, fogCol, fog);", ""},
    {"NO_WET", "    if (wet.x <= 0.0 || clearcoat", "    if (wet.x > -1.0 || clearcoat"},
    {"NO_GLINTS", "    if (lightCount > 0 && film <= 0.05", "    if (false && film <= 0.05"},
    {"NO_GLINTS", "    if (lightCount > 0 && (film > 0.05", "    if (false && (film > 0.05"},
    {"NO_FAN", "camDist < 160.0 ? lampShade() : 1.0;", "camDist < 160.0 ? 1.0 : 1.0;"},
    {"NO_WETMIRROR", "    if (film > 0.0) envSpec = wetMirror", "    if (false) envSpec = wetMirror"},
    // (HIGH's scene shader on MEDIUM and LOW, and the other way round)
    {"FULL", "#if PHONE >= 2\n#define LEAN 1", "#if 0\n#define LEAN 1"},
    {"FULL", "#if !defined(SOFT_SHADOWS)", "#if 0"},
    {"LEAN", "#if PHONE >= 2\n#define LEAN 1", "#if 1\n#define LEAN 1"},
    {"LEAN", "#if !defined(SOFT_SHADOWS)", "#if 1"},
    {"SOFT", "#if !defined(SOFT_SHADOWS)", "#if 0"},
    {"NOLITE", "#if defined(LITE_KIND)", "#if 0"},
    {"LITE", "#if defined(LITE_KIND)", "#if !defined(CAR) && !defined(ROAD)"},
    {"LITETREES", "#if defined(LITE_KIND)", "#if defined(TREES)"},
    {"BIAS0", "const float kMipBias = ", "const float kMipBias = 0.0, kWas = "},
    {"BIAS1", "const float kMipBias = ", "const float kMipBias = -1.0, kWas = "},
    {"BIAS2", "const float kMipBias = ", "const float kMipBias = -2.0, kWas = "},
    {"NO_FLOOD", "    mediump vec3 fillE = floodFill.rgb", "    mediump vec3 fillE = vec3(0.0); // floodFill.rgb"},
};
std::string labShader(std::string s) {
    std::stringstream words(lab.shader);
    for (std::string w; words >> w;)
        for (const LabEdit& e : kLabEdits)
            if (w == e.word)
                if (const size_t at = s.find(e.from); at != std::string::npos) s.replace(at, std::strlen(e.from), e.to);  // (some are not in every program)
    return s;
}
std::string kindVS(int kind) {
    std::string s = std::string(kCardVS) + (kind == 1 ? kPbrInstVS : kPbrVS);
    // (as the pixel shader reads them: less to write and to fetch for each vertex)
    if (!std::strstr(kKinds[kind].defines, "CAR")) swapIn(s, "out vec3 fragNormal", "out mediump vec3 fragNormal"), swapIn(s, "out vec4 fragTangent", "out mediump vec4 fragTangent");
    if (!std::strstr(kKinds[kind].defines, "ROAD")) swapIn(s, "out vec4 fragColor", "out mediump vec4 fragColor");
    return s;
}
std::string kindFS(int kind, bool weather) {
    if (!gKinds) return sceneShader(weather, std::strstr(kKinds[kind].defines, "CUT"));
    std::string s = sceneShader(weather, false);
    s.insert(s.find('\n') + 1, kKinds[kind].defines);
    // (LOW: all but road and cars; the other levels: the instanced trees, which are matt anyway)
    if (gLite && !gSafe && kind != 4 && kind != 5 && (gDetail == 0 || kind == 1)) s.insert(s.find('\n') + 1, "#define LITE_KIND 1\n");
    if (gSoftShadows && gDetail >= 2) s.insert(s.find('\n') + 1, "#define SOFT_SHADOWS 1\n");
    std::stringstream names(kKinds[kind].fixed);
    for (std::string n; names >> n;) {
        const bool whole = n == "ground" || n == "decal" || n == "detile" || n == "vertexTint";
        const std::string type = whole ? "int " : n == "alphaCut" ? "float " : "mediump float ";
        swapIn(s, "uniform " + type + n + ";", "const " + type + n + " = " + (whole ? "0;" : "0.0;"));
    }
    if (kind == 3) swapIn(s, "uniform int ground;", "const int ground = 1;");
    return labShader(s);
}
#endif

// RGBE PNG (see tools/import_assets.py) -> float RGB.
bool loadRGBE(const std::string& path, std::vector<float>* rgb, int* w, int* h) {
    Image img = LoadImage(path.c_str());
    if (!img.data) return false;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    *w = img.width;
    *h = img.height;
    const unsigned char* p = (const unsigned char*)img.data;
    rgb->resize((size_t)img.width * img.height * 3);
    for (int i = 0; i < img.width * img.height; ++i) {
        const unsigned char* q = p + i * 4;
        float f = q[3] ? std::ldexp(1.0f, q[3] - 136) : 0.0f;
        (*rgb)[i * 3 + 0] = q[0] * f;
        (*rgb)[i * 3 + 1] = q[1] * f;
        (*rgb)[i * 3 + 2] = q[2] * f;
    }
    UnloadImage(img);
    return true;
}

#if defined(RR_ES3)
unsigned short toHalf(float v) {
    if (!(v > 5.97e-8f)) return 0;  // (no negative light)
    if (v >= 65504.0f) return 0x7bff;
    int e;
    const float m = std::frexp(v, &e);  // v = m * 2^e, m in [0.5, 1)
    if (e < -13) return (unsigned short)(v * 16777216.0f);  // subnormal
    return (unsigned short)(((e + 14) << 10) + (int)((m * 2 - 1) * 1024.0f));
}
#endif

Texture2D floatTexture(const std::vector<float>& rgb, int w, int h, bool repeatU) {
    Texture2D t{};
#if defined(RR_ES3)
    // (32-bit floats are not filtered on phones)
    std::vector<unsigned short> half(rgb.size());
    for (size_t i = 0; i < rgb.size(); ++i) half[i] = toHalf(rgb[i]);
    t.id = rlLoadTexture(half.data(), w, h, PIXELFORMAT_UNCOMPRESSED_R16G16B16, 1);
#else
    t.id = rlLoadTexture(rgb.data(), w, h, PIXELFORMAT_UNCOMPRESSED_R32G32B32, 1);
#endif
    t.width = w;
    t.height = h;
    t.mipmaps = 1;
    t.format = PIXELFORMAT_UNCOMPRESSED_R32G32B32;
    rlTextureParameters(t.id, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(t.id, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(t.id, RL_TEXTURE_WRAP_S, repeatU ? RL_TEXTURE_WRAP_REPEAT : RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(t.id, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    return t;
}

#if defined(RR_ES3)
// assets/packed.txt: a line for each picture, "name|file" (pictures that are the same share a file)
const std::map<std::string, std::string>& packedList() {
    static const std::map<std::string, std::string> list = [] {
        std::map<std::string, std::string> m;
        std::ifstream in("assets/packed.txt");
        for (std::string line; std::getline(in, line);)
            if (const size_t bar = line.find('|'); bar != std::string::npos) m[line.substr(0, bar)] = line.substr(bar + 1);
        return m;
    }();
    return list;
}
std::map<unsigned, Vector3> packedMeans;
#endif

Texture2D loadTex(Image im) {
    Texture2D t{};
    if (im.data) t = LoadTextureFromImage(im);
    UnloadImage(im);
    if (t.id) {
        GenTextureMipmaps(&t);
        SetTextureFilter(t, aniso(TEXTURE_FILTER_ANISOTROPIC_16X));
        SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    }
    return t;
}

// The tiling noise of the ground shader (see vnoise there): 512 x 512, RGBA.
constexpr float kSkidW = 10.24f, kSkidL = 96.0f;  // (tyreMarks() in the shader has the same)
Texture2D makeNoiseTexture() {
    const int N = 512;
    auto hash = [](int x, int y, int seed) {
        unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return ((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
    };
    // value noise with `cells` cells a tile
    auto noise = [&](float u, float v, int cells, int seed) {
        const float x = u * cells, y = v * cells;
        const int xi = (int)std::floor(x), yi = (int)std::floor(y);
        float fx = x - xi, fy = y - yi;
        fx = fx * fx * (3 - 2 * fx);
        fy = fy * fy * (3 - 2 * fy);
        auto H = [&](int i, int j) { return hash(((i % cells) + cells) % cells, ((j % cells) + cells) % cells, seed); };
        const float a = H(xi, yi) + (H(xi + 1, yi) - H(xi, yi)) * fx, b = H(xi, yi + 1) + (H(xi + 1, yi + 1) - H(xi, yi + 1)) * fx;
        return a + (b - a) * fy;
    };
    auto fractal = [&](float u, float v, int seed) {
        float sum = 0, amp = 0.5f;
        for (int c = 6; c <= 192; c *= 2, amp *= 0.55f) sum += amp * noise(u, v, c, seed + c);
        return sum;
    };
    std::vector<unsigned char> px((size_t)N * N * 4);
    std::vector<float> f((size_t)N * N);
    std::vector<int> order((size_t)N * N);
    for (int ch = 0; ch < 2; ++ch) {
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) f[(size_t)y * N + x] = fractal((x + 0.5f) / N, (y + 0.5f) / N, 11 + 100 * ch);
        for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return f[a] < f[b]; });
        for (size_t i = 0; i < order.size(); ++i) px[(size_t)order[i] * 4 + ch] = (unsigned char)(i * 255 / (order.size() - 1));
    }
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) px[((size_t)y * N + x) * 4 + 2] = (unsigned char)(noise((x + 0.5f) / N, (y + 0.5f) / N, 64, 5) * 255);
    // tyre marks: pairs of long, soft-edged bands that swell, drift a little sideways and die away; the tile is
    // kSkidW metres across the road (the racing line in the middle) and kSkidL along it
    std::vector<float> clean((size_t)N * N, 1.0f);
    const float mx = kSkidW / N, my = kSkidL / N;
    for (int k = 0; k < 30; ++k) {
        auto R = [&](int i) { return hash(k, i, 77); };
        const float len = 14 + 44 * R(0) * R(0), y0 = kSkidL * R(1), x0 = (R(2) + R(3) + R(4) - 1.5f) * 2.4f;
        const float drift = (R(5) - 0.5f) * 1.1f, bow = (R(6) - 0.5f) * 0.5f, dark = 0.25f + 0.75f * R(7) * R(7);
        const bool both = R(8) < 0.6f;  // (or one locked wheel)
        for (int j = 0; j < (int)(len / my); ++j) {
            const float t = j * my / len, fade = std::min(1.0f, t / 0.45f) * std::min(1.0f, (1 - t) / 0.18f);
            const float body = fade * fade * (3 - 2 * fade) * dark;
            const int y = (int)(y0 / my + j) % N;
            for (int side = both ? 0 : 1; side < 2; ++side) {
                const float c = x0 + drift * t * t + bow * 4 * t * (1 - t) + (side ? 0.78f : -0.78f), half = 0.10f + 0.045f * fade;
                for (int i = (int)std::floor((c - 0.3f) / mx); i <= (int)((c + 0.3f) / mx) + 1; ++i) {
                    const float e = std::clamp((half + 0.05f - std::fabs(i * mx - c)) / 0.10f, 0.0f, 1.0f);
                    clean[(size_t)y * N + (((i + N / 2) % N) + N) % N] *= 1 - body * e * e * (3 - 2 * e);
                }
            }
        }
    }
    for (size_t i = 0; i < clean.size(); ++i) px[i * 4 + 3] = (unsigned char)((1 - clean[i]) * 255 + 0.5f);
    Image img{px.data(), N, N, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D t = LoadTextureFromImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_4X);
    SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    return t;
}

Vector3 vec3Of(const mjson::Value& v, Vector3 def) {
    if (v.type != mjson::Value::Array || v.size() < 3) return def;
    return {(float)v[0].num(), (float)v[1].num(), (float)v[2].num()};
}

}  // namespace

// ---------------------------------------------------------------- profiler

namespace prof {
namespace {
typedef std::chrono::steady_clock Clock;
constexpr int kSections = 24, kLag = 4;  // GPU times are read this many frames later, so nothing waits
// One section of the frame: totals since reset(), and this frame's own so that the worst frame shows too.
struct Section {
    const char* name;
    double cpu = 0, gpu = 0;
    long long draws = 0, tris = 0, binds = 0, bytes = 0, frags = 0;
    double cpuNow = 0, cpuMax = 0;
    long long trisNow = 0, trisMax = 0;
};
bool on = false;
int part = 2;  // (Counts)
std::vector<Section> secs;
int cur = -1;
Clock::time_point t0;
long frames = 0, gpuFrames = 0;
struct Slow { double ms; long frame; std::string what; };  // the worst frames since reset(), and where their time went
std::vector<Slow> slowest;
struct GpuFrame { unsigned q[kSections + 1], f[kSections + 1]; int sec[kSections + 1]; int n = 0; } ring[kLag];
bool fragQueries = false, fragOpen = false;  // shaded fragments, where the driver has pipeline statistics
int slot = 0;
constexpr unsigned kFragments = 0x82F4;  // FRAGMENT_SHADER_INVOCATIONS_ARB
int find(const char* n) {
    for (int i = 0; i < (int)secs.size(); ++i)
        if (!std::strcmp(secs[i].name, n)) return i;
    secs.push_back({n});
    return (int)secs.size() - 1;
}
void stamp(int sec) {
    GpuFrame& g = ring[slot];
    if (!gl::queryCounter || g.n > kSections) return;
    g.sec[g.n] = sec;
    if (fragOpen) gl::endQuery(kFragments);
    if ((fragOpen = fragQueries && sec >= 0)) gl::beginQuery(kFragments, g.f[g.n]);
    gl::queryCounter(g.q[g.n++], 0x8E28 /* TIMESTAMP */);
}
void collect(GpuFrame& g) {
    if (g.n > 1) {
        unsigned long long last = 0;
        for (int i = 0; i < g.n; ++i) {
            unsigned long long t = 0;
            gl::getQueryObjectui64v(g.q[i], 0x8866 /* QUERY_RESULT */, &t);
            if (i && g.sec[i - 1] >= 0) secs[g.sec[i - 1]].gpu += (double)(t - last) * 1e-9;
            last = t;
            if (fragQueries && g.sec[i] >= 0) {
                gl::getQueryObjectui64v(g.f[i], 0x8866, &t);
                secs[g.sec[i]].frags += (long long)t;
            }
        }
        ++gpuFrames;
    }
    g.n = 0;
}
}  // namespace

void draw(long long triangles) {
    ++counts.draws[part], counts.tris[part] += triangles;
    if (cur < 0) return;
    ++secs[cur].draws, secs[cur].tris += triangles, secs[cur].trisNow += triangles;
}
void bind() { ++counts.materials; if (cur >= 0) ++secs[cur].binds; }
void upload(long long bytes) { if (cur >= 0) secs[cur].bytes += bytes; }

// Each pass from its first draw to its last. The answers are read some frames later, so that nothing waits for them.
namespace {
typedef void (*QueryUiFn)(unsigned, unsigned, unsigned*);
typedef void (*IntFn)(unsigned, int*);
struct Asked { unsigned q = 0; int pass = -1; };
constexpr int kAsked = 160;
Asked asked[kAsked];
int askNext = 0, askOld = 0, askOpen = -1;
std::vector<Pass> passList;
bool timing = false;
constexpr unsigned kElapsed = 0x88BF;
void answers(bool all) {
    static const auto get = (QueryUiFn)glfwGetProcAddress("glGetQueryObjectuiv");
    static const auto integer = (IntFn)glfwGetProcAddress("glGetIntegerv");
    int broken = 0;
    if (askOld != askNext) integer(0x8FBB /* GPU_DISJOINT_EXT */, &broken);  // (the clock changed on the way: these are worth nothing)
    while (askOld != askNext) {
        unsigned ready = 0, ns = 0;
        get(asked[askOld].q, 0x8867 /* QUERY_RESULT_AVAILABLE */, &ready);
        if (!ready && !all) return;
        get(asked[askOld].q, 0x8866, &ns);
        if (!broken) passList[asked[askOld].pass].ms += ns * 1e-6, ++passList[asked[askOld].pass].frames;
        askOld = (askOld + 1) % kAsked;
    }
}
}  // namespace
bool passTimers(bool yes) {
#if defined(RR_ES3)
    static int has = -1;
    if (has < 0) {
        has = gl::timers ? 1 : 0;
        gl::genQueries = (gl::GenFn)glfwGetProcAddress("glGenQueries"), gl::beginQuery = (gl::BindFn)glfwGetProcAddress("glBeginQuery"), gl::endQuery = (gl::CapFn)glfwGetProcAddress("glEndQuery");
        if (!gl::genQueries || !gl::beginQuery || !gl::endQuery) has = 0;
        if (has)
            for (Asked& a : asked) gl::genQueries(1, &a.q);
    }
    if (!has) return false;
    if (!yes) pass(nullptr);
    if (yes) answers(true), passList.clear();
    timing = yes;
    if (!yes) answers(true);
    return true;
#else
    (void)yes;
    return false;
#endif
}
void pass(const char* name) {
    if (!timing) return;
    rlDrawRenderBatchActive();
    if (askOpen >= 0) gl::endQuery(kElapsed), askOpen = -1;
    answers(false);
    if (!name || (askNext + 1) % kAsked == askOld) return;
    int k = 0;
    while (k < (int)passList.size() && std::strcmp(passList[k].name, name)) ++k;
    if (k == (int)passList.size()) passList.push_back({name, 0, 0});
    asked[askNext].pass = k;
    gl::beginQuery(kElapsed, asked[askNext].q);
    askOpen = askNext, askNext = (askNext + 1) % kAsked;
}
const std::vector<Pass>& passes() { return passList; }

void enable() {
    on = true;
    gl::genQueries = (gl::GenFn)glfwGetProcAddress("glGenQueries");
#if !defined(__ANDROID__)  // (a tile renderer has no such order of events: processor times only)
    gl::queryCounter = (gl::QueryCounterFn)glfwGetProcAddress("glQueryCounter");
#endif
    gl::getQueryObjectui64v = (gl::GetQueryFn)glfwGetProcAddress("glGetQueryObjectui64v");
    if (!gl::genQueries || !gl::getQueryObjectui64v) gl::queryCounter = nullptr;
    if (gl::queryCounter)
        for (GpuFrame& g : ring) gl::genQueries(kSections + 1, g.q), gl::genQueries(kSections + 1, g.f);
    gl::beginQuery = (gl::BindFn)glfwGetProcAddress("glBeginQuery");
    gl::endQuery = (gl::CapFn)glfwGetProcAddress("glEndQuery");
    fragQueries = gl::queryCounter && gl::beginQuery && gl::endQuery && glfwExtensionSupported("GL_ARB_pipeline_statistics_query");
}

void mark(const char* name) {
    if (!on) return;
    rlDrawRenderBatchActive();  // what raylib has batched belongs to the section that drew it
    const auto now = Clock::now();
    if (cur >= 0) {
        const double d = std::chrono::duration<double>(now - t0).count();
        secs[cur].cpu += d, secs[cur].cpuNow += d;
    }
    cur = find(name);
    t0 = now;
    stamp(cur);
}

void frame() {
    if (!on) return;
    mark("sim + app");
    stamp(-1);  // closes this frame's last section
    ++frames;
    slot = (slot + 1) % kLag;
    // reading the timers waits when the graphics chip is more than kLag frames behind: that is its time, not the simulation's
    const auto before = Clock::now();
    collect(ring[slot]);
    const auto after = Clock::now();
    if (cur >= 0) {
        const double own = std::chrono::duration<double>(before - t0).count(), wait = std::chrono::duration<double>(after - before).count();
        secs[cur].cpu += own, secs[cur].cpuNow += own;
        const int w = find("wait for GPU");
        secs[w].cpu += wait, secs[w].cpuNow += wait;
        t0 = after;
    }
    double all = 0;
    for (const Section& x : secs) all += x.cpuNow;
    if (slowest.size() < 8 || 1000 * all > slowest.back().ms) {
        Slow w{1000 * all, frames, ""};
        for (const Section& x : secs)
            if (x.cpuNow > 0.1 * all) w.what += std::string("  ") + x.name + " " + std::to_string((int)std::lround(1000 * x.cpuNow));
        slowest.push_back(w);
        std::sort(slowest.begin(), slowest.end(), [](const Slow& a, const Slow& b) { return a.ms > b.ms; });
        if (slowest.size() > 8) slowest.pop_back();
    }
    for (Section& x : secs) {
        x.cpuMax = std::max(x.cpuMax, x.cpuNow), x.trisMax = std::max(x.trisMax, x.trisNow);
        x.cpuNow = 0, x.trisNow = 0;
    }
    stamp(cur);
}

void reset() {
    for (Section& s : secs) s = Section{s.name};
    frames = gpuFrames = 0;
    slowest.clear();
}

namespace {
#if defined(RR_ES3)
void say(const char* f, ...) {  // (a phone has no standard output)
    char b[400];
    va_list a;
    va_start(a, f);
    std::vsnprintf(b, sizeof b, f, a);
    va_end(a);
    b[std::strcspn(b, "\n")] = 0;
    TraceLog(LOG_INFO, "RRGO %s", b);
}
#else
const auto say = std::printf;
#endif
}  // namespace

void report() {
    if (!on || !frames) return;
    stamp(-1);
    for (int i = 1; i < kLag; ++i) collect(ring[(slot + i) % kLag]);  // (waits for the last frames)
    say("bench: a frame's mean, over %ld frames; CPU ms is submission time, fragments are shader runs\n", frames);
    say("bench: %-14s %8s %8s %8s %7s %7s %9s %9s %9s %9s\n", "section", "cpu", "cpu max", "gpu", "draws", "mats", "ktris", "ktris max", "kfrags", "upload kB");
    Section t{"total"};
    auto line = [](const Section& s, double gpu, double fr) {
        const double f = (double)frames;
        say("bench: %-14s %8.2f %8.2f %8.2f %7.0f %7.0f %9.1f %9.1f %9.0f %9.1f\n", s.name, 1000 * s.cpu / f, 1000 * s.cpuMax, gpu, s.draws / f, s.binds / f,
                    1e-3 * s.tris / f, 1e-3 * s.trisMax, fr, 1e-3 * s.bytes / f);
    };
    const double gf = (double)std::max(1L, gpuFrames);
    for (const Section& s : secs) {
        line(s, 1000 * s.gpu / gf, 1e-3 * s.frags / gf);
        t.cpu += s.cpu, t.gpu += s.gpu, t.draws += s.draws, t.tris += s.tris, t.binds += s.binds, t.bytes += s.bytes, t.frags += s.frags;
        t.cpuMax += s.cpuMax, t.trisMax += s.trisMax;
    }
    line(t, 1000 * t.gpu / gf, 1e-3 * t.frags / gf);
    for (const Slow& w : slowest) say("bench: slow frame %5ld %7.1f ms:%s\n", w.frame, w.ms, w.what.c_str());
}
}  // namespace prof

// by gMips: NEAREST (always the full picture), LINEAR_MIPMAP_LINEAR, NEAREST_MIPMAP_NEAREST, LINEAR_MIPMAP_NEAREST
static const int kMinFilter[4] = {0x2600, 0x2703, 0x2700, 0x2701};

Lab lab;
Counts counts;

// ---------------------------------------------------------------- textures

#if defined(RR_ES3)
int gMips = 0;

std::string packedFile(const std::string& picture) {
    if (!gl::astc) return "";
    const auto& list = packedList();
    const auto it = list.find(picture);
    return it == list.end() ? "" : it->second;
}

bool packedUnreadable() { return !gl::astc && !packedList().empty(); }

// The file: "RRT1", the blocks' width and height, the picture's, how many levels, 1 for a normal map (x and y alone, in red and
// alpha, which pack far better), the size of the levels' blocks, the mean colour (3 floats), then the blocks, deflated.
Texture2D loadPacked(const std::string& file) {
    Texture2D t{};
    if (file.empty() || !gl::astc) return t;
    struct Head { char tag[4]; int bw, bh, w, h, levels, normal, bytes; float mean[3]; } head;
    int size = 0;
    unsigned char* data = LoadFileData(file.c_str(), &size);
    if (data && size > (int)sizeof head) std::memcpy(&head, data, sizeof head);
    else head = {};
    static const int kBlocks[][3] = {{4, 4, 0x93B0}, {5, 4, 0x93B1}, {5, 5, 0x93B2}, {6, 5, 0x93B3}, {6, 6, 0x93B4}, {8, 8, 0x93B7}};  // (GL_COMPRESSED_RGBA_ASTC_*_KHR)
    int format = 0;
    for (const auto& b : kBlocks)
        if (b[0] == head.bw && b[1] == head.bh) format = b[2];
    auto bytes = [&](int l) {
        const int w = std::max(1, head.w >> l), h = std::max(1, head.h >> l);
        return (w + head.bw - 1) / head.bw * ((h + head.bh - 1) / head.bh) * 16;
    };
    bool good = !std::memcmp(head.tag, "RRT1", 4) && format && head.w > 0 && head.h > 0 && head.w <= 8192 && head.h <= 8192 && head.levels > 0 && head.levels <= 14;
    unsigned char* blocks = nullptr;
    if (good) {
        int all = 0, got = 0;
        for (int l = 0; l < head.levels; ++l) all += bytes(l);
        if (all == head.bytes) blocks = DecompressData(data + sizeof head, size - (int)sizeof head, &got);
        good = blocks && got == all;
    }
    if (good) {
        gl::genTextures(1, &t.id);
        gl::bindTexture(gl::TEXTURE_2D, t.id);
        // (by default the chip unpacks to 16-bit floats, which take twice the room in its texture cache)
        if (gl::astcDecodeMode) gl::texParameteri(gl::TEXTURE_2D, 0x8F69 /* TEXTURE_ASTC_DECODE_PRECISION_EXT */, 0x8058 /* RGBA8 */);
        // A raylib texture made from a PNG takes the nearest texel of the full picture until TRILINEAR is asked for, and only the
        // leaves and the boards do that (ANISOTROPIC alone does not, though the rest have mip levels too). The grain of the road
        // comes from that, so it stays the same here with gMips 0 and 4 (see loadTextureSets).
        gl::texParameteri(gl::TEXTURE_2D, 0x2800 /* TEXTURE_MAG_FILTER */, gMips == 1 || gMips == 3 ? 0x2601 /* LINEAR */ : (int)gl::NEAREST);
        gl::texParameteri(gl::TEXTURE_2D, 0x2801 /* TEXTURE_MIN_FILTER */, head.levels > 1 ? kMinFilter[gMips == 4 ? 2 : std::clamp(gMips, 0, 3)] : (int)gl::NEAREST);
        const unsigned char* p = blocks;
        for (int l = 0; l < head.levels; p += bytes(l++))
            gl::compressedTexImage2D(gl::TEXTURE_2D, l, (unsigned)format, std::max(1, head.w >> l), std::max(1, head.h >> l), 0, bytes(l), p);
        gl::texParameteri(gl::TEXTURE_2D, 0x813D /* TEXTURE_MAX_LEVEL */, head.levels - 1);
        if (head.normal) {
            gl::texParameteri(gl::TEXTURE_2D, 0x8E43 /* TEXTURE_SWIZZLE_G */, 0x1906 /* ALPHA */);
            gl::texParameteri(gl::TEXTURE_2D, 0x8E44 /* TEXTURE_SWIZZLE_B */, 1 /* ONE */);
        }
        gl::bindTexture(gl::TEXTURE_2D, 0);
        t.width = head.w, t.height = head.h, t.mipmaps = head.levels;
        t.format = PIXELFORMAT_COMPRESSED_ASTC_4x4_RGBA;  // (raylib has no names for the others; nobody asks)
        packedMeans[t.id] = {head.mean[0], head.mean[1], head.mean[2]};
    } else {
        TraceLog(LOG_WARNING, "RRGO: cannot use the packed picture %s", file.c_str());
    }
    MemFree(blocks);
    UnloadFileData(data);
    return t;
}

bool packedMean(unsigned id, Vector3* mean) {
    const auto it = packedMeans.find(id);
    if (it != packedMeans.end()) *mean = it->second;
    return it != packedMeans.end();
}

static const char* dumpDir() {
    static const char* const dir = std::getenv("RR_DUMP_TEXTURES");
    return dir && *dir ? dir : nullptr;
}
bool dumping() { return dumpDir() != nullptr; }

// Every level the picture has as RGBA, under a file name made from the picture's (called from several threads).
void dumpPicture(const std::string& picture, const Image& im) {
    if (!dumpDir() || !im.data) return;
    std::string name = picture;
    for (char& c : name)
        if (c == '/') c = '@';
    Image c = ImageCopy(im);
    ImageFormat(&c, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    std::ofstream out(std::string(dumpDir()) + "/" + name + ".raw", std::ios::binary);
    const int head[3] = {c.width, c.height, c.mipmaps};
    out.write((const char*)head, sizeof head);
    out.write((const char*)c.data, GetPixelDataSize(c.width, c.height, c.format));
    const unsigned char* p = (const unsigned char*)c.data + (size_t)c.width * c.height * 4;
    for (int l = 1; l < c.mipmaps; ++l) {
        const size_t n = (size_t)std::max(1, c.width >> l) * std::max(1, c.height >> l) * 4;
        out.write((const char*)p, n);
        p += n;
    }
    UnloadImage(c);
}
#endif

bool loadTextureSets(const std::vector<std::pair<std::string, TextureSet*>>& sets, std::string* err) {
    static const char* const names[3] = {"/albedo.jpg", "/normal.jpg", "/orm.jpg"};
    std::vector<Image> pics(sets.size() * 3);
#if defined(RR_ES3)
    packedList();
    parallelFor((int)pics.size(), [&](int i) {
        const std::string name = sets[i / 3].first + names[i % 3];
        if (!packedFile(name).empty()) return;
        pics[i] = LoadImage(name.c_str());
        if (dumping()) dumpPicture(name, pics[i]);
    });
    auto loadTex = [&](Image& im) {
        const int i = (int)(&im - pics.data());
        if (im.data) return gfx::loadTex(im);
        Texture2D t = packedTexture(sets[i / 3].first + names[i % 3]);
        // (raylib's SetTextureWrap puts the anisotropy back to none, and does so after a PNG as well)
        if (t.id && gMips == 1) SetTextureFilter(t, aniso(TEXTURE_FILTER_ANISOTROPIC_16X));
        return t;
    };
#else
    parallelFor((int)pics.size(), [&](int i) { pics[i] = LoadImage((sets[i / 3].first + names[i % 3]).c_str()); });
#endif
    bool ok = true;
    for (size_t i = 0; i < sets.size(); ++i) {
        TextureSet& t = *sets[i].second;
        t.albedo = loadTex(pics[i * 3]);
        t.normal = loadTex(pics[i * 3 + 1]);
        t.orm = loadTex(pics[i * 3 + 2]);
#if defined(RR_ES3)
        // (the road's grain is the full picture's, unsmoothed: no smaller level has it, not even two finer than asked for)
        if (gMips == 4 && (sets[i].first.find("/tarmac") != std::string::npos || sets[i].first.find("/asphalt") != std::string::npos))
            for (const Texture2D& x : {t.albedo, t.normal})
                if (x.id) gl::bindTexture(gl::TEXTURE_2D, x.id), gl::texParameteri(gl::TEXTURE_2D, 0x2801, (int)gl::NEAREST), gl::bindTexture(gl::TEXTURE_2D, 0);
        if (sets[i].first.find("/wall_") != std::string::npos || sets[i].first.find("/roof_") != std::string::npos)
            for (const Texture2D& x : {t.albedo, t.normal, t.orm})
                if (x.id) smoothFilter(x);
#endif
        if (t.albedo.id && t.normal.id && t.orm.id) continue;
        if (err && ok) *err = "missing textures in " + sets[i].first;
#if defined(RR_ES3)
        if (err && ok && packedUnreadable()) *err = "this phone's graphics chip cannot read ASTC textures (it needs the build with PNG textures)";
#endif
        unloadTextureSet(t);
        ok = false;
    }
    return ok;
}
bool loadTextureSet(const std::string& dir, TextureSet* out, std::string* err) { return loadTextureSets({{dir, out}}, err); }

TextureSet flatTextureSet(Texture2D albedo, float roughness, float metalness) {
    TextureSet t;
    t.albedo = albedo;
    t.flat = true;
    t.rough = (unsigned char)(roughness * 255) / 255.0f, t.metal = (unsigned char)(metalness * 255) / 255.0f;  // (as the texture has them)
    Image n = GenImageColor(1, 1, Color{128, 128, 255, 255});
    Image o = GenImageColor(1, 1, Color{255, (unsigned char)(roughness * 255), (unsigned char)(metalness * 255), 255});
    t.normal = LoadTextureFromImage(n);
    t.orm = LoadTextureFromImage(o);
    UnloadImage(n);
    UnloadImage(o);
    return t;
}

void unloadTextureSet(TextureSet& t) {
    for (Texture2D* x : {&t.albedo, &t.normal, &t.orm})
        if (x->id) {
#ifdef RR_ES3
            packedMeans.erase(x->id);
#endif
            UnloadTexture(*x), x->id = 0;
        }
}

// ---------------------------------------------------------------- renderer

// raylib blends whatever it draws. On phones that is off where nothing is see-through: the chip can then drop what lies
// behind, and need not read the picture back. (Not while raylib's batch still holds something of its own.)
#if defined(RR_ES3)
// 64 x 64 x 64 random numbers, for the clouds of spray and smoke. They stay in a texture slot that nothing else uses for a 3D
// texture, so raylib's own bookkeeping never meets them.
static constexpr int kCloudSlot = 14;
static unsigned gCloud = 0;
static bool makeCloudTexture() {
    typedef void (*Image3D)(unsigned, int, int, int, int, int, int, unsigned, unsigned, const void*);
    typedef void (*Store)(unsigned, int);
    const auto image = (Image3D)glfwGetProcAddress("glTexImage3D");
    const auto store = (Store)glfwGetProcAddress("glPixelStorei");
    if (!image || !store) return false;
    const unsigned TEXTURE_3D = 0x806F;
    std::vector<unsigned char> v(64 * 64 * 64);
    unsigned s = 2463534242u;
    for (unsigned char& b : v) s ^= s << 13, s ^= s >> 17, s ^= s << 5, b = (unsigned char)(s >> 11);
    gl::genTextures(1, &gCloud);
    rlActiveTextureSlot(kCloudSlot);
    gl::bindTexture(TEXTURE_3D, gCloud);
    store(0x0CF5 /* UNPACK_ALIGNMENT */, 1);
    image(TEXTURE_3D, 0, 0x8229 /* R8 */, 64, 64, 64, 0, 0x1903 /* RED */, 0x1401 /* UNSIGNED_BYTE */, v.data());
    gl::texParameteri(TEXTURE_3D, 0x2801, 0x2601), gl::texParameteri(TEXTURE_3D, 0x2800, 0x2601);  // linear
    for (unsigned wrap : {0x2802u, 0x2803u, 0x8072u}) gl::texParameteri(TEXTURE_3D, wrap, 0x2901);  // repeat
    rlActiveTextureSlot(0);
    return true;
}
#endif
static void covers(bool on) {
#if defined(RR_ES3)
    if (on) rlDisableColorBlend();
    else rlEnableColorBlend();
#else
    (void)on;
#endif
}

void Renderer::lookUp(Shader& s, Locs& l) {
    auto U = [&](const char* n) { return GetShaderLocation(s, n); };
    l.mvp = U("mvp"); l.model = U("matModel"); l.normalMat = U("matNormal"); l.viewPos = U("viewPos");
    l.lightVP = U("lightVP[0]"); l.sunDir = U("sunDir"); l.sunColor = U("sunColor"); l.sh = U("sh");
    l.skyYaw = U("skyYaw"); l.fog = U("fogDensity"); l.specMax = U("specScale");
    l.layerScale = U("layerScale"); l.tint = U("tint"); l.layerTint = U("layerTint"); l.roughMul = U("roughMul"); l.metalMul = U("metalMul");
    l.normalStrength = U("normalStrength"); l.clearcoat = U("clearcoat"); l.ccRough = U("ccRough");
    l.grime = U("grime"); l.weathering = U("weathering"); l.shadowDeepen = U("shadowDeepen"); l.shadeColour = U("shadeColour");
    l.layers = U("layers"); l.decal = U("decal"); l.depthBias = U("depthBias");
    l.alphaCut = U("alphaCut"); l.translucency = U("translucency"); l.vertexTint = U("vertexTint");
    l.a2c = U("alphaToCoverage");
    l.fogColor = U("fogColor");
    l.detile = U("detile");
    l.ground = U("ground"); l.layerMean = U("layerMean"); l.landParams = U("landParams");
    l.colorMap = U("colorMap"); l.colorMapRect = U("colorMapRect"); l.colorMapRange = U("colorMapRange");
    l.useColorMap = U("useColorMap");
    l.ormMap = U("ormMap");
    const char* texNames[9] = {"albedo0", "normal0", "orm0", "albedo1", "normal1", "orm1", "albedo2", "normal2", "noiseMap"};
    for (int i = 0; i < 9; ++i) l.tex[i] = U(texNames[i]);
    l.shadow[0] = U("shadowMap0");
    l.shadow[1] = U("shadowMap1");
    l.shadow[2] = U("shadowMap2");
    l.carShadow = U("carShadow");
    l.spec = U("specAtlas");
    l.skyMap = U("skyMap");
    l.blob = U("blob[0]");
    l.blobTilt = U("blobTilt[0]");
    l.blobCount = U("blobCount");
    l.trackMap = U("trackMap"); l.trackMapRect = U("trackMapRect"); l.trackMapY = U("trackMapY");
    l.wet = U("wet"); l.weatherTime = U("weatherTime"); l.floodFill = U("floodFill");
    l.glow = U("glow"); l.glowRect = U("glowRect[0]"); l.glowGain = U("glowGain");
    l.lightPos = U("lightPos[0]"); l.lightCol = U("lightCol[0]"); l.lightCount = U("lightCount"); l.blobTint = U("blobTint[0]");
    // the sampler slots never change: three layers (0-7; the third has no ORM map of its own),
    // the ground's noise (8), shadows (9-11), sky (12, 13), colour map (14); ground map (15)
    rlEnableShader(s.id);
    int slot = 0;
    auto S = [&](int loc) { rlSetUniform(loc, &slot, RL_SHADER_UNIFORM_INT, 1); ++slot; };
    for (int i = 0; i < 9; ++i) S(l.tex[i]);
    for (int i = 0; i < 3; ++i) S(l.shadow[i]);
    S(l.spec);
    S(l.skyMap);
    S(l.colorMap);
    if (l.trackMap >= 0) S(l.trackMap);
    rlDisableShader();
}

namespace {
unsigned depthTexture24(int w, int h) {
    unsigned id = 0;
    gl::genTextures(1, &id);
    gl::bindTexture(gl::TEXTURE_2D, id);
    gl::texImage2D(gl::TEXTURE_2D, 0, (int)gl::DEPTH_COMPONENT24, w, h, 0, gl::DEPTH_COMPONENT, gl::UNSIGNED_INT, nullptr);
    gl::bindTexture(gl::TEXTURE_2D, 0);
    rlTextureParameters(id, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_NEAREST);
    rlTextureParameters(id, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_NEAREST);
    rlTextureParameters(id, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(id, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    return id;
}
}  // namespace

int Renderer::checkShaders() {
    const std::string post = std::string("#version 330\n") + kPostCommon;
    auto withPost = [&](const char* fs) { return std::string(fs).replace(0, 13, post); };
    const std::string plain = std::string(kCardVS) + kPbrVS, instanced = std::string(kCardVS) + kPbrInstVS;
    struct Program { const char* name; const char* vs; std::string fs; const char* needs; };  // `needs`: a uniform it cannot work without
    const Program all[] = {
#if !defined(RR_ES3)
        {"scene", plain.c_str(), sceneShader(false, false), "albedo0"},
        {"scene, cut out", plain.c_str(), sceneShader(false, true), "alphaCut"},
        {"scene, instanced", instanced.c_str(), sceneShader(false, true), "alphaCut"},
        {"scene, weather", plain.c_str(), sceneShader(true, false), "trackMap"},
        {"scene, cut out, weather", plain.c_str(), sceneShader(true, true), "trackMap"},
        {"scene, instanced, weather", instanced.c_str(), sceneShader(true, true), "trackMap"},
#endif
        {"depth", kDepthVS, kDepthFS, "mvp"},
        {"depth, cut out", kDepthCutVS, kDepthCutFS, "alphaCut"},
        {"depth, instanced", kDepthInstVS, kDepthCutFS, "alphaCut"},
        {"sky", kSkyVS, withSkyCommon(kSkyFS), "skyTex"},
        {"tone map", nullptr, kTonemapFS, "exposure"},
        {"upscaling", nullptr, kUpscaleFS, "sharp"},
        {"depth of field", nullptr, withPost(kDofFS), "focus"},
        {"motion blur", nullptr, withPost(kMotionFS), "shutter"},
        {"bloom down", nullptr, kBloomDownFS, "threshold"},
        {"bloom up", nullptr, kBloomUpFS, "highTex"},
        {"smoke", kPuffVS, kPuffFS, "tint"},
        {"spray", kSoftVS, withPost(kSoftFS), "depthTex"},
        {"falling rain", kSoftVS, withPost(kRainFS), "depthTex"},
        {"spray over the picture", nullptr, kSoftMixFS, "softTex"},
        {"occlusion", nullptr, withPost(kSsaoFS), "radius"},
        {"occlusion, applied", nullptr, withPost(kAoApplyFS), "aoTex"},
    };
    int bad = 0;
#if defined(RR_ES3)
    for (int k = 0; k < kProgs * 2; ++k) {
        Shader s = loadProgram(kindVS(k % kProgs).c_str(), kindFS(k % kProgs, k >= kProgs).c_str());
        const bool ok = s.id != 0 && s.id != rlGetShaderIdDefault() && GetShaderLocation(s, k >= kProgs ? "trackMap" : "albedo0") >= 0;
        std::printf("%-6s %s%s\n", ok ? "ok" : "FAILED", kKinds[k % kProgs].name, k >= kProgs ? ", weather" : "");
        bad += !ok;
        UnloadShader(s);
    }
#endif
    for (const Program& p : all) {
        // (raylib puts its own default program in the place of one that does not compile)
        Shader s = loadProgram(p.vs, p.fs.c_str());
        const bool ok = s.id != 0 && s.id != rlGetShaderIdDefault() && GetShaderLocation(s, p.needs) >= 0;
        std::printf("%-6s %s\n", ok ? "ok" : "FAILED", p.name);
        bad += !ok;
        UnloadShader(s);
    }
    return bad;
}

void Renderer::setBudget(int detail, int nearMap, int farMap, int carMap, bool farWhole) {
#if defined(RR_ES3)
    gDetail = std::clamp(detail, 0, 2);
#else
    (void)detail;
#endif
    shadowRes_[0] = nearMap, shadowRes_[1] = farMap, shadowRes_[kCascades] = farWhole ? 1 : farMap, shadowRes_[kCarCascade] = carMap;
}

void Renderer::loadScenePrograms(bool weather) {
#if defined(RR_ES3)
    for (int k = 0; k < kProgs; ++k) pbr_[weather][k] = loadProgram(kindVS(k).c_str(), kindFS(k, weather).c_str());
#else
    pbr_[weather][kSolid] = loadProgram((std::string(kCardVS) + kPbrVS).c_str(), sceneShader(weather, false).c_str());
    pbr_[weather][kCut] = loadProgram((std::string(kCardVS) + kPbrVS).c_str(), sceneShader(weather, true).c_str());
    pbr_[weather][kInstanced] = loadProgram((std::string(kCardVS) + kPbrInstVS).c_str(), sceneShader(weather, true).c_str());
#endif
}

bool Renderer::init(int width, int height, std::string* err, int msaa) {
    msaa_ = wantMsaa_ = gl::load() ? std::max(1, msaa) : 1;
#if defined(RR_ES3)
    if (!gl::drawElements) {
        if (err) *err = "OpenGL ES 3.0 is needed";
        return false;
    }
    typedef const unsigned char* (*StrFn)(unsigned);
    if (const auto str = (StrFn)glfwGetProcAddress("glGetString"))
        if (const char* all = (const char*)str(0x1F03 /* EXTENSIONS */))
            for (const char* n : {"GL_EXT_multi_draw_arrays", "GL_EXT_disjoint_timer_query", "GL_KHR_texture_compression_astc_ldr", "GL_EXT_multisampled_render_to_texture2",
                                  "GL_EXT_shader_framebuffer_fetch", "GL_ARM_shader_framebuffer_fetch_depth_stencil"})
                TraceLog(LOG_INFO, "RRGO has %s: %s", n, std::strstr(all, n) ? "yes" : "no");
#endif
    locCache.clear();
    loadScenePrograms(false);
    depthInst_ = loadProgram(kDepthInstVS, kDepthCutFS);
    depth_s_ = loadProgram(kDepthVS, kDepthFS);
    depthCut_ = loadProgram(kDepthCutVS, kDepthCutFS);
    sky_ = loadProgram(kSkyVS, withSkyCommon(kSkyFS).c_str());
    tonemap_ = loadProgram(nullptr, kTonemapFS);
    upscale_ = loadProgram(nullptr, kUpscaleFS);
    edge_[0] = loadProgram(nullptr, kEdgeFS);
    edge_[1] = loadProgram(nullptr, (std::string("#version 330\n#define FINE 1\n") + (std::strchr(kEdgeFS, '\n') + 1)).c_str());
    tvCam_ = loadProgram(nullptr, kTvFS);
    const std::string common = std::string("#version 330\n") + kPostCommon;
    auto withPost = [&](const char* fs) { return std::string(fs).replace(0, 13, common); };  // (swaps the "#version 330\n" line)
    dof_ = loadProgram(nullptr, withPost(kDofFS).c_str());
    mblur_ = loadProgram(nullptr, withPost(kMotionFS).c_str());
    bloomDownS_ = loadProgram(nullptr, kBloomDownFS);
    bloomUpS_ = loadProgram(nullptr, kBloomUpFS);
    puff_ = loadProgram(kPuffVS, kPuffFS);
    ssao_ = loadProgram(nullptr, withPost(kSsaoFS).c_str());
    aoApply_ = loadProgram(nullptr, withPost(kAoApplyFS).c_str());
    for (Shader* s : {&pbr_[0][kSolid], &pbr_[0][kCut], &pbr_[0][kInstanced], &depth_s_, &depthCut_, &depthInst_, &sky_, &tonemap_, &tvCam_, &dof_, &mblur_, &bloomDownS_, &bloomUpS_, &puff_, &ssao_, &aoApply_})
        if (s->id == 0 || s->id == rlGetShaderIdDefault()) {
            if (err) *err = "shader compilation failed (OpenGL 3.3 required); see the log above";
            return false;
        }
    for (int k = 0; k < kProgs; ++k) {
        if (pbr_[0][k].id == 0 || pbr_[0][k].id == rlGetShaderIdDefault()) {
            if (err) *err = "scene shader compilation failed; see the log above";
            return false;
        }
        lookUp(pbr_[0][k], L_[k]);
    }
    for (auto [sh, d] : {std::pair<Shader*, DepthLocs*>{&depth_s_, &dl_}, {&depthCut_, &dlCut_}, {&depthInst_, &dlInst_}}) {
        d->mvp = GetShaderLocation(*sh, "mvp");
        d->alphaCut = GetShaderLocation(*sh, "alphaCut");
        d->uvScale = GetShaderLocation(*sh, "uvScale");
    }

    for (int c = 0; c < kMaps; ++c) plainRes_[c] = shadowRes_[c];
    // Sun shadow map: a depth texture.
    for (int c = 0; c < kMaps; ++c) {
        shadowFbo_[c] = rlLoadFramebuffer();
#if defined(RR_ES3)
        shadowTex_[c] = depthTexture24(shadowRes_[c], shadowRes_[c]);
#else
        shadowTex_[c] = rlLoadTextureDepth(shadowRes_[c], shadowRes_[c], false);
#endif
        rlFramebufferAttach(shadowFbo_[c], shadowTex_[c], RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        if (!rlFramebufferComplete(shadowFbo_[c])) {
            if (err) *err = "could not create the shadow-map framebuffers";
            return false;
        }
        // linear-filtered depth comparisons (sampler2DShadow)
        rlTextureParameters(shadowTex_[c], RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
        rlTextureParameters(shadowTex_[c], RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
        rlEnableTexture(shadowTex_[c]);
        gl::texParameteri(0x0DE1 /* TEXTURE_2D */, 0x884C /* COMPARE_MODE */, 0x884E /* COMPARE_REF_TO_TEXTURE */);
        gl::texParameteri(0x0DE1, 0x884D /* COMPARE_FUNC */, 0x0203 /* LEQUAL */);
        rlDisableTexture();
    }

    noiseTex_ = makeNoiseTexture();
    cube_ = GenMeshCube(2, 2, 2);
    {   // a soft puff of smoke: a round fall-off broken up by a little low-frequency noise
        const int n = 96;
        Image img = GenImageColor(n, n, BLANK);
        auto hash = [](int x, int y) {
            unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
        };
        auto vnoise = [&](float x, float y) {
            const int xi = (int)std::floor(x), yi = (int)std::floor(y);
            const float fx = x - xi, fy = y - yi, ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
            return (hash(xi, yi) * (1 - ux) + hash(xi + 1, yi) * ux) * (1 - uy) + (hash(xi, yi + 1) * (1 - ux) + hash(xi + 1, yi + 1) * ux) * uy;
        };
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float dx = (x + 0.5f) / n * 2 - 1, dy = (y + 0.5f) / n * 2 - 1;
                const float r = std::sqrt(dx * dx + dy * dy);
                const float edge = std::clamp(1.0f - r, 0.0f, 1.0f);
                const float ns = vnoise(x * 0.09f, y * 0.09f) * 0.6f + vnoise(x * 0.2f + 31, y * 0.2f) * 0.4f;
                const float a = std::pow(edge, 1.3f) * (0.55f + 0.7f * ns);
                const unsigned char v = (unsigned char)(std::clamp(a, 0.0f, 1.0f) * 255);
                ImageDrawPixel(&img, x, y, Color{255, 255, 255, v});
            }
        puffTex_ = LoadTextureFromImage(img);
        SetTextureFilter(puffTex_, TEXTURE_FILTER_BILINEAR);
        UnloadImage(img);
    }
    // (made now: compiled at the first puff of smoke, they stop the picture in the middle of a race)
    std::string cloud;
#if defined(RR_ES3)
    if (gCloudTex && !gSafe && makeCloudTexture()) cloud = "#define CLOUD_TEXTURE\n";
#endif
    soft_ = loadProgram(kSoftVS, std::string(kSoftFS).replace(0, 13, std::string("#version 330\n") + cloud + kPostCommon).c_str());
#if defined(RR_ES3)
    if (const int at = GetShaderLocation(soft_, "cloudTex"); at >= 0) {
        const int slot = kCloudSlot;
        SetShaderValue(soft_, at, &slot, SHADER_UNIFORM_INT);
    }
#endif
    rain_ = loadProgram(kSoftVS, std::string(kRainFS).replace(0, 13, std::string("#version 330\n") + kPostCommon).c_str());
    softMix_ = loadProgram(nullptr, kSoftMixFS);
    w_ = fullW_ = width;
    h_ = fullH_ = height;
    createTargets();
    if (!rlFramebufferComplete(fbo_)) {
        if (err) *err = "could not create the HDR framebuffer";
        return false;
    }
    return true;
}

unsigned Renderer::lightTexture(int w, int h) {
#if defined(RR_ES3)
    if (compact_) {
        unsigned id = 0;
        gl::genTextures(1, &id);
        gl::bindTexture(gl::TEXTURE_2D, id);
        gl::texImage2D(gl::TEXTURE_2D, 0, 0x8C3A /* R11F_G11F_B10F */, w, h, 0, 0x1907 /* RGB */, 0x8C3B, nullptr);
        gl::bindTexture(gl::TEXTURE_2D, 0);
        return id;
    }
#endif
    return rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, 1);
}

void Renderer::setTargets(int msaa, bool compact) {
    msaa = std::max(1, msaa);
    if (msaa == wantMsaa_ && compact == compact_) return;
    msaa_ = wantMsaa_ = msaa, compact_ = compact;
    if (!fbo_) return;
    freeTargets();
    createTargets();
    if (!compact_ || rlFramebufferComplete(fbo_)) return;
    compact_ = false;  // (not every chip can draw into it)
    freeTargets();
    createTargets();
}

void Renderer::createTargets() {
    const int usedW = w_, usedH = h_;
    w_ = fullW_, h_ = fullH_;  // (from here to the end: how large they are made)
    fbo_ = rlLoadFramebuffer();
    color_ = lightTexture(w_, h_);
    rlTextureParameters(color_, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(color_, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
    // (without it, blur at the picture's edge brings in the opposite edge)
    rlTextureParameters(color_, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(color_, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    // the depth is a texture of its own (24 bits, the multisampled target's format) so that the post
    // passes can read it
    depth_ = depthTexture24(w_, h_);
    rlFramebufferAttach(fbo_, color_, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferAttach(fbo_, depth_, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    makeTarget(ppA_, w_, h_);
    makeTarget(ppB_, w_, h_);
    bloomLevels_ = 0;
    for (int i = 0; i < kBloomLevels; ++i) {
        const int bw = w_ >> (i + 1), bh = h_ >> (i + 1);
        if (std::min(bw, bh) < 4) break;
        makeTarget(bloomDown_[i], bw, bh);
        makeTarget(bloomUp_[i], bw, bh);
        bloomLevels_ = i + 1;
    }
    tileMs_ = false;
#if defined(RR_ES3)
    if (msaa_ > 1 && gl::framebufferTexture2DMultisample) {
        msFbo_ = rlLoadFramebuffer();
        gl::bindFramebuffer(gl::FRAMEBUFFER, msFbo_);
        gl::framebufferTexture2DMultisample(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::TEXTURE_2D, color_, 0, msaa_);
        gl::framebufferTexture2DMultisample(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::TEXTURE_2D, depth_, 0, msaa_);
        tileMs_ = rlFramebufferComplete(msFbo_);
        gl::bindFramebuffer(gl::FRAMEBUFFER, 0);
        if (!tileMs_) {
            ((gl::DelFn)glfwGetProcAddress("glDeleteFramebuffers"))(1, &msFbo_);
            msFbo_ = 0;
        }
    }
#endif
    if (msaa_ > 1 && !tileMs_) {
        // the scene renders here, multisampled, then resolves into fbo_'s colour texture
        msFbo_ = rlLoadFramebuffer();
        gl::genRenderbuffers(1, &msColor_);
        gl::genRenderbuffers(1, &msDepth_);
        gl::bindRenderbuffer(gl::RENDERBUFFER, msColor_);
        gl::renderbufferStorageMultisample(gl::RENDERBUFFER, msaa_, compact_ ? 0x8C3A : gl::RGBA16F, w_, h_);  // (the same as the texture it is resolved into)
        gl::bindRenderbuffer(gl::RENDERBUFFER, msDepth_);
        gl::renderbufferStorageMultisample(gl::RENDERBUFFER, msaa_, gl::DEPTH_COMPONENT24, w_, h_);
        gl::bindRenderbuffer(gl::RENDERBUFFER, 0);
        gl::bindFramebuffer(gl::FRAMEBUFFER, msFbo_);
        gl::framebufferRenderbuffer(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::RENDERBUFFER, msColor_);
        gl::framebufferRenderbuffer(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::RENDERBUFFER, msDepth_);
        bool ok = rlFramebufferComplete(msFbo_);
        gl::bindFramebuffer(gl::FRAMEBUFFER, 0);
        if (!ok) {  // no multisampling then
            gl::deleteRenderbuffers(1, &msColor_);
            gl::deleteRenderbuffers(1, &msDepth_);
            rlUnloadFramebuffer(msFbo_);
            msFbo_ = msColor_ = msDepth_ = 0;
            msaa_ = 1;
        }
    }
    w_ = usedW, h_ = usedH;
    fitParts();
}

// What each target has of the picture, when that is smaller than they are.
void Renderer::fitParts() {
    // (a target for the spray as large as the picture is used by half for smoke alone: softHalf)
    auto halve = [this]() {
        if (softHalf_ && softT_.fbo && softT_.fullW == fullW_) softT_.w = std::max(1, softT_.w / 2), softT_.h = std::max(1, softT_.h / 2);
    };
    if (w_ == fullW_ && h_ == fullH_) {
        auto whole = [](Target& t) { t.w = t.fullW, t.h = t.fullH; };
        whole(ppA_), whole(ppB_), whole(softT_), whole(ldr_), whole(ldr2_);
        halve();
        for (int i = 0; i < kBloomLevels; ++i) whole(bloomDown_[i]), whole(bloomUp_[i]);
        return;
    }
    auto fit = [this](Target& t) {
        t.w = t.fullW ? std::max(1, (int)((long)t.fullW * w_ / fullW_)) : 0;
        t.h = t.fullH ? std::max(1, (int)((long)t.fullH * h_ / fullH_)) : 0;
    };
    fit(ppA_), fit(ppB_), fit(softT_), fit(ldr_), fit(ldr2_);
    halve();
    for (int i = 0; i < kBloomLevels; ++i) fit(bloomDown_[i]), fit(bloomUp_[i]);
}

void Renderer::makeTarget(Target& t, int w, int h) {
    t.w = t.fullW = w;
    t.h = t.fullH = h;
    t.fbo = rlLoadFramebuffer();
    t.tex = &t == &ldr_ || &t == &ldr2_ ? rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1) : &t == &softT_ ? rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, 1) : lightTexture(w, h);  // (the spray needs its alpha)
    rlTextureParameters(t.tex, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(t.tex, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(t.tex, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(t.tex, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    rlFramebufferAttach(t.fbo, t.tex, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
}

void Renderer::freeTarget(Target& t) {
    if (t.fbo) rlUnloadFramebuffer(t.fbo);  // (this frees a depth attachment, but not the colour)
    if (t.tex) rlUnloadTexture(t.tex);
    t = Target{};
}

void Renderer::freeTargets() {
    freeTarget(ppA_);
    freeTarget(ppB_);
    for (int i = 0; i < kBloomLevels; ++i) freeTarget(bloomDown_[i]), freeTarget(bloomUp_[i]);
    bloomLevels_ = 0;
    if (fbo_) rlUnloadFramebuffer(fbo_);  // also frees the depth
    if (color_) rlUnloadTexture(color_);
    fbo_ = color_ = depth_ = 0;
    freeTarget(softT_);
    freeTarget(ldr_);
    freeTarget(ldr2_);
    softLive_ = false;
#if defined(RR_ES3)
    if (msFbo_ && tileMs_) {  // (its attachments were fbo_'s)
        ((gl::DelFn)glfwGetProcAddress("glDeleteFramebuffers"))(1, &msFbo_);
        msFbo_ = 0;
    }
#endif
    if (msFbo_) {
        gl::deleteRenderbuffers(1, &msColor_);
        gl::deleteRenderbuffers(1, &msDepth_);
        rlUnloadFramebuffer(msFbo_);
        msFbo_ = msColor_ = msDepth_ = 0;
    }
}

void Renderer::resize(int width, int height, int roomW, int roomH) {
    roomW = std::max(width, roomW), roomH = std::max(height, roomH);
    if (width == w_ && height == h_ && roomW == fullW_ && roomH == fullH_) return;
    w_ = width;
    h_ = height;
    if (roomW == fullW_ && roomH == fullH_ && fbo_) {
        fitParts();
        return;
    }
    freeTargets();
    fullW_ = roomW;
    fullH_ = roomH;
    createTargets();
}

void Renderer::shutdown() {
    locCache.clear();
    far_ = farNext_ = FarMap{};
    farSlice_ = -1;
    near_ = NearMap{};
    freeTargets();
    for (int c = 0; c < kMaps; ++c) {
        if (shadowFbo_[c]) rlUnloadFramebuffer(shadowFbo_[c]);
        shadowFbo_[c] = 0;
    }
    for (Texture2D* t : {&skyTex_, &specTex_})
        if (t->id) UnloadTexture(*t), t->id = 0;
#if defined(RR_ES3)
    warm_[0] = warm_[1] = false;
#endif
    for (auto& set : pbr_)
        for (Shader& s : set)
            if (s.id) UnloadShader(s), s = Shader{};
    for (Shader* s : {&depth_s_, &depthCut_, &depthInst_, &sky_, &tonemap_, &upscale_, &edge_[0], &edge_[1], &tvCam_, &dof_, &mblur_, &bloomDownS_, &bloomUpS_, &puff_, &ssao_, &aoApply_, &soft_, &softMix_, &rain_})
        if (s->id) UnloadShader(*s), s->id = 0;
    if (noiseTex_.id) UnloadTexture(noiseTex_), noiseTex_ = Texture2D{};
#if defined(RR_ES3)
    if (gCloud) rlUnloadTexture(gCloud), gCloud = 0;
#endif
    if (puffTex_.id) UnloadTexture(puffTex_), puffTex_ = Texture2D{};
    if (cube_.vertexCount) UnloadMesh(cube_), cube_ = Mesh{};
}

bool Renderer::loadSky(const std::string& dir, const std::string& name, std::string* err) {
    std::vector<float> rgb;
    int w = 0, h = 0;
    if (!loadRGBE(dir + "/" + name + ".png", &rgb, &w, &h)) {
        if (err) *err = "cannot load sky " + dir + "/" + name + ".png";
        return false;
    }
    if (skyTex_.id) UnloadTexture(skyTex_);
    skyTex_ = floatTexture(rgb, w, h, true);
    if (!loadRGBE(dir + "/" + name + "_spec.png", &rgb, &w, &h) || w != 512 || h != 512) {
        if (err) *err = "cannot load " + dir + "/" + name + "_spec.png (512 x 512 expected)";
        return false;
    }
    if (specTex_.id) UnloadTexture(specTex_);
    specTex_ = floatTexture(rgb, w, h, false);
    {
        // fog colour: the mean of the blurriest level's horizon row (16 x 8 texels at y 496)
        Vector3 sum = {0, 0, 0};
        const int y = 496 + 4;
        for (int x = 0; x < 16; ++x) sum = Vector3Add(sum, {rgb[(y * 512 + x) * 3], rgb[(y * 512 + x) * 3 + 1], rgb[(y * 512 + x) * 3 + 2]});
        fogColor_ = Vector3Scale(sum, 0.9f / 16);
    }

    std::ifstream in(dir + "/" + name + ".json");
    std::stringstream ss;
    ss << in.rdbuf();
    mjson::Value j = mjson::parse(ss.str());
    if (j.type != mjson::Value::Object) {
        if (err) *err = "cannot read " + dir + "/" + name + ".json";
        return false;
    }
    const auto& sh = j["sh9"];
    for (int i = 0; i < 9; ++i) sh_[i] = vec3Of(sh[i], {0, 0, 0});
    hasSun_ = j["sun_dir"].type == mjson::Value::Array;
    skySun_.dir = vec3Of(j["sun_dir"], {0.3f, 0.6f, -0.7f});
    // overcast: a weak, high diffuse "sun" keeps some modelling and soft shadows
    skySun_.irradiance = hasSun_ ? vec3Of(j["sun_irradiance"], {0, 0, 0}) : Vector3{0.6f, 0.6f, 0.62f};
    if (!hasSun_) skySun_.dir = Vector3Normalize({0.2f, 0.9f, -0.3f});
    return true;
}

Sun Renderer::sun() const {
    Sun s = skySun_;
    // the sky texture is looked up with skyRotate(d): the sun's world direction is the inverse
    float c = std::cos(skyYaw), sn = std::sin(skyYaw);
    Vector3 d = s.dir;
    s.dir = Vector3Normalize({c * d.x - sn * d.z, d.y, sn * d.x + c * d.z});
    s.irradiance = Vector3Scale(s.irradiance, sunIntensity);
    if (over.sun) {
        s.irradiance = over.irradiance;
        if (over.elevation >= 0 || over.hasAzimuth) {
            const float el = over.elevation >= 0 ? over.elevation : std::asin(std::clamp(s.dir.y, -1.0f, 1.0f));
            const Vector3 h = over.hasAzimuth ? Vector3{std::sin(over.azimuth), 0, -std::cos(over.azimuth)} : skySun_.dir;
            const Vector3 w = {c * h.x - sn * h.z, 0, sn * h.x + c * h.z};
            const float hl = std::max(std::sqrt(w.x * w.x + w.z * w.z), 1e-4f);
            s.dir = {w.x / hl * std::cos(el), std::sin(el), w.z / hl * std::cos(el)};
        }
        return s;
    }
    if (haze > 0 && hasSun_) {
        // lower, stronger and warmer: shadows lengthen and the light comes from ahead
        const float elev = std::asin(std::clamp(s.dir.y, -1.0f, 1.0f));
        const float want = elev + (0.43f - elev) * haze;
        const float hl = std::max(std::sqrt(s.dir.x * s.dir.x + s.dir.z * s.dir.z), 1e-4f);
        s.dir = {s.dir.x / hl * std::cos(want), std::sin(want), s.dir.z / hl * std::cos(want)};
        s.irradiance = Vector3Multiply(s.irradiance, Vector3Lerp({1, 1, 1}, {1.1f, 1.0f, 0.85f}, haze));
    }
    return s;
}

void Renderer::lookFrom(const Camera3D& cam, float lowest) {
    cam_ = cam;
    camVP_ = MatrixMultiply(MatrixLookAt(cam.position, cam.target, cam.up), MatrixPerspective(cam.fovy * DEG2RAD, (double)fullW_ / fullH_, 0.5, 15000.0));
    camPlanes_.from(camVP_);
    lowest_ = lowest;
    sweep_ = true;
}

namespace {
struct SunAxes {
    Vector3 right, up;
    explicit SunAxes(Vector3 dir) {
        const Vector3 f = Vector3Negate(dir);
        right = Vector3Normalize(Vector3CrossProduct(f, {0, 1, 0}));
        up = Vector3CrossProduct(right, f);
    }
};
}  // namespace

void Renderer::beginShadows(Vector3 focus, float radius, int cascade) {
    cascade_ = cascade;
    if (cascade == kCarCascade) carCascadeLive_ = true;
    if (cascade == 1) far_.valid = false;
    if (cascade == 0) near_.valid = false;
    // Snap the focus to whole shadow-map texels across the sun's view, so the shadows
    // do not crawl and shimmer as the camera moves.
    const SunAxes ax(sun().dir);
    const float texel = 2 * radius / shadowRes_[cascade];
    const float fx = Vector3DotProduct(focus, ax.right), fy = Vector3DotProduct(focus, ax.up);
    focus = Vector3Add(focus, Vector3Add(Vector3Scale(ax.right, std::round(fx / texel) * texel - fx),
                                         Vector3Scale(ax.up, std::round(fy / texel) * texel - fy)));
    openShadowMap(cascade, focus, radius, true);
    lightVP_[cascade] = passVP_;
    if (sweep_ && cascade != 1) keepToView(cascade);
}

bool Renderer::beginNearShadows(Vector3 focus, float radius, int content, bool empty, int every) {
    const Vector3 dir = sun().dir;
    bool keep = near_.valid && near_.content == content && Vector3Equals(near_.sun, dir);
    if (keep && !empty) {
        keep = near_.age + 1 < every && Vector3Distance(focus, near_.focus) < 8.0f;  // (the map fades out over its last 13 m)
        // the whole of the camera's view lies within the one it was drawn for: its corners do, far off, and the eye
        const Vector3 fwd = Vector3Normalize(Vector3Subtract(cam_.target, cam_.position));
        const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam_.up)), up = Vector3CrossProduct(right, fwd);
        const float v = 1000.0f * std::tan(cam_.fovy * DEG2RAD * 0.5f), h = v * w_ / h_;
        for (int i = 0; i < 5 && keep; ++i) {
            Vector3 p = cam_.position;
            if (i < 4) p = Vector3Add(Vector3Add(p, Vector3Scale(fwd, 1000.0f)), Vector3Add(Vector3Scale(right, i & 1 ? h : -h), Vector3Scale(up, i & 2 ? v : -v)));
            keep = near_.view.touches(p, {0, 0, 0});
        }
    }
    nearDrawn_ = !keep;
    if (keep) {
        ++near_.age;
        return false;
    }
    ownVP_ = camVP_, wide_ = true;
    if (every > 1) {
        // 3 m back and an eighth wider: some 3 degrees to every side
        const Vector3 back = Vector3Scale(Vector3Normalize(Vector3Subtract(cam_.target, cam_.position)), -3.0f);
        const double fov = 2 * std::atan(1.125 * std::tan(0.5 * cam_.fovy * DEG2RAD));
        camVP_ = MatrixMultiply(MatrixLookAt(Vector3Add(cam_.position, back), Vector3Add(cam_.target, back), cam_.up), MatrixPerspective(fov, (double)w_ / h_, 0.5, 15000.0));
        camPlanes_.from(camVP_);
    }
    beginShadows(focus, radius, 0);
    near_ = NearMap{true, content, 0, dir, focus, camPlanes_};
    return true;
}

// Only the part of the map that the picture can look up is drawn: the camera's frustum, down to the lowest ground, as
// the sun sees it.
void Renderer::keepToView(int cascade) {
    const Matrix inv = MatrixInvert(camVP_);
    Vector3 c[8];
    for (int i = 0; i < 8; ++i) {
        const Quaternion q = QuaternionTransform({i & 1 ? 1.0f : -1.0f, i & 2 ? 1.0f : -1.0f, i & 4 ? 1.0f : -1.0f, 1.0f}, inv);
        c[i] = {q.x / q.w, q.y / q.w, q.z / q.w};
    }
    std::vector<Vector2> p;  // the corners of that solid, on the map (-1..1)
    auto put = [&](Vector3 v) {
        const Vector3 q = Vector3Transform(v, passVP_);  // (orthographic: w is 1)
        p.push_back({q.x, q.y});
    };
    const float floorY = lowest_ - 1.0f;
    for (const Vector3& v : c)
        if (v.y >= floorY) put(v);
    for (int i = 0; i < 8; ++i)
        for (int bit : {1, 2, 4})
            if (const int j = i | bit; j != i && (c[i].y < floorY) != (c[j].y < floorY)) put(Vector3Lerp(c[i], c[j], (floorY - c[i].y) / (c[j].y - c[i].y)));
    if (p.size() < 3) return;
    // its convex outline, cut to the map
    std::sort(p.begin(), p.end(), [](Vector2 a, Vector2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    std::vector<Vector2> hull;
    for (int pass = 0; pass < 2; ++pass) {
        const size_t start = hull.size();
        for (const Vector2& v : p) {
            while (hull.size() >= start + 2) {
                const Vector2 a = hull[hull.size() - 2], b = hull.back();
                if ((double)(b.x - a.x) * (v.y - a.y) - (double)(b.y - a.y) * (v.x - a.x) > 0) break;
                hull.pop_back();
            }
            hull.push_back(v);
        }
        hull.pop_back();
        std::reverse(p.begin(), p.end());
    }
    for (int side = 0; side < 4; ++side) {
        auto in = [&](Vector2 v) { return 1.0f - (side == 0 ? v.x : side == 1 ? -v.x : side == 2 ? v.y : -v.y); };
        std::vector<Vector2> cut;
        for (size_t i = 0; i < hull.size(); ++i) {
            const Vector2 a = hull[i], b = hull[(i + 1) % hull.size()];
            const float da = in(a), db = in(b);
            if (da >= 0) cut.push_back(a);
            if ((da >= 0) != (db >= 0)) cut.push_back(Vector2Lerp(a, b, da / (da - db)));
        }
        hull = std::move(cut);
    }
    const float grow = 1.0f / sweepRadius_;  // a metre: the filter's reach
    Vector2 lo{1, 1}, hi{-1, -1};
    for (const Vector2& v : hull) lo = Vector2Min(lo, v), hi = Vector2Max(hi, v);
    if (hull.empty()) lo = hi = {0, 0};
    lo = {std::max(lo.x - grow, -1.0f), std::max(lo.y - grow, -1.0f)}, hi = {std::min(hi.x + grow, 1.0f), std::min(hi.y + grow, 1.0f)};
    const float half = 0.5f * shadowRes_[cascade];
    const int x0 = (int)std::floor((lo.x + 1) * half), y0 = (int)std::floor((lo.y + 1) * half), x1 = (int)std::ceil((hi.x + 1) * half), y1 = (int)std::ceil((hi.y + 1) * half);
    rlEnableScissorTest();
    rlScissor(x0, y0, x1 - x0, y1 - y0);
    // and casters that miss it are left out
    const Matrix fit = MatrixMultiply(MatrixTranslate(-0.5f * (lo.x + hi.x), -0.5f * (lo.y + hi.y), 0), MatrixScale(2 / (hi.x - lo.x), 2 / (hi.y - lo.y), 1));
    lightPlanes_.from(MatrixMultiply(passVP_, fit));
}

bool Renderer::beginFarShadows(Vector3 focus, float radius, int content, int* slice, int* slices) {
    const Vector3 dir = sun().dir;
    const SunAxes ax(dir);
    const float grid = 48 * 2 * radius / shadowRes_[1];  // whole texels, so that a new map samples things where the old one did
    const float fx = Vector3DotProduct(focus, ax.right), fy = Vector3DotProduct(focus, ax.up);
    auto off = [&](const FarMap& m) { return std::max(std::fabs(m.x - fx), std::fabs(m.y - fy)); };
    auto fits = [&](const FarMap& m) { return m.valid && m.content == content && Vector3Equals(m.sun, dir); };
    const bool jump = !fits(far_) || off(far_) > 5 * grid;  // a cut to another camera: all of it, now
    if (!jump && farSlice_ >= 0 && (!fits(farNext_) || off(farNext_) > 3 * grid)) farSlice_ = -1;
    if (!jump && farSlice_ < 0 && off(far_) < 0.75f * grid) return false;
    farWaited_ = !jump && nearDrawn_ && !farWaited_;  // (not in the frame that has the near map to draw, if the next one has not)
    if (farWaited_) return false;
    const int map = jump ? 1 : kCascades;
    FarMap& m = jump ? far_ : farNext_;
    if (jump || farSlice_ < 0) {
        const float sx = std::round(fx / grid) * grid, sy = std::round(fy / grid) * grid;
        focus = Vector3Add(focus, Vector3Add(Vector3Scale(ax.right, sx - fx), Vector3Scale(ax.up, sy - fy)));
        m = FarMap{true, sx, sy, dir, content, {}};
        openShadowMap(map, focus, radius, true);
        m.vp = passVP_;
        farSlice_ = jump ? -1 : 0;
    } else {
        passVP_ = m.vp;
        openShadowMap(map, focus, 0, false);
    }
    cascade_ = 1;
    *slice = jump ? 0 : farSlice_;
    *slices = jump ? 1 : kFarSlices;
    if (jump) lightVP_[1] = m.vp;
    else if (++farSlice_ == kFarSlices) farSlice_ = kFarSlices;  // (endShadows() puts it to use)
    return true;
}

bool Renderer::beginWholeShadows(const std::function<std::vector<BoundingBox>()>& casters, int content) {
    const Vector3 dir = sun().dir;
    if (far_.valid && far_.content == content && Vector3Equals(far_.sun, dir)) return false;
    // the way round, as the sun sees it, in which they fit into the smallest square
    const std::vector<BoundingBox> boxes = casters();
    const SunAxes ax(dir);
    Vector3 up = ax.up, mid{0, 0, 0};
    float w = 1e9f, h = 1e9f;
    for (int turn = 0; turn < 180; turn += 3) {
        const float c = std::cos(turn * DEG2RAD), s = std::sin(turn * DEG2RAD);
        const Vector3 a[3] = {Vector3Add(Vector3Scale(ax.right, c), Vector3Scale(ax.up, s)), Vector3Subtract(Vector3Scale(ax.up, c), Vector3Scale(ax.right, s)), dir};
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        for (const BoundingBox& b : boxes)
            for (int k = 0; k < 3; ++k) {
                const float m = 0.5f * Vector3DotProduct(Vector3Add(b.min, b.max), a[k]);
                const float r = 0.5f * (std::fabs(a[k].x) * (b.max.x - b.min.x) + std::fabs(a[k].y) * (b.max.y - b.min.y) + std::fabs(a[k].z) * (b.max.z - b.min.z));
                lo[k] = std::min(lo[k], m - r), hi[k] = std::max(hi[k], m + r);
            }
        if (std::max(hi[0] - lo[0], hi[1] - lo[1]) >= std::max(w, h)) continue;
        w = hi[0] - lo[0], h = hi[1] - lo[1], up = a[1], mid = {0, 0, 0};
        for (int k = 0; k < 3; ++k) mid = Vector3Add(mid, Vector3Scale(a[k], 0.5f * (lo[k] + hi[k])));
    }
    // (the shader leaves out the map's outermost 2%; the depth's range is that of the map that follows the view, whose bias it goes by)
    const float range = 5.5f * 750.0f, hw = 0.53f * w, hh = 0.53f * h;
    passVP_ = MatrixMultiply(MatrixLookAt(Vector3Add(mid, Vector3Scale(dir, 0.5f * range)), mid, up), MatrixOrtho(-hw, hw, -hh, hh, 0, range));
    openShadowMap(1, mid, 0, true);
    cascade_ = 1;
    far_ = FarMap{true, 0, 0, dir, content, passVP_};
    farSlice_ = -1;
    lightVP_[1] = passVP_;
    TraceLog(LOG_INFO, "GFX: far shadows, once: %.0f x %.0f m, %.2f x %.2f m a texel", w, h, 2 * hw / shadowRes_[1], 2 * hh / shadowRes_[1]);
    return true;
}

#if defined(RR_ES3)
void Renderer::sizeShadowMaps() {
    for (int c = 0; c < kCascades; ++c) {
        const int want = lab.shadowMap[c] ? lab.shadowMap[c] : plainRes_[c];
        if (!shadowTex_[c] || want == shadowRes_[c]) continue;
        const unsigned t = depthTexture24(want, want);
        rlTextureParameters(t, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
        rlTextureParameters(t, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
        rlEnableTexture(t);
        gl::texParameteri(0x0DE1, 0x884C, 0x884E), gl::texParameteri(0x0DE1, 0x884D, 0x0203);
        rlDisableTexture();
        rlFramebufferAttach(shadowFbo_[c], t, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        rlUnloadTexture(shadowTex_[c]);
        shadowTex_[c] = t, shadowRes_[c] = want;
        if (c == 0) near_.valid = false;
        if (c == 1) far_.valid = false;
    }
}
#endif

// radius 0: go on with the map that is being drawn (passVP_ is set)
void Renderer::openShadowMap(int map, Vector3 focus, float radius, bool clear) {
    rlDrawRenderBatchActive();
    if (radius > 0) {
        const Vector3 dir = sun().dir;
        const Vector3 eye = Vector3Add(focus, Vector3Scale(dir, radius * 3));
        passVP_ = MatrixMultiply(MatrixLookAt(eye, focus, {0, 1, 0}), MatrixOrtho(-radius, radius, -radius, radius, radius * 0.5, radius * 6));
        sweepRadius_ = radius;
        sweepSun_ = dir;
    }
    lightPlanes_.from(passVP_);
    prof::part = 0;
    rlEnableFramebuffer(shadowFbo_[map]);
    rlViewport(0, 0, shadowRes_[map], shadowRes_[map]);
    if (clear) rlClearScreenBuffers();
    rlEnableDepthTest();
    covers(true);
}

#if defined(RR_ES3)
Drawn drawn;
#endif
namespace {
void drawRanges(const Ranges& w) {
#if defined(RR_ES3)
    drawn.tris += w.indices / 3, drawn.calls += (long long)w.count.size();
    // (no multi draw with a base vertex: StaticMesh::build has made the indices 32 bits, with the base in them)
    for (size_t i = 0; i < w.count.size(); ++i) gl::drawElements(4, w.count[i], 0x1405 /* UNSIGNED_INT */, (const void*)(2 * (size_t)w.offset[i]));
#else
    gl::multiDrawElementsBaseVertex(4 /* TRIANGLES */, w.count.data(), 0x1403 /* UNSIGNED_SHORT */, w.offset.data(), (int)w.count.size(), w.base.data());
#endif
}
}  // namespace

void Renderer::drawShadow(const Mesh& m, Matrix model, unsigned alphaTex, float alphaCut, float uvScale) {
    prof::draw(m.triangleCount);
    Matrix mvp = MatrixMultiply(model, passVP_);
    if (alphaTex) {
        rlEnableShader(depthCut_.id);
        rlSetUniformMatrix(dlCut_.mvp, mvp);
        rlSetUniform(dlCut_.alphaCut, &alphaCut, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(dlCut_.uvScale, &uvScale, RL_SHADER_UNIFORM_FLOAT, 1);
        rlActiveTextureSlot(0);
        rlEnableTexture(alphaTex);
        rlDisableBackfaceCulling();
    } else {
        rlEnableShader(depth_s_.id);
        rlSetUniformMatrix(dl_.mvp, mvp);
    }
    rlEnableVertexArray(m.vaoId);
    if (m.indices) rlDrawVertexArrayElements(0, m.triangleCount * 3, 0);
    else rlDrawVertexArray(0, m.vertexCount);
    rlDisableVertexArray();
    if (alphaTex) {
        rlDisableTexture();
        rlEnableBackfaceCulling();
    }
}

void Renderer::drawShadow(const StaticMesh& m, const Ranges& w, Matrix model, unsigned alphaTex, float alphaCut, float uvScale) {
    if (w.empty()) return;
    prof::draw(w.indices / 3);
    const Matrix mvp = MatrixMultiply(model, passVP_);
    if (alphaTex) {
        rlEnableShader(depthCut_.id);
        rlSetUniformMatrix(dlCut_.mvp, mvp);
        rlSetUniform(dlCut_.alphaCut, &alphaCut, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(dlCut_.uvScale, &uvScale, RL_SHADER_UNIFORM_FLOAT, 1);
        rlActiveTextureSlot(0);
        rlEnableTexture(alphaTex);
        rlDisableBackfaceCulling();
    } else {
        rlEnableShader(depth_s_.id);
        rlSetUniformMatrix(dl_.mvp, mvp);
    }
    rlEnableVertexArray(m.vao);
    drawRanges(w);
    rlDisableVertexArray();
    if (alphaTex) {
        rlDisableTexture();
        rlEnableBackfaceCulling();
    }
}

void Planes::from(const Matrix& m) {
    const Vector4 r[4] = {{m.m0, m.m4, m.m8, m.m12}, {m.m1, m.m5, m.m9, m.m13}, {m.m2, m.m6, m.m10, m.m14}, {m.m3, m.m7, m.m11, m.m15}};
    for (int i = 0; i < 3; ++i) {
        p[2 * i] = {r[3].x + r[i].x, r[3].y + r[i].y, r[3].z + r[i].z, r[3].w + r[i].w};
        p[2 * i + 1] = {r[3].x - r[i].x, r[3].y - r[i].y, r[3].z - r[i].z, r[3].w - r[i].w};
    }
}

void Renderer::endShadows() {
    prof::part = 2;
    covers(false);
    rlDisableScissorTest();
    rlDisableShader();
    rlDisableFramebuffer();
    if (wide_) camVP_ = ownVP_, camPlanes_.from(camVP_), wide_ = false;
    if (cascade_ == 1 && farSlice_ == kFarSlices) {
        std::swap(shadowFbo_[1], shadowFbo_[kCascades]);
        std::swap(shadowTex_[1], shadowTex_[kCascades]);
        far_ = farNext_;
        lightVP_[1] = far_.vp;
        farSlice_ = -1;
    }
}

void Renderer::beginScene(const Camera3D& cam) {
    cam_ = cam;
    view_ = MatrixLookAt(cam.position, cam.target, cam.up);
    proj_ = MatrixPerspective(cam.fovy * DEG2RAD, (double)fullW_ / fullH_, 0.5, 15000.0);
    const Matrix vp = MatrixMultiply(view_, proj_);
    prevViewProj_ = havePrev_ ? viewProj_ : vp;  // last frame's, for the motion blur
    havePrev_ = true;
    viewProj_ = vp;
    viewPlanes_.from(vp);
    sweep_ = false;
#if defined(RR_ES3)
    useLab();
#endif
    if (lab.motion > 0) prevViewProj_ = MatrixMultiply(MatrixMultiply(view_, MatrixTranslate(0, 0, -lab.motion)), proj_);
    if (weather.on && !pbr_[1][kSolid].id) {
        loadScenePrograms(true);
        bool good = true;
        for (int k = 0; k < kProgs; ++k) lookUp(pbr_[1][k], Lw_[k]), good = good && Lw_[k].trackMap >= 0;
        if (!good) {
            TraceLog(LOG_WARNING, "weather shader failed to compile: rain and floodlights are off");
            weather.on = false;
        }
    }
    weatherOn_ = weather.on && Lw_[kSolid].trackMap >= 0;
    prof::part = 1, counts.lights = weatherOn_ ? (long long)weather.lights.size() : 0, counts.footprints = (long long)blobs.size();
    for (ProgState& st : st_) st.frame = st.haveMat = false, st.blobs = -1;
    std::fill(std::begin(bound_), std::end(bound_), 0u);
    rlEnableFramebuffer(msFbo_ ? msFbo_ : fbo_);
    rlViewport(0, 0, w_, h_);
    rlClearColor(0, 0, 0, 255);
    rlClearScreenBuffers();
    rlEnableDepthTest();
    rlEnableBackfaceCulling();
#if defined(RR_ES3)
    if (!warm_[weatherOn_]) warm_[weatherOn_] = true, warmPrograms();
#endif
}

#if defined(RR_ES3)
// A phone's driver finishes a program when it is first drawn with, for up to 0.1 s: so each is, behind the camera, in the first
// picture that may need it (which is made under the loading screen), not when the first skid mark or fence comes into view.
void Renderer::warmPrograms() {
    const double t = GetTime();
    TextureSet any;
    any.albedo = any.normal = any.orm = noiseTex_;
    const Vector3 back = Vector3Add(cam_.position, Vector3Scale(Vector3Normalize(Vector3Subtract(cam_.position, cam_.target)), 60.0f));
    const Matrix at = MatrixTranslate(back.x, back.y, back.z);
    auto once = [&](const std::function<void(Material&)>& set) {
        Material m;
        m.layer[0] = &any;
        set(m);
        draw(cube_, m, at);
    };
    once([](Material&) {});
    once([](Material& m) { m.decal = true; });
    once([](Material& m) { m.normalStrength = 0; });
    once([](Material& m) { m.normalStrength = 0, m.decal = true; });
    once([](Material& m) { m.ground = 1; });
    once([](Material& m) { m.ground = 2; });
    once([](Material& m) { m.clearcoat = 0.5f; });
    once([](Material& m) { m.alphaCut = 0.5f; });
    const float16 one = MatrixToFloatV(at);
    unsigned vbo = rlLoadVertexBuffer(one.v, sizeof one.v, false);
    Material tree;
    tree.layer[0] = &any, tree.alphaCut = 0.5f, tree.translucency = 0.85f;
    drawInstanced(cube_, tree, vbo, 1);
    rlUnloadVertexBuffer(vbo);
    TraceLog(LOG_INFO, "RRGO: scene programs%s drawn once, %.0f ms", weatherOn_ ? " for weather" : "", 1000 * (GetTime() - t));
}
#endif

// What is the same for every draw of a frame: the lights, the sky, the fog and their textures.
void Renderer::frameUniforms(const Locs& L) {
    rlSetUniformMatrix(L.lightVP, lightVP_[0]);
    rlSetUniformMatrix(L.lightVP + 1, lightVP_[1]);
    rlSetUniformMatrix(L.lightVP + 2, lightVP_[2]);
    int carSh = carCascadeLive_ ? 1 : 0;
    rlSetUniform(L.carShadow, &carSh, RL_SHADER_UNIFORM_INT, 1);
    rlSetUniform(L.viewPos, &cam_.position, RL_SHADER_UNIFORM_VEC3, 1);
    Sun s = sun();
    rlSetUniform(L.sunDir, &s.dir, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(L.sunColor, &s.irradiance, RL_SHADER_UNIFORM_VEC3, 1);
    Vector3 sh[9];
    for (int i = 0; i < 9; ++i) sh[i] = Vector3Scale(sh_[i], skyIntensity);
    rlSetUniform(L.sh, sh, RL_SHADER_UNIFORM_VEC3, 9);
    rlSetUniform(L.skyYaw, &skyYaw, RL_SHADER_UNIFORM_FLOAT, 1);
    const float fogD = fogDensity * (1.0f + 0.6f * haze);
    rlSetUniform(L.fog, &fogD, RL_SHADER_UNIFORM_FLOAT, 1);
    Vector3 fc = Vector3Scale(fogColor_, skyIntensity);
    if (over.fog) fc = over.fogColor;
    if (haze > 0) fc = Vector3Lerp(fc, {fc.x * 1.25f + 0.10f, fc.y * 1.12f + 0.07f, fc.z * 0.98f + 0.03f}, haze);  // pale and warm
    rlSetUniform(L.fogColor, &fc, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(L.specMax, &skyIntensity, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(L.shadowDeepen, &shadowDeepen, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(L.shadeColour, &shadeColour, RL_SHADER_UNIFORM_VEC3, 1);
    const unsigned shared[5] = {shadowTex_[0], shadowTex_[1], shadowTex_[2], specTex_.id, skyTex_.id};
    for (int i = 0; i < 5; ++i) {
        rlActiveTextureSlot(9 + i);
        rlEnableTexture(shared[i]);
    }
    rlActiveTextureSlot(8);
    rlEnableTexture(noiseTex_.id);
    if (weatherOn_) {
        const Weather& w = weather;
        rlActiveTextureSlot(15);
        rlEnableTexture(w.groundMap);
        const Vector4 wv = {w.wetness, w.dryLine, w.puddles, w.rain}, fill = {w.floodFill.x, w.floodFill.y, w.floodFill.z, w.floodKey};
        rlSetUniform(L.trackMapRect, &w.mapRect, RL_SHADER_UNIFORM_VEC4, 1);
        rlSetUniform(L.trackMapY, &w.mapY, RL_SHADER_UNIFORM_VEC2, 1);
        rlSetUniform(L.wet, &wv, RL_SHADER_UNIFORM_VEC4, 1);
        rlSetUniform(L.weatherTime, &w.time, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.floodFill, &fill, RL_SHADER_UNIFORM_VEC4, 1);
        rlSetUniform(L.blobTint, w.blobTint, RL_SHADER_UNIFORM_VEC3, kBlobs);
        Vector3 pos[kLights], col[kLights];
        const int n = (int)std::min(w.lights.size(), (size_t)kLights);
        for (int i = 0; i < n; ++i) pos[i] = w.lights[i].p, col[i] = w.lights[i].c;
        rlSetUniform(L.lightCount, &n, RL_SHADER_UNIFORM_INT, 1);
        if (n) {
            rlSetUniform(L.lightPos, pos, RL_SHADER_UNIFORM_VEC3, n);
            rlSetUniform(L.lightCol, col, RL_SHADER_UNIFORM_VEC3, n);
        }
    }
    rlActiveTextureSlot(0);
}

namespace {
// The surfaces' pictures as gfx::lab wants them: each is changed when it is next used, and put back the same way.
struct Worn { int level = 0, mips = -1, aniso = -1, min = 0, mag = 0; float most = 1; };
std::map<unsigned, Worn> worn;
bool labPictures() { return lab.texture || lab.level || lab.mips >= 0 || lab.aniso >= 0 || !worn.empty(); }
unsigned labPicture(unsigned id, int slot) {
    static unsigned one[3] = {};
    if (!one[0]) {
        const unsigned char c[3][4] = {{128, 128, 128, 255}, {128, 128, 255, 255}, {255, 205, 0, 255}};
        for (int i = 0; i < 3; ++i) one[i] = rlLoadTexture(c[i], 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    }
    if (lab.texture && slot < 8) return one[slot % 3];
    if (slot >= 8) return id;
    Worn& w = worn[id];
    if (w.level == lab.level && w.mips == lab.mips && w.aniso == lab.aniso) return id;
    typedef void (*GetFn)(unsigned, unsigned, int*);
    typedef void (*GetFloatFn)(unsigned, unsigned, float*);
    typedef void (*FloatFn)(unsigned, unsigned, float);
    static const auto get = (GetFn)glfwGetProcAddress("glGetTexParameteriv");
    static const auto getFloat = (GetFloatFn)glfwGetProcAddress("glGetTexParameterfv");
    static const auto setFloat = (FloatFn)glfwGetProcAddress("glTexParameterf");
    rlActiveTextureSlot(slot);
    gl::bindTexture(gl::TEXTURE_2D, id);
    if (!w.min) get(gl::TEXTURE_2D, 0x2801, &w.min), get(gl::TEXTURE_2D, 0x2800, &w.mag), getFloat(gl::TEXTURE_2D, 0x84FE, &w.most);
    int top = 1000;
    get(gl::TEXTURE_2D, 0x813D /* MAX_LEVEL */, &top);
    gl::texParameteri(gl::TEXTURE_2D, 0x813C /* BASE_LEVEL */, std::min(lab.level, top > 20 ? 4 : top));
    gl::texParameteri(gl::TEXTURE_2D, 0x2801, lab.mips < 0 ? w.min : lab.mips ? kMinFilter[std::min(lab.mips, 3)] : 0x2601);
    gl::texParameteri(gl::TEXTURE_2D, 0x2800, lab.mips < 0 ? w.mag : lab.mips == 2 ? 0x2600 : 0x2601);
    setFloat(gl::TEXTURE_2D, 0x84FE, lab.aniso < 0 ? std::max(w.most, 1.0f) : (float)lab.aniso);
    w.level = lab.level, w.mips = lab.mips, w.aniso = lab.aniso;
    return id;
}
}  // namespace

#if defined(RR_ES3)
// The programs for lab.shader: made once, then kept, so that going back and forth costs nothing.
void Renderer::useLab() {
    if (lab.shader != labNow_) {
        Programs& old = labPrograms_[labNow_];
        std::memcpy(old.pbr, pbr_, sizeof pbr_), std::memcpy(old.plain, L_, sizeof L_), std::memcpy(old.wet, Lw_, sizeof Lw_), std::memcpy(old.warm, warm_, sizeof warm_);
        labNow_ = lab.shader;
        Programs& p = labPrograms_[labNow_];
        std::memcpy(pbr_, p.pbr, sizeof pbr_), std::memcpy(L_, p.plain, sizeof L_), std::memcpy(Lw_, p.wet, sizeof Lw_), std::memcpy(warm_, p.warm, sizeof warm_);
    }
    if (!weather.on && !pbr_[0][kSolid].id) {
        loadScenePrograms(false);
        for (int k = 0; k < kProgs; ++k) lookUp(pbr_[0][k], L_[k]);
    }
}
#endif

void Renderer::bindMaterial(const Material& mat, Prog prog, Matrix model, Matrix mvp) {
    if (prog == kSolid && mat.alphaCut > 0) prog = kCut;
#if defined(RR_ES3)
    const bool even = gKinds && mat.layer[0] && mat.layer[0]->flat;
    if (prog == kSolid)
        prog = mat.ground == 1 ? kLand : mat.ground ? kRoad : mat.clearcoat > 0 ? kCar
             : (even || mat.normalStrength == 0) && !mat.layer[1] && mat.grime <= 0 && mat.weathering <= 0 && !mat.detile ? kPlain : kSolid;
    const bool noOrm = even && prog != kSolid && prog != kLand && prog != kRoad;
#endif
    rlEnableShader(pbr_[weatherOn_][prog].id);
    const Locs& L = weatherOn_ ? Lw_[prog] : L_[prog];
    ProgState& st = st_[prog];
    if (!st.frame) {
        st.frame = true;
        frameUniforms(L);
    }
    rlSetUniformMatrix(L.mvp, mvp);
    if (L.model >= 0) rlSetUniformMatrix(L.model, model);
    if (L.normalMat >= 0) rlSetUniformMatrix(L.normalMat, MatrixTranspose(MatrixInvert(model)));
    if (const int n = (int)std::min(blobs.size(), (size_t)kBlobs); n != st.blobs) {
        // (the footprints are set before the scene and cleared once the cars are drawn)
        st.blobs = n;
        rlSetUniform(L.blobCount, &n, RL_SHADER_UNIFORM_INT, 1);
        if (n) {
            Vector4 at[kBlobs];
            Vector2 tilt[kBlobs];
            for (int i = 0; i < n; ++i) at[i] = {blobs[i].x, blobs[i].z, blobs[i].yaw, blobs[i].y}, tilt[i] = blobs[i].tilt;
            rlSetUniform(L.blob, at, RL_SHADER_UNIFORM_VEC4, n);
            rlSetUniform(L.blobTilt, tilt, RL_SHADER_UNIFORM_VEC2, n);
        }
    }
    if (!st.haveMat || std::memcmp(&st.mat, &mat, sizeof mat) != 0) {
        prof::bind();
        st.haveMat = true;
        std::memcpy((void*)&st.mat, (const void*)&mat, sizeof mat);
        auto flag = [](int loc, bool on) { const int v = on ? 1 : 0; rlSetUniform(loc, &v, RL_SHADER_UNIFORM_INT, 1); };
        int layers = 0;
        while (layers < 3 && mat.layer[layers]) ++layers;
        rlSetUniform(L.layers, &layers, RL_SHADER_UNIFORM_INT, 1);
        rlSetUniform(L.layerScale, mat.scale, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(L.tint, &mat.tint, RL_SHADER_UNIFORM_VEC3, 1);
        rlSetUniform(L.layerTint, mat.layerTint, RL_SHADER_UNIFORM_VEC3, 3);
#if defined(RR_ES3)
        const float rough = mat.roughness * (noOrm ? mat.layer[0]->rough : 1), metal = mat.metalness * (noOrm ? mat.layer[0]->metal : 1);
        rlSetUniform(L.roughMul, &rough, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.metalMul, &metal, RL_SHADER_UNIFORM_FLOAT, 1);
        flag(L.ormMap, !noOrm);
#else
        rlSetUniform(L.roughMul, &mat.roughness, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.metalMul, &mat.metalness, RL_SHADER_UNIFORM_FLOAT, 1);
#endif
        rlSetUniform(L.normalStrength, &mat.normalStrength, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.clearcoat, &mat.clearcoat, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.ccRough, &mat.clearcoatRoughness, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.depthBias, &mat.depthBias, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.alphaCut, &mat.alphaCut, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.translucency, &mat.translucency, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.grime, &mat.grime, RL_SHADER_UNIFORM_FLOAT, 1);
        rlSetUniform(L.weathering, &mat.weathering, RL_SHADER_UNIFORM_FLOAT, 1);
        flag(L.decal, mat.decal);
        flag(L.vertexTint, mat.vertexTint);
        rlSetUniform(L.ground, &mat.ground, RL_SHADER_UNIFORM_INT, 1);
        if (mat.ground) {
            rlSetUniform(L.layerMean, mat.layerMean, RL_SHADER_UNIFORM_VEC3, 3);
            rlSetUniform(L.landParams, &mat.landParams, RL_SHADER_UNIFORM_VEC3, 1);
        }
        flag(L.detile, mat.detile);
        flag(L.useColorMap, mat.colorMap != 0);
        flag(L.a2c, mat.alphaCut > 0 && msFbo_);
        rlSetUniform(L.colorMapRect, &mat.colorMapRect, RL_SHADER_UNIFORM_VEC4, 1);
        rlSetUniform(L.colorMapRange, &mat.colorMapRange, RL_SHADER_UNIFORM_VEC2, 1);
        if (weatherOn_) {
            rlSetUniform(L.glow, &mat.glow, RL_SHADER_UNIFORM_FLOAT, 1);
            rlSetUniform(L.glowRect, mat.glowRect, RL_SHADER_UNIFORM_VEC4, 3);
            rlSetUniform(L.glowGain, &mat.glowGain, RL_SHADER_UNIFORM_VEC3, 1);
        }
    }
    if (mat.decal) {
        rlEnableColorBlend();
        rlSetBlendMode(RL_BLEND_ALPHA);
        rlDisableDepthMask();
    }
    if (!mat.decal && mat.alphaCut <= 0) covers(true);
    if (mat.alphaCut > 0 && msFbo_) gl::enable(gl::SAMPLE_ALPHA_TO_COVERAGE);

    auto bind = [&](int slot, unsigned id) {
        if (labPictures()) id = labPicture(id, slot);
        if (slot && bound_[slot] == id) return;
        bound_[slot] = id;
        rlActiveTextureSlot(slot);
        rlEnableTexture(id);
    };
    if (mat.colorMap) bind(14, mat.colorMap);
    for (int l = 2; l >= 0; --l) {
        if (!mat.layer[l]) continue;
#if defined(RR_ES3)
        if (!noOrm)  // (else neither is read)
#endif
        {
            if (l < 2) bind(l * 3 + 2, mat.layer[l]->orm.id);  // (slot 8 is the noise)
            bind(l * 3 + 1, mat.layer[l]->normal.id);
        }
        bind(l * 3 + 0, mat.layer[l]->albedo.id);  // (slot 0 last, left active)
    }
    rlActiveTextureSlot(0);
    if (mat.doubleSided) rlDisableBackfaceCulling();
}

void Renderer::unbindMaterial(const Material& mat) {
    if (mat.doubleSided) rlEnableBackfaceCulling();
    if (mat.alphaCut > 0 && msFbo_) gl::disable(gl::SAMPLE_ALPHA_TO_COVERAGE);
    if (mat.decal) rlEnableDepthMask();
    if (!mat.decal && mat.alphaCut <= 0) covers(false);  // (blending is on in between, as raylib's 2D drawing expects)
    rlDisableTexture();                  // slot 0, which raylib and the texture loaders use
    rlDisableShader();
}

void Renderer::draw(const Mesh& m, const Material& mat, Matrix model) {
    prof::draw(m.triangleCount);
    bindMaterial(mat, kSolid, model, MatrixMultiply(model, viewProj_));
    rlEnableVertexArray(m.vaoId);
    if (m.indices) rlDrawVertexArrayElements(0, m.triangleCount * 3, 0);
    else rlDrawVertexArray(0, m.vertexCount);
    rlDisableVertexArray();
    unbindMaterial(mat);
}

void Renderer::draw(const StaticMesh& m, const Ranges& w, const Material& mat) {
    if (w.empty()) return;
    prof::draw(w.indices / 3);
    bindMaterial(mat, kSolid, MatrixIdentity(), viewProj_);
    rlEnableVertexArray(m.vao);
    drawRanges(w);
    rlDisableVertexArray();
    unbindMaterial(mat);
}

namespace {
// Points the instance attribute (a mat4 in locations 10-13; phones: a SmallInstance in 10-12) at a vertex buffer.
void bindInstances(unsigned vbo) {
    rlEnableVertexBuffer(vbo);
#if defined(RR_ES3)
    rlSetVertexAttribute(10, 3, RL_FLOAT, false, sizeof(SmallInstance), 0);
    rlSetVertexAttribute(11, 4, 0x1402 /* SHORT */, false, sizeof(SmallInstance), 12);
    rlSetVertexAttribute(12, 4, RL_UNSIGNED_BYTE, true, sizeof(SmallInstance), 20);
    for (int i = 10; i < 13; ++i) rlEnableVertexAttribute(i), rlSetVertexAttributeDivisor(i, 1);
#else
    for (int i = 0; i < 4; ++i) {
        rlEnableVertexAttribute(10 + i);
        rlSetVertexAttribute(10 + i, 4, RL_FLOAT, false, 64, i * 16);
        rlSetVertexAttributeDivisor(10 + i, 1);
    }
#endif
}
void unbindInstances() {
    for (int i = 0; i < 4; ++i) rlDisableVertexAttribute(10 + i);
    rlDisableVertexBuffer();
}
}  // namespace

void Renderer::drawInstanced(const Mesh& m, const Material& mat, unsigned instances, int count, Vector2 morph) {
    if (count <= 0) return;
#if defined(RR_ES3)
    drawn.instanced += (long long)m.triangleCount * count;
#endif
    prof::draw((long long)m.triangleCount * count);
    bindMaterial(mat, kInstanced, MatrixIdentity(), viewProj_);
#if defined(RR_ES3)
    rlSetUniform(uloc(pbr_[weatherOn_][kInstanced], "lodMorph"), &morph, RL_SHADER_UNIFORM_VEC2, 1);
    // The multisampling alone thins the leaves' edges out. Blended as well, they let through what was drawn before them, the
    // pale haze over the far land, and nothing that comes later gets between: nearest first, bushes had white outlines.
    rlDisableColorBlend();
#else
    (void)morph;
#endif
    rlEnableVertexArray(m.vaoId);
    bindInstances(instances);
    rlDrawVertexArrayElementsInstanced(0, m.triangleCount * 3, 0, count);
    unbindInstances();
    rlDisableVertexArray();
#if defined(RR_ES3)
    rlEnableColorBlend();
#endif
    unbindMaterial(mat);
}

void Renderer::drawShadowInstanced(const Mesh& m, unsigned instances, int count, unsigned alphaTex, float alphaCut, Vector3 away) {
    if (count <= 0) return;
    prof::draw((long long)m.triangleCount * count);
    rlEnableShader(depthInst_.id);
    rlSetUniformMatrix(dlInst_.mvp, passVP_);
#if defined(RR_ES3)
    rlSetUniform(uloc(depthInst_, "away"), &away, RL_SHADER_UNIFORM_VEC3, 1);
#else
    (void)away;
#endif
    rlSetUniform(dlInst_.alphaCut, &alphaCut, RL_SHADER_UNIFORM_FLOAT, 1);
    float one = 1.0f;
    rlSetUniform(dlInst_.uvScale, &one, RL_SHADER_UNIFORM_FLOAT, 1);
    rlActiveTextureSlot(0);
    rlEnableTexture(alphaTex);
    rlDisableBackfaceCulling();
    rlEnableVertexArray(m.vaoId);
    bindInstances(instances);
    rlDrawVertexArrayElementsInstanced(0, m.triangleCount * 3, 0, count);
    unbindInstances();
    rlDisableVertexArray();
    rlDisableTexture();
    rlEnableBackfaceCulling();
    rlDisableShader();
}

void Renderer::drawSky() {
    rlEnableShader(sky_.id);
    Matrix rot = view_;
    rot.m12 = rot.m13 = rot.m14 = 0;
    Matrix mvp = MatrixMultiply(rot, proj_);
    rlSetUniformMatrix(uloc(sky_, "mvp"), mvp);
    rlSetUniform(uloc(sky_, "skyYaw"), &skyYaw, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(uloc(sky_, "skyScale"), &skyIntensity, RL_SHADER_UNIFORM_FLOAT, 1);
    Sun s = sun();
    if (over.sun ? !over.disc : !hasSun_) s.irradiance = {0, 0, 0};
    rlSetUniform(uloc(sky_, "mist"), &over.mist, RL_SHADER_UNIFORM_FLOAT, 1);
    const Vector3 mistCol = over.fog ? over.fogColor : Vector3Scale(fogColor_, skyIntensity);
    rlSetUniform(uloc(sky_, "mistColor"), &mistCol, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(uloc(sky_, "sunDir"), &s.dir, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(uloc(sky_, "sunColor"), &s.irradiance, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(uloc(sky_, "halo"), &haze, RL_SHADER_UNIFORM_FLOAT, 1);
    int slot = 0;
    rlActiveTextureSlot(0);
    rlEnableTexture(skyTex_.id);
    rlSetUniform(uloc(sky_, "skyTex"), &slot, RL_SHADER_UNIFORM_INT, 1);
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    covers(true);
    rlEnableVertexArray(cube_.vaoId);
    if (cube_.indices) rlDrawVertexArrayElements(0, cube_.triangleCount * 3, 0);
    else rlDrawVertexArray(0, cube_.vertexCount);
    rlDisableVertexArray();
    covers(false);
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    rlDisableTexture();
    rlDisableShader();
}

void Renderer::endScene() {
    prof::part = 2;
    carCascadeLive_ = false;  // drawn again for the next frame, or not used
    if (msFbo_ && !tileMs_) {
        gl::bindFramebuffer(gl::READ_FRAMEBUFFER, msFbo_);
        gl::bindFramebuffer(gl::DRAW_FRAMEBUFFER, fbo_);
        gl::blitFramebuffer(0, 0, w_, h_, 0, 0, w_, h_, gl::COLOR_BUFFER_BIT | gl::DEPTH_BUFFER_BIT, gl::NEAREST);
#if defined(RR_ES3)
        const unsigned done[2] = {gl::COLOR_ATTACHMENT0, gl::DEPTH_ATTACHMENT};
        if (!gl::clearInstead) gl::invalidateFramebuffer(gl::READ_FRAMEBUFFER, 2, done);
#endif
    }
    rlDisableFramebuffer();
}

// All of the target that is open will be drawn over: a tile renderer need not fetch what was in it.
static void forget() {
#if defined(RR_ES3)
    if (gl::clearInstead) {
        rlClearScreenBuffers();
        return;
    }
    const unsigned old = gl::COLOR_ATTACHMENT0;
    gl::invalidateFramebuffer(gl::FRAMEBUFFER, 1, &old);
#endif
}

// The window before the picture goes over all of it. The scene leaves the depth test on, and the window's own depth is anything
// at all at the start of a frame: on an S23 Ultra it hid the whole picture (RR_DIRTY_WINDOW in mobile/src/main.cpp shows it).
static void wipeWindow() {
#if defined(RR_ES3)
    rlDisableDepthTest();
    rlClearScreenBuffers();
#endif
}

void Renderer::setPart(Shader& s, const char* sampler, unsigned tex) {
#if defined(RR_ES3)
    float k[4] = {0, 0, 0, 0};
    auto part = [&](int w, int h, int fw, int fh) {
        if (w >= fw && h >= fh) return;
        k[0] = 1.0f - (float)w / fw, k[1] = 1.0f - (float)h / fh, k[2] = 1.0f - (w - 0.5f) / fw, k[3] = 1.0f - (h - 0.5f) / fh;
    };
    if (tex == color_ || tex == depth_) part(w_, h_, fullW_, fullH_);
    for (const Target* t : {&ppA_, &ppB_, &softT_, &ldr_})
        if (t->tex == tex) part(t->w, t->h, t->fullW, t->fullH);
    for (int i = 0; i < bloomLevels_; ++i)
        for (const Target* t : {&bloomDown_[i], &bloomUp_[i]})
            if (t->tex == tex) part(t->w, t->h, t->fullW, t->fullH);
    static std::map<std::string, std::string> names;  // (uloc() goes by the address)
    std::string& name = names[sampler];
    if (name.empty()) name = std::string(sampler) + "Part";
    SetShaderValue(s, uloc(s, name.c_str()), k, SHADER_UNIFORM_VEC4);
#else
    (void)s, (void)sampler, (void)tex;
#endif
}

// One full-screen pass: `src` through `shader` into `dst`. (Render targets are stored bottom-up, hence
// the flipped source rectangle; every target here has the orientation of the scene's.)
void Renderer::runPass(Target& dst, Shader& shader, unsigned srcTex, const std::vector<std::pair<const char*, unsigned>>& samplers, unsigned over) {
    RenderTexture2D rt{};
    rt.id = dst.fbo;
    rt.texture = Texture2D{dst.tex, dst.w, dst.h, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
    const Texture2D src{srcTex, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
    prof::pass(&shader == &mblur_ ? "motion blur" : &shader == &bloomDownS_ || &shader == &bloomUpS_ ? "bloom" : &shader == &ssao_ || &shader == &aoApply_ ? "occlusion" : &shader == &dof_ ? "haze blur" : "spray onto picture");
    BeginTextureMode(rt);
    forget();
    BeginShaderMode(shader);
    setPart(shader, "texture0", srcTex);
    for (const auto& sm : samplers) setPart(shader, sm.first, sm.second);
    // (after the shader is begun: switching shaders or targets flushes the batch, which forgets samplers)
    for (const auto& sm : samplers)
        SetShaderValueTexture(shader, uloc(shader, sm.first), Texture2D{sm.second, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16});
    DrawTexturePro(src, {0, 0, 1, -1}, {0, 0, (float)dst.w, (float)dst.h}, {0, 0}, 0, WHITE);
    covers(true);
    EndShaderMode();  // (which draws it)
    covers(false);
    if (over) {
        rlSetBlendMode(RL_BLEND_ALPHA_PREMULTIPLY);
        // (the part of the spray's target that is in use)
        const float u = softT_.fullW ? (float)softT_.w / softT_.fullW : 1.0f, v = softT_.fullH ? (float)softT_.h / softT_.fullH : 1.0f;
        DrawTexturePro(Texture2D{over, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16}, {0, 0, u, -v}, {0, 0, (float)dst.w, (float)dst.h}, {0, 0}, 0, WHITE);
        rlSetBlendMode(RL_BLEND_ALPHA);  // (which draws it)
    }
    EndTextureMode();
}

void Renderer::present(int x, int y, int width, int height) {
    const PostParams& P = post;
    unsigned cur = color_;
    bool flip = false;
    auto nextTarget = [&]() -> Target& { Target& t = flip ? ppB_ : ppA_; flip = !flip; return t; };
    auto set1 = [](Shader& sh, const char* n, float v) { SetShaderValue(sh, uloc(sh, n), &v, SHADER_UNIFORM_FLOAT); };
    auto set2 = [](Shader& sh, const char* n, float a, float b) { float v[2] = {a, b}; SetShaderValue(sh, uloc(sh, n), v, SHADER_UNIFORM_VEC2); };
    auto seti = [](Shader& sh, const char* n, int v) { SetShaderValue(sh, uloc(sh, n), &v, SHADER_UNIFORM_INT); };
    auto depthTexture = [&](Shader& sh) {
        set1(sh, "zNear", 0.5f);
        set1(sh, "zFar", 15000.0f);
    };
    const float pxScale = h_ / 1080.0f;

    if (P.ao > 0 && bloomLevels_ >= 1) {
        // half-size occlusion into the first bloom level (which the bloom overwrites later), then applied
        depthTexture(ssao_);
        set2(ssao_, "size", (float)w_, (float)h_);
        set2(ssao_, "tanFov", 1.0f / proj_.m0, 1.0f / proj_.m5);
        set1(ssao_, "radius", P.aoRadius);
        runPass(bloomDown_[0], ssao_, cur, {{"depthTex", depth_}});
        Target& dst = nextTarget();
        depthTexture(aoApply_);
        set2(aoApply_, "aoTexel", 1.0f / bloomDown_[0].w, 1.0f / bloomDown_[0].h);
        set1(aoApply_, "strength", P.ao);
        runPass(dst, aoApply_, cur, {{"depthTex", depth_}, {"aoTex", bloomDown_[0].tex}});
        cur = dst.tex;
    }
    const float lensCoc = P.focusDist > 0 ? P.maxCoc : 0.0f;
    const float maxCoc = std::max(lensCoc, P.hazeCoc);
    const bool lens = maxCoc * pxScale >= 0.5f;
    if (P.shutter > 0 && !P.cut && havePrev_) {
        Target& dst = nextTarget();
        depthTexture(mblur_);
        SetShaderValueMatrix(mblur_, uloc(mblur_, "invVP"), MatrixInvert(viewProj_));
        SetShaderValueMatrix(mblur_, uloc(mblur_, "prevVP"), prevViewProj_);
        set1(mblur_, "shutter", P.shutter);
        set1(mblur_, "maxBlur", P.maxBlur);
        set2(mblur_, "size", (float)w_, (float)h_);
        seti(mblur_, "movers", P.movers);
        if (P.movers > 0) {
            SetShaderValueV(mblur_, uloc(mblur_, "mover"), P.mover, SHADER_UNIFORM_VEC4, P.movers);
            SetShaderValueV(mblur_, uloc(mblur_, "moverBlur"), P.moverBlur, SHADER_UNIFORM_VEC4, P.movers);
        }
        set1(mblur_, "keepDepth", P.keepDepth);
#if defined(RR_ES3)
        // (the spray, see below, goes on in the same pass if this is the last blur: a pass of its own costs a phone more)
        const bool last = softLive_ && !lens;
        runPass(dst, mblur_, cur, {{"depthTex", depth_}}, last ? softT_.tex : 0);
        if (last) softLive_ = false;
#else
        runPass(dst, mblur_, cur, {{"depthTex", depth_}});
#endif
        cur = dst.tex;
    }
    if (lens) {
        Target& dst = nextTarget();
        depthTexture(dof_);
        set2(dof_, "texel", 1.0f / w_, 1.0f / h_);
        set1(dof_, "pxScale", pxScale);
        set1(dof_, "focus", P.focusDist);
        set1(dof_, "focusTol", P.focusTol);
        set1(dof_, "lensK", P.lensK);
        set1(dof_, "maxCoc", maxCoc);
        set1(dof_, "hazeCoc", P.hazeCoc);
        set1(dof_, "hazeStart", P.hazeStart);
        set1(dof_, "hazeEnd", P.hazeEnd);
        seti(dof_, "taps", std::clamp(P.taps, 4, 48));
        runPass(dst, dof_, cur, {{"depthTex", depth_}});
        cur = dst.tex;
    }
    if (softLive_) {
        // the spray goes on after the blurs: they go by the depth buffer, which does not know it, and would smear it with
        // whatever stands far behind it
        softLive_ = false;
        Target& dst = nextTarget();
        runPass(dst, softMix_, cur, {{"softTex", softT_.tex}});
        cur = dst.tex;
    }
    unsigned bloomTex = cur;
    float bloomAmt = 0;
    if (P.bloom > 0 && bloomLevels_ >= 2) {
        const unsigned src0 = cur;
        const int srcW0 = w_, srcH0 = h_;
        for (int i = 0; i < bloomLevels_; ++i) {
            const unsigned src = i == 0 ? src0 : bloomDown_[i - 1].tex;
            const int sw = i == 0 ? srcW0 : bloomDown_[i - 1].w, sh = i == 0 ? srcH0 : bloomDown_[i - 1].h;
            set2(bloomDownS_, "texel", 1.0f / sw, 1.0f / sh);
            seti(bloomDownS_, "first", i == 0 ? 1 : 0);
            set1(bloomDownS_, "exposure", exposure);
            set1(bloomDownS_, "threshold", P.bloomThreshold);
            set1(bloomDownS_, "cap", P.glare > 0 ? 2.2f : 30.0f);
            runPass(bloomDown_[i], bloomDownS_, src);
        }
#if defined(RR_ES3)
        // (the smallest level has nothing below it: it is taken as it is)
        for (int i = bloomLevels_ - 2; i >= 0; --i) {
            const Target& below = i == bloomLevels_ - 2 ? bloomDown_[i + 1] : bloomUp_[i + 1];
            set2(bloomUpS_, "texel", 1.0f / below.w, 1.0f / below.h);
            set1(bloomUpS_, "weight", 1.0f);
            runPass(bloomUp_[i], bloomUpS_, below.tex, {{"highTex", bloomDown_[i].tex}});
        }
#else
        for (int i = bloomLevels_ - 1; i >= 0; --i) {
            if (i == bloomLevels_ - 1) {  // the smallest level has nothing below it
                set2(bloomUpS_, "texel", 1.0f / bloomDown_[i].w, 1.0f / bloomDown_[i].h);
                set1(bloomUpS_, "weight", 0.0f);
                runPass(bloomUp_[i], bloomUpS_, bloomDown_[i].tex, {{"highTex", bloomDown_[i].tex}});
            } else {
                set2(bloomUpS_, "texel", 1.0f / bloomUp_[i + 1].w, 1.0f / bloomUp_[i + 1].h);
                set1(bloomUpS_, "weight", 1.0f);
                runPass(bloomUp_[i], bloomUpS_, bloomUp_[i + 1].tex, {{"highTex", bloomDown_[i].tex}});
            }
        }
#endif
        bloomTex = bloomUp_[0].tex;
        bloomAmt = P.bloom;
    }

    Shader& tm = tonemap_;
    Texture2D t{cur, w_, h_, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
    SetShaderValue(tm, uloc(tm, "exposure"), &exposure, SHADER_UNIFORM_FLOAT);
    SetShaderValue(tm, uloc(tm, "bloomAmt"), &bloomAmt, SHADER_UNIFORM_FLOAT);
    SetShaderValue(tm, uloc(tm, "grade"), &P.grade, SHADER_UNIFORM_FLOAT);
    SetShaderValue(tm, uloc(tm, "vignette"), &P.vignette, SHADER_UNIFORM_FLOAT);
    SetShaderValue(tm, uloc(tm, "neutral"), &P.neutral, SHADER_UNIFORM_FLOAT);
    SetShaderValue(tm, uloc(tm, "tv"), &P.tv, SHADER_UNIFORM_FLOAT);
    SetShaderValue(tm, uloc(tm, "saturation"), &P.saturation, SHADER_UNIFORM_FLOAT);
    SetShaderValue(tm, uloc(tm, "contrast"), &P.contrast, SHADER_UNIFORM_FLOAT);
    if (P.glare > 0) {
        const Sun sn = sun();
        const Vector3 fwd = Vector3Normalize(Vector3Subtract(cam_.target, cam_.position));
        const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam_.up));
        const Vector3 up = Vector3CrossProduct(right, fwd);
        const Vector3 rt = Vector3Scale(right, 1.0f / proj_.m0), ut = Vector3Scale(up, 1.0f / proj_.m5);
        const float mx = std::max(sn.irradiance.x, std::max(sn.irradiance.y, sn.irradiance.z));
        Vector3 tint = {sn.irradiance.x / mx, sn.irradiance.y / mx, sn.irradiance.z / mx};
        tint = Vector3Multiply(tint, {1.0f, 0.92f, 0.78f});
        Vector3 su = {0, 0, 0};
        const float front = Vector3DotProduct(fwd, sn.dir);
        if (front > 0.05f) {
            const float ax = Vector3DotProduct(sn.dir, right) / (front * (1.0f / proj_.m0));
            const float ay = Vector3DotProduct(sn.dir, up) / (front * (1.0f / proj_.m5));
            su = {ax * 0.5f + 0.5f, ay * 0.5f + 0.5f, 1.0f};
        }
        const Shader& T = tm;
        SetShaderValue(T, uloc(T, "glare"), &P.glare, SHADER_UNIFORM_FLOAT);
        SetShaderValue(T, uloc(T, "camFwd"), &fwd, SHADER_UNIFORM_VEC3);
        SetShaderValue(T, uloc(T, "camRightT"), &rt, SHADER_UNIFORM_VEC3);
        SetShaderValue(T, uloc(T, "camUpT"), &ut, SHADER_UNIFORM_VEC3);
        SetShaderValue(T, uloc(T, "sunDirW"), &sn.dir, SHADER_UNIFORM_VEC3);
        SetShaderValue(T, uloc(T, "sunTint"), &tint, SHADER_UNIFORM_VEC3);
        SetShaderValue(T, uloc(T, "sunUV"), &su, SHADER_UNIFORM_VEC3);
        const float asp = (float)w_ / h_;
        SetShaderValue(T, uloc(T, "aspect"), &asp, SHADER_UNIFORM_FLOAT);
    } else {
        const float zero = 0;
        SetShaderValue(tm, uloc(tm, "glare"), &zero, SHADER_UNIFORM_FLOAT);
    }
    prof::pass("tone and colour");
    // (television looks at the finished picture: that goes to a target of its own first)
    Target* tv = P.camera > 0 ? &nextTarget() : nullptr;
    // (and so does the upscaling; the tone mapping is then paid for by the small picture's pixels)
    const bool up = !tv && P.upscale > 0 && w_ < width;
    Shader* smooth = !tv && P.edges > 0 && edge_[P.edges > 1].id != rlGetShaderIdDefault() ? &edge_[P.edges > 1] : nullptr;
    if (up || smooth) {
        if (!ldr_.fbo) makeTarget(ldr_, fullW_, fullH_), fitParts();
        tv = &ldr_;
    }
    if (tv) {
        BeginTextureMode(RenderTexture2D{tv->fbo, Texture2D{tv->tex, tv->w, tv->h, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16}, {}});
        forget();
    }
    setPart(tm, "texture0", cur), setPart(tm, "bloomTex", bloomTex), setPart(tm, "depthTex", depth_);
    BeginShaderMode(tm);
    if (P.glare > 0) SetShaderValueTexture(tm, uloc(tm, "depthTex"), Texture2D{depth_, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16});
    SetShaderValueTexture(tm, uloc(tm, "bloomTex"), Texture2D{bloomTex, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16});
    // render targets are stored bottom-up
    if (!tv) {
        wipeWindow();
        DrawTexturePro(t, {0, 0, (float)w_, (float)-h_}, {(float)x, (float)y, (float)width, (float)height}, {0, 0}, 0, WHITE);
        covers(true);
        EndShaderMode();
        covers(false);
        return;
    }
    DrawTexturePro(t, {0, 0, (float)w_, (float)-h_}, {0, 0, (float)w_, (float)h_}, {0, 0}, 0, WHITE);
    covers(true);
    EndShaderMode();
    covers(false);
    EndTextureMode();
    unsigned done = ldr_.tex;
    if (smooth) {
        prof::pass("edge smoothing");
        if (up) {
            if (!ldr2_.fbo) makeTarget(ldr2_, fullW_, fullH_), fitParts();
            BeginTextureMode(RenderTexture2D{ldr2_.fbo, Texture2D{ldr2_.tex, ldr2_.w, ldr2_.h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8}, {}});
            forget();
        } else wipeWindow();
        set2(*smooth, "texel", 1.0f / w_, 1.0f / h_);
        set2(*smooth, "edge", 1.0f - 0.5f / w_, 1.0f - 0.5f / h_);
        setPart(*smooth, "texture0", ldr_.tex);
        BeginShaderMode(*smooth);
        DrawTexturePro(Texture2D{ldr_.tex, w_, h_, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8}, {0, 0, (float)w_, (float)-h_},
                       up ? Rectangle{0, 0, (float)w_, (float)h_} : Rectangle{(float)x, (float)y, (float)width, (float)height}, {0, 0}, 0, WHITE);
        covers(true);
        EndShaderMode();
        covers(false);
        if (!up) return;
        EndTextureMode();
        done = ldr2_.tex;
    }
    if (up) {
        prof::pass("enlarging, display");
        set2(upscale_, "texel", 1.0f / w_, 1.0f / h_);
        set1(upscale_, "sharp", P.upscale);
        setPart(upscale_, "texture0", done);
        wipeWindow();
        BeginShaderMode(upscale_);
        DrawTexturePro(Texture2D{done, w_, h_, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8}, {0, 0, (float)w_, (float)-h_}, {(float)x, (float)y, (float)width, (float)height}, {0, 0}, 0, WHITE);
        covers(true);
        EndShaderMode();
        covers(false);
        return;
    }
    const float line = 1.0f / std::min(640.0f, (float)h_);
    set2(tvCam_, "texel", line * h_ / w_, line);
    set1(tvCam_, "amount", P.camera);
    set1(tvCam_, "seed", (float)(tvFrame_++ % 61));
    setPart(tvCam_, "texture0", tv->tex);
    BeginShaderMode(tvCam_);
    DrawTexturePro(Texture2D{tv->tex, w_, h_, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16}, {0, 0, (float)w_, (float)-h_},
                   {(float)x, (float)y, (float)width, (float)height}, {0, 0}, 0, WHITE);
    covers(true);
    EndShaderMode();
    covers(false);
}

// The drops are not kept: each has its place in a box of air that repeats for ever, and falls through it. Three boxes, near
// to far, each about as wide as the view at its distance, so that a long lens and a wide one see as much rain.
void Renderer::drawRain(float amount, Vector3 light, Vector3 velocity, float seconds, Vector3 eyeVelocity) {
    if (amount <= 0) return;
    if (rain_.id == rlGetShaderIdDefault()) return;
    const Vector3 fwd = Vector3Normalize(Vector3Subtract(cam_.target, cam_.position));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam_.up)), up = Vector3CrossProduct(right, fwd);
    const float tanV = 1.0f / proj_.m5, tanH = 1.0f / proj_.m0;
    const Matrix savedProj = rlGetMatrixProjection(), savedView = rlGetMatrixModelview();
    beginSoft();
    const float texel[2] = {1.0f / softT_.w, 1.0f / softT_.h}, zn = 0.5f, zf = 15000.0f;
    SetShaderValue(rain_, uloc(rain_, "texelSize"), texel, SHADER_UNIFORM_VEC2);
    setPart(rain_, "depthTex", depth_);
    SetShaderValue(rain_, uloc(rain_, "zNear"), &zn, SHADER_UNIFORM_FLOAT);
    SetShaderValue(rain_, uloc(rain_, "zFar"), &zf, SHADER_UNIFORM_FLOAT);
    BeginShaderMode(rain_);
    rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
    rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE);
    const int depthLoc = uloc(rain_, "depthTex");
    const Texture2D depth{depth_, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
    // what one 1/50 s exposure of a drop looks like from a moving camera
    const Vector3 trail = Vector3Scale(Vector3Subtract(velocity, eyeVelocity), 1.0f / 50.0f);
    auto b8 = [](float v) { return (unsigned char)(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); };
    const float thin = std::min(1.0f, std::pow(0.35f / std::max(Vector3Length(trail), 0.01f), 0.45f));  // (the same water over a longer streak)
    // (through a long lens the nearest rain is out of focus altogether and the picture's own begins further off)
    const float reach = std::clamp(0.30f / tanH, 0.7f, 12.0f);
    static constexpr float kNear[3] = {2.0f, 5.0f, 13.0f}, kFar[3] = {6.0f, 15.0f, 42.0f};
    for (int layer = 0; layer < 3; ++layer) {
        const float z0 = kNear[layer] * reach, z1 = kFar[layer] * reach, want = 2.3f * z1 * tanH;
        const float side = std::max(std::exp2(std::ceil(std::log2(want) * 2) * 0.5f), 1.5f);  // (in steps, or zooming would stir the rain)
        const int boxes = std::clamp((int)std::ceil((z1 - z0) / side), 1, 24);  // one behind the other along the view
        const int count = (int)((layer == 0 ? 400 : layer == 1 ? 900 : 1400) * (0.35f + 0.65f * amount));
        SetShaderValueTexture(rain_, depthLoc, depth);
        rlSetTexture(rlGetTextureIdDefault());
        rlBegin(RL_QUADS);
        unsigned seed = 7919u * (layer + 1);
        auto rnd = [&]() { seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5; return (seed >> 8) * (1.0f / 16777216.0f); };
        for (int i = 0; i < count; ++i) {
            const float speed = 0.85f + 0.3f * rnd();
            const Vector3 mid = Vector3Add(cam_.position, Vector3Scale(fwd, z0 + (z1 - z0) * (i % boxes + 0.5f) / boxes));
            auto wrap = [&](float home, float v, float centre) {
                const float x = home * side + (float)std::fmod((double)v * speed * seconds, (double)side) - centre;
                return centre + x - side * std::floor(x / side + 0.5f);
            };
            const float hx = rnd(), hy = rnd(), hz = rnd(), big = rnd();
            const Vector3 p = {wrap(hx, velocity.x, mid.x), wrap(hy, velocity.y, mid.y), wrap(hz, velocity.z, mid.z)};
            const Vector3 d = Vector3Subtract(p, cam_.position);
            const float z = Vector3DotProduct(d, fwd);
            if (z < z0 || z > z1 || std::fabs(Vector3DotProduct(d, right)) > z * tanH * 1.15f || std::fabs(Vector3DotProduct(d, up)) > z * tanV * 1.15f) continue;
            const Vector3 half = Vector3Scale(trail, 0.5f);
            Vector3 across = Vector3CrossProduct(half, d);
            const float l = Vector3Length(across);
            if (l < 1e-6f) continue;
            // a drop 2 to 4 mm wide, never drawn thinner than a pixel and a bit, but then fainter
            const float mm = 0.0011f + 0.0010f * big * big, px = z * tanV / softT_.h * 1.3f, w = std::max(mm, px);
            const float edge = std::min(1.0f, (z - z0) / (0.25f * z0)) * std::min(1.0f, (z1 - z) / (0.2f * z1));
            const float a = (0.36f + 0.44f * big) * std::pow(mm / w, 0.45f) * edge * (0.55f + 0.45f * amount) * thin;
            across = Vector3Scale(across, w / l);
            rlColor4ub(b8(light.x * 0.5f), b8(light.y * 0.5f), b8(light.z * 0.5f), b8(a));
            const Vector3 c[4] = {Vector3Subtract(Vector3Subtract(p, half), across), Vector3Add(Vector3Subtract(p, half), across),
                                  Vector3Add(Vector3Add(p, half), across), Vector3Subtract(Vector3Add(p, half), across)};
            static constexpr float uv[4][2] = {{-1, -1}, {-1, 1}, {1, 1}, {1, -1}};
            for (int v = 0; v < 4; ++v) rlTexCoord2f(uv[v][0], uv[v][1]), rlVertex3f(c[v].x, c[v].y, c[v].z);
        }
        rlEnd();
        rlDrawRenderBatchActive();
    }
    endSoft(savedProj, savedView);
}

Vector3 Renderer::ambientColor() const { return Vector3Scale(fogColor_, skyIntensity); }

void Renderer::openImmediate() {
    rlDrawRenderBatchActive();
    wasProj_ = rlGetMatrixProjection(), wasView_ = rlGetMatrixModelview();
    rlSetMatrixProjection(proj_);
    rlSetMatrixModelview(view_);
    rlActiveTextureSlot(0);
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
}
void Renderer::closeImmediate() {
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    rlSetMatrixProjection(wasProj_);
    rlSetMatrixModelview(wasView_);
}

void Renderer::drawPuffs(const std::vector<Puff>& puffs) {
    if (puffs.empty() || !puffTex_.id) return;
    std::vector<int> order(puffs.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
    auto dist2 = [&](const Puff& p) { return Vector3DistanceSqr(p.p, cam_.position); };
    std::sort(order.begin(), order.end(), [&](int a, int b) { return dist2(puffs[a]) > dist2(puffs[b]); });
    const Vector3 fwd = Vector3Normalize(Vector3Subtract(cam_.target, cam_.position));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam_.up));
    const Vector3 up = Vector3CrossProduct(right, fwd);

    rlDrawRenderBatchActive();
    const Matrix savedProj = rlGetMatrixProjection(), savedView = rlGetMatrixModelview();
    rlSetMatrixProjection(proj_);
    rlSetMatrixModelview(view_);
    const Vector3 tint = Vector3Scale(ambientColor(), 1.5f);
    SetShaderValue(puff_, uloc(puff_, "tint"), &tint, SHADER_UNIFORM_VEC3);
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    BeginShaderMode(puff_);
    rlSetTexture(puffTex_.id);
    rlBegin(RL_QUADS);
    int n = 0;
    for (int idx : order) {
        const Puff& p = puffs[idx];
        if (p.alpha <= 0.002f) continue;
        if (++n % 800 == 0) { rlEnd(); rlDrawRenderBatchActive(); rlBegin(RL_QUADS); }
        const float h = p.size * 0.5f, cs = std::cos(p.rot) * h, sn = std::sin(p.rot) * h;
        const Vector3 ax = Vector3Add(Vector3Scale(right, cs), Vector3Scale(up, sn));
        const Vector3 ay = Vector3Add(Vector3Scale(up, cs), Vector3Scale(right, -sn));
        // thin out as it nears the lens, so a car sitting in its own smoke is not hidden by it
        const float near = std::clamp((Vector3Distance(p.p, cam_.position) - 2.5f) / 7.5f, 0.0f, 1.0f);
        rlColor4ub(255, 255, 255, (unsigned char)(std::clamp(p.alpha * near * near, 0.0f, 1.0f) * 255));
        const Vector3 c[4] = {Vector3Subtract(Vector3Subtract(p.p, ax), ay), Vector3Subtract(Vector3Add(p.p, ay), ax),
                              Vector3Add(Vector3Add(p.p, ax), ay), Vector3Subtract(Vector3Add(p.p, ax), ay)};
        const float uv[4][2] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
        for (int k = 0; k < 4; ++k) {
            rlTexCoord2f(uv[k][0], uv[k][1]);
            rlVertex3f(c[k].x, c[k].y, c[k].z);
        }
    }
    rlEnd();
    rlSetTexture(0);
    EndShaderMode();
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    rlSetMatrixProjection(savedProj);
    rlSetMatrixModelview(savedView);
}

#if defined(RR_ES3)
void Renderer::softHalf(bool on) {
    if (on == softHalf_) return;
    softHalf_ = on;
    if (softT_.fbo) fitParts();
}
#endif

// Spray, glows and rain are drawn into a picture of their own, without the depth buffer attached (they read it).
void Renderer::beginSoft() {
    // (on phones at half the size: all of it is soft, and it is by far the most drawn over itself)
#if defined(RR_ES3)
    const int part = gDetail <= 1 ? 2 : 1;
#else
    const int part = 1;
#endif
    if (!softT_.fbo) makeTarget(softT_, std::max(fullW_ / part, 2), std::max(fullH_ / part, 2)), fitParts();
    rlDrawRenderBatchActive();
    if (!softOpen_) {
        rlEnableFramebuffer(softT_.fbo);
        rlViewport(0, 0, softT_.w, softT_.h);
    }
    softOpen_ = softHeld_;
    if (!softLive_) {
        rlClearColor(0, 0, 0, 0);
        rlClearScreenBuffers();
        softLive_ = true;
    }
    rlSetMatrixProjection(proj_);
    rlSetMatrixModelview(view_);
    rlDisableBackfaceCulling();
    rlDisableDepthTest();
    rlDisableDepthMask();
}

void Renderer::holdSoft(bool on) {
    softHeld_ = on;
    if (!on && softOpen_) softOpen_ = false, rlDisableFramebuffer();
}

void Renderer::endSoft(const Matrix& proj, const Matrix& view) {
    rlSetTexture(0);
    EndShaderMode();
    rlSetBlendMode(RL_BLEND_ALPHA);
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    if (!softOpen_) rlDisableFramebuffer();
    rlSetMatrixProjection(proj);
    rlSetMatrixModelview(view);
}

void Renderer::drawSoft(const std::vector<Soft>& list, Vector3 light, float screens, bool halos, Vector3 sunLight, Vector3 drift) {
    if (list.empty()) return;
    if (soft_.id == rlGetShaderIdDefault()) return;
    const Vector3 fwd = Vector3Normalize(Vector3Subtract(cam_.target, cam_.position));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, cam_.up));
    const Vector3 up = Vector3CrossProduct(right, fwd);
    const float tanV = 1.0f / proj_.m5, aspect = (float)w_ / h_;

    // what is in view, how much of the picture each covers, and which fit the budget
    struct Item { int i; float z, area, alpha; };  // (dropped first: a lot of picture for little smoke)
    std::vector<Item> items;
    items.reserve(list.size());
    for (int i = 0; i < (int)list.size(); ++i) {
        const Soft& p = list[i];
        const Vector3 d = Vector3Subtract(p.p, cam_.position);
        const float z = Vector3DotProduct(d, fwd);
        const float r = 0.5f * p.size * (1 + p.stretch);
        if (z < 0.6f) continue;
        const float hy = z * tanV, hx = hy * aspect;
        if (std::fabs(Vector3DotProduct(d, right)) > hx + r || std::fabs(Vector3DotProduct(d, up)) > hy + r) continue;
        const float tall = p.size / (2 * hy);  // of the picture's height
        float a = p.alpha;
        if (!halos) a *= std::clamp((z - 1.0f) / 3.2f, 0.0f, 1.0f) * (1.0f - 0.94f * std::clamp((tall - 0.5f) / 1.3f, 0.0f, 1.0f));
        if (a < 0.004f || tall * h_ < 0.7f) continue;
        items.push_back({i, z, std::min(tall * tall * (1 + p.stretch) / aspect, 1.0f), a});
    }
    // (the followed car's own are counted apart, then those of the cars close by: with a grid ahead they are the largest in
    // the picture and would all be left out first. Each has a part of the budget, and whatever those after it do not need)
    const auto near = std::partition(items.begin(), items.end(), [&](const Item& m) { return list[m.i].rank == 0; });
    const auto far = std::partition(near, items.end(), [&](const Item& m) { return list[m.i].rank == 1; });
    auto sum = [](std::vector<Item>::iterator from, std::vector<Item>::iterator to) {
        float t = 0;
        for (; from != to; ++from) t += from->area;
        return t;
    };
    const float wantNear = sum(near, far), wantFar = sum(far, items.end());
    float spent = 0;
    auto fit = [&](std::vector<Item>::iterator from, std::vector<Item>::iterator to, float room) {
        std::sort(from, to, [](const Item& a, const Item& b) { return a.area * b.alpha < b.area * a.alpha; });
        float total = 0;
        for (auto m = from; m != to; ++m) {
            total += m->area;
            if (total > room) { for (; m != to; ++m) m->alpha = 0; break; }
            m->alpha *= std::clamp((room - total) / (0.15f * room), 0.0f, 1.0f);  // the last ones in fade, not pop
        }
        spent += std::min(total, room);
    };
    fit(items.begin(), near, std::max(0.45f * screens, screens - wantNear - wantFar));
    fit(near, far, std::max(0.75f * (screens - spent), screens - spent - wantFar));
    fit(far, items.end(), screens - spent);
    items.erase(std::remove_if(items.begin(), items.end(), [](const Item& m) { return m.alpha <= 0; }), items.end());
    if (items.empty()) return;
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.z > b.z; });

    rlDrawRenderBatchActive();
    const Matrix savedProj = rlGetMatrixProjection(), savedView = rlGetMatrixModelview();
    beginSoft();
    const float texel[2] = {1.0f / softT_.w, 1.0f / softT_.h}, zn = 0.5f, zf = 15000.0f, h = halos ? 1.0f : 0.0f;
    SetShaderValue(soft_, uloc(soft_, "tint"), &light, SHADER_UNIFORM_VEC3);
    SetShaderValue(soft_, uloc(soft_, "texelSize"), texel, SHADER_UNIFORM_VEC2);
    setPart(soft_, "depthTex", depth_);
    SetShaderValue(soft_, uloc(soft_, "zNear"), &zn, SHADER_UNIFORM_FLOAT);
    SetShaderValue(soft_, uloc(soft_, "zFar"), &zf, SHADER_UNIFORM_FLOAT);
    SetShaderValue(soft_, uloc(soft_, "halos"), &h, SHADER_UNIFORM_FLOAT);
    const Vector3 sd = sun().dir;
    auto v3 = [&](const char* n, const Vector3& v) { SetShaderValue(soft_, uloc(soft_, n), &v, SHADER_UNIFORM_VEC3); };
    v3("sunTint", sunLight), v3("sunDir", sd), v3("eye", cam_.position), v3("axR", right), v3("axU", up), v3("axF", fwd), v3("drift", drift);
    BeginShaderMode(soft_);
    // (what comes out: light, already times its cover, and how much of what lies behind is covered; a glow covers nothing)
    if (halos) rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE, RL_ZERO, RL_ONE, RL_FUNC_ADD, RL_FUNC_ADD);
    else rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
    rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE);
    const int depthLoc = uloc(soft_, "depthTex");
    const Texture2D depth{depth_, 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16};
#if defined(RR_ES3)
    constexpr int kBatch = 600;  // (raylib's batch takes 2048 quads there, and each is three)
#else
    constexpr int kBatch = 1000;
#endif
    for (size_t k = 0; k < items.size();) {
        SetShaderValueTexture(soft_, depthLoc, depth);  // (a flushed batch forgets it)
        rlSetTexture(rlGetTextureIdDefault());
        rlBegin(RL_QUADS);
        for (int n = 0; n < kBatch && k < items.size(); ++n, ++k) {
            const Soft& p = list[items[k].i];
            Vector3 ax, ay;
            const float hs = p.size * 0.5f;
            float turn = 0;
            if (p.stretch > 0) {
                // drawn out along its axis, as far as the axis lies across the view
                float sx = Vector3DotProduct(p.axis, right), sy = Vector3DotProduct(p.axis, up);
                const float len = std::sqrt(sx * sx + sy * sy);
                if (len > 1e-3f) sx /= len, sy /= len; else sx = 1, sy = 0;
                turn = std::atan2(sy, sx);
                ax = Vector3Scale(Vector3Add(Vector3Scale(right, sx), Vector3Scale(up, sy)), hs * (1 + p.stretch * std::min(len, 1.0f)));
                ay = Vector3Scale(Vector3Add(Vector3Scale(right, -sy), Vector3Scale(up, sx)), hs);
            } else {
                ax = Vector3Scale(right, hs);
                ay = Vector3Scale(up, hs);
            }
            auto b8 = [](float v) { return (unsigned char)(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); };
            rlColor4ub(b8(p.color.x), b8(p.color.y), b8(p.color.z), b8(items[k].alpha));
            const Vector3 c[4] = {Vector3Subtract(Vector3Subtract(p.p, ax), ay), Vector3Subtract(Vector3Add(p.p, ay), ax),
                                  Vector3Add(Vector3Add(p.p, ax), ay), Vector3Subtract(Vector3Add(p.p, ax), ay)};
            const float uv[4][2] = {{-1, -1}, {-1, 1}, {1, 1}, {1, -1}};
            rlNormal3f(hs, 1.0f, turn);  // (it arrives as a unit vector: the shader divides by the middle one)
#if defined(RR_ES3)
            // (nothing is drawn beyond the circle in the square: without its four corners a sixth fewer fragments start)
            constexpr float k = 0.4143f;
            static constexpr float oct[12][2] = {{-1, -k}, {-1, k}, {-k, 1}, {-k, -1}, {-k, -1}, {-k, 1}, {k, 1}, {k, -1}, {k, -1}, {k, 1}, {1, k}, {1, -k}};
            for (const auto& o : oct) {
                rlTexCoord2f(o[0], o[1]);
                const Vector3 q = Vector3Add(p.p, Vector3Add(Vector3Scale(ax, o[0]), Vector3Scale(ay, o[1])));
                rlVertex3f(q.x, q.y, q.z);
            }
            continue;
#endif
            for (int v = 0; v < 4; ++v) {
                rlTexCoord2f(uv[v][0], uv[v][1]);
                rlVertex3f(c[v].x, c[v].y, c[v].z);
            }
        }
        rlEnd();
        rlDrawRenderBatchActive();
    }
    endSoft(savedProj, savedView);
}

// ---------------------------------------------------------------- meshes

int MeshBuilder::add(const Vertex& v) {
    if (v_.size() >= 65535) flush();
    v_.push_back(v);
    return (int)v_.size() - 1;
}

void MeshBuilder::tri(int a, int b, int c) {
    i_.push_back((unsigned short)a);
    i_.push_back((unsigned short)b);
    i_.push_back((unsigned short)c);
}

bool MeshBuilder::reserve(int needed) {
    if ((int)v_.size() + needed <= 65535) return false;
    flush();
    return true;
}

void MeshBuilder::flush() {
    ++chunk_;
    if (!v_.empty() && !i_.empty()) done_.push_back({std::move(v_), std::move(i_)});
    v_.clear();
    i_.clear();
}

std::vector<Mesh> MeshBuilder::build() {
    flush();
    std::vector<Mesh> out;
    for (Chunk& c : done_) {
        computeTangents(c.v, c.i);
        Mesh m{};
        m.vertexCount = (int)c.v.size();
        m.triangleCount = (int)c.i.size() / 3;
        const unsigned nv = (unsigned)m.vertexCount;
        m.vertices = (float*)MemAlloc(nv * 3 * sizeof(float));
        m.normals = (float*)MemAlloc(nv * 3 * sizeof(float));
        m.tangents = (float*)MemAlloc(nv * 4 * sizeof(float));
        m.texcoords = (float*)MemAlloc(nv * 2 * sizeof(float));
        m.texcoords2 = (float*)MemAlloc(nv * 2 * sizeof(float));
        m.colors = (unsigned char*)MemAlloc(nv * 4);
        m.indices = (unsigned short*)MemAlloc((unsigned)(c.i.size() * sizeof(unsigned short)));
        for (int k = 0; k < m.vertexCount; ++k) {
            const Vertex& v = c.v[k];
            std::memcpy(m.vertices + k * 3, &v.p, 12);
            std::memcpy(m.normals + k * 3, &v.n, 12);
            std::memcpy(m.tangents + k * 4, &v.t, 16);
            std::memcpy(m.texcoords + k * 2, &v.uv, 8);
            std::memcpy(m.texcoords2 + k * 2, &v.uv2, 8);
            std::memcpy(m.colors + k * 4, v.c, 4);
        }
        std::memcpy(m.indices, c.i.data(), c.i.size() * sizeof(unsigned short));
        UploadMesh(&m, false);
        prof::upload((long long)nv * 60 + (long long)c.i.size() * 2);
        out.push_back(m);
    }
    done_.clear();
    return out;
}

void streamBuffer(unsigned vbo, const void* data, int bytes, int capacity) {
    prof::upload(bytes);
    gl::bindBuffer(0x8892 /* ARRAY_BUFFER */, vbo);
    gl::bufferData(0x8892, capacity, nullptr, 0x88E0 /* STREAM_DRAW */);
    gl::bufferSubData(0x8892, 0, bytes, data);
    gl::bindBuffer(0x8892, 0);
}

void StaticMesh::build(std::vector<Mesh>& meshes, bool keepOrder, int few, bool coarser) {
    (void)coarser;
    unload();
    struct Rest { float uv[2], n[3]; unsigned char c[4]; float t[4]; };
    std::vector<Vector3> pos;
    std::vector<Rest> rest;
    std::vector<unsigned short> idx;
    std::vector<int> tri, next;
    std::vector<Vector3> mid;
    for (Mesh& m : meshes) {
        const int base = (int)pos.size();
        const Vector3* v = (const Vector3*)m.vertices;
        for (int i = 0; i < m.vertexCount; ++i) {
            pos.push_back(v[i]);
            Rest r{};
            std::memcpy(r.uv, m.texcoords + i * 2, 8);
            std::memcpy(r.n, m.normals + i * 3, 12);
            std::memcpy(r.c, m.colors + i * 4, 4);
            std::memcpy(r.t, m.tangents + i * 4, 16);
            rest.push_back(r);
        }
        Group g{};
        g.first = (int)clusters.size();
        auto leaf = [&](int a, int b) {  // triangles tri[a..b) become a cluster
            Vector3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
            Cluster c{};
            c.first = (int)idx.size();
            c.count = 3 * (b - a);
            c.base = base;
            for (int k = a; k < b; ++k)
                for (int j = 0; j < 3; ++j) {
                    const unsigned short i = m.indices[tri[k] * 3 + j];
                    idx.push_back(i);
                    lo = Vector3Min(lo, v[i]);
                    hi = Vector3Max(hi, v[i]);
                }
            c.c = Vector3Scale(Vector3Add(lo, hi), 0.5f);
            c.h = Vector3Scale(Vector3Subtract(hi, lo), 0.5f);
            clusters.push_back(c);
        };
        const int n = m.triangleCount;
        tri.resize(n);
        mid.resize(n);
        for (int k = 0; k < n; ++k) {
            tri[k] = k;
            mid[k] = Vector3Scale(Vector3Add(Vector3Add(v[m.indices[k * 3]], v[m.indices[k * 3 + 1]]), v[m.indices[k * 3 + 2]]), 1.0f / 3);
        }
        auto extent = [&](int a, int b, Vector3* centre) {
            Vector3 lo = mid[tri[a]], hi = lo;
            for (int k = a; k < b; ++k) lo = Vector3Min(lo, mid[tri[k]]), hi = Vector3Max(hi, mid[tri[k]]);
            *centre = Vector3Scale(Vector3Add(lo, hi), 0.5f);
            return Vector3Subtract(hi, lo);
        };
        constexpr int kMany = 1024;
        constexpr float kSmall = 14.0f;  // m
        if (keepOrder) {
            for (int a = 0; a < n;) {
                int b = std::min(n, a + few);
                Vector3 lo = mid[a], hi = lo;
                for (int k = a; k < b; ++k) lo = Vector3Min(lo, mid[k]), hi = Vector3Max(hi, mid[k]);
                for (; b < n && b - a < kMany; ++b) {
                    lo = Vector3Min(lo, mid[b]), hi = Vector3Max(hi, mid[b]);
                    if (std::max(hi.x - lo.x, hi.z - lo.z) > 2 * kSmall) break;
                }
                leaf(a, b);
                a = b;
            }
        } else if (n > 0) {
            std::vector<std::pair<int, int>> todo{{0, n}};
            while (!todo.empty()) {
                const auto [a, b] = todo.back();
                todo.pop_back();
                Vector3 c;
                const Vector3 e = extent(a, b, &c);
                const float most = std::max({e.x, e.y, e.z});
                if (b - a <= few || (b - a <= kMany && most < kSmall) || most < 0.5f) { leaf(a, b); continue; }
                // halve it across its longest side; both halves keep the triangles' order
                const auto side = [&](int t) { return most == e.x ? mid[t].x < c.x : most == e.y ? mid[t].y < c.y : mid[t].z < c.z; };
                next.clear();
                int w = a;
                for (int k = a; k < b; ++k) {
                    if (side(tri[k])) tri[w++] = tri[k];
                    else next.push_back(tri[k]);
                }
                std::copy(next.begin(), next.end(), tri.begin() + w);
                if (w == a || w == b) { leaf(a, b); continue; }
                todo.push_back({w, b});
                todo.push_back({a, w});
            }
        }
        g.count = (int)clusters.size() - g.first;
        const BoundingBox bb = GetMeshBoundingBox(m);
        g.c = Vector3Scale(Vector3Add(bb.min, bb.max), 0.5f);
        g.h = Vector3Scale(Vector3Subtract(bb.max, bb.min), 0.5f);
        groups.push_back(g);
        UnloadMesh(m);
        m = Mesh{};
    }
    if (idx.empty()) return;
#if defined(RR_ES3)
    std::vector<unsigned> wide(idx.size());
    for (const Cluster& c : clusters)
        for (int i = c.first; i < c.first + c.count; ++i) wide[i] = (unsigned)idx[i] + (unsigned)c.base;
    if (coarser) {
        // All corners in the same cell of a grid go to the middle of them; triangles left with no area are not drawn. The cells
        // are the whole track's, so that neighbouring clusters still meet, and too small to see from where they are used.
        const size_t given = pos.size();
        for (int k = 0; k < kCoarser; ++k) {
            struct Cell { Vector3 sum{0, 0, 0}; int n = 0; };
            std::unordered_map<unsigned long long, int> at;
            std::vector<Cell> cells;
            std::vector<int> cellOf(given), moved(given, -1);
            for (size_t i = 0; i < given; ++i) {
                const Vector3 p = pos[i];
                auto c = [&](float x) { return (unsigned long long)((long long)std::floor(x / kCell[k]) + (1 << 20)) & 0x1fffff; };
                // (spectators' corners say which way the card is turned: they stay)
                const bool card = rest[i].t[3] > 1.5f;
                const auto [it, isNew] = card ? std::pair{at.end(), true} : at.try_emplace(c(p.x) << 42 | c(p.y) << 21 | c(p.z), (int)cells.size());
                cellOf[i] = card ? (int)cells.size() : it->second;
                if (isNew) cells.push_back({});
                Cell& d = cells[cellOf[i]];
                d.sum = Vector3Add(d.sum, p), ++d.n;
            }
            for (Cluster& c : clusters) {
                c.first2[k] = (int)wide.size();
                for (int i = c.first; i < c.first + c.count; i += 3) {
                    const unsigned v[3] = {wide[i], wide[i + 1], wide[i + 2]};
                    if (cellOf[v[0]] == cellOf[v[1]] || cellOf[v[1]] == cellOf[v[2]] || cellOf[v[0]] == cellOf[v[2]]) continue;
                    for (unsigned j : v) {
                        const Cell& d = cells[cellOf[j]];
                        if (d.n > 1 && moved[j] < 0) {
                            moved[j] = (int)pos.size();
                            pos.push_back(Vector3Scale(d.sum, 1.0f / d.n));
                            const Rest r = rest[j];
                            rest.push_back(r);
                        }
                        wide.push_back(d.n > 1 ? (unsigned)moved[j] : j);
                    }
                }
                c.count2[k] = (int)wide.size() - c.first2[k];
            }
        }
        // (a corner moved to the middle of its cell may leave its cluster's box)
        for (Group& g : groups)
            for (int q = g.first; q < g.first + g.count; ++q) {
                Cluster& c = clusters[q];
                Vector3 lo = Vector3Subtract(c.c, c.h), hi = Vector3Add(c.c, c.h);
                for (int k = 0; k < kCoarser; ++k)
                    for (int i = c.first2[k]; i < c.first2[k] + c.count2[k]; ++i) lo = Vector3Min(lo, pos[wide[i]]), hi = Vector3Max(hi, pos[wide[i]]);
                c.c = Vector3Scale(Vector3Add(lo, hi), 0.5f), c.h = Vector3Scale(Vector3Subtract(hi, lo), 0.5f);
                lo = Vector3Min(lo, Vector3Subtract(g.c, g.h)), hi = Vector3Max(hi, Vector3Add(g.c, g.h));
                g.c = Vector3Scale(Vector3Add(lo, hi), 0.5f), g.h = Vector3Scale(Vector3Subtract(hi, lo), 0.5f);
            }
    }
#endif
    vao = rlLoadVertexArray();
    rlEnableVertexArray(vao);
    vbo[0] = rlLoadVertexBuffer(pos.data(), (int)(pos.size() * sizeof(Vector3)), false);
    rlSetVertexAttribute(0, 3, RL_FLOAT, false, 0, 0);
    rlEnableVertexAttribute(0);
    vbo[1] = rlLoadVertexBuffer(rest.data(), (int)(rest.size() * sizeof(Rest)), false);
    const int size[4] = {2, 3, 4, 4}, at[4] = {0, 8, 20, 24};  // raylib's locations 1..4: uv, normal, colour, tangent
    for (int k = 0; k < 4; ++k) {
        rlSetVertexAttribute(1 + k, size[k], k == 2 ? RL_UNSIGNED_BYTE : RL_FLOAT, k == 2, sizeof(Rest), at[k]);
        rlEnableVertexAttribute(1 + k);
    }
#if defined(RR_ES3)
    ebo = rlLoadVertexBufferElement(wide.data(), (int)(wide.size() * 4), false);
#else
    ebo = rlLoadVertexBufferElement(idx.data(), (int)(idx.size() * 2), false);
#endif
    rlDisableVertexArray();
    rlDisableVertexBuffer();
}

void StaticMesh::unload() {
    if (vao) rlUnloadVertexArray(vao);
    for (unsigned b : {vbo[0], vbo[1], ebo})
        if (b) rlUnloadVertexBuffer(b);
    vao = vbo[0] = vbo[1] = ebo = 0;
    clusters.clear();
    groups.clear();
}

void computeTangents(std::vector<Vertex>& v, const std::vector<unsigned short>& idx) {
    std::vector<Vector3> tan(v.size(), {0, 0, 0}), bit(v.size(), {0, 0, 0});
    for (size_t k = 0; k + 2 < idx.size(); k += 3) {
        int a = idx[k], b = idx[k + 1], c = idx[k + 2];
        Vector3 e1 = Vector3Subtract(v[b].p, v[a].p), e2 = Vector3Subtract(v[c].p, v[a].p);
        Vector2 d1 = Vector2Subtract(v[b].uv, v[a].uv), d2 = Vector2Subtract(v[c].uv, v[a].uv);
        float det = d1.x * d2.y - d2.x * d1.y;
        if (std::fabs(det) < 1e-12f) continue;
        float r = 1.0f / det;
        Vector3 t = Vector3Scale(Vector3Subtract(Vector3Scale(e1, d2.y), Vector3Scale(e2, d1.y)), r);
        Vector3 bt = Vector3Scale(Vector3Subtract(Vector3Scale(e2, d1.x), Vector3Scale(e1, d2.x)), r);
        for (int i : {a, b, c}) {
            tan[i] = Vector3Add(tan[i], t);
            bit[i] = Vector3Add(bit[i], bt);
        }
    }
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].t.w != 0) continue;  // the caller gave it one
        Vector3 n = v[i].n;
        Vector3 t = Vector3Subtract(tan[i], Vector3Scale(n, Vector3DotProduct(n, tan[i])));
        if (Vector3Length(t) < 1e-8f) {
            // no UV gradient: any vector across the normal will do
            t = std::fabs(n.x) < 0.9f ? Vector3CrossProduct(n, {1, 0, 0}) : Vector3CrossProduct(n, {0, 0, 1});
        }
        t = Vector3Normalize(t);
        float w = Vector3DotProduct(Vector3CrossProduct(n, t), bit[i]) < 0 ? -1.0f : 1.0f;
        v[i].t = {t.x, t.y, t.z, w};
    }
}

}  // namespace gfx
