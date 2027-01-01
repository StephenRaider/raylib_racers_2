#pragma once
// The 3D track: road, kerbs, paint, barriers, pit lane and the terrain around them,
// built from an rr::Track (its heights and banking) and drawn with gfx::Renderer.
#include <array>
#include <functional>
#include <string>
#include <vector>

#include "gfx.hpp"
#if defined(RR_ES3)
#include "hidden.hpp"
#endif
#include "occluders.hpp"
#include "track.hpp"

class TrackScene {
public:
    // placed: called when the ground and occluders() are final, before the meshes have gone to the graphics card.
    bool build(const rr::Track& track, const std::string& assetsDir, unsigned seed, std::string* err, const std::function<void()>& placed = {});
    void setReach(float near, float far, float trees = 1) { nearReach_ = near, farReach_ = far, treeReach_ = trees; }
    void leaveOutTrees(bool yes) { noTrees_ = yes; }
    void unload();

    // slice of slices: the far cascade is drawn a part at a time (gfx::Renderer::beginFarShadows)
    void drawShadows(gfx::Renderer& r, int slice = 0, int slices = 1) const;
    std::vector<BoundingBox> casterBoxes() const;  // boxes round everything that drawShadows() can draw
    // A height no ground within `reach` metres of this spot is below.
    float lowestGround(Vector3 at, float reach) const;
    void draw(gfx::Renderer& r) const;
    // See-through meshes (fences): blended, no depth writes, so they go over the sky and the cars. Call after both.
    void drawCutouts(gfx::Renderer& r) const;

    // ---- night and rain (atmosphere.cpp); nothing here is built until it is first asked for
    // Floodlights on or off: their masts (beside stretches the venue has no lamp posts on) and lit heads.
    void setLamps(bool on, const std::function<bool(Vector3 foot, float top)>& inTheWay = {});
    const std::vector<Vector3>& smallLamps() const { return smallLamps_; }  // the low ones behind the barriers, likewise
    const std::vector<Vector3>& lampHeads() const { return lampHeads_; }  // after setLamps(true)
    // The ground from above: r floodlight, g racing line, b where water collects, a road height.
    struct GroundMap {
        unsigned tex = 0;
        Vector4 rect{0, 0, 1, 1};  // x0, z0, 1 / width, 1 / depth
        Vector2 y{0, 1};           // lowest height, range
        int w = 0, h = 0;
        std::vector<unsigned char> px;     // the whole picture, until the lamps are built and their light is in it
        std::vector<unsigned char> flood;  // the r channel, for light on things that are not meshes
        float floodAt(float x, float z) const;
    };
    const GroundMap& groundMap();

    // World position (y up) of the road surface at track distance s, lateral offset (+ left), plus up.
    Vector3 roadPoint(float s, float lateral, float up = 0) const;
    // Terrain (or road) height under a world x, z.
    float groundHeight(float x, float z) const;
    Vector3 centre() const { return centre_; }
    float extent() const { return extent_; }
    const rr::Track& track() const { return own_; }  // the scene's own copy
    // Everything that stands beside the track, for the cameras' line of sight.
    const Occluders& occluders() const { return occluders_; }

#if defined(RR_ES3)
    // What the land hides (hidden.hpp): used unless told otherwise; a bake writes the file instead, at the next build().
    void useHidden(bool yes) {
        if (yes != useHidden_)
            for (const TreeType& t : treeTypes_) t.look[0].valid = t.look[1].valid = false;
        useHidden_ = yes;
    }
    static std::string bakeHiddenTo;

private:
    mutable HiddenMap hidden_;
    HiddenMap::Land land_;
    bool useHidden_ = true;
    mutable bool hiding_ = false;  // this frame's camera is on a known stretch
    void findHidden(const std::string& file);
    // The one question for the colour pass (never the shadows): a box that cannot be seen.
    bool hides(Vector3 c, Vector3 h, bool flat = false) const { return hiding_ && hidden_.hides(c, h, flat); }
    // For trees, whose gathering is kept for a while: hidden from the next stretches too.
    bool treeHidden(Vector3 c, Vector3 h) const { return hiding_ && hidden_.hidesAround(c, h); }
    mutable int stretch_ = -1;     // that stretch
#else
    bool hides(Vector3, Vector3, bool = false) const { return false; }
#endif

private:
    rr::Track own_;  // a copy: the scene outlives the race it was built for (a restart brings a new one)
    const rr::Track* tr_ = nullptr;
    Occluders occluders_;
    void findOccluders();
    // For weaker graphics chips: how far the full trees and the fine ground reach, and the far trees (1: as built).
    float nearReach_ = 1, farReach_ = 1;
    float treeReach_ = 1;  // phones: the distances at which trees get simpler, times this
    bool noTrees_ = false;
    struct Part {
        std::vector<Mesh> meshes;        // as built; finishPart() moves them into geo (except the cutouts')
        std::vector<BoundingBox> boxes;  // one per mesh, for culling
        std::vector<Mesh> lod;           // optional coarser copies of meshes, used past lodDist
        gfx::StaticMesh geo, geoLod;     // the same, one group per mesh
        float lodDist = 0;
        gfx::Material mat;
        bool shadows = true;
        unsigned alphaTex = 0;           // cut-out shadows (leaves)
        float maxDist = 0;               // > 0: not drawn further off than this, nor in the far shadows
        bool late = false;               // drawn after the trees (blended: painted ground)
        bool cutout = false;             // drawn by drawCutouts() (fence mesh)
        bool night = false;              // drawn only while the lamps are on
        int kind = gfx::Lab::PROPS;      // (to leave out some of it: gfx::lab.hide)
    };
    std::vector<Part> parts_;
    int kind_ = gfx::Lab::PROPS;         // what the parts being built are
    static bool leftOut(const Part& p) { return gfx::lab.hide >> p.kind & 1; }
    gfx::TextureSet tarmac_, asphaltWorn_, concrete_, turf_, gravel_, earth_, metal_;
    bool lampsOn_ = false, lampsBuilt_ = false;
    void poolLight();
    std::vector<std::array<Vector3, 2>> lightStrips_;  // on the roofs of stands and the pit building
    std::vector<Vector3> smallLamps_;
    std::vector<Vector3> lampHeads_;     // the venue's lamp posts, then the masts of buildLamps()
    void buildLamps(const std::function<bool(Vector3 foot, float top)>& inTheWay);
    GroundMap groundMap_;
    std::vector<float> racingLine() const;  // lateral offset at each centreline sample
    static void finishPart(Part& p);     // boxes for culling; drops the CPU copies
    Texture2D treeAtlas_{};
    gfx::TextureSet foliage_, rubber_;
    Texture2D colorNear_{}, colorFar_{};  // baked ground cover (earth, gravel) for the distance

