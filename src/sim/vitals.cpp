// What injuries do to a body: blood loss, useless limbs, unconsciousness, dying and death.
#include "sim/damage.h"

namespace {
constexpr float LITRES = 5.f;
constexpr float DEAD_BLOOD = .42f, FAINT_BLOOD = .53f;
// litres/s through a fully severed main vessel of each part (compressed time: a lost leg kills in about 15 s)
const float ARTERY[PART_COUNT] = {.3f, .45f, .5f, .3f, .15f, .1f, .04f, .15f, .1f, .04f, .36f, .17f, .04f, .36f, .17f, .04f};

const PartId CHILD[PART_COUNT] = {P_NONE, P_NONE, P_NONE, P_NONE, P_LARM_L, P_HAND_L, P_NONE, P_LARM_R, P_HAND_R, P_NONE,
                                  P_SHIN_L, P_FOOT_L, P_NONE, P_SHIN_R, P_FOOT_R, P_NONE};

void statuses(CombatState& c, SimWorld& w, Actor& a, ActorInj& s, float dt) {
    // bits set by others (hazards, relics) get the usual duration
    struct { uint32_t bit; float* t; float usual; } st[] = {{ST_BURN, &s.burn, 4}, {ST_POISON, &s.poison, 8}, {ST_STUN, &s.stun, 1}, {ST_FROZEN, &s.frozen, 3.5f}, {ST_BLIND, &s.blind, 4}};
    for (auto& x : st) {
        if ((a.status & x.bit) && *x.t <= 0) *x.t = x.usual;
        if (*x.t > 0) { *x.t -= dt; a.status |= x.bit; if (*x.t <= 0) *x.t = 0, a.status &= ~x.bit; }
    }
    if (s.burn > 0) {
        float before = s.shock;
        s.shock += dt * .055f / toughness(a);
        if (before < 1 && s.shock >= 1) s.cause = DC_FIRE;
        a.pain = std::min(1.f, a.pain + dt * .5f);
        if ((s.burnTick -= dt) <= 0) {
            s.burnTick = .7f;
            uint32_t id = a.piece[c.rng.i(PART_COUNT)];
            if (Piece* p = w.st.piece(id)) {
                const PieceInj& in = injOf(c, *p);
                Vector3 r = c.rng.unit() * (in.radius * 1.5f), lp = in.mid + r, ld = normalize(r * -1.f);
                float t = traceFlesh(a.body, *p, in, lp, in.mid, 0);
                if (t <= 1) {
                    Wound wd; wd.kind = Wound::BURN; wd.tip = lerp(lp, in.mid, t); wd.dir = ld; wd.halfLen = c.rng.range(.03f, .06f); wd.width = wd.halfLen; wd.depth = .004f;
                    wd.edge = normalize(cross(ld, fabsf(ld.y) < .8f ? Vector3{0, 1, 0} : Vector3{1, 0, 0}));
                    if (p->wounds.size() < MAX_WOUNDS - 2) putWound(w, id, wd, nullptr);
                }
            }
            if (s.painCd <= 0) { s.painCd = .8f; w.emit({EV_PAIN, M_NONE, 0, a.id, 0, a.pos + Vector3{0, 1.6f, 0}, {}, {}, .6f}); }
        }
    }
    if (s.poison > 0) s.shock += dt * .04f / toughness(a);
}

void die(CombatState& c, SimWorld& w, uint16_t id, uint8_t cause) {
    Actor* a = w.st.actor(id);
    ActorInj& s = c.act[id];
    if (!a || !a->alive) return;
    bool hopeless = cause == DC_DECAP || cause == DC_BISECT || (cause == DC_CRUSH && c.inj[a->piece[P_HEAD]].brain >= 1);
    const ActorSim* as = w.actorSim(id);
    uint16_t killer = as ? as->lastHitBy : 0;
    if (a->player >= 0 && !hopeless) {
        if (s.down) return;
        s.down = true; a->status |= ST_DOWN; a->hp = 0;
        a->blood = std::max(a->blood, DEAD_BLOOD);
        w.emit({EV_PLAYER_DOWN, M_NONE, (int16_t)cause, id, killer, a->pos, {}, {}, 1});
        return;
    }
    a->alive = false; a->hp = 0; a->pain = 0; a->status &= ~(ST_DOWN | ST_STUN);
    s.dead = true; s.twitch = cause == DC_CRUSH || cause == DC_BLOOD ? 1.2f : 2.8f;
    w.emit({EV_DEATH, M_NONE, (int16_t)cause, id, killer, a->pos, {}, {}, 1});
    w.setLimp(id);
    const Actor* k = w.st.actor(killer);
    if (k && k->player >= 0 && a->team != k->team) {
        bool last = true;
        for (auto& o : w.st.actors) last &= !(o.alive && o.team == a->team);
        if (cause == DC_DECAP || cause == DC_BISECT || last) requestSlowmo(c);
    }
}

void twitch(CombatState& c, SimWorld& w, const Actor& a, float strength, float dt) {
    if (!c.rng.chance(dt * 9)) return;
    PartId part = (PartId)(P_UARM_L + c.rng.i(P_FOOT_R - P_UARM_L + 1));
    if (Piece* p = w.st.piece(a.piece[part])) w.impulse(p->id, p->x.pos + c.rng.unit() * .1f, c.rng.unit() * (strength * partInfo(a.body, part).mass));
}
}  // namespace

