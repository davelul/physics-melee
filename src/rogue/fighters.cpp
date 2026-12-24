#include <cstring>
#include "rogue/director_impl.h"
#include "rogue/meta.h"
// Bodies and what they carry.

using DI = Director::Impl;

uint32_t limbGroup(PartId p) {
    uint32_t b = 1u << p;
    for (uint32_t g : {ARM_L, ARM_R, LEG_L, LEG_R, HEAD_BIT}) if (g & b) return g;
    return TORSO;
}
static bool ranged(const WeaponDef& d) { return d.cls == WC_BOW || d.cls == WC_CROSSBOW || d.cls == WC_THROWN; }

int DI::relic(int s, RelicId id) { int n = 0; for (auto r : slot(s).relics) n += r == id; return n; }
bool DI::hasRanged(int s) { for (auto d : slot(s).weapons) if (d && ranged(weaponDef(d))) return true; return false; }
int DI::setCount(int s, int set) {   // different pieces of the set, not body parts
    uint64_t seen = 0; int n = 0;
    for (int k = 0; k < PART_COUNT; k++) {
        uint16_t a = slot(s).armor[k];
        if (!a || armorDef(a).set != set || px[s].lo.armorHp[k] <= 0 || (seen >> (a & 63) & 1)) continue;
        seen |= 1ull << (a & 63); n++;
    }
    return n;
}

// ------------------------------------------------------------------------------- players
void DI::applyClass(int s, bool keepWeapon) {
    auto& p = slot(s); auto& x = px[s];
    stowWeapons(s);
    const ClassDef& c = classDefs()[p.startClass < classDefs().size() ? p.startClass : 0];
    if (!keepWeapon) p.startWeapon = c.weapon;
    memset(p.weapons, 0, sizeof p.weapons); memset(p.armor, 0, sizeof p.armor);
    p.weapons[0] = p.startWeapon; p.weapons[1] = c.offhand; p.activeSlot = 0;
    p.arrows = c.arrows;
    x.lo = {};
    if (hasRanged(s)) p.arrows = std::max(p.arrows, 24);
    for (auto a : c.armors) for (int k = 0; k < PART_COUNT; k++) if (armorDef(a).parts >> k & 1) { p.armor[k] = a; x.lo.armorHp[k] = 1; }
}
void DI::spawnPlayer(int s, Vector3 pos, float yaw, float blood) {
    auto& p = slot(s); auto& x = px[s];
    BodyDef b; b.kind = AK_PLAYER; b.seed = 100 + s; b.palette = (uint8_t)s;
    int dwarf = relic(s, RL_DWARF), giant = relic(s, RL_GIANT);
    if (dwarf && giant) b.bulk = 1.5f;             // the curses meet in the middle
    else if (dwarf) { b.height = 1.35f; b.bulk = .95f; }
    else if (giant) { b.height = 2.15f; b.bulk = 1.25f; }
    uint16_t armor[PART_COUNT];
    for (int k = 0; k < PART_COUNT; k++) armor[k] = x.lo.armorHp[k] > 0 ? p.armor[k] : 0;
    if (length(pos) > .1f && !yaw) yaw = atan2f(-pos.x, -pos.z);
    p.actor = w->spawnActor(b, TEAM_PLAYERS, pos, yaw, armor);
    Actor* a = st().actor(p.actor);
    a->player = (int8_t)s; memcpy(a->name, p.name, sizeof a->name); a->blood = blood; a->hp = blood;
    for (int k = 0; k < PART_COUNT; k++) if (Piece* q = st().piece(a->piece[k])) if (q->armor) q->armorHp = x.lo.armorHp[k];
    x.life = Life::UP; x.held[0] = x.held[1] = 0; x.heldSlot[0] = x.heldSlot[1] = -1; x.equipCd = 0; x.tipValid = false;
    x.downT = x.reviveT = 0;
}
Scars DI::scars(int s) {
    Scars c;
    Actor* a = st().actor(slot(s).actor);
    if (!a) return c;
    c.blood = a->blood;
    for (int k = 0; k < PART_COUNT; k++) {
        Piece* q = st().piece(a->piece[k]);
        if (!q) { c.missing |= 1u << k; continue; }
        c.cuts[k] = q->cuts; c.dents[k] = q->dents; c.bloody[k] = q->bloody;
    }
    return c;
}
uint32_t DI::damagedParts(int s) {
    Scars c = scars(s);
    uint32_t m = c.missing;
    for (int k = 0; k < PART_COUNT; k++) if (!c.cuts[k].empty()) m |= 1u << k;
    return m;
}
void DI::removePart(uint16_t actor, PartId part) {
    Actor* a = st().actor(actor);
    if (!a) return;
    a->disabledParts |= 1u << part;
    uint32_t id = a->piece[part];
    a->piece[part] = 0;
    for (int k = 0; k < PART_COUNT; k++) if (k != part && partInfo((PartId)k).parent == part && a->piece[k]) removePart(actor, (PartId)k);
    if (id) w->removePiece(id);
}
void DI::applyScars(int s, const Scars& c, uint32_t regrow) {
    uint16_t id = slot(s).actor;
    size_t quiet = st().events.size();
    for (int k = 0; k < PART_COUNT; k++) {
        if ((regrow >> k & 1) || !st().actor(id)) continue;
        uint32_t pc = st().actor(id)->piece[k];
        if (!pc) continue;
        if (c.missing >> k & 1) { removePart(id, (PartId)k); continue; }
        for (auto& cut : c.cuts[k]) w->splitPiece(pc, cut.n, cut.d);
        for (auto& d : c.dents[k]) w->addDent(pc, d);
        if (Piece* q = st().piece(pc)) q->bloody = std::max(q->bloody, c.bloody[k] * .4f);
    }
    std::vector<uint32_t> off;
    for (auto& q : st().pieces) if (q.actor == id && !q.attached) off.push_back(q.id);
    for (auto q : off) w->removePiece(q);
    st().events.resize(std::min(quiet, st().events.size()));      // old injuries, nobody screams twice
}
// The field surgeon: stops the bleeding, mends muscle and organs. What is gone stays gone unless it is in `regrow`.
void DI::rebuildPlayer(int s, float blood, uint32_t regrow, const Vector3* at) {
    auto& p = slot(s);
    Actor* a = st().actor(p.actor);
    if (!a) return;
    stowWeapons(s);
    Scars c = scars(s);
    a = st().actor(p.actor);
    Vector3 pos = at ? *at : a->pos; float yaw = a->yaw; Intent in = w->actorSim(p.actor)->intent;
    pos.y = std::max(pos.y, 0.f) + .03f;
    w->removeActor(p.actor);
    spawnPlayer(s, pos, yaw ? yaw : .001f, 1);
    applyScars(s, c, regrow);
    if (a = st().actor(p.actor); a) a->blood = a->hp = blood;
    w->setIntent(p.actor, in);
}

