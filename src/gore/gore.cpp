#include "gore/gore.h"
struct Gore::Impl {};
Gore::Gore() : im(new Impl) {} Gore::~Gore() = default;
void Gore::loadArena(uint16_t, uint32_t) {}
void Gore::update(const GameState&, float) { newDecals.clear(); }