void applyStatus(SimWorld& w, uint16_t id, uint32_t bits, float sec) {
    Actor* a = w.st.actor(id);
    if (!a || !a->alive) return;
    CombatState& c = combatOf(w);
    ActorInj& s = c.act[id];
    float res = a->player >= 0 ? .6f : 1 / toughness(*a);
    auto add = [&](uint32_t b, float& t, float usual) { if (bits & b) t = std::max(t, (sec > 0 ? sec : usual) * res), a->status |= b; };
    add(ST_BURN, s.burn, 4); add(ST_POISON, s.poison, 8); add(ST_STUN, s.stun, 1); add(ST_FROZEN, s.frozen, 3.5f); add(ST_BLIND, s.blind, 4);
    if (bits & ST_ENRAGED) a->status |= ST_ENRAGED;
    if (bits & ST_BLEED) if (Piece* p = w.st.piece(a->piece[P_CHEST])) {   // the worst wound tears further open
        uint32_t worst = p->id;
        for (auto x : a->piece) if (x && c.inj[x].open > c.inj[worst].open) worst = x;
        c.inj[worst].open = std::min(.3f, c.inj[worst].open + .012f);
    }
}

void healActor(SimWorld& w, uint16_t id, float amount) {
    Actor* a = w.st.actor(id);
    if (!a || !a->alive) return;
    CombatState& c = combatOf(w);
    ActorInj& s = c.act[id];
    float k = saturate(1 - amount);
    s.shock *= k; s.isDying = false; s.cause = DC_BLOOD; s.dying = 0; s.down = false;
    a->status &= ~ST_DOWN;
    for (auto x : a->piece) if (x) {
        PieceInj& in = c.inj[x];
        in.open *= k; in.artery = in.artery > .5f && amount < .3f ? .3f : in.artery * k; in.internal *= k;
        in.muscle *= k; in.tendon *= k; in.heart *= k * .5f; in.lung *= k; in.brain *= k * .5f; in.organ *= k; in.spine = in.spine >= .6f && amount < .5f ? in.spine : in.spine * k;
        in.bone = in.bone >= 1 && amount < .5f ? 1 : in.bone * k;
        if (amount >= .99f) {
            in.sites.clear(); in.spilled = 0; in.arrows = 0;
            if (Piece* p = w.st.piece(x); p && !p->wounds.empty()) { p->wounds.clear(); p->woundRev++; }
            for (auto& pr : w.st.projectiles) if (pr.stuckPiece == x) pr.age = 1e9f;
        }
    }
    a->blood = std::min(1.f, std::max(a->blood, FAINT_BLOOD + .05f) + amount * .6f);
    a->pain *= k;
    s.lastBlood = a->blood;
}

