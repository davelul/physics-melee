#pragma once
#include <deque>
#include <memory>
#include "anatomy/anatomy.h"
#include "render/gl.h"
#include "render/renderer.h"
#include "rogue/items.h"
#include "world/arena.h"

struct V4 { float x = 0, y = 0, z = 0, w = 0; };
inline V4 v4(Vector3 v, float w = 0) { return {v.x, v.y, v.z, w}; }

// std140 mirror of the Frame block in common.glsl
struct FrameBlock {
    float viewProj[16], view[16], shadowMat[16];
    V4 cam, sun, screen, paper, ink, tone, fog, blood, arena, right, up, fwd, focus;
};
enum DrawFlags { FL_ARMOR = 1, FL_WET = 2, FL_FROZEN = 4, FL_BURN = 8, FL_HERO = 16 };
struct DrawItem {
    const GpuMesh* mesh = nullptr;
    Matrix m{};
    Vector3 centre{}; float radius = 0;     // world bounds
    float objId = 0, lineId = 0, bloody = 0, seed = 0, clipY = 1e9f, bend = 0;
    V4 bind{0, 0, 0, -1}, scale{1, 1, 1, 0}, tint{};
    int flags = 0, player = -1;             // player slot that owns it (fades when the camera is close)
    float maxFade = 1, mood = 0, shut = 0;
    AnatShape anat{};
    const Piece* piece = nullptr;
    bool castShadow = true;
};
struct SpriteInst { Vector3 pos; float size; V4 axis; V4 par; };       // see sprite.vs.glsl
struct DropInst { Vector3 pos; float size; V4 vel; V4 col; };
struct SplatInst { Vector3 pos; float size; V4 nrm, dir, col; };
struct TrailVtx { Vector3 p; V4 uv; float seed; };
struct Flash { int type; Vector3 pos; float size; Vector3 axis; float stretch, t, life, seed, extra; Vector3 vel; };

struct Renderer::Impl {
    Renderer& r;
    explicit Impl(Renderer& r) : r(r) {}

    // programs and targets
    Program pStatic, pDyn, pShadow, pAo, pCompose, pFinal, pPaper, pFloor, pWall, pDrop, pTrail, pSprite, pDecay;
    int builtQuality = -1;
    GLuint ubo = 0, noise = 0, paperTex = 0, emptyVao = 0, quadVbo = 0;
    Target gbuf, comp, ao, bloodMap;
    GLuint overlayFbo = 0, shadowTex[2]{}, shadowFbo[2]{};     // [0] scenery only, [1] with everything
    int shadowSize = 0;
    Stream sprites, drops, floorSt, wallSt, trails;
    FrameBlock fb{};

    // arena
    std::shared_ptr<const ArenaDef> arena;
    GpuMesh arenaMesh;
    Palette pal{};
    Vector3 shadowCentre{1e9f, 0, 0};
    float mapHalf = 16;
    int decayTile = 0;
    std::vector<SplatInst> wall; size_t wallNext = 0; bool wallDirty = false;

    // meshes
    MeshPool pool;
    struct Shared { std::shared_ptr<const CpuMesh> keep; GpuMesh g; uint32_t used = 0; };
    struct Keyed { GpuMesh g; uint32_t rev = 0, used = 0; };
    std::unordered_map<const CpuMesh*, Shared> bodyMeshes;     // immutable, shared between identical bodies
    std::unordered_map<uint64_t, Keyed> extraMeshes;
    struct Model { GpuMesh g; Vector3 tipTop{}, tipBottom{}; };
    std::unordered_map<uint32_t, Model> models;                // weapons, props, projectiles, loot
    uint32_t frame = 0;
    std::deque<Matrix> linkMats;

    // scene
    std::vector<DrawItem> items;
    std::vector<SpriteInst> spr;
    std::vector<Flash> flashes;
    std::vector<TrailVtx> trailV;
    struct TrailPoint { float t; Vector3 base, tip; float speed; };
    struct Trail { std::deque<TrailPoint> pts; float bloody = 0; uint32_t seen = 0; };
    std::unordered_map<uint32_t, Trail> trail;
    struct WoundAge { Vector3 tip; float born; };
    struct PieceSeen { std::vector<WoundAge> w; uint32_t seen = 0; };
    std::unordered_map<uint32_t, PieceSeen> woundAge;
    float now = 0;
    Rng rng{77};

    void init();
    void buildPrograms();
    void setupQuad(Stream& s, std::initializer_list<int> comps);
    void loadShadow(int size);
    const GpuMesh* bodyMesh(const std::shared_ptr<const CpuMesh>& m);
    const Model& model(uint32_t kind, uint32_t id);            // kind: 0 weapon, 1 prop, 2 projectile, 3 armour piece, 4 builtin
    void evict();

    // scene.cpp
    void gather(const FrameInput& in);
    void addItem(DrawItem d, const Xform& x, Vector3 scale = {1, 1, 1});
    void gatherWeapons(const FrameInput& in);
    void gatherLoot(const FrameInput& in);
    // fx.cpp
    void events(const FrameInput& in);
    void updateFlashes(float dt);
    void updateTrails(const FrameInput& in);
    void sprite(int type, Vector3 pos, float size, float t, float seed, float extra = 0, Vector3 axis = {}, float stretch = 1);

    // renderer.cpp
    void stampBlood(const FrameInput& in);
    void shadowPass(const FrameInput& in);
    void setItemUniforms(Program& p, const DrawItem& d, float fade);
    void viewPass(const FrameInput& in, const ViewCam& v, GLuint outFbo, float sx, float sy, int outH);
    void drawMesh(const GpuMesh& g) { glBindVertexArray(g.vao); glDrawElements(GL_TRIANGLES, g.count, GL_UNSIGNED_INT, nullptr); }
    void fullscreen() { glBindVertexArray(emptyVao); glDrawArrays(GL_TRIANGLES, 0, 3); }
    void putFrame() { glBindBuffer(GL_UNIFORM_BUFFER, ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof fb, &fb, GL_STREAM_DRAW); }
    void paletteToFrame();
};
float hashId(uint32_t id);   // 0..1
