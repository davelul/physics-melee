#pragma once
#include "sim/world.h"
// Owns the roguelike run: lobby -> waves -> rewards/shop -> bosses -> next act. Writes st.run and spawns actors.
//
// MetaCommands (all ignored when they make no sense in the current phase):
//   MC_READY       a: 0 toggle, 1 ready, 2 not ready. When everybody is ready: lobby -> wave 1, shop -> next wave,
//                  victory -> endless mode, game over -> new run.
//   MC_SET_CLASS   a = classDefs() index (lobby).       MC_SET_WEAPON  a = weapon id (lobby, replaces the class weapon)
//   MC_TAKE_OFFER  a = index in PlayerSlot::offers. In RP_REWARD one pick empties the list; in the shop it buys.
//   MC_REROLL      new goods for PlayerSlot::rerollCost gold (shop)
//   MC_SKIP        no thanks to the reward / done shopping
//   MC_EQUIP       a = weapon slot 0..2 to take in hand; b = 1 sells it instead (shop)
//   MC_RESTART     back to the lobby with a new run     MC_SET_NAME    text
class Director {
public:
    explicit Director(uint32_t seed);
    ~Director();
    void playerJoin(SimWorld& w, int slot, const char* name);
    void playerLeave(SimWorld& w, int slot);
    void meta(SimWorld& w, int slot, const MetaCommand& c);
    void step(SimWorld& w, float dt);          // called every tick before SimWorld::step
    void observe(SimWorld& w);                 // called every tick after SimWorld::step: the app may clear st.events before the next step
    struct Impl;
    std::unique_ptr<Impl> im;
};
