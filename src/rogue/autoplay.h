#pragma once
#include <vector>
#include "core/state.h"
// Menu decisions for a bot player (--bot, tests): readies up, picks offers, spends gold, continues after victory.
// Call about twice a second; returns the commands to send for this slot.
std::vector<MetaCommand> autoMeta(const GameState& st, int slot);
