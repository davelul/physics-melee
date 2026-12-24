// The player bot plays the real game (director, waves, rewards) without help. Early waves must be winnable for it,
// and nothing may stall: every wave has to end one way or the other.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "rogue/autoplay.h"
#include "sim/bot.h"
#include "sim/host.h"

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    const int runs = argc > 1 ? atoi(argv[1]) : 2, seconds = argc > 2 ? atoi(argv[2]) : 45;
    int reached = 0, bad = 0; double ms = 0; long ticks = 0;
    for (int run = 0; run < runs; run++) {
        const int players = 1 + run % 2;
        Host h(run * 5 + 3);
        std::vector<BotState> bots;
        for (int p = 0; p < players; p++) { h.join(p, "Bot"); bots.emplace_back(run * 10 + p + 1, .8f); }
        int best = 0, downs = 0, kills = 0; float quiet = 0, longest = 0; char kinds[512] = "";
        for (int k = 0; k < seconds * 120; k++) {
            GameState& st = h.state();
            for (int p = 0; p < players; p++) {
                if (k % 30 == 0) for (auto& c : autoMeta(st, p)) h.meta(p, c);
                h.input(p, botPlay(bots[p], st, st.run.players[p].actor, SIM_DT));
            }
            auto t0 = std::chrono::steady_clock::now();
            h.tick(); ticks++;
            ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            quiet += SIM_DT;
            for (auto& e : st.events) {
                downs += e.type == EV_PLAYER_DOWN; kills += e.type == EV_DEATH;
                if (e.type == EV_CUT || e.type == EV_STAB || e.type == EV_CRUSH || e.type == EV_CLASH || e.type == EV_ARMOR_HIT || e.type == EV_BLOCK) quiet = 0;
            }
            st.events.clear();
            if (st.run.phase != RP_FIGHT) quiet = 0;
            if (argc > 3 && quiet > 7 && quiet < 7 + 1.5f * SIM_DT) for (auto& a : st.actors) if (a.alive) {
                AiInfo i{}; aiInfo(*h.ai, a.id, i); const Intent& in = h.sim.actorSim(a.id)->intent;
                printf("   %.0fs lull: #%d kind %d p%d %s target %d pos %.1f %.1f %.1f hp %.2f status %x lost %x weapon %s move %.1f %.1f btn %x\n", k / 120.f, a.id, a.body.kind, a.player, i.mode ? i.mode : "-", a.player >= 0 ? bots[a.player].target : i.target,
                    a.pos.x, a.pos.y, a.pos.z, a.hp, a.status, a.disabledParts, a.weapon[0] ? weaponDef(st.weapon(a.weapon[0])->def).name : "-", in.move.x, in.move.y, in.buttons);
            }
            longest = std::max(longest, quiet);
            if (st.run.wave > best) {
                best = st.run.wave; char b[32]; snprintf(b, sizeof b, " w%d@%.0fs", best, k / 120.f);
                if (strlen(kinds) + 32 < sizeof kinds) strcat(kinds, b);
            }
            if (st.run.phase == RP_GAMEOVER) break;
        }
        printf("run %d, %d player(s): wave %d, %d deaths, %d downs, longest lull %.1fs |%s\n", run, players, best, kills, downs, longest, kinds);
        reached = std::max(reached, best); bad += longest > 14;
    }
    printf("%.2f ms per host tick\n", ms / ticks);
    if (reached < 2) { printf("FAIL the bot never got past the first wave\n"); return 1; }
    if (bad) { printf("FAIL a fight stalled\n"); return 1; }
    return 0;
}