// ------------------------------------------------------------------------------- weapons
void DI::stowWeapons(int s) {      // put everything on the back; syncWeapons draws it again
    auto& x = px[s];
    for (int h = 0; h < 2; h++) {
        if (WeaponEntity* e = st().weapon(x.held[h])) {
            // A downed player drops what he holds. It is still his unless somebody else took it.
            if (x.heldSlot[h] >= 0 && (!e->holder || e->holder == slot(s).actor)) {
                x.lo.dur[x.heldSlot[h]] = e->durability; x.lo.bloody[x.heldSlot[h]] = e->bloody;
                w->removeWeapon(e->id);
            }
        } else if (x.heldSlot[h] >= 0) slot(s).weapons[x.heldSlot[h]] = 0;   // broken, or a comrade has it now
        x.held[h] = 0; x.heldSlot[h] = -1;
    }
}
void DI::syncWeapons(int s, float dt) {
    auto& p = slot(s); auto& x = px[s];
    x.equipCd -= dt;
    Actor* a = st().actor(p.actor);
    if (!a || x.life != Life::UP || !a->alive) return;
    for (int h = 0; h < 2; h++) {              // noticed that something left the hand?
        if (!x.held[h]) continue;
        WeaponEntity* e = st().weapon(x.held[h]);
        int k = x.heldSlot[h];
        if (e && e->holder == p.actor && a->weapon[h] == e->id) {
            x.lo.dur[k] = e->durability; x.lo.bloody[k] = e->bloody;
            if (e->durability > 0) continue;
            w->emit({EV_WEAPON_BREAK, weaponDef(e->def).mat, 0, e->id, 0, e->x.pos, {}, {}, 1});
            w->removeWeapon(e->id);
        } else if (e) x.lost.push_back({e->id, k});
        p.weapons[k] = 0; x.held[h] = 0; x.heldSlot[h] = -1; x.equipCd = .4f;
        a = st().actor(p.actor);
        if (k == p.activeSlot) for (int j = 0; j < 3; j++) if (p.weapons[j] && weaponDef(p.weapons[j]).cls != WC_SHIELD) { p.activeSlot = (uint8_t)j; break; }
    }
    int want[2] = {-1, -1};
    bool hand[2] = {!a->partDisabled(P_HAND_R) && a->piece[P_HAND_R], !a->partDisabled(P_HAND_L) && a->piece[P_HAND_L]};
    auto cls = [&](int k) { return weaponDef(p.weapons[k]).cls; };
    int act = p.activeSlot < 3 ? p.activeSlot : 0, shield = -1;
    for (int k = 2; k >= 0; k--) if (p.weapons[k] && cls(k) == WC_SHIELD) shield = k;
    if (p.weapons[act] && cls(act) == WC_SHIELD) {
        shield = act; act = -1;
        for (int k = 2; k >= 0; k--) if (p.weapons[k] && k != shield && cls(k) != WC_SHIELD && !weaponDef(p.weapons[k]).twoHanded) act = k;
    }
    if (act >= 0 && !p.weapons[act]) act = -1;
    if (hand[0]) want[0] = act;
    else if (hand[1] && act >= 0) want[1] = act;              // the other arm has to do
    if (hand[1] && want[1] < 0 && !(act >= 0 && weaponDef(p.weapons[act]).twoHanded)) {
        want[1] = shield;
        if (shield < 0 && act >= 0 && relic(s, RL_TWIN_HANDS))
            for (int k = 2; k >= 0; k--) if (k != act && p.weapons[k] && !weaponDef(p.weapons[k]).twoHanded && !ranged(weaponDef(p.weapons[k]))) want[1] = k;
    }
    for (int h = 0; h < 2; h++) {
        if (x.heldSlot[h] == want[h] && (want[h] < 0 || st().weapon(x.held[h])->def == p.weapons[want[h]])) continue;
        if (x.held[h]) { w->removeWeapon(x.held[h]); x.held[h] = 0; x.heldSlot[h] = -1; x.equipCd = std::max(x.equipCd, .18f); }
        if (want[h] < 0 || x.equipCd > 0 || x.heldSlot[1 - h] == want[h]) continue;
        a = st().actor(p.actor);
        if (a->weapon[h]) w->drop(p.actor, h);
        uint32_t id = w->spawnWeapon(p.weapons[want[h]], {a->pos + Vector3{0, 1, 0}, {0, 0, 0, 1}});
        WeaponEntity* e = st().weapon(id);
        e->durability = std::max(.02f, x.lo.dur[want[h]]); e->bloody = x.lo.bloody[want[h]];
        w->equip(p.actor, id, h);
        if (st().actor(p.actor)->weapon[h] != id) { w->removeWeapon(id); x.equipCd = 1; continue; }
        x.held[h] = id; x.heldSlot[h] = (int8_t)want[h];
    }
}
void DI::dropSlot(int s, int k, bool toss) {
    auto& p = slot(s); auto& x = px[s];
    if (k < 0 || k > 2 || !p.weapons[k]) return;
    Actor* a = st().actor(p.actor);
    uint32_t id = 0;
    for (int h = 0; h < 2; h++) if (x.heldSlot[h] == k) {
        id = x.held[h]; x.held[h] = 0; x.heldSlot[h] = -1;
        w->drop(p.actor, h);
        if (!st().weapon(id)) { p.weapons[k] = 0; x.lo.dur[k] = 1; x.lo.bloody[k] = 0; return; }   // thrown or broken this very tick
    }
    if (!id && a) {
        id = w->spawnWeapon(p.weapons[k], {a->pos + Vector3{0, 1, 0} + yawForward(a->yaw) * .5f, {0, 0, 0, 1}});
        if (auto* e = st().weapon(id)) { e->durability = x.lo.dur[k]; e->bloody = x.lo.bloody[k]; }
    }
    if (a && id) {
        float m = weaponDef(p.weapons[k]).mass;
        w->weaponImpulse(id, st().weapon(id)->x.pos, (yawForward(a->yaw) * (toss ? 5.f : 1.5f) + Vector3{0, 2, 0}) * m);
    }
    p.weapons[k] = 0; x.lo.dur[k] = 1; x.lo.bloody[k] = 0;
}
int DI::placeWeapon(int s, uint16_t def, float dur, float bloody) {
    auto& p = slot(s); auto& x = px[s];
    bool shield = weaponDef(def).cls == WC_SHIELD;
    int k = -1;
    if (shield) for (int j = 0; j < 3; j++) if (p.weapons[j] && weaponDef(p.weapons[j]).cls == WC_SHIELD) k = j;
    if (k < 0) for (int j = 2; j >= 0; j--) if (!p.weapons[j]) k = j;
    if (k < 0) k = shield ? (p.activeSlot + 1) % 3 : p.activeSlot;
    dropSlot(s, k, false);
    p.weapons[k] = def; x.lo.dur[k] = dur; x.lo.bloody[k] = bloody;
    if (!shield) p.activeSlot = (uint8_t)k;
    return k;
}
void DI::wearArmor(int s, uint16_t def) {
    auto& p = slot(s); auto& x = px[s];
    int before[16]{};
    for (size_t k = 1; k < armorSets().size(); k++) before[k] = setCount(s, (int)k);
    for (int k = 0; k < PART_COUNT; k++) if (armorDef(def).parts >> k & 1) {
        p.armor[k] = def; x.lo.armorHp[k] = 1;
        w->setArmor(p.actor, (PartId)k, def);
    }
    int set = armorDef(def).set;
    if (set && before[set] < armorSets()[set].need && setCount(s, set) >= armorSets()[set].need)
        banner(std::string(armorSets()[set].name) + "\n" + armorSets()[set].desc, 5);
}

