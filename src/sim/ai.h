#pragma once
#include "sim/world.h"
// Fills in intents for every living non-player actor.
struct AiState; struct AiDeleter { void operator()(AiState*) const; };
using AiPtr = std::unique_ptr<AiState, AiDeleter>;
AiPtr makeAi(uint32_t seed);
void aiStep(AiState& ai, SimWorld& w, float dt);