    // Trees are instanced: per species one mesh for the whole tree up close, one of two
    // crossed pictures for further out and a plain one for the shadow maps, placed per 96 m tile so whole
    // tiles cull together. Instance matrices are gathered and uploaded each pass.
    struct TreeType {
        Mesh lod[6]{};  // near, far, shadow; phones: half the cards, one flat picture, a third of the cards
        bool bush = false;
        float radius = 0.3f;  // of the crown, for a tree 1 m tall
        int total = 0;
        unsigned vbo[3][4] = {};  // per pass (colour, near shadows, far shadows) and level of detail
        mutable int held[3][4] = {};                 // instances in them
        mutable unsigned long long key[3] = {};      // which tiles those are
#if defined(RR_ES3)
        // The camera the trees of pass 0 were gathered for, [0] up close and [1] the flat ones far off.
        struct Look { bool valid = false; Vector3 at{}; Matrix view{}; Vector2 angles{}; float near = 0, far = 0; int stretch = -1; };
        mutable Look look[2];
        mutable unsigned small[3][5] = {};           // the buffers, and what they have room for
        mutable int room[3][5] = {}, count[3][5] = {};
#endif
    };
    std::vector<TreeType> treeTypes_;
    struct TreeTile {
        BoundingBox box{};
        BoundingBox lodBox{};                   // of the 96 m tile it is a quarter of, whose distance picks the detail
        std::vector<std::vector<Matrix>> inst;  // per tree type
        std::vector<std::vector<gfx::SmallInstance>> small;  // phones: these, once the matrices have served
    };
    std::vector<TreeTile> treeTiles_;
    gfx::Material treeMat_;
    mutable std::vector<Matrix> gather_[4];
    void drawTrees(gfx::Renderer& r, int pass, int slice = 0, int slices = 1) const;
#if defined(RR_ES3)
    void packTrees();
    void fillTrees(const TreeType& tt, int pass, int level, const std::vector<gfx::SmallInstance>& v) const;
    void drawTreesNear(gfx::Renderer& r) const;
    mutable std::vector<gfx::SmallInstance> pick_[5];
    mutable std::vector<std::pair<float, int>> close_, wide_;  // (distance, tile)
#endif
    mutable std::vector<std::pair<int, int>> seen_;      // (flags, tile), scratch
    mutable gfx::Ranges ranges_[2], band_[4];            // scratch: full and coarse; by distance
    template <class In> void gather(const Part& p, float maxDist, Vector3 cam, bool coarse, bool byDistance, int slice, int slices, In in) const;
    mutable std::vector<int> order_;                     // parts_ as they are drawn: what hides most first, the ground last

    // terrain heights, for groundHeight(): a fine grid near the track and a coarse one beyond
    struct Grid {
        float x0 = 0, z0 = 0, step = 1;
        int nx = 0, nz = 0;
        std::vector<float> h;
        bool inside(float x, float z) const;
        float at(float x, float z) const;  // bilinear
    };
    Grid nearGrid_, farGrid_;
    Vector3 centre_{};
    float extent_ = 500;

