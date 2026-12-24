#include "rogue/autoplay.h"
#include "rogue/items.h"
std::vector<MetaCommand> autoMeta(const GameState& st, int slot) {
    std::vector<MetaCommand> out;
    const RunState& r = st.run;
    const PlayerSlot& p = r.players[slot];
    if (!p.connected || r.phase == RP_FIGHT) return out;
    auto cmd = [&](MetaType t, int a = 0) { MetaCommand c; c.type = t; c.a = (int16_t)a; out.push_back(c); };
    if (r.phase == RP_REWARD && !p.offers.empty()) {   // relics are the most fun
        int best = 0;
        for (int k = 0; k < (int)p.offers.size(); k++) if (p.offers[k].kind == IK_RELIC) best = k;
        cmd(MC_TAKE_OFFER, best);
        return out;
    }
    if (r.phase == RP_INTERMISSION && !p.ready)
        for (int k = 0; k < (int)p.offers.size(); k++) {
            const Offer& o = p.offers[k];
            if (o.taken || o.cost > p.gold || o.kind == IK_WEAPON) continue;
            if (o.kind == IK_ARROWS && p.arrows > 0) continue;
            const Actor* a = st.actor(p.actor);
            if (o.kind == IK_HEAL && a && a->blood > .8f) continue;
            cmd(MC_TAKE_OFFER, k);
            return out;
        }
    if (!p.ready) cmd(MC_READY, 1);
    return out;
}
