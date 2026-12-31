// The weathered buildings of a venue ("style buildings 2" in its .venue file): brick, render, cladding and tiled roofs of
// their own materials (Material::weathering), and windows made of single panes instead of one repeated picture of a row
// of them. Called by the kits in venue.cpp and venue_a.cpp; drawing only.
#pragma once
#include "gfx.hpp"

namespace buildings {

struct Col { float r, g, b; };  // linear albedo

// brick .. panel: vertex colour times the texture's grain (panel: smooth sheets, kept cleaner than the rest); pane: window glass, its vertex colour what is behind it;
// lit: the same, shining when the lamps are on; thin: posts, frames and gutters, not drawn far off.
struct Sink { gfx::MeshBuilder *brick = nullptr, *plaster = nullptr, *tiles = nullptr, *stone = nullptr, *ribbed = nullptr, *clad = nullptr, *panel = nullptr, *pane = nullptr, *lit = nullptr, *thin = nullptr; };

// An object's axes: x along the track, y up, z away from it.
struct Frame {
    Vector3 o, x, z;
    Vector3 at(float px, float py, float pz) const { return {o.x + x.x * px + z.x * pz, o.y + py + x.y * px + z.y * pz, o.z + x.z * px + z.z * pz}; }
};

// One side of a building: x along it, y up, and how far out from it. uo, vo: where its texture starts.
struct Face {
    Vector3 o, u, n;
    float uo = 0, vo = 0;
    Vector3 at(float x, float y, float out) const { return {o.x + u.x * x + n.x * out, o.y + u.y * x + y + n.y * out, o.z + u.z * x + n.z * out}; }
};

void rect(gfx::MeshBuilder& mb, const Face& f, float x0, float x1, float y0, float y1, float out, Col c, float aoLow = 1, float aoHigh = 1);
// something flat standing out from the wall, from out0 to out1
void slab(gfx::MeshBuilder& mb, const Face& f, float x0, float x1, float y0, float y1, float out0, float out1, Col c, float ao = 1);
// a stretch of wall whose lowest metre is dirtier
void wall(gfx::MeshBuilder& mb, const Face& f, float x0, float x1, float y0, float y1, Col c);
// a row of panes about `pane` m wide in a frame; each reflects a little differently, some have their blinds down
void glazing(const Sink& k, const Face& f, float x0, float x1, float y0, float y1, float out, float pane, Col frame, int seed, float lit, float blinds = 0.3f);
// a single window with its frame, bars and sill
void window(const Sink& k, const Face& f, float x, float y, float w, float h, int nx, int ny, Col frame, int seed, float lit = 0.25f);
void door(const Sink& k, const Face& f, float x, float y, float w, float h, Col c, Col frame);
void box(gfx::MeshBuilder& mb, const Frame& f, float x0, float x1, float y0, float y1, float z0, float z1, Col c, float ao = 0.75f);
void beam(gfx::MeshBuilder& mb, Vector3 a, Vector3 b, float w, Col c);

// front at z 0. style 0: half-timbered and rendered, slate roofs; 1: stone cottages; 2: a seaside town, brick; 3: a timber
// hut of the mountain rescue; 4: a village of the south-east, painted render under clay tiles
void house(const Sink& k, const Frame& f, int style, float w, float d, float h, int seed);
void church(const Sink& k, const Frame& f, int style, int seed);  // in the material of those houses
void hall(const Sink& k, const Frame& f, float w, float d, float h, int seed);  // a long old building of several storeys
void office(const Sink& k, const Frame& f, float w, float d, int floors, int seed);  // w, d: half its sides, round the frame
void hangar(const Sink& k, const Frame& f, float w, float d, float h, int seed);  // w: half its width
void controltower(const Sink& k, const Frame& f, float H);
void cone(gfx::MeshBuilder& mb, Vector3 centre, float r, float h, Col c);  // a round tower's roof
void toilets(const Sink& k, const Frame& f, int n, int seed);
void lighthouse(const Sink& k, const Frame& f, float H);
void cabin(const Sink& k, const Frame& f, int seed);
void container(const Sink& k, const Frame& f, int seed);
void motorhome(const Sink& k, const Frame& f, float drop, Col team, int seed);

}  // namespace buildings
