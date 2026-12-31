#pragma once
// The eleven 2013 cars: models, wheels and team names.
#include <map>
#include <string>
#include <vector>

#include "gfx.hpp"
#include "raylib.h"

struct CarInfo {
    std::string id;     // f1_2013_01
    std::string team;   // from car.json
    Color colour{200, 200, 200, 255};
    bool present = false;
};

class CarLibrary {
public:
    void init(const std::string& assetsDir);
    int count() const { return (int)infos_.size(); }
    const CarInfo& info(int i) const { return infos_[i]; }
    // Draws car `i` with `base` mapping the model's frame (+Z forward, +X left, +Y up, origin on the ground at
    // the wheelbase centre) into the world.
    void draw(int i, const Matrix& base, float steer, float wheelRot, LitShader& sh);
    void trim(int keep);   // unloads all but the car `keep` (call after changing car)
    float wheelbaseHalf(int i) const;  // not used for physics, only the model's hubs
    bool loaded(int i) const { return slots_.count(i) > 0; }

private:
    struct Hub { float x, y, z; bool front; };
    struct Slot {
        Model body{}, flap{};
        Hub hubs[4]{};
        bool hasFlap = false;
    };
    Slot* get(int i);
    std::string dir_;
    std::vector<CarInfo> infos_;
    std::map<int, Slot> slots_;
    Model wheelFront_{}, wheelRear_{};
    bool wheelsLoaded_ = false;
};