void vitalsStep(SimWorld& w, float dt) {
    CombatState& c = combatOf(w);
    for (auto& p : w.st.pieces) {      // loose meat drips for a while
        if (p.attached) continue;
        PieceInj& in = c.inj[p.id];
        in.artery *= 1 - std::min(1.f, dt * .5f); in.open *= 1 - std::min(1.f, dt * .4f);
        p.bleed = in.open * .5f + in.artery * ARTERY[p.part];
        if (p.bleed < .0005f) p.bleed = 0;
    }
    std::vector<uint16_t> ids;
    for (auto& a : w.st.actors) ids.push_back(a.id);
    for (uint16_t id : ids) {
        Actor* a = w.st.actor(id);
        ActorSim* as = w.actorSim(id);
        if (!a || !as) continue;
        ActorInj& s = c.act[id];
        if (!a->alive) {
            if (!s.dead) {         // fell into the abyss, or was put down by the director
                s.dead = true;
                if (a->pos.y < -20) w.emit({EV_DEATH, M_NONE, DC_FALL, id, as->lastHitBy, a->pos, {}, {}, 1}), w.setLimp(id);
            }
            for (auto x : a->piece) if (Piece* p = w.st.piece(x)) { PieceInj& in = c.inj[x]; in.open *= 1 - dt * .5f; in.artery *= 1 - dt * .7f; p->bleed = in.open + in.artery * ARTERY[p->part]; }
            if (s.twitch > 0) { s.twitch -= dt; twitch(c, w, *a, .8f + s.twitch * .5f, dt); }
            continue;
        }
        // outside help: a cleared ST_DOWN or a jump in blood means someone treated the wounds
        if (s.down && !(a->status & ST_DOWN)) { a->status |= ST_DOWN; healActor(w, id, .5f); }
        else if (a->blood > s.lastBlood + .02f) healActor(w, id, a->blood >= .995f ? 1.f : std::min(.9f, (a->blood - s.lastBlood) * 1.6f));
        else if (a->hp >= .999f && s.shock > .05f && a->blood >= .999f) s.shock = 0;
        s.painCd -= dt;
        a->pain = std::max(0.f, a->pain - dt * .16f);
        a->poise = std::min(1.f, a->poise + dt * .3f);
        statuses(c, w, *a, s, dt);

        if (s.down) {       // the director counts down; the body only lies there
            a->hp = 0;
            w.knockdown(id, .4f);
            for (auto x : a->piece) if (Piece* p = w.st.piece(x)) p->bleed = std::min(.02f, c.inj[x].open + c.inj[x].artery * ARTERY[p->part]);
            if (!a->piece[P_HEAD]) die(c, w, id, DC_DECAP);
            else if (!a->piece[P_PELVIS] || !a->piece[P_BELLY]) die(c, w, id, DC_BISECT);
            s.lastBlood = a->blood;
            continue;
        }

        // ---- blood
        float loss = 0, clot = a->player >= 0 ? 2.3f : 1.f, heart = 0, lung = 0, brain = 0, organ = 0;
        float cap[PART_COUNT];
        uint32_t out = 0;         // no longer controllable
        bool spineHigh = false, spineLow = false;
        for (int k = 0; k < PART_COUNT; k++) {
            cap[k] = 1;
            Piece* p = w.st.piece(a->piece[k]);
            if (!p) { out |= 1u << k; continue; }
            PieceInj& in = c.inj[p->id];
            const float pulse = .75f + .35f * sinf((float)w.st.time * 8.5f + a->id);
            // a stump spurts, then the vessel cramps shut
            in.artery = in.artery > .28f ? in.artery - (in.artery - .26f) * dt / 13 * clot : in.artery * (1 - dt * .02f * clot);
            in.open *= 1 - dt / 16 * clot;
            in.internal *= 1 - dt / 45 * clot;
            float art = in.artery * ARTERY[k] * saturate((a->blood - .3f) * 2.2f);
            p->bleed = in.open + art * pulse;
            loss += in.open + art + in.internal;
            heart = std::max(heart, in.heart); lung = std::max(lung, in.lung); brain = std::max(brain, in.brain); organ = std::max(organ, in.organ);
            cap[k] = (1 - .75f * in.muscle) * (in.bone >= 1 ? .12f : 1 - .3f * in.bone) * (1 - std::min(.45f, in.dent * 4)) * powf(.78f, (float)std::min(in.arrows, 5));
            if (isLimb((PartId)k)) {
                bool hand = k == P_HAND_L || k == P_HAND_R, foot = k == P_FOOT_L || k == P_FOOT_R;
                if (in.bone >= 1 && !foot) out |= 1u << k;
                if (in.muscle > (hand ? .55f : .8f)) out |= 1u << k;
                // the tendons of the fingers run through the forearm
                if ((k == P_LARM_L || k == P_LARM_R) && in.muscle > .45f) out |= 1u << CHILD[k];
            } else if (in.spine > .6f) (k == P_HEAD || k == P_CHEST ? spineHigh : spineLow) = true;
        }
        for (int k = 0; k < PART_COUNT; k++) if ((out & (1u << k)) && CHILD[k] != P_NONE) out |= 1u << CHILD[k];
        const uint32_t legs = 1u << P_THIGH_L | 1u << P_SHIN_L | 1u << P_FOOT_L | 1u << P_THIGH_R | 1u << P_SHIN_R | 1u << P_FOOT_R;
        if (spineHigh || spineLow) out |= legs;
        if (heart > .25f) loss += .14f + .3f * heart;
        const float volume = LITRES * std::max(.6f, a->body.bulk * a->body.bulk * a->body.height / 1.8f);
        a->blood -= loss * dt * as->bleedMul * (a->player >= 0 ? .4f : 1.f) / volume;
        a->status = loss > .012f ? a->status | ST_BLEED : a->status & ~ST_BLEED;
        if (lung > .15f) s.shock += lung * dt * .035f;                 // breath runs out
        if (organ > .3f) s.shock += organ * dt * .012f;
        const uint32_t hands = 1u << P_HAND_L | 1u << P_HAND_R, shins = 1u << P_SHIN_L | 1u << P_SHIN_R;
        const bool wrecked = (out & hands) == hands && (out & shins) == shins;
        if (a->player < 0 && (s.shock > .75f || wrecked)) s.shock += dt * (wrecked ? .06f : .025f);    // nobody lingers for ever
        else s.shock = std::max(0.f, s.shock - dt * (a->player >= 0 ? .012f : .004f));

        // ---- strength
        float weak = .35f + .65f * saturate((a->blood - .46f) / .3f);
        float all = weak * (s.frozen > 0 ? .3f : 1) * (s.stun > 0 ? .25f : 1) * (1 - .3f * saturate(s.shock)) * (s.isDying ? .22f : 1);
        for (int k = 0; k < PART_COUNT; k++) {
            float v = cap[k] * all;
            if (out & (1u << k)) v = 0;
            if (v < .97f) w.weaken(id, (PartId)k, v);
        }
        uint32_t fresh = out & ~(uint32_t)s.disabled;
        float torn = 0;
        for (int k = P_UARM_L; k < PART_COUNT; k++) if (!a->piece[k] && !(s.lost & (1u << k))) torn += isLeg((PartId)k) ? .075f : .055f;
        s.lost = 0;
        for (int k = 0; k < PART_COUNT; k++) if (!a->piece[k]) s.lost |= (uint16_t)(1u << k);
        if (torn > 0) { s.painCd = 0; hurtActor(c, w, id, torn, 1); }
        s.disabled = (uint16_t)out;
        a->disabledParts = (uint16_t)out;
        for (int h = 0; h < 2; h++) if (a->weapon[h] && (out & (1u << (h ? P_HAND_L : P_HAND_R)))) w.drop(id, h);
        const uint32_t left = 1u << P_THIGH_L | 1u << P_SHIN_L, right = 1u << P_THIGH_R | 1u << P_SHIN_R;
        if (fresh & (left | right)) w.knockdown(id, a->player >= 0 ? 1.f : 1.8f);          // the leg folds
        bool wreck = (spineHigh || spineLow) && a->piece[P_PELVIS];
        if (wreck) w.knockdown(id, .3f);
        if (a->player >= 0 && (wreck || a->blood < FAINT_BLOOD)) { die(c, w, id, wreck ? DC_SPINE : DC_BLOOD); s.lastBlood = a->blood; continue; }   // a player who cannot get up can be helped up
        if (a->blood < FAINT_BLOOD && !s.isDying) w.knockdown(id, .5f);

        // ---- death
        auto doom = [&](float sec, uint8_t cause) { if (!s.isDying) { s.isDying = true; s.dying = sec; s.cause = cause; } };
        a = w.st.actor(id);
        if (!a->piece[P_HEAD]) { die(c, w, id, DC_DECAP); continue; }
        if (!a->piece[P_PELVIS] || !a->piece[P_BELLY]) {
            if (a->player < 0 && !s.isDying && c.rng.chance(.55f)) doom(c.rng.range(1.5f, 3.5f), DC_BISECT);    // the upper half has not understood yet
            else if (!s.isDying) { die(c, w, id, DC_BISECT); continue; }
            w.knockdown(id, .4f);
            twitch(c, w, *a, 2.2f, dt * 1.5f);
        }
        if (brain >= .6f) { die(c, w, id, s.cause == DC_DECAP ? DC_DECAP : s.cause == DC_CRUSH || c.inj[a->piece[P_HEAD]].bone >= 1 ? DC_CRUSH : DC_BRAIN); continue; }
        if (c.inj[a->piece[P_HEAD]].spine > .6f) doom(.6f, DC_SPINE);
        else if (heart >= .3f) doom(c.rng.range(1.4f, 4.f) * (1.3f - heart * .8f), DC_HEART);
        if (s.isDying && (s.dying -= dt) <= 0) { die(c, w, id, s.cause); if (a->alive) continue; continue; }
        if (a->blood < DEAD_BLOOD) { die(c, w, id, heart > .25f ? DC_HEART : DC_BLOOD); continue; }
        if (s.shock >= 1) { die(c, w, id, s.cause == DC_FIRE ? DC_FIRE : c.inj[a->piece[P_CHEST]].internal + c.inj[a->piece[P_BELLY]].internal > .02f ? DC_CRUSH : s.poison > 0 ? DC_OTHER : DC_BLOOD); continue; }
        a->hp = saturate((a->blood - DEAD_BLOOD) / (1 - DEAD_BLOOD)) * (1 - saturate(s.shock)) * (1 - brain) * (s.isDying ? .15f : 1.f);
        s.lastBlood = a->blood;
    }
}
