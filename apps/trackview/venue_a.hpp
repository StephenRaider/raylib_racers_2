// A few more trackside pieces for venue files (venue_a.cpp): sand dunes, village houses, airfield hangars and control
// tower, camp sites, dry-stone walls, wind turbines and masts; and what fills the ground beyond the fences (lanes, worn patches,
// banks, ponds, yards of vehicles) and one landmark a circuit. Called by the kit in venue.cpp; drawing only.
#pragma once
#include <functional>
#include <vector>

#include "buildings.hpp"
#include "gfx.hpp"
#include "track.hpp"

namespace venue_a {

struct Sink { gfx::MeshBuilder *solid, *thin, *glass, *turf, *paint; buildings::Sink walls; };  // thin is not drawn far off; turf is matt; paint is blended onto the ground

struct Ctx {
    const rr::Track& track;
    std::function<Sink(float s)> at;                  // the builders of the stretch at s
    std::function<float(rr::Vec2)> ground;
    std::function<bool(rr::Vec2, float)> clear;       // at least so far beyond every barrier
    std::function<bool(Vector3)> built;               // whether a stand, a road, trees... have taken this spot
    std::vector<Vector4>* taken;                      // where single vehicles, cabins... stand already, w their radius
    // a spectator (sitting on the ground or standing), in the colours of its picture times the tint
    std::function<void(Vector3 p, Vector3 look, bool sitting, float r, float g, float b, int seed)> person;
};

bool isKind(const std::string& kind);
// How far beyond the barrier the piece reaches (no trees there); false when it takes no ground near the track.
bool footprint(const rr::Track::Feature& f, float* from, float* to);
void build(const Ctx& ctx, const rr::Track::Feature& f, int side, bool weathered);  // weathered: the buildings of buildings.hpp

}  // namespace venue_a
