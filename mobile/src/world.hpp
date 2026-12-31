#pragma once
// The track as meshes: road, kerbs, run-off, walls, trees and the sky.
#include <memory>
#include <vector>

#include "env.hpp"
#include "gfx.hpp"
#include "track.hpp"

// Sim plan (x forward, y left, z up) to the renderer (x, y up, -z).
inline Vector3 toWorld(rr::Vec2 p, float h) { return {p.x, h, -p.y}; }

class World {
public:
    ~World();
    bool load(const std::string& trkPath, std::string* err);
    void build(const EnvLook& env);  // (re)builds every mesh with the weather's colours
    void draw(Vector3 cam, LitShader& sh, const EnvLook& env);
    void drawSky(Vector3 cam, LitShader& sh);
    rr::Track track;

private:
    struct Chunk {
        Model road{}, ground{};
        Vector3 centre{};
        float radius = 0;
        bool hasRoad = false, hasGround = false;
    };
    void freeMeshes();
    std::vector<Chunk> chunks_;
    Model sky_{};
    bool hasSky_ = false;
};
