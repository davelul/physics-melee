#include "sim/ai_brain.h"

const Style& styleOf(ActorKind k) {
    //                          aggr  cour  parry feint power back  windup combo  head torso arms legs   ring rush
    static const Style T[AK_COUNT] = {
        /* player      */ {.6f, 1.f, .8f, .1f, .3f, .4f, 1.f, 2, {.25f, .4f, .2f, .15f}, 0, false},
        /* peasant     */ {.35f, .35f, .15f, 0, 0, .5f, 1.15f, 1, {.08f, .55f, .22f, .15f}, .8f, false},
        /* raider      */ {.75f, .6f, .35f, .05f, .3f, .3f, .95f, 3, {.2f, .4f, .25f, .15f}, .3f, true},
        /* swordsman   */ {.6f, .8f, 1.f, .3f, .2f, .7f, .9f, 2, {.25f, .25f, .35f, .15f}, 0, false},
        /* archer      */ {.35f, .5f, .3f, 0, 0, .8f, 1.f, 1, {.15f, .55f, .15f, .15f}, 1.5f, false},
        /* knight      */ {.5f, 1.f, .8f, .06f, .55f, .1f, 1.15f, 2, {.3f, .35f, .2f, .15f}, 0, false},
        /* brute       */ {.7f, 1.f, 0, 0, .8f, 0, 1.45f, 2, {.2f, .5f, .1f, .2f}, 0, false},
        /* fanatic     */ {1.f, 1.f, .1f, .05f, .1f, 0, .78f, 5, {.2f, .4f, .3f, .1f}, 0, true},
        /* shieldbearer*/ {.35f, .9f, .6f, 0, .1f, .3f, 1.f, 1, {.3f, .4f, .1f, .2f}, 0, false},
        /* butcher     */ {.75f, 1.f, .1f, .05f, .7f, 0, 1.3f, 3, {.15f, .5f, .15f, .2f}, 0, false},
        /* twinblade   */ {.9f, 1.f, .8f, .25f, .3f, .6f, .72f, 4, {.25f, .3f, .3f, .15f}, 0, false},
        /* king        */ {.7f, 1.f, .7f, .2f, .6f, .2f, 1.05f, 3, {.3f, .3f, .25f, .15f}, 0, false},
    };
    return T[k < AK_COUNT ? k : AK_PEASANT];
}

void AiDeleter::operator()(AiState* a) const { delete a; }
AiPtr makeAi(uint32_t seed) { AiPtr p(new AiState); p->rng = Rng(seed); return p; }
void aiSetDifficulty(AiState& ai, float d) { ai.difficulty = std::clamp(d, .3f, 3.f); ai.fixedDifficulty = true; }
bool aiInfo(const AiState& ai, uint16_t actor, AiInfo& out) {
    static const char* names[MD_COUNT] = {"idle", "cheer", "ring", "engage", "flee", "cower", "fetch", "shoot", "crawl", "wander", "limp"};
    auto it = ai.brains.find(actor);
    if (it == ai.brains.end()) return false;
    const Brain& b = it->second;
    out = {names[b.mode], b.target, b.token, b.morale, b.sw.strikes, b.sw.lastGap, b.parry.noticed, b.parry.parries};
    return true;
}

void aiStep(AiState& S, SimWorld& w, float dt) {
    if (!S.fixedDifficulty) S.difficulty = w.st.run.wave > 0 ? std::min(1.7f, .68f + .045f * w.st.run.wave) : 1.f;
    if (w.arena() != S.world.arena) { S.world.setArena(w.arena()); S.nav.bake(w, S.world.radius); }
    if ((S.groupT -= dt) <= 0) { aiGroup(S, w, 1 / 15.f); S.groupT = 1 / 15.f; }
    for (auto& a : w.st.actors) {
        if (a.player >= 0 || !a.alive) continue;
        if (w.st.run.phase == RP_LOBBY) {   // practice dummies: stand, look, take it
            Intent in; in.yaw = a.yaw; in.blade = {.3f, .1f}; float best = 1e9f;
            for (auto& p : w.st.actors) if (p.team != a.team && p.alive && length(p.pos - a.pos) < best) best = length(p.pos - a.pos), in.yaw = yawTo(a.pos, p.pos);
            w.setIntent(a.id, in);
            continue;
        }
        auto [it, fresh] = S.brains.try_emplace(a.id);
        Brain& b = it->second;
        if (fresh) {
            b.id = a.id; b.kind = a.body.kind; b.rng = Rng(S.rng.next() ^ (uint64_t)a.id << 32);
            b.thinkT = S.rng.range(0, .06f);           // staggered
            b.strafe = b.rng.chance(.5f) ? 1.f : -1.f;
            b.stuckPos = a.pos; b.spReady = w.st.time + b.rng.range(1.5f, 4);
            b.morale = std::min(1.f, styleOf(b.kind).courage + .35f);
            b.lastHp = a.hp; b.lastBlood = a.blood;
            b.skill = saturate(enemyDef(b.kind).skill + (S.difficulty - 1) * .25f);
        }
        if ((b.thinkT -= dt) <= 0) {
            float step = 1 / 17.f;
            aiThink(S, w, b, a, step);
            b.thinkT += step;
        }
        aiPlay(S, w, b, a, dt);
    }
}
