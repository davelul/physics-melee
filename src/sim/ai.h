#pragma once
#include "sim/world.h"
// Fills in intents for every living non-player actor.
struct AiState; struct AiDeleter { void operator()(AiState*) const; };
using AiPtr = std::unique_ptr<AiState, AiDeleter>;
AiPtr makeAi(uint32_t seed);
void aiStep(AiState& ai, SimWorld& w, float dt);
// 1 = normal, ~0.6 gentle, 1.5+ brutal. Scales reactions, wind-ups, aggression and how many attack at once.
void aiSetDifficulty(AiState& ai, float difficulty);

// What an enemy is up to, for tests and debugging.
struct AiInfo { const char* mode; uint16_t target; bool token; float morale; int strikes; float lastMiss; int noticed, parries; };
bool aiInfo(const AiState& ai, uint16_t actor, AiInfo& out);
