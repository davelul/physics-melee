// Headless: a player bot fights in the real simulation. Checks nothing explodes and that limbs come off.
#include <cstdio>
#include <chrono>
#include "sim/host.h"
int main() {
    Host h(7); h.join(0, "bot");
    int splits = 0, deaths = 0, bad = 0; float maxH = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < 120 * 20; k++) {
        GameState& st = h.state();
        const Actor* me = st.actor(st.run.players[0].actor), *e = nullptr;
        if (me) for (auto& a : st.actors) if (a.alive && a.team != me->team && (!e || length(a.pos - me->pos) < length(e->pos - me->pos))) e = &a;
        Intent in;
        if (e) { Vector3 d = e->pos - me->pos; in.yaw = atan2f(d.x, d.z); in.move.y = length(d) > 1.2f; }
        in.blade = {std::clamp(1.6f * sinf(k / 120.f * 7), -1.f, 1.f), .3f * sinf(k / 50.f)};
        h.input(0, in);
        h.tick();
        for (auto& ev : st.events) { splits += ev.type == EV_SPLIT; deaths += ev.type == EV_DEATH; }
        st.events.clear();
        for (auto& p : st.pieces) { if (!(fabsf(p.x.pos.x) < 100)) bad++; }
        me = st.actor(st.run.players[0].actor);          // the tick may have moved the actors
        if (me && me->alive) if (auto* p = st.piece(me->piece[P_HEAD])) maxH = std::max(maxH, p->x.pos.y);
        if (k % 240 == 0) { auto* m = st.actor(st.run.players[0].actor); auto* hd = m ? st.piece(m->piece[P_HEAD]) : nullptr;
            printf("t=%2d actors=%zu pieces=%zu splits=%d deaths=%d head.y=%.2f\n", k / 120, st.actors.size(), st.pieces.size(), splits, deaths, hd ? hd->x.pos.y : -1); }
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / (120 * 20);
    printf("%.3f ms/tick, max head height %.2f\n", ms, maxH);
    if (bad || !splits || maxH > 3) { printf("FAIL bad=%d splits=%d\n", bad, splits); return 1; }
    return 0;
}
