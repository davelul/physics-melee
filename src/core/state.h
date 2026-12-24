#pragma once
// GameState is the ONLY thing presentation code (renderer, gore, audio, ui) reads.
// The host's simulation writes it; network clients rebuild it from packets.
#include <memory>
#include <string>
#include <vector>
#include "core/ids.h"
#include "core/vec.h"
#include "cut/mesh.h"

constexpr int MAX_PLAYERS = 4;

// A plane in part-local space. The piece keeps the side where dot(p, n) <= d.
struct CutPlane { Vector3 n; float d; };

// A wound that did not go all the way through, in part-local space.
struct Wound {
    enum Kind : uint8_t { GASH, STAB, CRUSH, BURN };
    Kind kind = GASH;
    Vector3 tip{};    // GASH/STAB: deepest point (middle of deepest edge). CRUSH/BURN: centre on the surface
    Vector3 dir{};    // unit, points from the surface into the body
    Vector3 edge{};   // GASH: unit, along the blade edge (perpendicular to dir). normal = cross(dir, edge)
    float depth = 0;  // metres from surface to tip
    float halfLen = 0;// GASH: half length along edge. CRUSH/BURN: radius
    float width = 0;  // opening at the surface (half width)
};

// Armour deformation in part-local space: vertices inside radius are pushed along dir by depth.
struct Dent { Vector3 pos, dir; float radius, depth; };

// One rigid chunk of a body. Starts as a whole part; cutting it makes more pieces of the same part.
struct Piece {
    uint32_t id = 0;
    uint16_t actor = 0;
    PartId part = P_PELVIS;
    bool attached = true;           // still connected to the actor's chest
    Xform x, prevX;                 // world transform now / previous tick (interpolate for rendering)
    Vector3 vel{}, angVel{};
    uint16_t armor = 0;             // ArmorDef id, 0 = none
    float armorHp = 0;              // 0..1
    std::vector<CutPlane> cuts;     // applied in order
    std::vector<Wound> wounds;      // newest last, capped at MAX_WOUNDS (shader uniform array)
    std::vector<Dent> dents;
    std::shared_ptr<const CpuMesh> flesh, armorMesh;  // part-local geometry; armorMesh may be null
    uint32_t meshRev = 0;           // bumped whenever flesh/armorMesh is replaced -> renderer re-uploads
    uint32_t woundRev = 0;
    float bloody = 0;               // 0..1 how blood-soaked the surface is
    float bleed = 0;                // litres/s now leaving through this piece (gore uses it for drips)
    float age = 0;                  // seconds since it was cut loose (0 while attached)
};
constexpr int MAX_WOUNDS = 8;

// Look and proportions; body meshes and the anatomy field are built from this and nothing else.
struct BodyDef {
    ActorKind kind = AK_PLAYER;
    uint32_t seed = 1;
    float height = 1.8f;   // metres
    float bulk = 1.0f;     // thickness multiplier (0.8 thin .. 1.6 brute)
    uint8_t palette = 0;   // cloth/ink variant
};

struct Actor {
    uint16_t id = 0;
    BodyDef body;
    Team team = TEAM_ENEMIES;
    int8_t player = -1;             // player slot 0..3 or -1
    bool alive = true;
    float hp = 1;                   // summary 0..1 for bars; death is decided by the anatomy (see damage)
    float blood = 1;                // 0..1 of full volume
    float stamina = 1, pain = 0, poise = 1;
    uint32_t status = 0;
    uint16_t disabledParts = 0;     // bit per PartId: lost, or no longer controllable
    uint32_t piece[PART_COUNT]{};   // attached piece per part, 0 if gone
    uint32_t weapon[2]{};           // WeaponEntity id in [0]=right hand, [1]=left hand; 0 = empty
    Vector3 pos{};                  // feet position
    float yaw = 0;
    float pitch = 0;
    Vector2 blade{};                // current blade aim (-1..1, x = right)
    float draw = 0;                 // bow draw 0..1
    char name[24]{};
    bool partDisabled(PartId p) const { return disabledParts & (1u << p); }
};