// ------------------------------------------------------------------------------- stats
void DI::refreshStats(int s, float) {
    auto& p = slot(s); auto& x = px[s];
    ActorSim* a = w->actorSim(p.actor); Actor* me = st().actor(p.actor);
    if (!a || !me) return;
    float dmg = 1, force = 1, armor = 1, bleed = 1, stam = 1, steal = 0, speed = 4.2f;
    dmg += .12f * relic(s, RL_WHETSTONE); armor += .15f * relic(s, RL_THICK_HIDE);
    bleed *= powf(.8f, (float)relic(s, RL_BLOOD_SAUSAGE)); speed *= 1 + .08f * relic(s, RL_JESTER_FEET);
    force += .12f * relic(s, RL_SMITH_ARM); stam += .2f * relic(s, RL_OX_HEART);
    steal += .06f * relic(s, RL_VAMPIRE_TOOTH);
    if (int n = relic(s, RL_BERSERK)) dmg *= 1 + .6f * n * saturate((.95f - me->blood) / .4f);
    if (int n = relic(s, RL_DEATH_DANCE)) dmg *= 1 + std::min(.5f, .05f * p.combo) * n;
    if (relic(s, RL_LIMB_KING)) dmg *= 1 + std::min(.5f, .02f * (x.limbs / 5));
    if (int n = relic(s, RL_GLASS_CANNON)) { dmg *= powf(1.7f, (float)n); armor *= powf(.5f, (float)n); bleed *= powf(1.5f, (float)n); }
    if (int n = relic(s, RL_BLOOD_PACT)) { dmg *= 1 + .35f * n; steal += .08f * n; }
    if (int n = relic(s, RL_LEAD_EDGE)) { dmg *= 1 + .5f * n; force *= powf(.72f, (float)n); }
    if (relic(s, RL_DWARF)) speed *= 1.25f;
    if (relic(s, RL_GIANT)) { force *= 1.35f; speed *= .88f; }
    if (relic(s, RL_THORN_CROWN)) dmg *= 1.2f;
    if (x.die == 1) dmg *= 2; else if (x.die == 2) speed *= 1.5f; else if (x.die == 3) armor *= .5f;
    float kg = 0;
    for (int k = 0; k < PART_COUNT; k++) if (p.armor[k] && x.lo.armorHp[k] > 0) kg += armorDef(p.armor[k]).weight;
    if (setCount(s, 1) >= armorSets()[1].need) dmg *= 1.2f;
    if (setCount(s, 4) >= armorSets()[4].need) { armor *= 1.35f; kg *= .3f; }
    if (setCount(s, 5) >= armorSets()[5].need) { speed *= 1.15f; force *= 1.15f; }
    speed *= 1 - std::min(.3f, kg * .008f);
    if (mod == MOD_BLOOD_MOON) bleed *= 2;
    if (mod == MOD_FROST) speed *= .92f;
    // swinging a two-hander with what is left
    for (int h = 0; h < 2; h++) if (auto* e = st().weapon(me->weapon[h])) {
        const WeaponDef& d = weaponDef(e->def);
        if (d.twoHanded && (!me->piece[P_HAND_L] || !me->piece[P_HAND_R])) force *= d.mass > 3 ? .45f : .6f;
    }
    a->damageMul = dmg; a->weaponForce = force; a->armorMul = armor; a->bleedMul = bleed; a->staminaMul = stam; a->lifesteal = steal; a->moveSpeed = speed;
    if (relic(s, RL_BLOOD_PACT)) me->blood = std::min(me->blood, .75f);
    // wear and tear: half of it is refunded with oiled steel
    if (int n = relic(s, RL_OILED_STEEL)) for (int h = 0; h < 2; h++) if (auto* e = st().weapon(x.held[h])) {
        float before = x.lo.dur[x.heldSlot[h]];
        if (e->durability < before) e->durability += (before - e->durability) * (1 - powf(.5f, (float)n));
    }
    for (int k = 0; k < PART_COUNT; k++) {
        Piece* q = st().piece(me->piece[k]);
        x.lo.armorHp[k] = p.armor[k] && q && q->armor ? q->armorHp : 0;
    }
}
void DI::heal(int s, float blood, bool shared) {
    Actor* a = st().actor(slot(s).actor);
    if (!a || px[s].life != Life::UP) return;
    // vitals answers a jump of more than .02 by also mending wounds and adding as much again
    float cap = relic(s, RL_BLOOD_PACT) ? .75f : 1.f;
    a->blood = std::min(cap, a->blood + (blood > .04f ? blood * .51f : std::min(blood, .02f)));
    if (shared || !relic(s, RL_BLOOD_BOND)) return;
    for (int t = 0; t < MAX_PLAYERS; t++) if (t != s && slot(t).connected) heal(t, blood * .5f, true);
}

