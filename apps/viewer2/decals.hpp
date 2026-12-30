#pragma once
// RR2's drawing of the viewer's track effects (apps/viewer/effects.*) on the PBR renderer: the rubber on the
// racing line, skid marks, tyre tracks in the grass and gravel, and the dust and clods thrown up, as lit,
// alpha-blended decals over the track and billboards in the air.
#include <vector>

#include "effects.hpp"
#include "gfx.hpp"
#include "race.hpp"

class Decals {
public:
    ~Decals() { release(); }
    void release();  // frees the meshes and textures (needs the GL context)
    // Between gfx::Renderer::beginScene and endScene, after the opaque scene.
    void draw(gfx::Renderer& gr, const Effects& fx, const rr::Race& race, Vector3 camPos);

private:
    void init();
    // Marks in blocks of kBlock, in the order they lie in the list (a ring): only the blocks that changed are built again.
    static constexpr size_t kBlock = 200;
    struct Block {
        std::vector<Mesh> meshes;
        BoundingBox box{};
        std::vector<Effects::Mark> of;  // what it was built from
    };
    void buildMarks(const std::vector<Effects::Mark>& marks, std::vector<Block>& out);
    void drawMarks(gfx::Renderer& gr, const std::vector<Block>& blocks, const gfx::Material& mat);
    void unload(std::vector<Mesh>& m);

    bool ready_ = false;
    gfx::TextureSet flat_{}, puff_{};
    gfx::Material matRubber_, matMarks_, matTracks_, matDust_;
    std::vector<Block> skids_, tracks_;
    unsigned skidVer_ = ~0u;
    int skidAge_ = 0;
    struct Chunk {
        std::vector<Mesh> meshes;
        BoundingBox box{};
        std::vector<Vector3> pos;  // the corners, once
        std::vector<float> cell;   // the opacities it was built from
    };
    void buildRubber(Chunk& ch, int c0, const rr::Race& race, const rr::TrackRubber& rub);
    std::vector<Chunk> rubber_;
    const rr::Race* race_ = nullptr;
    int rubberNext_ = 0;
};
