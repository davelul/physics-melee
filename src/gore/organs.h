#pragma once
// Loose pieces: organs, bone chips, armour shards. Ellipsoid rigid bodies with a jiggling linear deformation.
#include "gore/organ_mesh.h"
#include "gore/blood.h"

struct Organ {
    bool on = false, asleep = false;
    OrganKind kind = OG_CHUNK;
    uint8_t variant = 0, generation = 0;
    bool own = false;                 // shape is unique to this slot (sliced organ, armour shard)
    OrganShape shape;
    Vector3 p{}, v{}, w{};
    Quaternion q{0, 0, 0, 1};
    float scale = 1, age = 0, quiet = 0, wetness = 0, bloody = .3f, trail = 0;
    float squash = 0, squashV = 0;    // compression along `up`
    Vector3 up{0, 1, 0}, sway{}, swayV{};
    bool touching = false;
    uint16_t actor = 0;
    float beat = 0;                   // heart: seconds of beating left
    float phase = 0;
    int rope = -1; uint32_t ropeGen = 0;   // hangs from the end of this rope
    uint32_t rev = 0, shapeRev = 0;
    CpuMesh def[OrganShape::PARTS];   // deformed copies, reused
    bool deformed = false;
    float defKey[4]{};                // last built deformation
    Vector3 defUp{};
};

struct Organs {
    static constexpr int MAX = 200;
    std::vector<Organ> o{MAX};
    Rng rng{5};
    int spawn(OrganKind k, int variant, Vector3 p, Quaternion q, Vector3 v, float scale, uint16_t actor);
    int spawnShape(OrganShape&& s, OrganKind k, Vector3 p, Quaternion q, Vector3 v, uint16_t actor);
    bool cut(int i, Vector3 n, float d, Vector3 kick);    // plane in the organ's own frame; false if it missed
    void clear() { for (auto& x : o) { x.on = false; } }
    void step(Organ& x, float h, const Ground& g, const BodyCol* bodies, int nb, Blood& blood);
    void draw(std::vector<ExtraDraw>& out);
    int count() const { int n = 0; for (auto& x : o) n += x.on; return n; }
private:
    int cursor = 0;
    int slot();
    void deform(Organ& x);
};