// ------------------------------------------------------------------------------- buttons, falling and getting up
void DI::buttons(int s, float) {
    auto& p = slot(s); auto& x = px[s];
    ActorSim* a = w->actorSim(p.actor); Actor* me = st().actor(p.actor);
    if (!a || !me) { x.prevButtons = 0; return; }
    uint16_t now = a->intent.buttons, hit = now & ~x.prevButtons;
    // The slots own the player's weapons, so the body must not act on these by itself. Restored in afterSim(): the same
    // intent may serve several ticks.
    x.rawButtons = now; x.masked = true;
    a->intent.buttons &= ~(B_INTERACT | B_DROP | B_SLOT1 | B_SLOT2 | B_SLOT3);
    x.prevButtons = now;
    if (hit & B_READY) ready(s, 0);
    if (x.life != Life::UP) return;
    for (int k = 0; k < 3; k++) if ((hit & (B_SLOT1 << k)) && p.weapons[k]) p.activeSlot = (uint8_t)k;
    if (hit & B_DROP) dropSlot(s, p.activeSlot, true);
    if (hit & B_INTERACT) {
        bool nurse = false;
        for (int t = 0; t < MAX_PLAYERS; t++) if (t != s && px[t].life == Life::DOWN) if (auto* o = st().actor(slot(t).actor)) nurse |= length(o->pos - me->pos) < 1.9f;
        uint32_t best = 0; float d = 1.8f; bool limb = false; uint16_t def = 0;
        for (auto& e : st().weapons) if (!e.holder && e.durability > 0) { float l = length(e.x.pos - me->pos); if (l < d) { d = l; best = e.id; limb = false; def = e.def; } }
        d = std::min(d, 1.4f);
        if (!best) for (auto& q : st().pieces) if (!q.attached && (q.part == P_LARM_L || q.part == P_LARM_R || q.part == P_SHIN_L || q.part == P_SHIN_R)) {
            float l = length(q.x.pos - me->pos);
            if (l < d) { d = l; best = q.id; limb = true; def = q.part == P_LARM_L || q.part == P_LARM_R ? WID_ARM : WID_LEG; }
        }
        if (best && !nurse) {
            float dur = 1, bl = 1; Vector3 at = me->pos;
            if (limb) {      // the whole loose chunk becomes the club
                uint16_t owner = st().piece(best)->actor; Vector3 c = st().piece(best)->x.pos;
                uint32_t g = limbGroup(st().piece(best)->part);
                std::vector<uint32_t> gone;
                for (auto& q : st().pieces) if (q.actor == owner && !q.attached && (g >> q.part & 1) && length(q.x.pos - c) < .7f) gone.push_back(q.id);
                for (auto q : gone) w->removePiece(q);
            } else { auto* e = st().weapon(best); dur = e->durability; bl = e->bloody; w->removeWeapon(best); }
            placeWeapon(s, def, dur, bl);
            if (hasRanged(s) && p.arrows < 6) p.arrows = 6;
            w->emit({EV_PICKUP, weaponDef(def).mat, IK_WEAPON, p.actor, def, at, {}, {}, 1});
        }
    }
}
void DI::afterSim() {
    for (int s = 0; s < MAX_PLAYERS; s++) {
        auto& x = px[s];
        if (!slot(s).connected) continue;
        if (x.masked) if (auto* a = w->actorSim(slot(s).actor)) a->intent.buttons = x.rawButtons;
        x.masked = false;
        if (x.life != Life::DOWN) continue;
        if (Actor* a = st().actor(slot(s).actor)) { a->hp = saturate(x.downT / DOWN_TIME); a->draw = saturate(x.reviveT / REVIVE_TIME); }
    }
}
void DI::revive(int s, int helper) {
    auto& p = slot(s);
    Actor* a = st().actor(p.actor);
    if (!a) return;
    rebuildPlayer(s, .7f, 0);
    px[s].life = Life::UP;
    w->emit({EV_REVIVE, M_NONE, (int16_t)s, p.actor, helper >= 0 ? slot(helper).actor : 0u, st().actor(p.actor)->pos, {}, {}, 1});
}
void DI::playerLife(int s, float dt) {
    auto& p = slot(s); auto& x = px[s];
    Actor* a = st().actor(p.actor);
    bool fightOn = run().phase == RP_FIGHT;
    if (x.life == Life::DEAD) {
        if (!fightOn && run().phase != RP_GAMEOVER && (x.respawnT -= dt) <= 0) {
            const auto& sp = w->arena()->playerSpawns;
            if (a) w->removeActor(p.actor);
            for (float& hp : x.lo.armorHp) hp = std::max(hp, run().phase == RP_LOBBY ? 1.f : 0.f);
            spawnPlayer(s, sp[s % sp.size()], 0, .8f);
        }
        return;
    }
    if (!a) { x.life = Life::DEAD; x.respawnT = 0; return; }
    if (x.life == Life::UP) {
        if (a->alive && !(a->status & ST_DOWN)) return;
        bool head = a->piece[P_HEAD], whole = a->piece[P_BELLY] && a->piece[P_PELVIS] && a->piece[P_CHEST];
        if (a->pos.y < -10) whole = false;
        // the weapons he dropped belong to him while he lies there
        if (relic(s, RL_LAST_WORD)) {
            Vector3 c = a->pos;
            w->emit({EV_EXPLOSION, M_NONE, 1, p.actor, 0, c + Vector3{0, .8f, 0}, {}, {}, 5});
            for (auto& [id, e] : ex) if (!e.dead) if (Actor* q = st().actor(id); q && length(q->pos - c) < 5.5f) {
                shove(id, normalize(Vector3{q->pos.x - c.x, .4f, q->pos.z - c.z}) * 6); w->knockdown(id, 2.2f); bleed(id, .1f, s);
            }
        }
        if (!fightOn) { x.life = Life::DEAD; x.respawnT = 1.6f; stowWeapons(s); p.actor = 0; w->removeActor(a->id); return; }
        for (size_t k = 0; k < p.relics.size(); k++) if (p.relics[k] == RL_PHOENIX) {
            p.relics.erase(p.relics.begin() + k);
            uint32_t back = head && whole ? 0u : ~0u;
            Vector3 at = a->pos; if (at.y < -5) at = w->arena()->playerSpawns[s % w->arena()->playerSpawns.size()];
            explode(at + Vector3{0, 1, 0}, 3.5f, .6f, s);
            rebuildPlayer(s, .8f, back, &at);
            w->emit({EV_REVIVE, M_NONE, (int16_t)s, p.actor, 0, at, {}, {}, 1});
            for (int f = 0; f < 6; f++) w->emit({EV_FIRE, M_NONE, 0, p.actor, 0, at + Vector3{sinf(f * 1.05f), .3f, cosf(f * 1.05f)}, {0, 1, 0}, {}, 1});
            banner("FØNIKSFJÆR\nDet lukter svidd kylling.", 3);
            return;
        }
        if (a->status & ST_DOWN) {}        // announced by the damage code
        else w->emit({EV_PLAYER_DOWN, M_NONE, (int16_t)s, p.actor, 0, a->pos, {}, {}, 1});
        slowmo(.45f, .5f);
        if (head && whole) {
            x.life = Life::DOWN; x.downT = DOWN_TIME; x.reviveT = 0; x.diedLying = !a->alive;
            if (!a->alive) w->knockdown(p.actor, 1e9f);
            a = st().actor(p.actor);
            a->status |= ST_DOWN;
            if (playerCount() > 1) banner(std::string(p.name) + " BLØR UT\nHold E ved siden av for å lappe.", 4);
        } else x.life = Life::DEAD;
    } else {   // DOWN
        a->status |= ST_DOWN;
        x.downT -= dt;
        int helper = -1;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            if (t == s || !slot(t).connected || px[t].life != Life::UP) continue;
            Actor* o = st().actor(slot(t).actor); ActorSim* os = w->actorSim(slot(t).actor);
            Piece* core = st().piece(a->piece[P_CHEST]);
            if (o && os && o->alive && ((px[t].masked ? px[t].rawButtons : os->intent.buttons) & B_INTERACT) && length((core ? core->x.pos : a->pos) - o->pos) < 2.f) helper = t;
        }
        x.reviveT = helper >= 0 ? x.reviveT + dt : std::max(0.f, x.reviveT - 2 * dt);
        if (x.reviveT >= REVIVE_TIME) { revive(s, helper); return; }
        if (playerCount() == 1 && x.grit > 0 && x.downT < DOWN_TIME - 2.4f) {
            x.grit--;
            Vector3 c = a->pos;
            revive(s, -1);
            for (auto& [id, e] : ex) if (!e.dead) if (Actor* q = st().actor(id); q && length(q->pos - c) < 3.5f) { shove(id, normalize(Vector3{q->pos.x - c.x, .2f, q->pos.z - c.z}) * 5); w->knockdown(id, 1.4f); }
            banner(x.grit > 0 ? "ANDRE PUST\nDøden så en annen vei. Den gjør det én gang til." : "ANDRE PUST\nDøden så en annen vei. Det var siste gang.", 4);
            crowd(1);
            return;
        }
        bool gone = !a->piece[P_HEAD] || !a->piece[P_BELLY] || !a->piece[P_PELVIS] || (!a->alive && !x.diedLying);
        if (x.downT <= 0 || gone) x.life = Life::DEAD;
    }
    if (x.life == Life::DEAD) {      // leave the corpse, take the seat
        stowWeapons(s);
        a = st().actor(p.actor);
        if (a) { a->player = -1; a->alive = false; a->status &= ~ST_DOWN; a->hp = 0; ex[a->id].dead = true; w->setLimp(a->id); }
        p.actor = 0; p.combo = 0; x.respawnT = 0;
        if (playerCount() > 1) banner(std::string(p.name) + " ER DØD\nTilbake etter bølgen. Lommene blir lettere.", 4);
    }
}

