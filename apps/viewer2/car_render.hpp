#pragma once
// A car of the 2013 pack (assets/cars/<id>: body.glb, wheel_front.glb, wheel_rear.glb,
// car.json) drawn with the PBR renderer: clear-coat paint, rubber tyres, metal rims,
// front wheels that steer, and a body that rolls, pitches and heaves on its springs.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "gfx.hpp"
#include "race.hpp"
#include "raymath.h"

class TrackScene;

class CarRender {
public:
    struct Finish {           // the paint
        float metalness = 0.0f, roughness = 0.3f, clearcoat = 1.0f, clearcoatRoughness = 0.03f;
    };
    bool load(const std::string& dir, const Finish& paint, std::string* err);
    // Another car of the same model: shares this one's meshes and textures, has its own suspension.
    void shareFrom(const CarRender& src);
    bool isOwner() const { return owner_; }
    void unload();

    // Follows the car: wheels on the road, the body on its suspension. dt in seconds.
    void update(const rr::Car& car, const rr::Track& track, const TrackScene& scene, float dt);
    // The DRS flap (car.json "drs"): 0 closed, 1 fully open; it turns about its hinge by
    // up to drs.max_angle_deg. update() sets it from the simulated flap (CarState::drsFlap), so this is
    // only for a viewer without a race.
    void setDrsOpen(float open) { drsOpen_ = open < 0 ? 0 : open > 1 ? 1 : open; }
    bool hasDrs() const { return !drs_parts_.empty(); }
    // The team colour. With paint schemes in the model's folder (livery_design_NN.png and livery_number.png, from
    // tools/make_liveries.py): scheme number `scheme` in this colour, with a second colour, sponsors, bare carbon low down
    // and the race number. Without them the whole body in this colour and the parts that are dark in the model's own
    // paint plain black (livery_default.png and livery_mask.png). Does nothing when the folder has a livery.png of its own.
    // The finish of the bodywork's paint (this car only, even when it shares meshes with another).
    void setFinish(const Finish& f);
    bool ownFinish(Finish* f) const { return hasFinish_ ? *f = finish_, true : false; }  // (car.json may name the finish of its paint)
    void setPaint(Color c, int scheme = 0, int number = 0);
    void clearPaint();   // back to the model's own livery
    static Color secondColour(Color team);   // what goes with a team colour: white, black, navy or gold
    // The driver's helmet, overalls and gloves in the team's colours; the number picks the helmet's pattern.
    void setDriver(Color team, int number);
    // Paints the pictures for many cars at once, on all the processor's cores, for the setPaint() and setDriver() calls
    // that follow with the same arguments. (Without it those do it themselves, one after the other.)
    struct Wish { CarRender* car; bool painted; Color paint; int scheme; Color team; int number; };
    static void prepare(const std::vector<Wish>& wishes);
    // The tyre compound fitted (RR_TIRE_*, update() follows the car's): the lettering on the sidewall is
    // red on the softs, yellow on the mediums, white on the hards, green on intermediates (4) and blue
    // on wets (5), which also have a grooved tread.
    static int tyreLook(int compound);
    // Makes the sidewalls of the dry compounds now, instead of at the first pit stop (a dropped frame).
    void prepareTyres();
    void draw(gfx::Renderer& r) const;
    void drawShadow(gfx::Renderer& r) const;

