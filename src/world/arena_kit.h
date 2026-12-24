#pragma once
// Private to src/world: what the arena authors share. Floors go through floorX(), so that arenaFloorHeight() knows them.
#include "world/arena.h"
#include "world/kit.h"

// Accepts an Xform or {position, rotation}, but not three floats, so vis(m, {x, y, z}) means a position.
struct Place {
    Xform x;
    Place(const Xform& q) : x(q) {}
    Place(Vector3 p, Quaternion q) : x{p, q} {}
};
struct ArenaMaker {
    std::shared_ptr<ArenaDef> a = std::make_shared<ArenaDef>();
    CpuMesh& v;                                  // static visual
    Rng r;
    std::vector<ArenaCollider> floors;
    struct Disc { float x, z, r; };
    std::vector<Disc> taken;                     // areas that must stay free of random obstacles

    ArenaMaker(uint16_t id, uint32_t seed, const char* name, float radius, Vector3 light, int paper);
    std::shared_ptr<const ArenaDef> finish();

    // --- placing ---
    void vis(const CpuMesh& m) { v.append(m); }
    void vis(const CpuMesh& m, const Place& p) { v.append(m, p.x); }
    void vis(const CpuMesh& m, Vector3 p, float yaw = 0) { v.append(m, mk::at(p, yaw)); }
    void colBox(const Xform& x, Vector3 half) { a->colliders.push_back({ArenaCollider::BOX, x, half, nullptr}); }
    void colCyl(Vector3 base, float rad, float h) { a->colliders.push_back({ArenaCollider::CYLINDER, mk::at(base + Vector3{0, h * .5f, 0}), {rad, h * .5f, rad}, nullptr}); }
    void colMesh(const CpuMesh& m, const Xform& x = {}) { a->colliders.push_back({ArenaCollider::MESH, {}, {}, std::make_shared<CpuMesh>(mk::moved(m, x))}); }
    void solid(const CpuMesh& m, const Xform& x);      // visual + box collider around the mesh's local bounds
    void prop(PropType t, Vector3 p, float yaw = 0, float scale = 1, float phase = 0);
    void block(float x, float z, float rad) { taken.push_back({x, z, rad}); }
    // Random free spot inside the arena; keeps `rad` + 0.75 m clear of everything placed so far and rings minR..maxR from the centre.
    bool spot(float rad, float minR, float maxR, Vector3& out);
    void enemy(float x, float z);
    void players(float z, float spacing = 1.5f);
    float ground(float x, float z) const;

    // --- floors ---
    void floorDisc(float R, float y, uint8_t surf, int rings, uint8_t shade = 128);          // sand/dirt/ice, flat
    void floorTilesRound(float r0, float r1, float y, float tile, bool collider = true);
    void floorTilesRect(float x0, float x1, float z0, float z1, float y, float tile, float missing = 0, bool collider = true);
    void floorHeight(float R, float cell, const std::function<float(float, float)>& h, uint8_t surf, const std::function<float(float, float)>& shade);
    void platform(float x0, float x1, float z0, float z1, float y, float tile);              // raised, stone sides
    void stairs(Vector3 p, float yaw, float width, int n, float rise, float run);            // p = foot of the stairs, climbs toward local +Z

    // --- boundaries ---
    struct Gap { float ang, half; };             // radians
    void roundWall(float R, float depth, float blockLen, float course, const std::function<float(float)>& height, const std::vector<Gap>& gaps, float colliderH = 6);
    void wall(Vector3 p0, Vector3 p1, float h, float depth, float blockLen, float course, float ragged = 0, bool collider = true);   // inner face on the line, body to the left of p0 -> p1
    void gate(Vector3 p, float yaw, float w, float h, bool portcullis = true);                // opening faces local +Z, solid

    // --- backdrop ---
    void mountains(float R0, float hMin, float hMax, uint8_t shade, float base = -3, float from = 0, float to = 2 * PI);
    void sun(Vector3 dir, float dist, float size, int rays, bool glow, bool crescent = false);
    void castle(Vector3 p, float yaw, float s);
    void spruces(int n, float R0, float R1, float hMin, float hMax, float y = 0);
    void ground(float R0, float R1, float y, uint8_t surf, uint8_t shade);                     // ring around the arena
};