// ------------------------------------------------------------------------------- enemies
Vector3 DI::gatePos(int g) {
    const auto& sp = w->arena()->enemySpawns;
    Vector3 best = sp[g % sp.size()]; float farthest = -1;
    for (size_t k = 0; k < sp.size(); k++) {       // first gate from g on that is not in somebody's face
        Vector3 c = sp[(g + k) % sp.size()]; float d = 1e9f;
        for (auto& p : run().players) if (Actor* a = st().actor(p.actor)) d = std::min(d, length(a->pos - c));
        if (d > 6) { best = c; break; }
        if (d > farthest) { farthest = d; best = c; }
    }
    Vector3 in = normalize(Vector3{-best.x, 0, -best.z}, {0, 0, 1}), side{in.z, 0, -in.x};
    for (int t = 0; t < 6; t++) {
        Vector3 p = best + in * rng.range(0, 1.4f) + side * rng.range(-1.1f, 1.1f);
        bool clear = !w->rayStatic(best + Vector3{0, 1, 0}, p + Vector3{0, 1, 0});
        for (auto& a : st().actors) if (a.alive && length(a.pos - p) < .8f) clear = false;
        if (clear) return p;
    }
    return best;
}
static const char* const FIRST[] = {"Rød-Geir", "Svarte-Per", "Olav", "Gunnar", "Tjukk-Jon", "Halte-Lars", "Stygge-Knut", "Ragnhild", "Sigurd", "Gyda", "Torkel", "Brage"};
static const char* const TITLE[AF_COUNT] = {"", " den Rasende", " Jernskinn", " Kruttbuk", " Blodmunn", " Rappfot"};