    // The body's frame (after suspension): origin on the ground under the middle of the
    // wheelbase, x to the car's left, y up, z forward.
    Matrix body() const { return body_; }
    Vector2 roadTilt() const { return roadTilt_; }  // how the road under it climbs, per metre of x and of z
    Vector3 origin() const { return {body_.m12, body_.m13, body_.m14}; }
    Vector3 forward() const { return Vector3Normalize({body_.m8, body_.m9, body_.m10}); }
    Vector3 up() const { return Vector3Normalize({body_.m4, body_.m5, body_.m6}); }
    Vector3 left() const { return Vector3Normalize({body_.m0, body_.m1, body_.m2}); }
    float wheelbase() const { return wheelbase_; }
    // The rain light: the model's own panel on the rear crash structure (car.json: rain_light), body frame. The matrix
    // takes a panel 1 wide and 1 high, facing -z, onto it.
    Matrix rainLight() const { return MatrixMultiply(rainLight_, body_); }
    Vector3 rainLightAt() const { return Vector3Transform({0, 0, 0}, rainLight()); }
    Vector3 head() const { return head_; }   // the middle of the driver's helmet, body frame

private:
    struct Wheel { Vector3 hub; float radius; bool front, mirrored; };
    struct Part {
        Mesh mesh{}, coarse{};          // coarse: vertices within 2 cm merged, for cars a hundred pixels long or less
        Mesh rough{}, pair{};           // phones: within 5 cm; a wheel part's pair: that for both wheels of the axle, body frame
        gfx::Material mat;
        const gfx::TextureSet* set = nullptr;
        bool livery = false;            // wears the team paint
        unsigned char tyre = 0;         // wheel parts: 1 the sidewall (lettering), 2 the tread
    };
    std::vector<Part> body_parts_;
    std::vector<Part> steer_parts_;     // the steering wheel, turned about its column
    Vector3 steerHub_{-0.028f, 0.50f, 0.61f};  // body frame
    Vector3 steerAxis_{0.0f, 0.2f, 1.0f};
    Matrix steerM_ = MatrixIdentity();
    std::vector<Part> drs_parts_;       // the rear wing's flap, turned about its hinge
    Vector3 drsPivot_{0, 0, 0};         // body frame
    Vector3 drsAxis_{1, 0, 0};
    float drsMax_ = 0, drsOpen_ = 0;
    Matrix drsM_ = MatrixIdentity();
    std::vector<Part> wheel_parts_[2];  // front, rear (left-side wheel)
    // the same for the shadow maps: positions only, everything that moves together in one mesh
    enum { kBody, kSteer, kDrs, kWheelF, kWheelR, kHead, kSolids };  // (the driver but for the head goes with the body)
    std::vector<Mesh> solid_[kSolids], solidCoarse_[kSolids], solidRough_[kSolids];
    Mesh whole_{};                      // phones: all of solidRough_ in one, as it stands, body frame
    void makeWhole();
    Matrix atRest(const Wheel& w) const;
    static std::vector<Mesh> solidOf(const std::vector<Part>& parts, Mesh Part::*which);
    static void makeCoarse(std::vector<Part>& parts, float cell, Mesh Part::*to);
    std::vector<gfx::TextureSet*> sets_;
    std::vector<Model> models_;         // keep the glTF textures alive
    std::string liveryFile_;            // dir/livery.png, if there is one
    Texture2D liveryTex_{};
#if defined(RR_ES3)
    std::map<std::string, Texture2D> packed_;  // the models' pictures, where they are packed (gfx::packedTexture), by file
#endif
    // team paints: the model's paint and mask, and a texture set per colour made from them
    CarRender* origin_ = this;          // the car that owns the meshes (and these)
    Image paintBase_{}, paintMask_{};
    struct Paint { gfx::TextureSet* set = nullptr; int users = 0; };
    std::map<uint64_t, Paint> paintSets_;   // freed when the last car changes out of them
    uint64_t paintKey_ = 0;                 // the one this car wears (0: none)
    std::string dir_;
    Image design_{}, numberMap_{}, digits_{};  // the scheme used last, where the race numbers go, and their figures
    int designOf_ = -1;
    gfx::TextureSet* paintSet(uint64_t key, Color c, int scheme, int number);
    static uint64_t paintKey(Color c, int scheme, int number);
    Image loadDesign(int scheme) const;
    void loadNumbers();
    bool bakeScheme(Image& onto, const Image& design, Color c, int number) const;
    Image bakePaint(const Image& design, Color c, int number) const;
    std::map<uint64_t, Image> baked_;   // by prepare(), waiting for setPaint()
    void dropPaint();
    // the driver: head and body in one mesh with a small picture of its own per car, the hands on the wheel,
    // a forearm that follows each hand
    std::vector<Part> driver_parts_, head_parts_, hand_parts_, arm_parts_[2];
    // the head turns on the neck: into the corner ahead, against the forces, shaken by speed and bumps
    void moveHead(const rr::Car& car, const rr::Track& track, float dt);
    Matrix headM_ = MatrixIdentity();
    Finish finish_;
    bool hasFinish_ = false;
    float headYaw_ = 0, headPitch_ = 0, headRoll_ = 0, headTime_ = 0, rough_ = 0;
    Vector3 elbow_[2]{}, wrist_[2]{};
    Matrix armM_[2]{};
    Vector3 head_{-0.028f, 0.715f, 0.21f};
    gfx::TextureSet driverSet_{};
    Image driverPic_{}, driverOrm_{};   // drawn, not yet textures
    Image driverMask_{};                // the modelled driver's colour weights (none: home-made); the origin's
    void drawDriver(Color team, int number);
    void buildDriver(Vector3 lo, Vector3 hi);
    // tyre looks: 0 as modelled (yellow lettering), 1 soft, 2 hard, 3 inter, 4 wet
    int look_ = -1;
    std::string wheelFile_[2];          // the lettered sidewalls are shared by every model with the same wheels
    std::map<int, gfx::TextureSet*> tyreSets_;
    std::vector<Texture2D> tyreTex_;    // what those sets own (but for the sidewalls)
    gfx::TextureSet* tyreSet(int kind, int role, int look, const gfx::TextureSet* base);
    void setLook(int look);

    Wheel wheels_[4]{};                 // FL, FR, RL, RR
    float wheelbase_ = 3.45f, track_ = 1.45f;

    Matrix rainLight_ = MatrixMultiply(MatrixScale(0.09f, 0.12f, 1), MatrixTranslate(-0.018f, 0.36f, -2.40f));
    Matrix body_ = MatrixIdentity();
    Vector2 roadTilt_{};
    Matrix wheel_[4]{};
    // suspension: body pitch (+ nose down), roll (+ left side up), heave (m, + up),
    // each a damped spring chasing what the loads ask for
    float pitch_ = 0, roll_ = 0, heave_ = 0, vp_ = 0, vr_ = 0, vh_ = 0;
    bool first_ = true;
    bool owner_ = true;  // false: the meshes belong to the car this one shares them with
    int hint_ = -1;          // the track sample nearest the car; -1: not known yet
    rr::Vec2 lastPos_{};

    bool loadPart(const std::string& file, const Finish& paint, int liveryMaterial, std::vector<Part>* out, bool wheel,
                  float wheelRadius, std::string* err, std::vector<Part>* steerOut = nullptr, int steerMaterial = -1);
};
