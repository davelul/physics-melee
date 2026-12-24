// The arena bites: pendulums split, saws eat, spikes stab, powder tears and spreads, lava burns.
#include <chrono>
#include <cstdio>
#include <functional>
#include "sim/combat.h"
#include "world/hazards.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

struct Tally { int split = 0, stab = 0, boom = 0, fire = 0, death = 0; };
static Tally run(SimWorld& w, int ticks, const std::function<void(int)>& each = {}) {
    Tally t;
    for (int k = 0; k < ticks; k++) {
        w.st.events.clear();
        if (each) each(k);
        w.step(); hazardStep(w, SIM_DT);
        for (auto& e : w.st.events) { t.split += e.type == EV_SPLIT; t.stab += e.type == EV_STAB; t.boom += e.type == EV_EXPLOSION; t.fire += e.type == EV_FIRE; t.death += e.type == EV_DEATH; }
    }
    for (auto& p : w.st.pieces) CHECK(std::isfinite(p.x.pos.x + p.x.pos.y + p.vel.x), "piece %u flew to nan", p.id);
    return t;
}
static uint16_t man(SimWorld& w, Vector3 p, ActorKind k = AK_RAIDER) { BodyDef b; b.kind = k; uint16_t none[PART_COUNT]{}; return w.spawnActor(b, TEAM_ENEMIES, p, 0, none); }
static const Prop* find(const SimWorld& w, PropType t) { for (auto& p : w.st.props) if (p.type == t && !p.broken) return &p; return nullptr; }

int main() {
    {   SimWorld w; w.loadArena(5, 3);          // the throne room swings
        const Prop* p = find(w, PROP_PENDULUM); CHECK(p, "no pendulum");
        man(w, {0, .05f, p->x.pos.z}); man(w, {1.2f, .05f, p->x.pos.z});
        Tally t = run(w, 480); printf("pendulum: %d splits, %d deaths\n", t.split, t.death);
        CHECK(t.split >= 2, "the pendulum cut nobody (%d)", t.split);
        CHECK(t.death >= 1, "nobody died");
    }
    {   SimWorld w; w.loadArena(5, 3);
        const Prop* p = find(w, PROP_SPIKES); CHECK(p, "no spikes");
        man(w, p->x.pos + Vector3{0, .6f, 0}); uint16_t far = man(w, {0, .05f, -9});
        Tally t = run(w, 720); printf("spikes: %d stabs\n", t.stab);
        CHECK(t.stab >= 2 && t.stab < 40, "spikes: %d stabs", t.stab);
        CHECK(w.st.actor(far) && w.st.actor(far)->blood > .98f, "bystander bled");
    }
    {   SimWorld w; w.loadArena(1, 3);          // the slaughterhouse saw
        const Prop* p = find(w, PROP_SAW); CHECK(p, "no saw");
        uint16_t a = man(w, p->x.pos + Vector3{0, .05f, 0}); w.knockdown(a, 5);
        Tally t = run(w, 480); printf("saw: %d splits, %d deaths\n", t.split, t.death);
        CHECK(t.split >= 1 && t.split < 40, "saw: %d splits", t.split);
    }
    {   SimWorld w; w.loadArena(4, 2);
        for (auto& p : w.st.props) if (p.type != PROP_EXPLOSIVE) p.broken = true;
        const Prop* p = find(w, PROP_EXPLOSIVE); CHECK(p, "no powder");
        Vector3 at = p->x.pos; uint32_t id = p->id; uint16_t hero = man(w, {0, .05f, 0}, AK_PLAYER), near = 0;
        for (int k = 0; k < 4; k++) near = man(w, {at.x + 1.1f * sinf(k * PI / 2), .05f, at.z + 1.1f * cosf(k * PI / 2)});
        Tally t = run(w, 240, [&](int k) { if (k == 30) w.emit({EV_KICK, M_WOOD, 0, hero, id, at, {0, 0, 1}, {}, 1}); });
        printf("powder: %d blasts, %d splits, %d deaths, %d fires\n", t.boom, t.split, t.death, t.fire);
        CHECK(t.boom >= 1 && t.split >= 1 && t.death >= 1, "a feeble blast");
        CHECK(w.actorSim(near) && w.actorSim(near)->lastHitBy == hero, "the kick earned nothing");
    }
    {   SimWorld w; w.loadArena(ARENA_SMIA, 2);
        float r = (LAVA_R0 + LAVA_R1) * .5f - .8f; uint16_t a = man(w, {r * sinf(.8f), 0, r * cosf(.8f)}), b = man(w, {0, .05f, r});   // the second stands on a bridge
        bool burnt = false, safe = true;
        run(w, 240, [&](int) { burnt |= (w.st.actor(a)->status & ST_BURN) != 0; safe &= !(w.st.actor(b)->status & ST_BURN); });
        float d = hypotf(w.st.actor(a)->pos.x, w.st.actor(a)->pos.z);
        printf("lava: burnt %d, bridge safe %d, came out to %.1f m\n", burnt, safe, d);
        CHECK(burnt && safe, "lava");
        CHECK(d < LAVA_R0 + .1f, "stuck in the lava at %.1f", d);
    }
    {   auto play = [] { SimWorld w; w.loadArena(5, 7); for (int k = 0; k < 12; k++) man(w, {k % 2 ? 1.f : -1.f, .05f, -8.f + k * 1.2f}); double ms = 0;
            for (int k = 0; k < 360; k++) { w.st.events.clear(); w.step(); auto t0 = std::chrono::steady_clock::now(); hazardStep(w, SIM_DT); ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
            float h = 0; for (auto& p : w.st.pieces) h += p.x.pos.x * 3 + p.x.pos.y * 5 + p.x.pos.z; return std::tuple{w.st.pieces.size(), h, ms / 360}; };
        auto [n, h, ms] = play(); auto [n2, h2, ms2] = play();
        printf("12 fighters: %.3f ms per tick, %zu pieces, repeat %s\n", std::min(ms, ms2), n, n == n2 && h == h2 ? "identical" : "differs");
        CHECK(std::min(ms, ms2) < 1.5, "too slow: %.2f ms", std::min(ms, ms2));
    }
    printf(fails ? "%d failures\n" : "ok\n", fails);
    return fails != 0;
}
