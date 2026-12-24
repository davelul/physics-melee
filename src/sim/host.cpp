#include "sim/host.h"
#include "world/hazards.h"
Host::Host(uint32_t seed) : dir(seed), ai(makeAi(seed)) { sim.loadArena(0, seed); }
void Host::input(int slot, const Intent& in) {
    if (slot < 0 || slot >= MAX_PLAYERS) return;
    uint16_t a = sim.st.run.players[slot].actor;
    if (a) sim.setIntent(a, in);
}
void Host::tick() {
    dir.step(sim, SIM_DT);
    aiStep(*ai, sim, SIM_DT);
    sim.step();
    hazardStep(sim, SIM_DT);
    dir.observe(sim);   // before the app clears st.events
}
