#pragma once
// Private to src/rogue.
#include <map>
#include "rogue/director.h"

enum class Life : uint8_t { NONE, UP, DOWN, DEAD };
enum Affix : uint8_t { AF_NONE, AF_RAGING, AF_IRON, AF_BURSTING, AF_VAMPIRE, AF_FLEET, AF_COUNT };
enum Modifier : uint8_t {
    MOD_NONE, MOD_BLOOD_MOON, MOD_STORM, MOD_ARCHERS, MOD_ARMOUR, MOD_PEASANTS, MOD_GIANTS, MOD_DWARFS, MOD_KITCHEN, MOD_DUEL,
    MOD_POWDER, MOD_GOLD, MOD_FROST, MOD_COUNT
};
struct ModifierDef { const char* name; const char* desc; int minWave; float budget; };
const ModifierDef& modifierDef(Modifier m);

struct Loadout {                        // what a player keeps when the actor is rebuilt
    float dur[3]{1, 1, 1}, bloody[3]{};
    float armorHp[PART_COUNT]{};
};
struct PlayerX {
    Life life = Life::NONE;
    Loadout lo;
    uint32_t held[2]{};                 // weapon entities this director put in the hands
    int8_t heldSlot[2]{-1, -1};
    float equipCd = 0;
    std::vector<std::pair<uint32_t, int>> lost;       // knocked out of the hand this wave: entity, slot
    uint16_t prevButtons = 0;
    float downT = 0, reviveT = 0, respawnT = 0; bool diedLying = false;
    int grit = 0;                       // alone there is nobody to help: two second winds per act
    int rerolls = 0; bool freebie = false;
    uint32_t variety = 0;               // limb groups taken during this combo
    int arrowsSeen = 0;
    // relic runtime
    int hits = 0, limbs = 0, die = 0;
    float bellT = 0, throwT = 0, thornCd = 0, rollCd = 0, airT = 0;
    Vector3 tip{}, tipEnd{}; bool tipValid = false;
    uint16_t rawButtons = 0; bool masked = false;     // see buttons()
};
// Permanent damage, so a body can be rebuilt with the same parts missing.
struct Scars {
    float blood = 1;
    uint32_t missing = 0;
    std::vector<CutPlane> cuts[PART_COUNT];
    std::vector<Dent> dents[PART_COUNT];
    float bloody[PART_COUNT]{};
};
struct EnemyX {
    bool dead = false, elite = false, boss = false, dummy = false, raging = false;
    Affix affix = AF_NONE;
    int gold = 0, phase = 0;
    float speed = 3, force = 1;
    float hitCd = 0, lastBlood = 1, deadT = 0;
    uint16_t killer = 0; int cause = DC_OTHER;
};
struct Fuse { uint32_t piece; float t; int slot; int stacks; };                 // powder skulls
struct Missile { uint32_t piece; uint16_t target; float t; int slot; };         // thrown body parts

constexpr uint32_t ARM_L = 7u << P_UARM_L, ARM_R = 7u << P_UARM_R, LEG_L = 7u << P_THIGH_L, LEG_R = 7u << P_THIGH_R;
constexpr uint32_t HEAD_BIT = 1u << P_HEAD, TORSO = 1u << P_PELVIS | 1u << P_BELLY | 1u << P_CHEST;
constexpr float DOWN_TIME = 30, REVIVE_TIME = 3;
uint32_t limbGroup(PartId p);

struct Director::Impl {
    Rng rng;
    SimWorld* w = nullptr;              // valid during a call
    uint32_t seed;
    bool started = false;
    size_t handled = 0;                 // events already seen
    uint32_t lastProjectile = 0;
    PlayerX px[MAX_PLAYERS];
    std::map<uint16_t, EnemyX> ex;
    std::vector<Fuse> fuses;
    std::vector<Missile> missiles;
    std::vector<uint32_t> roots;        // loose chunks already counted
    // wave
    std::vector<std::pair<ActorKind, bool>> queue;   // still to come: kind, elite
    Modifier mod = MOD_NONE, lastMod = MOD_NONE;
    float spawnT = 0, clearT = -1, overT = -1, calm = 0, tidyT = 0, bannerT = 0, slowT = 0, slowScale = 1, crowdCd = 0;
    int gate = 0, pack = 0, warmed = 0;
    uint32_t nextPickup = 1;
    std::map<uint32_t, float> pickupAge;
    float dummyT[MAX_PLAYERS]{};
    int dummies = 0;

    explicit Impl(uint32_t s) : rng(s), seed(s) {}
    GameState& st() { return w->st; }
    RunState& run() { return w->st.run; }
    PlayerSlot& slot(int s) { return w->st.run.players[s]; }

    // director.cpp - the run
    void begin(SimWorld& world);
    void toLobby(uint32_t newSeed);
    void startWave();
    void fight(float dt);
    void enterReward();
    void enterShop();
    void leaveShop();
    bool everybodyReady();
    int playerCount();
    void banner(const std::string& text, float seconds);
    void slowmo(float scale, float seconds);
    void crowd(float mag);
    void rollShop(int s, bool keepServices);
    Offer rollOffer(int s, ItemKind kind, bool rich);
    bool take(int s, Offer o);
    void ready(int s, int mode);
    void meta(int s, const MetaCommand& c);
    void tick(float dt);
    void tidy(float dt);

    // fighters.cpp - players, enemies, gear
    void applyClass(int s, bool keepWeapon = false);
    void spawnPlayer(int s, Vector3 pos, float yaw, float blood);
    void rebuildPlayer(int s, float blood, uint32_t regrow, const Vector3* at = nullptr);
    Scars scars(int s);
    void applyScars(int s, const Scars& c, uint32_t regrow);
    void removePart(uint16_t actor, PartId part);
    uint32_t damagedParts(int s);        // parts that are missing or cut
    void stowWeapons(int s);
    void syncWeapons(int s, float dt);
    void wearArmor(int s, uint16_t def);
    int placeWeapon(int s, uint16_t def, float dur, float bloody);
    void dropSlot(int s, int k, bool toss);
    void refreshStats(int s, float dt);
    void buttons(int s, float dt);
    void playerLife(int s, float dt);
    void afterSim();                     // undo the button mask, show the downed player's clock
    void revive(int s, int helper);
    void heal(int s, float blood, bool shared = false);
    void setGold(int s, int amount) { slot(s).gold = std::max(0, slot(s).gold + amount); }
    int setCount(int s, int set);
    int relic(int s, RelicId id);
    bool hasRanged(int s);
    BodyDef enemyBody(ActorKind k, int variant);
    void prewarm();                      // builds the enemies' meshes one part at a time while nobody is fighting
    uint16_t spawnEnemy(ActorKind k, bool elite, Vector3 pos);
    Vector3 gatePos(int g);
    void enemyTick(float dt);
    void enemyDied(uint16_t id, EnemyX& x);
    void dropPickup(ItemKind kind, uint16_t item, int amount, Vector3 pos);
    void pickups(float dt);

    // relics.cpp - reactions to what happened in the simulation
    void events();
    void onHit(int s, uint16_t victim, const Event& e);
    void onDismember(uint16_t victim, const Event& e);
    void relicTick(int s, float dt);
    void projectiles();
    void shadowEdge(int s, float dt);
    void bleed(uint16_t victim, float blood, int bySlot);
    void explode(Vector3 pos, float radius, float power, int bySlot);
    void shove(uint16_t actor, Vector3 vel);         // change of velocity for the whole body
    int slotOf(uint16_t actor);
};
void copyText(char* dst, size_t cap, const std::string& s);   // never splits a UTF-8 letter
