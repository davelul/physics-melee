#pragma once
#include "sim/world.h"
// Fills in intents for every living non-player actor.
struct AiState; struct AiDeleter { void operator()(AiState*) const; };
using AiPtr = std::unique_ptr<AiState, AiDeleter>;
AiPtr makeAi(uint32_t seed);
void aiStep(AiState& ai, SimWorld& w, float dt);
// 1 = normal, ~0.6 gentle, 1.5+ brutal. Scales reactions, wind-ups, aggression and how many attack at once.
// Until this is called the difficulty follows the wave number (0.8 in wave 1, 1.0 around wave 6, at most 1.7).
void aiSetDifficulty(AiState& ai, float difficulty);

// What an enemy is up to, for tests and debugging.
struct AiInfo { const char* mode; uint16_t target; bool token; float morale; int strikes; float lastGap; int noticed, parries; };
bool aiInfo(const AiState& ai, uint16_t actor, AiInfo& out);
