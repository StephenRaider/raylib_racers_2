#pragma once
#include <functional>
// RR2's PBR renderer core: HDR render target, image-based lighting from an HDRI sky,
// a shadow-casting sun, metallic-roughness materials and ACES tone mapping.
// Nothing here knows about tracks or cars.
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "raylib.h"
#include "raymath.h"

namespace gfx {

// Called between the steps of a long load with the name of the step (nothing by default), so that a loading screen can move.
extern std::function<void(const char*)> loadTick;
inline void tick(const char* step) { if (loadTick) loadTick(step); }

extern bool gSmokeTest;        // every tyre smokes all the time, for measuring
#if defined(RR_ES3)
extern int gDetail;  // what a phone's shaders leave out: 2 nothing much .. 0 most (Renderer::setBudget)
extern bool gSmokeHalf;        // smoke without rain: at half size and less of it over itself (false: as before, to compare)
extern bool gCloudTex;         // before Renderer::init: the clouds' noise from a texture (false: worked out, to compare)
extern bool gSafe;             // before Renderer::init: only the plainest ways of OpenGL, for a chip that shows nonsense
extern std::string gTrouble;   // what its compiler said against our shaders (nothing, if all is well)
extern int gTroubles;           // how often
extern bool gLab;               // measuring (set before the cars are loaded): they keep their full shadow meshes too
extern bool gLite, gSoftShadows;  // phones, before Renderer::init: plain light for trees (LOW: for all but road and cars); HIGH's wide shadow filter of up to 0.6
extern bool gHalf, gKinds;  // for measuring, before Renderer::init: false: shaders in full precision; one scene shader for all materials
// (every extra sample of a slanting texture is paid for on a phone; few are seen on its small screen)
inline TextureFilter aniso(TextureFilter f) { return gDetail <= 1 && f > TEXTURE_FILTER_ANISOTROPIC_4X ? TEXTURE_FILTER_ANISOTROPIC_4X : f; }
#else
inline TextureFilter aniso(TextureFilter f) { return f; }
#endif


// Frame profiler for `--bench`: CPU and GPU time, draw calls, material changes, triangles, shaded fragments and
// bytes uploaded per named section of the frame. mark() ends the running section and starts the next; off (and free) unless enabled.
namespace prof {
void enable();
void frame();                 // at the top of each frame
void mark(const char* name);  // name must be a string literal
void reset();                 // forget what was measured so far (after a warm-up)
void report();                // prints the averages and each section's worst frame
void draw(long long triangles);  // called for every draw, material change and buffer upload
void bind();
void upload(long long bytes);
// Phones: the graphics chip's own time for each render pass (EXT_disjoint_timer_query). pass() ends the running one, null: none.
bool passTimers(bool on);     // false: the chip has none
void pass(const char* name);
struct Pass { const char* name; double ms; long frames; };
const std::vector<Pass>& passes();  // added up since passTimers(true)
}  // namespace prof

// For finding out what costs what (mobile/src/lab.cpp): everything here stands at "as the game is".
struct Lab {
    enum Kind { ROAD, PAINT, KERBS, BARRIERS, GROUND, FARLAND, STRUCTURES, PROPS, SIGNS, CROWD, GLASS, BUILDINGS, MARKS, LAMPS, KINDS };
    unsigned hide = 0;        // kinds of scenery, 1 << Kind
    std::string shader;       // changes to the scene's shader (labShader in gfx.cpp), space between them
    int texture = 0;          // 1: a single texel in place of every surface's pictures
    int level = 0;            // leave out so many of the largest levels of the surfaces' pictures
    int mips = -1, aniso = -1;  // the surfaces' pictures: 0/1 with their smaller levels; samples
    int carShadow = 0;        // what the car casts its shadow with: 0 its coarse copy, 1 the full mesh, 2 a box, 3 one simple mesh for all cars, 4 the same but not in the near car's own map
    bool carLodOld = false;   // cars get simpler as late as up to 0.7: no rough copy, and the coarse one only past 5 cm a pixel
    int carParts = 0;         // left out: 1 wheels, 2 driver and steering wheel, 4 body
    int onlyCar = -1, notCar = -1;  // whose car alone is drawn, whose is not
    float nearRadius = 110;   // how far the near shadow map reaches, m
    int shadowMap[3] = {0, 0, 0};   // the maps' sides (0: as set up)
    float motion = 0;         // m the camera moved since the last picture, when it stands still
    bool noSky = false, noMarks = false, noSpray = false, noHalos = false, noRain = false;
    float bloom = -1, grade = -1, vignette = -1;  // < 0: as the weather asks
    bool flatTone = false;    // no colour at all after the tone curve
};
extern Lab lab;
// What a frame drew, by part: 0 shadow maps, 1 the picture, 2 whatever else. For the same.
struct Counts { long long draws[3] = {}, tris[3] = {}, materials = 0, lights = 0, footprints = 0; };
extern Counts counts;

#if defined(RR_ES3)
struct Drawn { long long tris = 0, calls = 0, instanced = 0; };  // of static scenery, and instanced triangles, since last cleared (for tests)
extern Drawn drawn;
#endif

// One PBR texture set (assets/materials/<name>/albedo.jpg, normal.jpg, orm.jpg).
struct TextureSet {
    Texture2D albedo{}, normal{}, orm{};
    bool flat = false;            // made by flatTextureSet: the other two are of one colour, so phones do not read them
    float rough = 1, metal = 1;   // (what the last one says then)
    bool ok() const { return albedo.id != 0; }
};
bool loadTextureSet(const std::string& dir, TextureSet* out, std::string* err);
bool loadTextureSets(const std::vector<std::pair<std::string, TextureSet*>>& sets, std::string* err);  // (their pictures are unpacked side by side)
// A set from one albedo texture (with alpha), with a flat normal map and constant roughness.
TextureSet flatTextureSet(Texture2D albedo, float roughness, float metalness = 0.0f);
void unloadTextureSet(TextureSet& t);
// For cars and buildings, whose pictures are mostly seen smaller than they are: blended between texels and levels. (On the
// desktop they have always taken the nearest texel of the full picture, as raylib does until TRILINEAR is asked for.)
inline void smoothFilter(Texture2D t, TextureFilter f = TEXTURE_FILTER_ANISOTROPIC_16X) {
#if defined(RR_ES3)
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
#endif
    SetTextureFilter(t, aniso(f));
}
#if defined(RR_ES3)
// Pictures packed for the phone's graphics chip (ASTC blocks, mip levels made beforehand: mobile/tools/encode_textures.py).
// `picture` is the name the game knows it by, mostly the path of the PNG or JPG; assets/packed.txt says which are there.
std::string packedFile(const std::string& picture);  // "" when it is not packed, or this chip cannot read ASTC
Texture2D loadPacked(const std::string& file);       // id 0 when that fails
inline Texture2D packedTexture(const std::string& picture) { return loadPacked(packedFile(picture)); }
// The smaller levels of the surfaces' and cars' pictures (see loadPacked): 0 never, always the full picture; 1 smoothly; 2 the
// nearest level, one finer than asked for (kMipBias); 3 between 1 and 2; 4 as 2, but the road keeps its full picture and its grain.
extern int gMips;
bool packedMean(unsigned id, Vector3* mean);         // a packed texture's mean colour, squared (it cannot be read back)
bool packedUnreadable();                             // the game's pictures are packed and this chip cannot read them
bool dumping();                                      // for the tool: RR_DUMP_TEXTURES=dir writes the pictures out
void dumpPicture(const std::string& picture, const Image& im);
#endif

// How a mesh is shaded. Up to three texture layers, mixed per vertex by the vertex
// colour's rgb (weights); the vertex alpha is baked ambient occlusion. Layers repeat
// every `scale` metres of the mesh's UVs.
struct Material {
    const TextureSet* layer[3] = {nullptr, nullptr, nullptr};
    float scale[3] = {1, 1, 1};
    Vector3 tint = {1, 1, 1};     // multiplies the albedo (linear)
    Vector3 layerTint[3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
    float roughness = 1.0f;       // multiplies the roughness map
    float metalness = 1.0f;       // multiplies the metalness map
    float normalStrength = 1.0f;
    float clearcoat = 0.0f;       // a glossy varnish layer on top (car paint)
    float clearcoatRoughness = 0.05f;
    // The ground has its own shading (see groundLand, groundTarmac, groundPaint in gfx.cpp and buildRoad, buildTerrain):
    // 1 land, 2 the track's tarmac, 3 other tarmac, 4 painted lines. Its colours are layerMean (linear);
    // layerTint is then 1 / the texture's mean, so that the texture only gives the grain.
    int ground = 0;
    Vector3 layerMean[3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
    Vector3 landParams = {0, 0, 0.6f};  // land: drier by this much, how much farmland, how long the grass (0..1)
    bool doubleSided = false;
    // A decal (skid marks, rubber, dust): lit like the rest, but alpha blended over what is behind it, with
    // the vertex colour's alpha times the albedo texture's alpha as its opacity, and no depth writes.
    bool decal = false;
    float depthBias = 0.0f;       // pulls the surface towards the camera (decals over the road), ~1e-6 units
    float alphaCut = 0.0f;        // > 0: leaf cut-outs, layer 0's alpha below this is dropped
    float translucency = 0.0f;    // sunlight through leaves seen from the shady side
    bool detile = false;          // hide the texture's repetition (large flat surfaces: tarmac)
    float grime = 0.0f;           // 0..1: rubber marks, dust and grit on the surface (kerbs)
    // 0..1: a building's years out of doors: uneven fading, rain streaks, splashed dirt where the vertex alpha is low
    // (the foot of a wall), moss on what lies flat. UVs: metres along the wall, height (or up the roof's slope).
    float weathering = 0.0f;
    bool vertexTint = false;      // one-layer materials: the vertex colour's rgb multiplies the albedo
    // Far-off land: a baked map (over world x/z) of what the vertices say (g bare earth, b gravel as a plain
    // amount) replaces them between colorMapRange.x and .y metres from the camera.
    unsigned colorMap = 0;
    Vector4 colorMapRect = {0, 0, 1, 1};  // x0, z0 of the map, then 1 / width, 1 / depth (m)
    Vector2 colorMapRange = {190, 280};
    // Light of its own when the lamps are on (weather programs only): this many times its albedo; with rectangles of
    // the albedo texture (x0, y0, x1, y1 in uv) that glow differently: a big screen, lit windows.
    float glow = 0.0f;
    Vector4 glowRect[3] = {};
    Vector3 glowGain = {0, 0, 0};
};

// The six planes of a clip space (xyz points in): for culling boxes given by centre and half size.
struct Planes {
    Vector4 p[6] = {};
    void from(const Matrix& clip);
    bool touches(Vector3 c, Vector3 h) const {
        for (const Vector4& q : p)
            if (q.x * c.x + q.y * c.y + q.z * c.z + q.w < -(fabsf(q.x) * h.x + fabsf(q.y) * h.y + fabsf(q.z) * h.z)) return false;
        return true;
    }
    // the box or its shadow, `along` being how far that reaches
    bool touchesSwept(Vector3 c, Vector3 h, Vector3 along) const {
        for (const Vector4& q : p) {
            const float d = q.x * c.x + q.y * c.y + q.z * c.z + q.w, m = q.x * along.x + q.y * along.y + q.z * along.z;
            if (d + (m > 0 ? m : 0) < -(fabsf(q.x) * h.x + fabsf(q.y) * h.y + fabsf(q.z) * h.z)) return false;
        }
        return true;
    }
};

// Scenery that never moves, of one material: any number of meshes in one set of buffers, cut into clusters of a few
// hundred triangles that lie close together. A frame draws the clusters that matter with a single multi-draw call.
struct StaticMesh {
    // Phones: the same surface with everything smaller than kCell[k] metres gone, for clusters further off than kFrom[k].
    static constexpr int kCoarser = 3;
    static constexpr float kCell[kCoarser] = {0.2f, 0.6f, 1.5f}, kFrom[kCoarser] = {150, 420, 1000};
    struct Cluster {
        Vector3 c, h;
        int first, count, base;  // indices from `first`; base: vertex offset
        int first2[kCoarser] = {}, count2[kCoarser] = {-1, -1, -1};  // (-1: there is none)
    };
    struct Group { Vector3 c, h; int first, count; };                          // one of the meshes it was made of: its clusters
    std::vector<Cluster> clusters;
    std::vector<Group> groups;
    unsigned vao = 0, vbo[2] = {0, 0}, ebo = 0;
    // Takes the meshes (with their CPU copies) over and unloads them, leaving empty ones in the list. keepOrder: the triangles stay in the order they
    // were built in (blended materials, which overlap). few: triangles a cluster may have whatever its size.
    void build(std::vector<Mesh>& meshes, bool keepOrder, int few = 96, bool coarser = false);
    void unload();
};
struct Ranges {  // what to draw of a StaticMesh; neighbours merge
    std::vector<int> count, base;
    std::vector<const void*> offset;
    int end = -1;
    long long indices = 0;
#if defined(RR_ES3)
    static constexpr int kBridge = 200;  // triangles
    bool bridge = false;                 // for the next add()
#endif
    void clear() { count.clear(), base.clear(), offset.clear(), end = -1, indices = 0; }
    bool empty() const { return count.empty(); }
    void add(const StaticMesh::Cluster& c) {
#if defined(RR_ES3)
        // (the indices have the base in them). What lies between this and the last range may be drawn along with them when
        // that is little and the caller says (bridge) that nobody can see it: a draw call costs more than a few triangles out of sight.
        const int gap = c.first - end;
        if (end >= 0 && (gap == 0 || (bridge && gap > 0 && gap <= 3 * kBridge))) count.back() += gap + c.count, indices += gap;
#else
        if (c.first == end && base.back() == c.base) count.back() += c.count;
#endif
        else count.push_back(c.count), base.push_back(c.base), offset.push_back((const void*)((size_t)c.first * 2));
        end = c.first + c.count;
        indices += c.count;
    }
    void addCoarser(const StaticMesh::Cluster& c, int k) {  // k: 0.. of kCoarser
        if (c.count2[k] < 0) { add(c); return; }
        if (!c.count2[k]) return;  // (too small to see)
        StaticMesh::Cluster d = c;
        d.first = c.first2[k], d.count = c.count2[k];
        add(d);
    }
    void append(const Ranges& o) {
        count.insert(count.end(), o.count.begin(), o.count.end());
        base.insert(base.end(), o.base.begin(), o.base.end());
        offset.insert(offset.end(), o.offset.begin(), o.offset.end());
        end = -1, indices += o.indices;
    }
};
// Replaces a dynamic buffer's contents without waiting for the GPU to be done with the old ones.
void streamBuffer(unsigned vbo, const void* data, int bytes, int capacity);
// Phones: a tree in the instance buffers, in place of a matrix.
struct SmallInstance {
    Vector3 at;
    short c, s, h, pad;      // cosine and sine of its yaw times its width, its height: all in 1/512 m
    unsigned char tint[4];   // 102 is 1
};
static_assert(sizeof(SmallInstance) == 24, "the shaders' layout");

struct Sun {
    Vector3 dir = {0.4f, 0.75f, -0.55f};  // towards the sun
    Vector3 irradiance = {4.4f, 4.4f, 4.0f};
};

class Renderer {
public:
    // msaa: samples per pixel for the scene (1 = off); 4 smooths edges, leaves and fences.
    bool init(int width, int height, std::string* err, int msaa = 4);
    // Before init(): what a phone can afford (RR_ES3 builds). detail 2: everything the desktop has, 1 and 0 leave more out
    // of the scene shader; the sides of the near, far and car shadow maps.
    // farWhole: the far map is for beginWholeShadows() (it needs no second one to be drawn meanwhile).
    void setBudget(int detail, int nearMap, int farMap, int carMap, bool farWhole = false);
    void shutdown();
    static int checkShaders();  // compiles every program, those for rain and floodlights too; how many failed (tests/shaders)
    // The picture's size. roomW, roomH (phones): the targets are made this large and the picture drawn into a part of them, so
    // that a smaller one of the same room comes without a hitch.
    void resize(int width, int height, int roomW = 0, int roomH = 0);
    // Edge smoothing and the pictures' format, also while running. compact: light in 32 bits a pixel, half the memory traffic (phones).
    void setTargets(int msaa, bool compact);

    // assets/sky/<name>.png + _spec.png + .json
    bool loadSky(const std::string& skyDir, const std::string& name, std::string* err);
    float skyYaw = 0.0f;        // rotates the sky (and its sun) about the vertical, radians
    float exposure = 0.8f;
    float skyIntensity = 1.0f;  // ambient and reflections
    float sunIntensity = 1.0f;
    float fogDensity = 0.00022f;
    float haze = 0.0f;          // 0..1: the "sunny haze" look: low warm sun, thicker warm fog, a halo round the sun
    Vector3 shadeColour = {0.86f, 0.94f, 1.1f};  // the tint of that shade
    float shadowDeepen = 0.5f;  // 0..1: how much darker (and cooler) the sky light is inside a shadow, in a sunny sky
    // Contact shadows under cars: up to kBlobs footprints (centre x, z, yaw, ground height),
    // darkening the ground under and around each car and the car's own underside. Set each frame.
    static constexpr int kBlobs = 12;
    struct Blob { float x, z, yaw, y; Vector2 tilt; };  // (tilt: the road's climb per metre of x and z)
    std::vector<Blob> blobs;
    Sun sun() const;            // after skyYaw and sunIntensity

    // Overrides for the presets (assets/presets); all off for the plain looks.
    struct SkyOverride {
        bool sun = false;                 // use the values below instead of the sky's own sun
        Vector3 irradiance = {0, 0, 0};   // facing it
        float elevation = 0;              // rad; < 0: the sky's own
        float azimuth = 0;                // rad, clockwise from the middle of the sky picture; used when hasAzimuth
        bool hasAzimuth = false;
        bool disc = true;                 // draw the sun's disc and glow in the sky
        bool fog = false;                 // use fogColor instead of the sky's horizon
        Vector3 fogColor = {0, 0, 0};
        float mist = 0;                   // 0..1: the sky itself fades into the fog towards the horizon (rain)
    } over;

    // Wet ground and floodlights. While `on`, the scene is drawn with a second pair of programs that have these
    // terms in them (compiled when first needed); while off, the plain programs run and none of this costs anything.
    static constexpr int kLights = 24;
    struct Weather {
        bool on = false;
        float wetness = 0;      // 0..1
        float dryLine = 0;      // 0..1: how far the racing line has dried
        float puddles = 0;      // 0..1
        float rain = 0;         // 0..1: rings on standing water
        float time = 0;         // s
        // The ground from above, one RGBA texture over world x/z: r floodlight (1 on the road, falling off beyond the
        // barriers), g racing line, b where water collects, a the road's height (see TrackScene::groundMap).
        unsigned groundMap = 0;
        Vector4 mapRect = {0, 0, 1, 1};
        Vector2 mapY = {0, 1};
        float floodKey = 0;     // 0..1: how much of the directional light is the floodlights' (1 at night)
        Vector3 floodFill = {0, 0, 0};  // irradiance of the light coming from all the other masts
        // Bright things mirrored by wet road and lacquer: the lamp heads and rear lights near the view.
        struct Light { Vector3 p; Vector3 c; };
        std::vector<Light> lights;
        Vector3 blobTint[12] = {};  // the cars' colours, for their reflection in the road
    } weather;

    // A frame: shadow passes, then the colour pass into the HDR target, then present().
    // Shadow casters are drawn between beginShadows/endShadows with drawShadow(), once per
    // cascade: 0 sharp and close to the camera, 1 coarse and far, and optionally 2: a small,
    // fine one round the car in view, for its own shadow only (draw those cars there, not in 0).
    // Cascade 2 is used for the frame it is drawn in.
    static constexpr int kCascades = 3;
    static constexpr int kCarCascade = 2;
    void beginShadows(Vector3 focus, float radius, int cascade = 0);
    // Phones: cascade 0 when only scenery is drawn into it. The map is drawn for a somewhat wider view than the camera's, and
    // kept for up to `every` - 1 more frames while the view stays inside that one, the sun is the same and so is `content`
    // (what is drawn); an empty one for as long as it stays empty. False: the map is still good, draw nothing.
    bool beginNearShadows(Vector3 focus, float radius, int content, bool empty, int every);
    // The frame's camera, before its shadow passes: casters whose shadow cannot fall into the view are then left out of
    // cascades 0 and 2. lowest: the lowest ground that cascade 0 reaches (how far down shadows fall).
    void lookFrom(const Camera3D& cam, float lowest);
    bool willSee(const BoundingBox& b) const { return camPlanes_.touches(Vector3Scale(Vector3Add(b.min, b.max), 0.5f), Vector3Scale(Vector3Subtract(b.max, b.min), 0.5f)); }  // after lookFrom()
    // How many metres one pixel is across at this spot.
    float pixelSize(Vector3 at) const { return 2 * Vector3Distance(at, cam_.position) * tanf(cam_.fovy * DEG2RAD * 0.5f) / h_; }
    // Cascade 1 holds static things only, so it is kept and drawn again only when the view's focus has moved some way,
    // and then into a second map over several frames, which takes over when it is complete. `content` names what is
    // drawn (a change redraws it). False: nothing to do this frame; else draw slice *slice of *slices, then endShadows().
    bool beginFarShadows(Vector3 focus, float radius, int content, int* slice, int* slices);
    // Phones: cascade 1 once for everything there is, laid over `casters` as closely as it goes, until the sun or `content`
    // changes. False: nothing to do; else draw all of it, then endShadows(). (boxes: called when it has to be drawn)
    bool beginWholeShadows(const std::function<std::vector<BoundingBox>()>& casters, int content);
    void drawShadow(const Mesh& mesh, Matrix model, unsigned alphaTex = 0, float alphaCut = 0.5f, float uvScale = 1.0f);
    // Instanced: `count` model matrices (column major, 64 bytes each) in the vertex buffer
    // `instances`; each matrix's bottom row (m3, m7, m11) carries a colour tint. Phones: SmallInstances; away: moved by so
    // much times their height; morph: the distance from which they turn into their next level of detail, and 1 / over how many metres.
    void drawShadowInstanced(const Mesh& mesh, unsigned instances, int count, unsigned alphaTex, float alphaCut, Vector3 away = {});
    void drawShadow(const StaticMesh& mesh, const Ranges& what, Matrix model, unsigned alphaTex = 0, float alphaCut = 0.5f, float uvScale = 1.0f);
    int cascade() const { return cascade_; }
    int shadowSize() const { return shadowRes_[cascade_]; }  // texels along a side of the map being drawn
    // Whether a world box is in the camera's view (after beginScene) or in the sun's (after beginShadows).
    bool inView(const BoundingBox& b) const { return inView(Vector3Scale(Vector3Add(b.min, b.max), 0.5f), Vector3Scale(Vector3Subtract(b.max, b.min), 0.5f)); }
    bool inView(Vector3 c, Vector3 h) const {
        if (sight > 0) {  // the fog hides what is further off
            const float dx = fmaxf(fabsf(c.x - cam_.position.x) - h.x, 0), dz = fmaxf(fabsf(c.z - cam_.position.z) - h.z, 0);
            if (dx * dx + dz * dz > sight * sight) return false;
        }
        return viewPlanes_.touches(c, h);
    }
    float sight = 0;  // m, 0: as far as there is anything
    bool inShadowView(const BoundingBox& b) const { return inShadowView(Vector3Scale(Vector3Add(b.min, b.max), 0.5f), Vector3Scale(Vector3Subtract(b.max, b.min), 0.5f)); }
    bool inShadowView(Vector3 c, Vector3 h) const {
        if (!lightPlanes_.touches(c, h)) return false;
        if (!sweep_ || cascade_ == 1) return true;
        // (grown a little: the filter's width, and casters that are pushed down or away from the light)
        const float reach = fminf(5.5f * sweepRadius_, (c.y + h.y - lowest_) / fmaxf(sweepSun_.y, 0.02f)) + 2.0f;
        return camPlanes_.touchesSwept(c, {h.x + 0.6f, h.y + 0.6f, h.z + 0.6f}, Vector3Scale(sweepSun_, -reach));
    }
    void endShadows();
    void beginScene(const Camera3D& cam);
    void draw(const Mesh& mesh, const Material& mat, Matrix model);
    void draw(const StaticMesh& mesh, const Ranges& what, const Material& mat);
    void drawInstanced(const Mesh& mesh, const Material& mat, unsigned instances, int count, Vector2 morph = {});
    Vector3 cameraPosition() const { return cam_.position; }
    const Matrix& viewMatrix() const { return view_; }  // (of beginScene)
    Vector2 viewAngles() const { return {atanf(1.0f / proj_.m0), atanf(1.0f / proj_.m5)}; }  // half of what it takes in, across and up
    Vector3 cameraTarget() const { return cam_.target; }
    void drawSky();
    void endScene();
    // Post effects for the next present(): depth of field and a far haze blur, camera motion blur
    // and bloom. All off by default (a plain tone-mapped picture); the viewer sets them per frame.
    struct PostParams {
    int edges = 0;      // smooth the edges of the finished picture: 1 quickly, 2 finely (in place of multisampling)
    float upscale = 0;  // over 0: a picture smaller than the screen is enlarged along its edges and sharpened this much (0: plainly stretched)
        // thin-lens depth of field, sizes in pixels at 1080 lines (scaled to the real height)
        float focusDist = 0;    // m to the plane in focus; 0 = no lens blur
        float focusTol = 0;     // 1/m: how far off focus (in dioptres) before blur starts: the subject's depth
        float lensK = 0;        // blur px per dioptre of defocus: the longer the lens, the larger
        float maxCoc = 0;       // the largest blur circle, px
        // blur of far-off things on any camera
        float hazeCoc = 0;      // blur px at hazeEnd
        float hazeStart = 80, hazeEnd = 500;
        int taps = 24;          // gather samples (quality)
        // motion blur of the camera's own movement (reprojected from the depth buffer)
        float shutter = 0;      // fraction of a frame's movement smeared; 0 = off
        float maxBlur = 0.03f;  // longest smear, as a fraction of the picture
        // the cars, which move by themselves: an ellipse round each (centre uv, radii uv) and its own smear (uv; z, w unused)
        static constexpr int kMovers = 12;
        int movers = 0;
        Vector4 mover[kMovers] = {}, moverBlur[kMovers] = {};
        float keepDepth = 0;    // m: anything nearer (the car's own nose) is not blurred
        bool cut = false;       // the camera jumped since the last frame: no smear
        // screen-space ambient occlusion: contact darkening where surfaces meet (under cars, kerb and barrier feet)
        float ao = 0;           // strength 0..1; 0 = off
        float aoRadius = 0.7f;  // m
        float glare = 0;        // 0..1: sun glare, a warm veil when looking towards the sun, and lens ghosts
        float grade = 0;        // 0..1: filmic colour grade (a little contrast, cool shade, warm light)
        float vignette = 0.35f; // edge darkening strength
        float neutral = 0;      // 0..1: broadcast grade: no extra contrast or colour split, natural saturation
        float tv = 0;           // 0..1: the contrast, colour and slightly warm light of a TV broadcast
        // bloom
        float bloom = 0;        // strength; 0 = off
        float bloomThreshold = 1.0f;
        float camera = 0;       // 0..1: as if watched on television (kTvFS), after everything else
        float saturation = 1, contrast = 0;  // last of all: colour, and an S-curve about a mid grey
    } post;

    // Tone map to the current framebuffer (the screen, or a texture for screenshots), after the post effects.
    void present(int x, int y, int width, int height);

    // Soft camera-facing puffs of smoke, drawn into the scene after the sky (depth tested, not written).
    struct Puff { Vector3 p; float size; float alpha; float rot; };
    void drawPuffs(const std::vector<Puff>& puffs);
    // Between beginScene and endScene: whatever f draws with rlgl, in world coordinates, without depth writes.
    template <class F> void immediate(const F& f) { openImmediate(); f(); closeImmediate(); }

    // Spray and light halos: soft-edged billboards drawn into the resolved picture (one sample a pixel) after
    // endScene(), fading where they meet the scene. `screens` caps the total area drawn, in screenfuls: the
    // billboards that cover the most are dropped first, and any that nears the lens thins out.
    struct Soft {
        Vector3 p;
        Vector3 axis;         // world direction it is drawn out along
        float size, stretch;  // m across; how much longer than wide
        float alpha;
        Vector3 color;        // halos: 0..1, times the call's light; spray: x how much sky it sees, y how streaky, z how much sun reaches it
        int rank = 2;         // whose part of the budget: 0 the followed car's, 1 a car's close by, 2 all else
    };
    // Phones: between holdSoft(true) and holdSoft(false) drawSoft() and drawRain() share one opening of their picture.
    void holdSoft(bool on);
#if defined(RR_ES3)
    void softHalf(bool on);  // smoke alone: at half the picture's size, whatever the level (rain needs its fine lines)
#endif
    // halos: light is theirs. Spray: light is the sky's, sunLight the sun's (or the floodlights'), drift how far the wind has blown.
    void drawSoft(const std::vector<Soft>& list, Vector3 light, float screens, bool halos, Vector3 sunLight = {}, Vector3 drift = {});
    // Falling rain (amount 0..1): the drops' velocity and the camera's in m/s, seconds a clock. After the spray.
    void drawRain(float amount, Vector3 light, Vector3 velocity, float seconds, Vector3 eyeVelocity);
    Vector3 ambientColor() const;  // what a white, matt thing looks like in the shade: the sky's horizon light

    int width() const { return w_; }
    int height() const { return h_; }

private:
    void openImmediate();
    void closeImmediate();
    Matrix wasProj_{}, wasView_{};
    int w_ = 0, h_ = 0, fullW_ = 0, fullH_ = 0;  // the picture; the targets it is a part of (the same but on phones)
    unsigned fbo_ = 0, color_ = 0, depth_ = 0;
    static constexpr int kMaps = kCascades + 1;    // the last: cascade 1's next version, while it is being drawn
    unsigned shadowFbo_[kMaps] = {}, shadowTex_[kMaps] = {};
    int shadowRes_[kMaps] = {4096, 2048, 2048, 2048};
    struct FarMap { bool valid = false; float x = 0, y = 0; Vector3 sun{}; int content = 0; Matrix vp{}; } far_, farNext_;
    struct NearMap { bool valid = false; int content = 0, age = 0; Vector3 sun{}, focus{}; Planes view{}; } near_;
    bool nearDrawn_ = false, farWaited_ = false, wide_ = false;  // wide_: camVP_ and camPlanes_ stand for the wider view
    Matrix ownVP_{};
    int farSlice_ = -1;            // the next slice of farNext_ to draw; -1: not at it
    static constexpr int kFarSlices = 6;
    Matrix camVP_{};               // what lookFrom() was given
    void keepToView(int cascade);
    Matrix passVP_{};              // the shadow pass being drawn
    Planes viewPlanes_, camPlanes_, lightPlanes_;
    bool sweep_ = false;           // lookFrom() was called for this frame
    float sweepRadius_ = 0, lowest_ = 0;
    Vector3 sweepSun_{};
    int plainRes_[kMaps] = {};
#if defined(RR_ES3)
public:
    void sizeShadowMaps();  // by gfx::lab.shadowMap, before the frame's shadow passes
private:
#endif
    void openShadowMap(int map, Vector3 focus, float radius, bool clear);
    bool carCascadeLive_ = false;  // cascade 2 was drawn for this frame
    int msaa_ = 4;
    int wantMsaa_ = 4;  // (msaa_: what the chip gave)
    bool compact_ = false;
    unsigned lightTexture(int w, int h);  // a picture to draw light into
    bool tileMs_ = false;          // (RR_ES3) msFbo_ resolves by itself, inside the chip's tile memory
    unsigned msFbo_ = 0, msColor_ = 0, msDepth_ = 0;  // multisampled scene target, resolved into fbo_ (colour and depth)
    // post-processing: two full-size ping-pong targets and the bloom chain (down and up, half size and smaller)
    struct Target { unsigned fbo = 0, tex = 0; int w = 0, h = 0, fullW = 0, fullH = 0; };  // (w, h: the part in use)
    static constexpr int kBloomLevels = 6;
    Target ppA_, ppB_, bloomDown_[kBloomLevels], bloomUp_[kBloomLevels];
    int bloomLevels_ = 0;
    Shader dof_{}, mblur_{}, bloomDownS_{}, bloomUpS_{}, puff_{}, ssao_{}, aoApply_{}, soft_{}, softMix_{}, rain_{};
    Target softT_;               // spray and halos, on their own: laid over the picture once the lens has blurred it
    Target ldr_, ldr2_;  // the finished picture before upscaling, and with its edges smoothed
    bool softLive_ = false;
    bool softHeld_ = false, softOpen_ = false, softHalf_ = false;
    void beginSoft();
    void endSoft(const Matrix& proj, const Matrix& view);
    Texture2D puffTex_{};
    Texture2D noiseTex_{};  // tiling noise for the ground
    Matrix prevViewProj_{};
    bool havePrev_ = false;
    void makeTarget(Target& t, int w, int h);
    void freeTarget(Target& t);
    void runPass(Target& dst, Shader& s, unsigned tex, const std::vector<std::pair<const char*, unsigned>>& samplers = {}, unsigned over = 0);  // over: a picture with alpha to lay over the result
    void fitParts();
    void setPart(Shader& s, const char* sampler, unsigned tex);  // tells the shader which part of that target is in use
    int cascade_ = 0;
    Matrix lightVP_[kCascades] = {}, viewProj_{};
    Shader depth_s_{}, depthCut_{}, depthInst_{}, sky_{}, tonemap_{}, upscale_{}, edge_[2]{}, tvCam_{};
    int tvFrame_ = 0;
    Texture2D skyTex_{}, specTex_{};
    Vector3 sh_[9]{};
    Sun skySun_{};
    Vector3 fogColor_{0.6f, 0.7f, 0.8f};
    bool hasSun_ = false;
    Mesh cube_{};
    Camera3D cam_{};
    Matrix view_{}, proj_{};
    // The scene's programs. Only cut-outs may discard: without that the depth test can run (and write) before the shader.
    enum Prog { kSolid, kInstanced, kCut,
#if defined(RR_ES3)
                kLand, kRoad, kCar, kPlain,  // (kSolid is then what is left: see kKinds)
#endif
                kProgs };
    struct Locs {
        int mvp, model, normalMat, viewPos, lightVP, sunDir, sunColor, sh, skyYaw, fog, exposure, specMax;
        int layerScale, tint, layerTint, depthBias, alphaCut, translucency, vertexTint, roughMul, metalMul, normalStrength, clearcoat, ccRough, ground, layerMean, landParams, layers, decal, shadowDeepen;
        int tex[9], shadow[kCascades], spec, skyMap, blob, blobTilt, blobCount, a2c, fogColor, detile, grime, weathering, colorMap, colorMapRect, colorMapRange, useColorMap, ormMap;
        int carShadow;
        int trackMap, trackMapRect, trackMapY, wet, weatherTime, floodFill, glow, glowRect, glowGain, shadeColour, lightPos, lightCol, lightCount, blobTint;
    } L_[kProgs]{}, Lw_[kProgs]{};  // by Prog, then the same with weather
    Shader pbr_[2][kProgs]{};     // plain, and with weather
    void loadScenePrograms(bool weather);
#if defined(RR_ES3)
    bool warm_[2] = {};
    struct Programs { Shader pbr[2][kProgs]{}; Locs plain[kProgs]{}, wet[kProgs]{}; bool warm[2] = {}; };
    std::map<std::string, Programs> labPrograms_;  // (gfx::lab.shader)
    std::string labNow_;
    void useLab();
    void warmPrograms();
#endif
    bool weatherOn_ = false;       // this frame's programs
    void lookUp(Shader& s, Locs& l);
    // What each of the scene programs was last given, so that a draw only sends what changed.
    struct ProgState { bool frame = false, haveMat = false; int blobs = -1; Material mat; } st_[kProgs];
    unsigned bound_[16] = {};   // textures on the scene's slots since beginScene (slot 0 is always rebound)
    void frameUniforms(const Locs& l);
    struct DepthLocs { int mvp = -1, alphaCut = -1, uvScale = -1; } dl_, dlCut_, dlInst_;
    void bindMaterial(const Material& mat, Prog prog, Matrix model, Matrix mvp);
    void unbindMaterial(const Material& mat);
    void createTargets();
    void freeTargets();
};

// Mesh helpers: build meshes of any size as 16-bit indexed chunks.
struct Vertex {
    Vector3 p, n;
    Vector4 t;      // tangent (xyz) and bitangent sign (w)
    Vector2 uv;
    Vector2 uv2;    // second UV set (baked lighting, later)
    unsigned char c[4] = {255, 0, 0, 255};  // layer weights rgb, ambient occlusion a
};

class MeshBuilder {
public:
    // Adds a vertex and returns its index in the current chunk.
    int add(const Vertex& v);
    void tri(int a, int b, int c);
    // Starts a new chunk when fewer than `needed` vertices fit in the current one;
    // returns true when it did (indices restart at 0).
    bool reserve(int needed);
    std::vector<Mesh> build();  // uploads; the builder is left empty
    int vertexCount() const { return (int)v_.size(); }
    int chunk() const { return chunk_; }  // changes whenever a new chunk starts


private:
    struct Chunk { std::vector<Vertex> v; std::vector<unsigned short> i; };
    std::vector<Chunk> done_;
    std::vector<Vertex> v_;
    std::vector<unsigned short> i_;
    int chunk_ = 0;
    void flush();
};

// Tangents from positions, UVs and normals of an indexed triangle list (in place).
void computeTangents(std::vector<Vertex>& v, const std::vector<unsigned short>& idx);

}  // namespace gfx
