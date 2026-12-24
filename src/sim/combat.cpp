#include "sim/combat.h"
#include <unordered_map>
// SKELETON combat: an edge that enters a body fast enough splits the piece at once along the sweep plane.
// The combat agent replaces this with energy-based cut tracks, wounds, blunt trauma, armour and arrows.
struct CombatState { std::unordered_map<uint64_t, float> cooldown; };
void CombatDeleter::operator()(CombatState* c) const { delete c; }
CombatPtr makeCombat() { return CombatPtr(new CombatState); }

void combatStep(CombatState& c, SimWorld& w, float dt) {
    std::erase_if(c.cooldown, [&](auto& k) { return (k.second -= dt) <= 0; });
    for (size_t wi = 0; wi < w.st.weapons.size(); wi++) {
        WeaponEntity e = w.st.weapons[wi];
        if (!e.holder) continue;
        const Actor* holder = w.st.actor(e.holder);
        for (auto& z : weaponDef(e.def).zones) {
            if (z.type != Z_EDGE) continue;
            for (size_t pi = 0; pi < w.st.pieces.size(); pi++) {
                Piece& p = w.st.pieces[pi];
                const Actor* a = w.st.actor(p.actor);
                if (!a || p.actor == e.holder || (a->team == holder->team && a->alive)) continue;
                if (length(p.x.pos - e.x.pos) > 2.2f) continue;
                uint64_t key = (uint64_t)e.id << 32 | p.id;
                if (c.cooldown.count(key)) continue;
                for (int s = 0; s <= 12; s++) {
                    Vector3 lp = lerp(z.a, z.b, s / 12.f), pos = e.x.apply(lp);
                    if (!insidePiece(a->body, p, p.x.inv(pos))) continue;
                    Vector3 v = pos - e.prevX.apply(lp); v = v / dt - p.vel;
                    float sp = length(v);
                    if (sp < 5) break;
                    Vector3 edge = e.x.dir(normalize(z.b - z.a)), n = normalize(cross(edge, v));
                    Vector3 ln = p.x.invDir(n); float d = dot(ln, p.x.inv(pos));
                    w.emit({EV_CUT, tissueAt(a->body, p.part, p.x.inv(pos)), 0, p.id, e.id, pos, v, n, 20 * sp});
                    if (auto* as = w.actorSim(p.actor)) as->lastHitBy = e.holder;
                    c.cooldown[key] = .3f;
                    w.impulse(p.id, pos, normalize(v) * 8);
                    if (uint32_t nid = w.splitPiece(p.id, ln, d)) c.cooldown[(uint64_t)e.id << 32 | nid] = .3f;
                    break;
                }
            }
        }
    }
    for (auto& p : w.st.projectiles) {
        p.age += dt; p.prevX = p.x;
        p.vel.y -= 9.8f * dt; p.x.pos += p.vel * dt;
    }
    std::erase_if(w.st.projectiles, [](auto& p) { return p.age > 20; });
}
void vitalsStep(SimWorld& w, float dt) {
    for (auto& a : w.st.actors) {
        if (!a.alive) continue;
        for (int k = 0; k < PART_COUNT; k++) if (!a.piece[k]) a.blood -= dt * .08f;
        a.hp = a.blood;
        if (!a.piece[P_HEAD] || !a.piece[P_BELLY] || a.blood < .4f) {
            a.alive = false; a.hp = 0;
            ActorSim* s = w.actorSim(a.id);
            w.emit({EV_DEATH, M_NONE, (int16_t)(a.piece[P_HEAD] ? DC_BLOOD : DC_DECAP), a.id, s->lastHitBy, a.pos, {}, {}, 1});
            w.setLimp(a.id);
        }
    }
}
