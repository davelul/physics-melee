#pragma once
// Woodcut look: ink hatching on parchment, blood and innards are the only colour.
#include <memory>
#include "core/state.h"

struct ViewCam { Camera3D cam; Rectangle viewport; int player; };  // viewport in pixels of the backbuffer

// Anything drawn with the world shader outside GameState (organs, arena debris) goes through this list.
struct ExtraDraw { const CpuMesh* mesh; uint64_t key; uint32_t rev; Xform x; float scale; float bloody; Color tint; bool wet; };  // key identifies the mesh for GPU caching

struct BloodInstance { Vector3 pos; float size; Vector3 vel; float age; Color color; };  // airborne drop, drawn as stretched blob
struct DecalStamp { Vector3 pos, normal, dir; float size; uint32_t seed; Color color; };  // splat on static geometry (floor/walls), permanent

struct FrameInput {
    const GameState* st;
    float alpha;                             // 0..1 between prevX and x
    float time, dt;
    const std::vector<ExtraDraw>* extra;
    const std::vector<BloodInstance>* drops;
    const std::vector<DecalStamp>* newDecals; // stamped into the persistent blood map this frame
    float hurt[MAX_PLAYERS];                 // 0..1 vignette per player slot
};
// The five printings (ArenaDef::paper picks one, modulo the count).
struct Palette {
    const char* name;
    Vector3 paper, ink;
    Vector3 tone; float toneAmount;          // second woodblock; an absolute colour when `night`
    Vector3 fog; float fogDist;
    Vector3 blood;
    bool night;                              // white lines cut out of black
    float sky;                               // -1 light .. 2 heavy
};
const Palette& palette(int paper);

class Renderer {
public:
    Renderer(); ~Renderer();
    float progress();                             // how many of the shaders are compiled, 0..1; asking starts the work if needed (only browsers make us wait)
    bool ready() { return progress() >= 1; }
    void loadArena(uint16_t id, uint32_t seed);   // call when st.run.arena/seed changes
    void clearDecals();
    void draw(const FrameInput& in, const std::vector<ViewCam>& views);  // renders the 3D views to the current framebuffer
    // The bare parchment (with plate mark) for menus. Leaves raylib's 2D state intact.
    void drawPaper(int paper, float time);
    struct Settings { float renderScale = 1; bool shadows = true; int quality = 2; bool gore = true; } settings;
    struct Impl; std::unique_ptr<Impl> im;
};