struct WeaponEntity {
    uint32_t id = 0;
    uint16_t def = 0;               // WeaponDef id
    uint16_t holder = 0;            // actor id, 0 = lying in the world
    uint8_t hand = 0;               // 0 right (and both for two-handers), 1 left
    Xform x, prevX;
    Vector3 vel{}, angVel{};
    float bloody = 0;
    float durability = 1;           // 0 = broken
    Vector3 flailHead{};            // world pos of the ball for WC_FLAIL
};

struct Projectile {
    uint32_t id = 0;
    uint16_t def = 0;               // WeaponDef id that fired it (decides the look)
    uint16_t owner = 0;
    Xform x, prevX;                 // +Y is the flight direction, origin at the tip
    Vector3 vel{};
    uint32_t stuckPiece = 0;        // follows this piece...
    Xform stuckLocal;               // ...at this part-local transform
    float age = 0;
};

// Physical props (barrels, cages, severed statue heads...) and hazards; built by world/arena.
struct Prop {
    uint32_t id = 0;
    uint16_t type = 0;              // PropType in world/arena.h
    Xform x, prevX;
    float scale = 1;
    float t = 0;                    // animation phase (spinning blades etc.)
    bool broken = false;
};

// Loot lying in the arena
struct Pickup { uint32_t id = 0; uint8_t kind = 0; uint16_t item = 0; int amount = 0; Vector3 pos{}; };

// ---- one-shot events ------------------------------------------------------------
enum EvType : uint8_t {
    EV_NONE,
    EV_CUT,           // edge moving through material. a=piece b=weapon mat, pos, dir=blade velocity, n=cut plane normal, mag=energy J
    EV_STAB,          // same, point
    EV_CRUSH,         // blunt hit on a body. a=piece b=weapon
    EV_SPLIT,         // piece a was cut in two; new piece is b. pos/n = world cut plane (n points toward b), mag = area m^2
    EV_DISMEMBER,     // part i of actor a came off; b = root piece of the loose chunk
    EV_BONE_BREAK,    // a=piece
    EV_ORGAN_SPILL,   // a=piece, i=Mat of the organ, pos, dir: gore should spawn this organ
    EV_ARMOR_HIT, EV_ARMOR_DENT, EV_ARMOR_BREAK,  // a=piece b=weapon mat
    EV_CLASH,         // weapon a against weapon b (or b=0: against world), mag=J
    EV_BLOCK,         // shield/weapon a stopped weapon b
    EV_SWING,         // weapon a, mag=tip speed (sent when a swing passes the whoosh threshold)
    EV_FOOTSTEP, EV_JUMP, EV_LAND, EV_BODYFALL,   // a=actor
    EV_BOW_DRAW, EV_BOW_RELEASE, EV_ARROW_HIT,    // a=actor / a=projectile
    EV_DEATH,         // a=actor b=killer actor, i=DeathCause
    EV_PAIN,          // a=actor voice, mag=0..1
    EV_PICKUP, EV_WEAPON_BREAK, EV_EXPLOSION, EV_FIRE, EV_KICK, EV_REVIVE, EV_PLAYER_DOWN,
    EV_WAVE_START, EV_WAVE_CLEAR, EV_BOSS_INTRO, EV_GAME_OVER, EV_VICTORY, EV_UI, EV_CROWD,
    EV_COUNT
};
enum DeathCause : uint8_t { DC_BLOOD, DC_BRAIN, DC_HEART, DC_DECAP, DC_SPINE, DC_BISECT, DC_CRUSH, DC_FALL, DC_FIRE, DC_OTHER };

struct Event {
    EvType type = EV_NONE;
    Mat mat = M_NONE;
    int16_t i = 0;
    uint32_t a = 0, b = 0;
    Vector3 pos{}, dir{}, n{};
    float mag = 0;
};

// ---- the roguelike run --------------------------------------------------------------
enum RunPhase : uint8_t { RP_LOBBY, RP_INTERMISSION, RP_FIGHT, RP_REWARD, RP_GAMEOVER, RP_VICTORY };

