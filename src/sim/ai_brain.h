#pragma once
// Private to the enemy AI (ai.cpp, ai_think.cpp, ai_play.cpp).
#include <unordered_map>
#include "sim/ai.h"
#include "sim/ai_motion.h"
#include "sim/ai_steer.h"

enum AiMode : uint8_t { MD_IDLE, MD_CHEER, MD_RING, MD_ENGAGE, MD_FLEE, MD_COWER, MD_FETCH, MD_SHOOT, MD_CRAWL, MD_WANDER, MD_LIMP, MD_COUNT };
enum AiSpecial : uint8_t { SP_NONE, SP_CHARGE, SP_SLAM, SP_WHIRL, SP_DASH, SP_LEAP, SP_THROW };

struct Style {
    float aggression;     // 0..1, short pauses and probing
    float courage;        // 0..1, 1 = never runs
    float parry;          // multiplies skill
    float feint, power, backstep;   // chances
    float windup;         // telegraph length multiplier
    int combo;            // longest chain
    float parts[4];       // head, torso, arms, legs
    float ring;           // extra distance while waiting for a turn
    bool rush;            // sprints in
};
const Style& styleOf(ActorKind k);

struct Brain {
    uint16_t id = 0;
    ActorKind kind = AK_PEASANT;
    Rng rng{1};
    Swinger sw;
    float skill = .3f;            // with difficulty applied
    AiMode mode = MD_IDLE;
    float modeT = 0;              // seconds in this mode
    float thinkT = 0;

    // target
    uint16_t target = 0;
    float retargetT = 0;
    uint16_t grudge = 0; float grudgeT = 0;   // whoever hurt us last
    float lastHp = 1, lastBlood = 1;

    // body, refreshed every think
    int hand = -1, shield = -1, arms = 2, legs = 2; bool low = false;   // low = on the ground
    float reach = 1.2f, range = 1, lowRange = .8f, lowGap = 0; uint32_t lowFor = ~0u; float stompT = 0; int lowSwings = 0;    // tip distance; distance at which cuts land
    WeaponClass cls = WC_FIST;
    float mass = 1;

    // movement
    Vector3 dir{};                // world, length = speed 0..1
    bool sprint = false;
    float strafe = 1, strafeT = 0;
    Vector3 stuckPos{}; float stuckT = 0, detourT = 0; Vector3 detour{};
    float bestD = 99, noGainT = 0, waySide = 0; int wayFails = 0;    // progress toward a distant target
    float yawCmd = 0; bool yawInit = false;

    // turn taking
    bool token = false; float tokenT = 0, waitT = 0, tokenCd = 0;
    double pauseUntil = 0;
    int combo = 0;
    double fakeUntil = 0;

    // defence
    Parrier parry;
    bool wasParrying = false; uint32_t foeSwing = 0; float evadeT = 0; bool punish = false; double dodgeReady = 0; float dodgeT = 0;

    // nerves
    float morale = 1; bool desperate = false; float panicT = 0;

    // picking up
    uint32_t fetch = 0; float fetchT = 0, reachT = 0; double fetchAgain = 0;

    // shooting
    float drawT = 0, aimT = 0, holdFor = .5f; double shotReady = 0; Vector2 aimErr{}, aimBias{}; bool los = false; uint32_t arrow = 0; bool watchArrow = false;
    float arrowBest = 9; Vector3 arrowErr{}; bool drewKnife = false;

    // specials and boss phases
    AiSpecial sp = SP_NONE; float spT = 0; int spStage = 0; Vector3 spDir{}; double spReady = 0;
    int phase = 1; bool lostArm = false;
    double kickReady = 0;
    uint8_t blocked = 0;          // consecutive thinks with a friend in the way
};

struct Seen { bool alive; uint16_t lost; };

struct AiState {
    Rng rng{1};
    float difficulty = 1; bool fixedDifficulty = false;
    std::unordered_map<uint16_t, Brain> brains;
    std::unordered_map<uint16_t, Seen> seen;
    std::unordered_map<uint16_t, double> nextStrike;   // per target: keeps strikes readable instead of simultaneous
    SteerWorld world;
    NavGrid nav; int navTurn = 0;
    float groupT = 0;
    int fighters = 0;
};

inline Vector3 flat(Vector3 v) { v.y = 0; return v; }
inline float yawTo(Vector3 from, Vector3 to) { return atan2f(to.x - from.x, to.z - from.z); }
inline bool standing(const Actor& a) { return a.alive && !(a.status & ST_DOWN); }

void aiGroup(AiState& S, SimWorld& w, float dt);
void aiThink(AiState& S, SimWorld& w, Brain& b, Actor& a, float dt);
void aiPlay(AiState& S, SimWorld& w, Brain& b, Actor& a, float dt);
void startSpecial(Brain& b, AiSpecial s, double now);
// True while the special owns the intent.
bool playSpecial(AiState& S, SimWorld& w, Brain& b, Actor& a, const Actor* t, float dt, Intent& in);
