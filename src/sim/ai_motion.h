#pragma once
// Swing planning and playback shared by the enemies and the player bot. A fighter only ever produces an Intent, so
// everything here works in blade space (Intent::blade) and learns what blade space means by asking weaponTarget().
#include "sim/world.h"

// Directions are the attacker's own: SW_RIGHT_LEFT starts on his right.
enum SwingKind : uint8_t {
    SW_RIGHT_LEFT, SW_LEFT_RIGHT, SW_DOWN_LEFT, SW_DOWN_RIGHT, SW_OVERHEAD, SW_RISE_LEFT, SW_RISE_RIGHT,
    SW_THRUST, SW_BASH, SW_SPIN, SW_KIND_COUNT
};
struct SwingReq {
    SwingKind kind = SW_RIGHT_LEFT;
    PartId part = P_CHEST;
    float windup = .5f;       // telegraph, seconds
    float strike = .16f;      // seconds the target pose needs to cross
    float recover = .35f;
    Vector2 error{};          // deliberate aim error in blade units
    bool power = false;       // B_ATTACK during the strike
    bool feint = false;       // fake this side first, then strike from the other
};
struct BladeAim { Vector2 blade; float miss; float along; };  // miss = metres from the blade to the point, along = 0 grip .. 1 tip

// Blade position that puts the held weapon through a world point when standing at `feet` with this yaw/pitch.
BladeAim aimBlade(const GameState& st, const Actor& me, int hand, Vector3 point, Vector3 feet, float yaw, float pitch, uint16_t buttons);
// Horizontal distance from the feet that the striking weapon covers at chest height.
float weaponReach(const GameState& st, const Actor& me, int hand, bool thrust);
// Where along the weapon it does its work, 0 grip .. 1 tip (an axe head, the outer half of a sword).
float sweetSpot(const WeaponDef& d);
// Distance to the target's middle at which cuts land with the sweet spot.
float strikeRange(const GameState& st, const Actor& me, int hand);
// Same for somebody lying down: where a full downward stroke ends. clearance = how far above the floor the tip stays.
// Distance from which the blade gets down to a body on the floor, and by how much it still falls short. Not cheap: ask once per weapon.
float groundRange(const GameState& st, const Actor& me, int hand, float& clearance);
bool lyingLow(const GameState& st, const Actor& a, float floorY);
PartId nearestPart(const GameState& st, const Actor& target, Vector3 to);
Vector3 weaponTip(const WeaponEntity& w);
Vector3 weaponPointVel(const WeaponEntity& w, float along);   // along = metres from the grip
Vector3 partPos(const GameState& st, const Actor& a, PartId p);     // falls back to a point near the feet
Vector3 actorVel(const GameState& st, const Actor& a);              // horizontal, from the torso pieces
// Hand that can strike: 0/1, or -1 when nothing usable is held. Shields only count when `shieldToo`.
int strikingHand(const GameState& st, const Actor& a, bool shieldToo = false);
int shieldHand(const GameState& st, const Actor& a);
bool isRanged(uint16_t def);
bool armWorks(const Actor& a, int hand);
int legsWorking(const Actor& a);

// An enemy blade on its way to this body.
struct Threat { uint32_t weapon = 0; uint16_t holder = 0; float time = 0; Vector3 point{}, dir{}; float speed = 0; };
bool incomingThreat(const GameState& st, const Actor& me, float horizon, Threat& out);
// Guard pose that crosses the incoming blade in front of the body.
Vector2 parryBlade(const GameState& st, const Actor& me, int hand, const Threat& t, float yaw, float pitch);

// Notices incoming swings, decides once per swing whether to answer, and holds the crossing guard.
struct Parrier {
    enum Answer : uint8_t { NONE, PARRY, DODGE };
    struct Odds { float parry, dodge, reaction; };          // chances 0..1, seconds before the guard starts to move
    Answer update(const GameState& st, const Actor& me, const Odds& o, Rng& r, float dt);
    bool holding(double now) const { return now < until; }
    Vector2 pose{};
    uint16_t holder = 0;       // whose swing it was
    int noticed = 0, parries = 0;
private:
    bool roll = false, dodge = false; double seen = -9, reactAt = 0, until = 0; float solveT = 0;
};

SwingKind mirrored(SwingKind k);
SwingKind chained(SwingKind k, Rng& r);              // what flows naturally from where the last swing ended
// Weapon- and target-appropriate cut. last = SW_KIND_COUNT when there is none.
SwingKind chooseSwing(Rng& r, WeaponClass cls, PartId part, SwingKind last);
PartId chooseTargetPart(Rng& r, const GameState& st, const Actor& target, float skill, const float weight[4]);  // head, torso, arms, legs
float swingMass(const WeaponDef& d);                 // 1 for an ordinary sword, up to ~2 for the heaviest

// Yaw/pitch that lands a projectile on a moving point.
bool solveBallistic(Vector3 from, Vector3 target, Vector3 targetVel, float speed, float gravity, float& yaw, float& pitch);

Vector2 slewBlade(Vector2 from, Vector2 to, float maxStep);

class Swinger {
public:
    enum Phase : uint8_t { IDLE, WINDUP, STRIKE, FOLLOW, RECOVER };
    void start(const SwingReq& r);
    void cancel() { phase = IDLE; }
    bool active() const { return phase != IDLE; }
    bool committed() const { return phase == STRIKE || phase == FOLLOW; }   // no longer able to abort
    // Advances the swing; writes in.blade and adds buttons. `guard` is where the blade rests. in.yaw/pitch must be set.
    void step(const GameState& st, const Actor& me, const Actor* target, Vector2 guard, float dt, Intent& in);
    Phase phase = IDLE;
    SwingReq req;
    float t = 0;
    Vector2 blade{};                    // current command, continuous between swings
    float lastMiss = 9;                 // closest the real blade came to the aimed part in the last strike
    float lastGap = 9;                  // same, to the surface of any part of the target: ~0 = touched him
    float rangeBias = 0;                // learned: stand this much closer (negative) or further
    int strikes = 0;                    // strikes launched
private:
    void solve(const GameState& st, const Actor& me, const Actor* target, float lead, const Intent& in);
    void observe(const GameState& st, const Actor& me, const Actor* target);
    Vector2 from{}, through{}, to{}, bias{};
    float solveT = 0, best = 9, gap = 9;
    Vector3 bestErr{};
    bool via = false, fresh = false;
    Vector2 viaAt{};
};
