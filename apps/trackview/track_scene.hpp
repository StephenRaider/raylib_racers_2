#pragma once
// The 3D track: road, kerbs, paint, barriers, pit lane and the terrain around them,
// built from an rr::Track (its heights and banking) and drawn with gfx::Renderer.
#include <string>
#include <vector>

#include "gfx.hpp"
#include "track.hpp"

class TrackScene {
public:
    bool build(const rr::Track& track, const std::string& assetsDir, unsigned seed, std::string* err);
    void unload();

    void drawShadows(gfx::Renderer& r) const;
    void draw(gfx::Renderer& r) const;

    // World position (y up) of the road surface at track distance s, lateral offset (+ left), plus up.
    Vector3 roadPoint(float s, float lateral, float up = 0) const;
    // Terrain (or road) height under a world x, z.
    float groundHeight(float x, float z) const;
    Vector3 centre() const { return centre_; }
    float extent() const { return extent_; }

private:
    const rr::Track* tr_ = nullptr;
    struct Part {
        std::vector<Mesh> meshes;
        std::vector<BoundingBox> boxes;  // one per mesh, for culling
        std::vector<Mesh> lod;           // optional coarser copies of meshes, used past lodDist
        float lodDist = 0;
        gfx::Material mat;
        bool shadows = true;
        unsigned alphaTex = 0;           // cut-out shadows (leaves)
        float maxDist = 0;               // > 0: not drawn further off than this, nor in the far shadows
        bool late = false;               // drawn after the trees (blended: fence mesh)
    };
    std::vector<Part> parts_;
    gfx::TextureSet tarmac_, asphaltWorn_, concrete_, turf_, gravel_, earth_, metal_;
    Texture2D treeAtlas_{};
    gfx::TextureSet foliage_, rubber_;
    Texture2D colorNear_{}, colorFar_{};  // baked ground cover (earth, gravel) for the distance

    // Trees are instanced: per species one mesh for the whole tree up close, one of two
    // crossed pictures for further out and a plain one for the shadow maps, placed per 96 m tile so whole
    // tiles cull together. Instance matrices are gathered and uploaded each pass.
    struct TreeType {
        Mesh lod[3]{};  // near, far, shadow
        bool bush = false;
        float radius = 0.3f;  // of the crown, for a tree 1 m tall
        int total = 0;
        unsigned vbo[3][2] = {};  // per pass (colour, near shadows, far shadows) and level of detail
    };
    std::vector<TreeType> treeTypes_;
    struct TreeTile {
        BoundingBox box{};
        std::vector<std::vector<Matrix>> inst;  // per tree type
    };
    std::vector<TreeTile> treeTiles_;
    gfx::Material treeMat_;
    mutable std::vector<Matrix> gather_[2];
    void drawTrees(gfx::Renderer& r, int pass) const;
    const Mesh& pick(const Part& p, size_t i, Vector3 cam, bool coarse) const;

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
    void loadVenue(const std::string& assetsDir);
    void buildVenue(const std::string& assetsDir);
    gfx::TextureSet venueAtlas_, venueFence_;
    void buildVenueB();  // venue_b.cpp: palms, vines, village, offices, leaf roofs, light towers
    // The one clearance rule for everything placed beside the track: the point is at least `margin` beyond the barrier
    // of the nearest stretch of track (whichever that is), and not in the pit building.
    bool clearOf(rr::Vec2 p, float margin) const;
    // How far beyond the barrier a feature's footprint reaches (false: it takes no ground trees could stand on).
    static bool featureFootprint(const rr::Track::Feature& f, float* from, float* to);
    // Whether a stand, a building, a road... of the feature lines covers this spot (no trees there).
    bool builtUpon(float s, int side, float beyondBarrier) const;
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