// Every kind has a handful of individuals per run, so meshes come from the cache here and on the clients.
constexpr int VARIANTS = 4;
BodyDef DI::enemyBody(ActorKind kind, int v) {
    const EnemyDef& e = enemyDef(kind);
    if (kind >= AK_BOSS_BUTCHER) v = 0;
    Rng r(seed * 31ull + kind * 97ull + v);
    BodyDef b{kind, r.next(), e.height, e.bulk, (uint8_t)r.i(8)};
    if (kind < AK_BOSS_BUTCHER) { b.height *= r.range(.94f, 1.06f); b.bulk *= r.range(.9f, 1.12f); }
    return b;
}
void DI::prewarm() {
    const int kinds = AK_COUNT - AK_PEASANT, total = kinds * VARIANTS * PART_COUNT;
    if (warmed >= total) return;
    int part = warmed % PART_COUNT, body = warmed / PART_COUNT, kind = AK_PEASANT + body % kinds, v = body / kinds;
    warmed++;
    if (kind < AK_BOSS_BUTCHER || v == 0) buildFlesh(enemyBody((ActorKind)kind, v), (PartId)part);
}

uint16_t DI::spawnEnemy(ActorKind kind, bool elite, Vector3 pos) {
    const EnemyDef& e = enemyDef(kind);
    const int wave = run().wave, n = std::max(1, playerCount()), loop = wave > 0 ? (wave - 1) / 15 : 0;
    const bool boss = kind >= AK_BOSS_BUTCHER;
    EnemyX x;
    x.boss = boss; x.elite = elite; x.speed = e.moveSpeed; x.force = e.strength; x.gold = e.gold;
    BodyDef b = enemyBody(kind, rng.i(VARIANTS));
    if (elite) { b.height *= 1.08f; b.bulk *= 1.12f; x.affix = (Affix)(1 + rng.i(AF_COUNT - 1)); }
    float dmg = std::min(1.35f, .4f + .043f * wave) + .15f * loop, armorMul = 1 + .15f * loop;
    if (!boss) switch (mod) {
        case MOD_GIANTS: b.height *= 1.22f; b.bulk *= 1.25f; x.force *= 1.5f; x.speed *= .9f; break;
        case MOD_DWARFS: b.height *= .72f; b.bulk *= .85f; x.force *= .9f; x.speed *= 1.3f; break;
        case MOD_STORM: x.speed *= 1.35f; break;
        case MOD_FROST: x.speed *= .72f; break;
        case MOD_DUEL: x.force *= 1.2f; armorMul *= 1.2f; break;
        case MOD_POWDER: if (!elite) x.affix = AF_BURSTING; break;
        case MOD_GOLD: x.gold = x.gold * 2 + 2; break;
        default: break;
    }
    b.height = std::clamp(b.height, 1.2f, 2.6f); b.bulk = std::clamp(b.bulk, .75f, 1.8f);
    if (elite) { x.gold = x.gold * 3 + 4; x.force *= 1.2f; armorMul *= 1.35f; dmg *= 1.15f; }
    if (boss) { armorMul *= 1.7f * (1 + .35f * (n - 1)); x.gold = (int)(x.gold * (1 + .5f * loop)); }
    if (x.affix == AF_FLEET) x.speed *= 1.35f;
    for (int s = 0; s < MAX_PLAYERS; s++) if (relic(s, RL_THORN_CROWN)) x.raging = true;
    if (x.affix == AF_RAGING) x.raging = true;
    x.force *= 1 + .012f * std::min(wave, 40);

    uint16_t armor[PART_COUNT]{};
    float chance = e.armorChance + .012f * wave + (elite ? .25f : 0) + (mod == MOD_ARMOUR ? .5f : 0);
    auto wear = [&](uint16_t id) {
        const ArmorDef& d = armorDef(id);
        for (int k = 0; k < PART_COUNT; k++) if ((d.parts >> k & 1) && d.hp * d.hardness > armorDef(armor[k]).hp * armorDef(armor[k]).hardness) armor[k] = id;
    };
    for (auto id : e.armors) if (rng.chance(chance)) wear(id);
    if (mod == MOD_ARMOUR && !boss) for (uint16_t id : {16, 17, 18}) if (rng.chance(.7f)) wear(id);
    if (x.affix == AF_IRON) { for (uint16_t id : {19, 41, 24, 22}) wear(id); armorMul *= 1.2f; }

    float yaw = atan2f(-pos.x, -pos.z);
    uint16_t id = w->spawnActor(b, TEAM_ENEMIES, pos, yaw, armor);
    Actor* a = st().actor(id);
    a->poise = e.poise * (elite ? 1.5f : 1);
    std::string name = e.name;
    if (elite) name = std::string(FIRST[rng.i((int)std::size(FIRST))]) + TITLE[x.affix];
    if (boss) name = kind == AK_BOSS_BUTCHER ? "Mester Rolf" : kind == AK_BOSS_KING ? "Kong Ragnvald" : "Tvillingen";
    copyText(a->name, sizeof a->name, name);
    ActorSim* s = w->actorSim(id);
    s->moveSpeed = x.speed; s->weaponForce = x.force; s->damageMul = dmg; s->armorMul = armorMul;
    s->bleedMul = (mod == MOD_BLOOD_MOON ? 2.f : 1.f) * (boss ? .45f / (1 + .25f * (n - 1)) : elite ? .75f : 1.f);
    if (x.affix == AF_VAMPIRE) s->lifesteal = .3f;

    uint16_t weapon = e.weapons[rng.i((int)e.weapons.size())];
    for (int t = 0; t < 4 && !boss && weaponDef(weapon).tier > 1 + run().act + (elite ? 1 : 0); t++) weapon = e.weapons[rng.i((int)e.weapons.size())];
    uint16_t off = !e.offhand.empty() && (boss || kind == AK_SHIELDBEARER || rng.chance(.4f)) ? e.offhand[rng.i((int)e.offhand.size())] : 0;
    if (mod == MOD_KITCHEN && !boss) {
        static constexpr uint16_t KITCHEN[] = {54, 5, 56, 33, 22, 54, 5, 12, 57};
        weapon = KITCHEN[rng.i((int)std::size(KITCHEN) - (wave < 8 ? 1 : 0))]; off = rng.chance(.5f) ? 53 : 0;
    }
    if (weaponDef(weapon).twoHanded) off = 0;
    Vector3 at = pos + Vector3{0, 1, 0};
    w->equip(id, w->spawnWeapon(weapon, {at, {0, 0, 0, 1}}), 0);
    if (off) w->equip(id, w->spawnWeapon(off, {at, {0, 0, 0, 1}}), 1);
    ex[id] = x;
    return id;
}
void DI::enemyTick(float dt) {
    std::vector<uint16_t> ids;
    for (auto& [id, x] : ex) ids.push_back(id);
    for (uint16_t id : ids) {
        EnemyX& x = ex[id];
        if (x.dead) { x.deadT += dt; continue; }
        Actor* a = st().actor(id); ActorSim* s = w->actorSim(id);
        if (!a || !a->alive || !s) { enemyDied(id, x); continue; }
        x.hitCd -= dt;
        if (x.raging) a->status |= ST_ENRAGED;
        if (int by = slotOf(s->lastHitBy); by >= 0 && (x.boss || x.elite) && relic(by, RL_KINGSLAYER) && a->blood < x.lastBlood)
            a->blood = std::max(0.f, a->blood - (x.lastBlood - a->blood) * .5f * relic(by, RL_KINGSLAYER));
        x.lastBlood = a->blood;
        const bool frozen = a->status & ST_FROZEN, dizzy = a->status & ST_STUN;
        s->moveSpeed = x.speed * (x.raging ? 1.25f : 1) * (frozen ? .5f : 1) * (dizzy ? .3f : 1);
        s->weaponForce = x.force * (x.raging ? 1.2f : 1);
        if (!x.boss) continue;
        run().bossActor = !st().actor(run().bossActor) || !st().actor(run().bossActor)->alive ? id : run().bossActor;
        bool wounded = a->blood < .62f || !a->piece[P_HAND_L] || !a->piece[P_HAND_R] || !a->piece[P_FOOT_L] || !a->piece[P_FOOT_R];
        if (x.phase || !wounded) continue;
        x.phase = 1; x.raging = true;
        crowd(1);
        const ActorKind kind = a->body.kind;
        if (kind == AK_BOSS_BUTCHER) {
            banner("SLAKTEREN ROPER PÅ LÆRLINGENE\n«Hent bøtta!»", 4);
            for (int k = 0; k < 2 + playerCount(); k++) queue.push_back({AK_PEASANT, false});
        } else if (kind == AK_BOSS_TWINBLADE) {
            banner("DET VAR TO AV DEM\nSelvfølgelig var det to av dem.", 4);
            uint16_t twin = spawnEnemy(kind, false, gatePos(rng.i(97)));
            EnemyX& t = ex[twin];
            t.phase = 1; t.gold = 30; t.force *= .85f;
            if (auto* ts = w->actorSim(twin)) ts->armorMul *= .6f;
        } else {
            banner("KONGEN KALLER PÅ GARDEN\n«Dere er døde. Det er ingen unnskyldning.»", 4);
            for (int k = 0; k < 2 + playerCount(); k++) queue.push_back({k % 2 ? AK_KNIGHT : AK_FANATIC, false});
        }
        spawnT = .8f;
    }
}
void DI::enemyDied(uint16_t id, EnemyX& x) {
    x.dead = true; x.deadT = 0; calm = 0;
    Actor* a = st().actor(id);
    if (run().bossActor == id) run().bossActor = 0;
    if (!a || x.dummy) return;
    if (!x.killer) if (auto* s = w->actorSim(id)) x.killer = s->lastHitBy;
    Vector3 pos = a->pos, core = pos;
    if (Piece* c = st().piece(a->piece[P_CHEST])) core = c->x.pos;
    int k = slotOf(x.killer);
    float greed = mod == MOD_ARMOUR || mod == MOD_BLOOD_MOON ? 1.4f : 1.f;
    for (int s = 0; s < MAX_PLAYERS; s++) {
        auto& p = slot(s); auto& q = px[s];
        if (!p.connected || q.life == Life::NONE) continue;
        float mul = greed * (1 + .25f * relic(s, RL_VULTURE)) * (relic(s, RL_BAD_BARGAIN) ? 2.f : 1.f) * (relic(s, RL_THORN_CROWN) ? 1.6f : 1.f);
        if (setCount(s, 2) >= armorSets()[2].need) mul *= 2;
        if (s != k) { setGold(s, (int)(x.gold * mul * .4f + .5f)); continue; }
        p.kills++; p.combo++;
        int groups = 0; for (uint32_t g : {ARM_L, ARM_R, LEG_L, LEG_R, HEAD_BIT, TORSO}) groups += (q.variety & g) != 0;
        bool humour = relic(s, RL_GALLOWS_HUMOUR);
        p.comboTime = humour ? 12.f : 6.f;
        float style = 1 + (.1f * std::min(p.combo - 1, 15) + .15f * groups) * (1 + .5f * relic(s, RL_GALLOWS_HUMOUR));
        if (x.cause == DC_DECAP) style += .3f; else if (x.cause == DC_BISECT) style += .5f; else if (x.cause == DC_FALL || x.cause == DC_FIRE) style += .4f;
        setGold(s, std::max(1, (int)(x.gold * mul * style + .5f)));
        heal(s, .03f + .04f * relic(s, RL_BLOOD_THIRST));        // blood for blood
        static constexpr struct { int n; const char* t; } CALLS[] = {{4, "BLODIG BRA"}, {7, "SLAKTEFEST"}, {11, "FOLKET HYLER"}, {16, "PRESTEN GÅR HJEM"}, {24, "DET FINNES IKKE ORD"}};
        for (auto& c : CALLS) if (p.combo == c.n) { banner(std::string(c.t) + "\n" + p.name + ": " + std::to_string(c.n) + " på rad", 2.5f); crowd(std::min(1.f, .4f + c.n * .05f)); }
        if (p.combo >= 3) crowd(std::min(1.f, .2f + .06f * p.combo));
        Profile& pf = profile();
        pf.kills++; pf.bossKills += x.boss; pf.bestCombo = std::max(pf.bestCombo, p.combo); pf.dirty = true;
    }
    if (x.affix == AF_BURSTING) { explode(core, x.elite ? 3.2f : 2.4f, x.elite ? .5f : .3f, -1); }
    if (x.boss) { slowmo(.2f, .8f); crowd(1); }
    bool any = false; for (int s = 0; s < MAX_PLAYERS; s++) any |= slot(s).connected && hasRanged(s);
    int heartChance = x.boss || x.elite ? 100 : 16;
    if (rng.i(100) < heartChance) dropPickup(IK_HEAL, 0, x.boss ? 40 : 18, pos);
    if (x.boss) for (int g = 0; g < 5; g++) dropPickup(IK_GOLD, 0, 10, pos + Vector3{rng.range(-1, 1), 0, rng.range(-1, 1)});
    else if (x.elite || rng.chance(.28f)) dropPickup(IK_GOLD, 0, 2 + rng.i(3 + run().wave / 2), pos + Vector3{rng.range(-.4f, .4f), 0, rng.range(-.4f, .4f)});
    if (any && rng.chance(a->body.kind == AK_ARCHER ? .8f : .25f)) dropPickup(IK_ARROWS, 0, 3 + rng.i(4), pos + Vector3{rng.range(-.5f, .5f), 0, rng.range(-.5f, .5f)});
}