    // nearest centreline sample to a plan-view point (spatial hash over the samples)
    float cell_ = 24.0f;
    float hx0_ = 0, hy0_ = 0;
    int hw_ = 0, hh_ = 0;
    std::vector<std::vector<int>> hash_;
    std::vector<int> hashGap_;  // how many rings of cells round each one are empty
    int nearest(rr::Vec2 p, float maxDist, float* dist) const;

    // Where the rubber lies, for the picture only: a racing line worked out from the track's shape (the smoothest path
    // between its edges) and the speeds it allows. Per centreline sample: the line's lateral offset (+ left), how much
    // rubber (0..1), how hard cars brake there (0..1), and how much they run wide over the left and right edge (0..1).
    struct Groove { float lat = 0, rubber = 0, brake = 0, wide[2] = {0, 0}; };
    std::vector<Groove> groove_;
    gfx::Material landMat_;  // the terrain's, for the strips that join it
    void findGroove();
    void buildRoad(unsigned seed);
    void buildTerrain(unsigned seed);
    void buildTrees(const std::string& assetsDir, unsigned seed);
    void buildProps(const std::string& assetsDir);
    // What the track file's "feature" lines ask for beside the track (track_features.cpp): tyre walls, catch
    // fences, marshal posts, grandstands, buildings, footbridges, hoardings, distant skylines.
    void buildFeatures(const std::string& assetsDir);
    // The trackside kit (venue.cpp): stands with their crowds, hoardings, fences, gantries, the pit building...
    // Built from the "feature" lines of the track file and of assets/venues/<slug of the track's name>.venue
    // (docs/visual_overhaul/VENUES.md), plus a few defaults every track gets.
    std::vector<rr::Track::Feature> features_;  // the track file's lines, then the venue file's, then the defaults
    std::vector<std::string> treeLines_;  // the venue file's "trees" lines (without that word), for buildTrees()
    // The venue file's "style" lines: what makes this circuit look like itself (VENUES.md). Empty: the usual.
    struct Style {
        std::vector<Vector3> kerbs;           // paint tints of the blocks, in turn (red, white)
        std::vector<int> runoff;              // colours (venue.cpp's kColours) of the bands behind the kerbs where cars run wide
        std::vector<float> grass;             // dry, farmland, long: the terrain's landParams
        std::vector<float> turf;              // r g b: the grass itself
        int buildings = 0;                    // 2: the weathered buildings of buildings.cpp
        int pits = 0;                         // which look the pit building has then (kPits in venue.cpp)
    } style_;
    bool parseStyle(const std::string& line);  // (without the word "style"); false: not understood
    void loadVenue(const std::string& assetsDir);
    void buildVenue(const std::string& assetsDir);
    gfx::TextureSet venueAtlas_, venueFence_;
    gfx::TextureSet wallBrick_, wallPlaster_, wallClad_, wallStone_, wallRibbed_, roofTiles_;  // (only loaded for style buildings 2)
    void buildVenueB();  // venue_b.cpp: palms, vines, village, offices, leaf roofs, light towers
    // The one clearance rule for everything placed beside the track: the point is at least `margin` beyond the barrier
    // of the nearest stretch of track (whichever that is), and not in the pit building.
    bool clearOf(rr::Vec2 p, float margin) const;
    // How far beyond the barrier a feature's footprint reaches (false: it takes no ground trees could stand on).
    static bool featureFootprint(const rr::Track::Feature& f, float* from, float* to);
    // Whether a stand, a building, a road... of the feature lines covers this spot (no trees there).
    bool builtUpon(float s, int side, float beyondBarrier, bool skipRepeated = false) const;
    // The last "forest" line covering this spot: how far behind the barrier its trees start (m; -1 when the line does
    // not say) and how many of them are broadleaved park trees (0..1).
    void forestStyle(float s, int side, float* setback, float* park) const;
    // The first feature of this kind that covers track distance s on that side (+1 left, -1 right).
    const rr::Track::Feature* featureAt(const char* kind, float s, int side) const;
    // 0..1: how much the "forest" and "clearing" lines push the woodland here (-1: they say nothing).
    float forestBias(float s, int side) const;
    Texture2D skylineTex_{};
    gfx::TextureSet skyline_;
    // The paddock: pit garages along the pit lane.
    bool garagesAt(float s) const;     // pit side, along the pit lane
    // How far out (lateral, from the centreline) the ground stays level with the track
    // before blending into the land: the barrier, or the paddock and grandstand behind it.
    float flatUntil(float s, int side, float halfWidth) const;
    // How far the paddock behind the garages reaches (m, up to 45) at each centreline sample: less where another part
    // of the track is close behind it (a hairpin's inside), so the slab never hangs over a road at another height.
    std::vector<float> pitReach_;
    float pitReach(float s) const { return pitReach_.empty() ? 45.0f : pitReach_[tr_->indexAt(s)]; }
    // 0..1: how much a plan-view point lies in a conifer plantation (before keeping clear of the track)
    float plantation(rr::Vec2 p) const;
    unsigned seed_ = 1;
};