struct Offer { uint8_t kind = 0; uint16_t item = 0; int cost = 0; bool taken = false; };  // kind = ItemKind (rogue/items.h)

struct PlayerSlot {
    bool connected = false;
    bool ready = false;
    char name[24]{};
    uint16_t actor = 0;             // 0 while dead / not spawned
    uint16_t startWeapon = 1;       // chosen in the lobby
    uint8_t startClass = 0;
    int gold = 0, kills = 0, dismembers = 0, combo = 0;
    float comboTime = 0;
    uint16_t weapons[3]{};          // carried weapon defs (slot 0 is in hand)
    uint8_t activeSlot = 0;
    uint16_t armor[PART_COUNT]{};   // ArmorDef per part
    int arrows = 0;
    std::vector<uint16_t> relics;   // RelicDef ids, duplicates = stacks
    std::vector<Offer> offers;      // current reward / shop choices for this player
    int rerollCost = 0;             // gold for MC_REROLL right now
};

struct RunState {
    RunPhase phase = RP_LOBBY;
    int act = 1, wave = 0;
    int enemiesLeft = 0;
    float phaseTime = 0;            // seconds left (intermission) or elapsed (fight)
    uint32_t seed = 1;
    uint16_t arena = 0;             // ArenaDef id
    uint16_t bossActor = 0;
    char banner[96]{};
    PlayerSlot players[MAX_PLAYERS];
};

struct GameState {
    uint32_t tick = 0;
    double time = 0;
    float timeScale = 1;            // slow motion on spectacular cuts (host decides)
    std::vector<Actor> actors;
    std::vector<Piece> pieces;
    std::vector<WeaponEntity> weapons;
    std::vector<Projectile> projectiles;
    std::vector<Prop> props;
    std::vector<Pickup> pickups;
    std::vector<Event> events;      // everything since the presentation last consumed them; the app clears it each frame
    RunState run;

    template <class V> static auto findIn(V& v, uint32_t id) -> decltype(&v[0]) {
        if (id) for (auto& e : v) if (e.id == id) return &e;
        return nullptr;
    }
    Actor* actor(uint32_t id) { return findIn(actors, id); }
    Piece* piece(uint32_t id) { return findIn(pieces, id); }
    WeaponEntity* weapon(uint32_t id) { return findIn(weapons, id); }
    const Actor* actor(uint32_t id) const { return findIn(actors, id); }
    const Piece* piece(uint32_t id) const { return findIn(pieces, id); }
    const WeaponEntity* weapon(uint32_t id) const { return findIn(weapons, id); }
};

// ---- control ----------------------------------------------------------------------------
enum Button : uint16_t {
    B_ATTACK = 1,    // LMB: draws the bow; with melee: "power" grip (faster, costs stamina)
    B_BLOCK = 2,     // RMB: raise shield / hold blade in guard
    B_THRUST = 4,    // wheel / side button: stab along the camera
    B_JUMP = 8, B_DODGE = 16, B_SPRINT = 32, B_INTERACT = 64, B_KICK = 128, B_DROP = 256,
    B_SLOT1 = 512, B_SLOT2 = 1024, B_SLOT3 = 2048, B_READY = 4096,
    B_AIMED = 8192,  // swings pass through what the crosshair points at (see sim/mark.h)
};
// One tick of control for an actor. Players and AI produce exactly the same struct.
struct Intent {
    Vector2 move{};      // x = right, y = forward, relative to yaw, length <= 1
    float yaw = 0;       // where to look
    float pitch = 0;     // + = up
    Vector2 blade{};     // blade target -1..1, x = right, y = up. Moving this IS the swing
    uint16_t buttons = 0;
};
enum MetaType : uint8_t { MC_NONE, MC_READY, MC_SET_WEAPON, MC_SET_CLASS, MC_TAKE_OFFER, MC_REROLL, MC_SKIP, MC_RESTART, MC_SET_NAME, MC_EQUIP };
struct MetaCommand { MetaType type = MC_NONE; int16_t a = 0, b = 0; char text[24]{}; };
