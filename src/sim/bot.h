#pragma once
#include "sim/ai_motion.h"
#include "sim/ai_steer.h"
// Plays a player slot from GameState alone, so it works on the host, on a client and in tests.
struct BotState {
    explicit BotState(uint32_t seed = 1, float skill = .8f) : rng(seed), skill(skill) {}
    Rng rng;
    float skill;                 // 0..1
    Swinger sw;
    Parrier parry;
    SteerWorld world;
    std::shared_ptr<const ArenaDef> arena;
    uint32_t arenaKey = ~0u;
    uint16_t target = 0;
    float thinkT = 0, yaw = 0, strafe = 1, strafeT = 0, dodgeT = 0, drawT = 0, aimT = 0, readyT = 0;
    double pauseUntil = 0, dodgeReady = 0, kickReady = 0;
    int combo = 0, hand = -1;
    bool started = false, wasParrying = false, sprint = false, interact = false;
    float range = 1, lowRange = .8f, lowGap = 0; uint32_t lowFor = ~0u;
    Vector3 dir{};
};
Intent botPlay(BotState& b, const GameState& st, uint16_t actorId, float dt);