// ------------------------------------------------------------------------------- loot on the ground
void DI::dropPickup(ItemKind kind, uint16_t item, int amount, Vector3 pos) {
    auto& v = st().pickups;
    if (v.size() >= 40) { pickupAge.erase(v.front().id); v.erase(v.begin()); }
    Vector3 h;
    if (w->rayStatic(pos + Vector3{0, 1, 0}, pos - Vector3{0, 3, 0}, &h)) pos.y = h.y;
    Pickup p; p.id = nextPickup++; p.kind = kind; p.item = item; p.amount = amount; p.pos = pos;
    v.push_back(p); pickupAge[p.id] = 0;
}
void DI::pickups(float dt) {
    int longer = 0;
    for (int s = 0; s < MAX_PLAYERS; s++) longer = std::max(longer, relic(s, RL_PICKPOCKET));
    auto& v = st().pickups;
    for (size_t k = 0; k < v.size();) {
        Pickup& p = v[k];
        float& age = pickupAge[p.id];
        age += dt;
        bool gone = age > 40.f + 40.f * longer;
        for (int s = 0; s < MAX_PLAYERS && !gone; s++) {
            Actor* a = st().actor(slot(s).actor);
            if (!a || px[s].life != Life::UP || !a->alive || age < .5f) continue;
            if (p.kind == IK_HEAL && a->blood > .97f) continue;
            if (p.kind == IK_ARROWS && !hasRanged(s)) continue;
            Vector3 d = a->pos - p.pos; float l = length(d);
            float pull = 1.6f + 3.f * relic(s, RL_PICKPOCKET);
            if (l < pull && l > .01f) p.pos += d * (std::min(1.f, 5 * dt / l));
            if (l > .7f) continue;
            if (p.kind == IK_HEAL) heal(s, p.amount * .01f);
            else if (p.kind == IK_GOLD) { for (int t = 0; t < MAX_PLAYERS; t++) if (slot(t).connected) setGold(t, p.amount); }
            else if (p.kind == IK_ARROWS) slot(s).arrows += p.amount;
            w->emit({EV_PICKUP, M_NONE, (int16_t)p.kind, slot(s).actor, p.item, p.pos, {}, {}, (float)p.amount});
            gone = true;
        }
        if (gone) { pickupAge.erase(p.id); v.erase(v.begin() + k); } else k++;
    }
}
