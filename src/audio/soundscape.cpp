#include "audio/soundscape.h"
#include "rogue/items.h"
#include "world/arena.h"
using namespace snd;

static uint64_t cdKey(uint32_t a, uint32_t b) { return (uint64_t)a << 32 | b; }

bool Soundscape::ready(Cd what, uint32_t who, float seconds) {
    double& t = cd[cdKey(what, who)]; if (now < t) return false; t = now + seconds; return true;
}

Soundscape::Place Soundscape::place(Vector3 p, float ref) const {
    if (ears.empty() || ref <= 0) return {1, 1, 20000, 0, 0, true};
    size_t k = 0; float d = 1e9f;
    for (size_t i = 0; i < ears.size(); i++) { float q = length(p - ears[i].pos); if (q < d) { d = q; k = i; } }
    if (!(d < 70)) return {0, 0, 20000, 0, d, false};
    const Ear& e = ears[k]; Vector3 to = d > 1e-3f ? (p - e.pos) * (1 / d) : e.fwd;
    float g = std::pow(ref / std::max(ref, d), 1.15f) * saturate((70 - d) / 20), pan = std::clamp(dot(to, e.right), -1.f, 1.f) * .85f * saturate(d / 1.5f);
    if (ears.size() > 1) pan = pan * .5f + (k == 0 ? -.4f : .4f);              // each half of the screen keeps to its own side
    float lp = 20000 / (1 + d / 16); if (dot(to, e.fwd) < 0) lp *= 1 + .5f * dot(to, e.fwd);
    return {g * std::sqrt(1 - pan), g * std::sqrt(1 + pan), lp, .6f + d * .06f, d, true};
}

void Soundscape::play(Sfx id, Vector3 pos, float gain, float rate, float delay, uint32_t key) {
    const SfxDef& def = SFX[id]; Place p = place(pos, def.ref);
    if (!p.audible || gain * std::max(p.l, p.r) < .012f) return;
    // Several identical contacts in the same instant are one sound.
    if (!key) for (Recent& r : recent) if (r.id == id && r.gain > 0 && now + delay - r.t < .045 && now + delay - r.t > -.02 && length(r.pos - pos) < 1.6f) { if (gain < r.gain * 1.3f) return; gain *= .7f; }
    uint32_t v = rng.next(); if (def.variants > 1 && v % def.variants == last[id]) v++;
    last[id] = (uint8_t)(v % def.variants);
    const Sample* s = mx.bank.get(id, v); if (!s) return;
    recent[nextRecent++ & 31] = {(uint8_t)id, pos, now + delay, gain};
    PlayCmd c; c.id = id; c.prio = (uint8_t)def.prio; c.key = key; c.s = s; gain *= rng.range(.86f, 1.12f);
    c.l = p.l * gain; c.r = p.r * gain; c.lp = p.lp; c.send = def.send * p.send; c.rate = rate * rng.range(.95f, 1.055f); c.delay = delay;
    if (mx.push(c)) played[id]++;
}
void Soundscape::flat(Sfx id, float gain, float rate, float delay, float pan) {
    const Sample* s = mx.bank.get(id, rng.next()); if (!s) return;
    PlayCmd c; c.id = id; c.prio = (uint8_t)SFX[id].prio; c.s = s; c.l = gain * std::sqrt(1 - pan); c.r = gain * std::sqrt(1 + pan); c.send = SFX[id].send; c.rate = rate; c.delay = delay;
    c.timeless = id <= S_UI_START || id == S_SLOWMO || id == S_VICTORY || id == S_GAME_OVER;
    if (mx.push(c)) played[id]++;
}
void Soundscape::musical(Sfx id, float gain, float delay) { flat(id, gain, std::exp2(mx.tonic.load() / 12.f), delay); }

void Soundscape::loop(uint32_t key, Sfx id, Vector3 pos, float gain, float rate) {
    Place p = place(pos, SFX[id].ref); liveKeys.push_back(key); bool on = std::find(keys.begin(), keys.end(), key) != keys.end();
    PlayCmd c; c.id = id; c.prio = (uint8_t)SFX[id].prio; c.key = key; c.l = p.l * gain; c.r = p.r * gain; c.lp = p.lp; c.send = SFX[id].send * p.send; c.rate = rate;
    c.s = mx.bank.get(id, key); if (!c.s) return; c.start = rng.u();          // starts the loop, or steers it when it is running
    if (mx.push(c) && !on) { keys.push_back(key); played[id]++; }
}

Vector3 Soundscape::mouth(const GameState& st, const Actor& a) const {
    if (const Piece* h = st.piece(a.piece[P_HEAD])) return h->x.pos;
    return a.pos + Vector3{0, a.body.height * .9f, 0};
}

// The same recordings become different people: a bigger body has a longer throat and heavier vocal folds.
void Soundscape::voice(const Actor& a, Sfx id, float gain, float delay, float pitch) {
    float r = std::pow(1.8f / std::max(1.f, a.body.height), 1.25f) * std::pow(1 / std::max(.6f, a.body.bulk), .3f);
    r *= 1 + .1f * ((a.body.seed * 2654435761u >> 16 & 255) / 127.5f - 1);
    switch (a.body.kind) {
    case AK_FANATIC: r *= 1.27f; break;
    case AK_PEASANT: r *= 1.05f; break;
    case AK_BRUTE: r *= .92f; break;
    case AK_BOSS_BUTCHER: r *= .94f; break;
    case AK_BOSS_TWINBLADE: r *= 1.08f; break;
    case AK_BOSS_KING: r *= .82f; break;
    default: break;
    }
    if (a.status & ST_POISON) r *= .95f;
    Vector3 p = a.pos + Vector3{0, a.body.height * .9f, 0};
    if (a.body.kind >= AK_BOSS_BUTCHER) gain *= 1.25f;
    play(id, p, gain, r * pitch, delay);
}

void Soundscape::cheer(float amount, bool gasp) {
    crowdHeat = std::min(1.f, crowdHeat + amount * .35f);
    if (now - cheerAt < (amount > .8f ? .7 : 1.6)) return;
    cheerAt = now; float g = .35f + .65f * std::min(1.f, amount), pan = rng.range(-.45f, .45f);
    if (gasp) flat(S_GASP, g, rng.range(.94f, 1.06f), .05f, pan);
    if (!gasp || amount > .6f) { flat(S_CHEER, g, rng.range(.93f, 1.07f), gasp ? .45f : .12f, pan); if (amount > .9f) flat(S_CHEER, g * .8f, rng.range(.85f, .95f), .3f, -pan); }
}

static bool woody(const WeaponEntity* w, Mat m) { return m == M_WOOD || (w && (weaponDef(w->def).mat == M_WOOD || weaponDef(w->def).cls == WC_BOW)); }

void Soundscape::impact(const GameState& st, const Event& e, bool block) {
    const WeaponEntity *a = st.weapon(e.a), *b = st.weapon(e.b); float g = std::clamp(.35f + std::sqrt(std::max(0.f, e.mag)) * .055f, .3f, 1.25f);
    float mass = (a ? weaponDef(a->def).mass : 1.4f) + (b ? weaponDef(b->def).mass : 1.2f), rate = std::clamp(std::pow(2.8f / std::max(.5f, mass), .22f), .72f, 1.35f);
    bool shield = a && weaponDef(a->def).cls == WC_SHIELD; if (b && weaponDef(b->def).cls == WC_SHIELD) shield = true;
    uint32_t pair = std::min(e.a, e.b) * 7919u + std::max(e.a, e.b);
    if (e.type == EV_CLASH && !b) {                       // against the arena
        if (!ready(CD_WALL, e.a, .13f)) return;
        if (e.mat == M_GOLD) { play(S_CLASH_HEAVY, e.pos, g, 1.35f); musical(S_BELL, .5f); return; }
        play(e.mat == M_WOOD || woody(a, M_NONE) ? S_HIT_WOOD : S_HIT_STONE, e.pos, g * .85f, rate); return;
    }
    if (!ready(CD_CLASH, pair, .11f)) { if (!shield && ready(CD_SCRAPE, pair, .35f)) play(S_SCRAPE, e.pos, .5f + .5f * g, rate); return; }
    if (block || shield) {
        const WeaponEntity* s = a && weaponDef(a->def).cls == WC_SHIELD ? a : b; Mat m = s ? weaponDef(s->def).mat : e.mat;
        if (s && weaponDef(s->def).cls == WC_SHIELD) { play(m == M_WOOD || m == M_LEATHER ? S_BLOCK_WOOD : S_BLOCK_METAL, e.pos, g, rate); if (m == M_WOOD && b && !woody(b, M_NONE)) play(S_CLASH_LIGHT, e.pos, g * .3f, rate); }
        else play(e.mag > 60 ? S_CLASH_HEAVY : S_CLASH_LIGHT, e.pos, g, rate);
    } else if (woody(a, e.mat) || woody(b, M_NONE)) play(S_CLASH_WOOD, e.pos, g, rate);
    else { bool heavy = e.mag > 70 || mass > 4.5f; play(heavy ? S_CLASH_HEAVY : S_CLASH_LIGHT, e.pos, g, rate); if (heavy && e.mag > 140) mx.duck(.35f); }
    heat += .04f * g;
}

void Soundscape::event(const GameState& st, const Event& e) {
    const Piece* pc = nullptr; const Actor* ac = nullptr;
    float E = std::max(0.f, e.mag), hit = std::clamp(.4f + std::sqrt(E) * .06f, .4f, 1.25f);
    switch (e.type) {
    case EV_CUT: case EV_STAB: {
        pc = st.piece(e.a); bool stab = e.type == EV_STAB;
        if (e.mat == M_BONE || e.mat == M_SPINE || e.mat == M_MARROW) { if (ready(CD_BONE, e.a, .16f)) play(S_BONE_CHOP, e.pos, hit, stab ? 1.15f : 1); break; }
        if (matIsMetal(e.mat)) { if (ready(CD_ARMOR, e.a, .12f)) play(e.mat == M_MAIL ? S_MAIL_HIT : S_SCRAPE, e.pos, hit); break; }
        if (stab) { if (ready(CD_STAB, e.a, .18f)) play(S_STAB, e.pos, hit); }
        else if (E > 42 && ready(CD_DEEP, e.a, .2f)) { cd[cdKey(CD_CUT, e.a)] = now + .12; play(S_SLICE_DEEP, e.pos, hit); if (ready(CD_SPLASH, e.a, .5f)) play(S_PATTER, {e.pos.x, .1f, e.pos.z}, .8f, 1, .22f); }
        else if (ready(CD_CUT, e.a, .1f)) play(S_SLICE_LIGHT, e.pos, hit * .85f, rng.range(.92f, 1.12f));
        heat += .02f; break; }
    case EV_CRUSH: {
        if (!ready(CD_BONE, e.a, .12f)) break;
        pc = st.piece(e.a); bool head = pc && pc->part == P_HEAD;
        if (matIsMetal(e.mat)) { play(S_BLUNT, e.pos, hit * .7f); break; }          // the armour itself is heard through EV_ARMOR_*
        if (head && E > 55) { play(S_SKULL, e.pos, hit); mx.duck(.4f); cheer(.5f, true); } else play(S_BLUNT, e.pos, hit, head ? 1.2f : 1);
        heat += .03f; break; }
    case EV_SPLIT: {
        for (Vector3 d : dismembered) if (length(d - e.pos) < 1.3f) return;
        pc = st.piece(e.a); bool big = pc && pc->part <= P_CHEST;
        play(S_SLICE_DEEP, e.pos, 1, big ? .85f : 1.05f); play(S_BONE_CHOP, e.pos, .7f, big ? .9f : 1.1f); play(S_PATTER, {e.pos.x, .1f, e.pos.z}, .9f, 1, .3f); break; }
    case EV_DISMEMBER: {
        PartId part = (PartId)std::clamp<int>(e.i, 0, PART_COUNT - 1); ac = st.actor(e.a);
        bool trunk = part <= P_CHEST, head = part == P_HEAD, small = part == P_HAND_L || part == P_HAND_R || part == P_FOOT_L || part == P_FOOT_R, leg = part >= P_THIGH_L && !small;
        play(head ? S_DECAP : trunk ? S_BISECT : S_DISMEMBER, e.pos, small ? .8f : 1, small ? 1.22f : leg ? .87f : 1);
        play(S_SPURT, e.pos, head ? 1.3f : 1, 1, .1f); play(S_PATTER, {e.pos.x, .1f, e.pos.z}, 1, 1, .45f); play(S_PATTER, {e.pos.x, .1f, e.pos.z}, .6f, .9f, 1.1f);
        mx.duck(head || trunk ? .75f : .5f);
        if (ac && ac->alive && !head && ac->piece[P_HEAD]) { cd[cdKey(CD_VOICE, ac->id)] = now + 1.2; voice(*ac, S_SCREAM, 1, trunk ? .3f : .09f); }
        cheer(head ? .95f : trunk ? 1.f : .55f, head || trunk); heat += head || trunk ? .4f : .25f; break; }
    case EV_BONE_BREAK: play(S_BONE_BREAK, e.pos, 1); heat += .08f; break;
    case EV_ORGAN_SPILL:
        if (!ready(CD_GUTS, e.a, .35f)) break;
        if (e.i == M_BRAIN) play(S_LIMB_FLOP, e.pos, 1.1f, 1.25f); else if (e.i == M_GUT || e.i == M_STOMACH || e.i == M_LIVER) play(S_GUTS, e.pos, 1, e.i == M_LIVER ? .9f : 1); else play(S_LIMB_FLOP, e.pos, .9f, 1.1f, .15f);
        break;
    case EV_ARMOR_HIT: case EV_ARMOR_DENT: case EV_ARMOR_BREAK: {
        Mat m = e.mat; if (m == M_NONE && (pc = st.piece(e.a))) m = armorDef(pc->armor).mat;
        bool hard = m == M_IRON || m == M_STEEL || m == M_GOLD || m == M_OBSIDIAN || m == M_BONE || m == M_HORN;
        if (e.type == EV_ARMOR_BREAK) {
            if (hard) { play(S_ARMOR_BREAK, e.pos, 1); mx.duck(.5f); cheer(.35f); } else if (m == M_MAIL) { play(S_MAIL_HIT, e.pos, 1.5f, .85f); play(S_MAIL_HIT, e.pos, .9f, 1.1f, .16f); } else { play(S_LEATHER_HIT, e.pos, 1.3f, .8f); play(S_SLICE_LIGHT, e.pos, .8f, .8f); }
            heat += .1f; break;
        }
        if (e.type == EV_ARMOR_DENT) { if (hard) play(S_ARMOR_DENT, e.pos, hit); else play(S_BLUNT, e.pos, hit * .8f); cd[cdKey(CD_ARMOR, e.a)] = now + .15; break; }
        if (!ready(CD_ARMOR, e.a, .09f)) break;
        play(m == M_MAIL ? S_MAIL_HIT : hard ? S_PLATE_HIT : m == M_WOOD ? S_HIT_WOOD : S_LEATHER_HIT, e.pos, hit); break; }
    case EV_CLASH: impact(st, e, false); break;
    case EV_BLOCK: impact(st, e, true); break;
    case EV_SWING: {
        const WeaponEntity* w = st.weapon(e.a); if (!w || !ready(CD_SWING, e.a, .16f)) break;
        const WeaponDef& d = weaponDef(w->def); float s = E / 12, g = std::clamp(s * std::sqrt(s), .3f, 1.3f), r = std::clamp(.72f + .28f * s, .75f, 1.35f); Sfx id = S_WHOOSH_SWORD;
        switch (d.cls) {
        case WC_FIST: g *= .6f; [[fallthrough]];
        case WC_DAGGER: case WC_THROWN: id = S_WHOOSH_DAGGER; break;
        case WC_SWORD2H: case WC_AXE2H: case WC_POLEARM: case WC_SCYTHE: id = S_WHOOSH_GREAT; break;
        case WC_MACE1H: case WC_HAMMER2H: case WC_SHIELD: id = S_WHOOSH_BLUNT; if (d.mass < 2.2f) r *= 1.2f; break;
        case WC_FLAIL: id = S_WHOOSH_CHAIN; break;
        default: break;
        }
        play(id, w->x.apply({0, d.length * .7f, 0}), g, r);
        ac = st.actor(w->holder); if (ac && ac->alive && g > .9f && rng.chance(.22f) && ready(CD_VOICE, ac->id, .9f)) voice(*ac, S_GRUNT, .8f); break; }
    case EV_FOOTSTEP: case EV_JUMP: case EV_LAND: case EV_BODYFALL: {
        ac = st.actor(e.a); if (!ac) { if (e.type == EV_BODYFALL) play(S_BODYFALL, e.pos); break; }
        float size = ac->body.height / 1.8f * std::sqrt(ac->body.bulk), rate = std::clamp(1 / size, .72f, 1.2f); int plates = 0;
        for (int p = 0; p < PART_COUNT; p++) if (const Piece* q = ac->piece[p] ? st.piece(ac->piece[p]) : nullptr) plates += q->armor && matIsMetal(armorDef(q->armor).mat);
        if (e.type == EV_FOOTSTEP) { if (!ready(CD_STEP, e.a, .12f)) break; float g = std::clamp(.55f + E * .1f, .5f, 1.2f) * (ac->player >= 0 ? .75f : 1); play(size > 1.25f ? S_STEP_HEAVY : S_STEP_LIGHT, e.pos, g, size > 1.25f ? std::min(1.1f, rate * 1.25f) : rate); if (plates > 1) play(S_STEP_ARMOR, e.pos, g * std::min(1.f, .4f + plates * .1f), rate); }
        else if (e.type == EV_JUMP) { play(S_JUMP, e.pos, 1, rate); if (rng.chance(.35f)) voice(*ac, S_GRUNT, .6f); }
        else if (e.type == EV_LAND) { play(S_LAND, e.pos, std::clamp(.45f + E * .09f, .4f, 1.4f), rate); if (plates > 1) play(S_STEP_ARMOR, e.pos, 1, rate); }
        else if (ready(CD_FALL, e.a, .5f)) play(plates > 2 ? S_BODYFALL_ARMOR : S_BODYFALL, e.pos, std::clamp(.7f + E * .08f, .6f, 1.3f), rate); break; }
    case EV_BOW_DRAW: if ((ac = st.actor(e.a))) play(S_BOW_CREAK, ac->pos + Vector3{0, 1.4f, 0}, 1, 1, 0, 0x10000000u | e.a); break;
    case EV_BOW_RELEASE: {
        PlayCmd c; c.type = PlayCmd::STOP; c.key = 0x10000000u | e.a; mx.push(c); WeaponClass k = WC_BOW;
        ac = st.actor(e.a); if (const WeaponEntity* w = ac ? st.weapon(ac->weapon[0]) : st.weapon(e.a)) k = weaponDef(w->def).cls;
        Vector3 p = length(e.pos) > 0 || !ac ? e.pos : ac->pos + Vector3{0, 1.4f, 0};
        play(k == WC_CROSSBOW ? S_CROSSBOW : k == WC_BOW ? S_BOW_RELEASE : S_WHOOSH_SWORD, p, 1); break; }
    case EV_ARROW_HIT:
        if (matIsFlesh(e.mat)) play(S_ARROW_FLESH, e.pos, hit); else { play(S_ARROW_HARD, e.pos, hit); if (matIsMetal(e.mat)) play(e.mat == M_MAIL ? S_MAIL_HIT : S_PLATE_HIT, e.pos, .6f, 1.3f); else if (e.mat == M_WOOD) play(S_HIT_WOOD, e.pos, .7f, 1.2f); } break;
    case EV_DEATH: {
        ac = st.actor(e.a); if (!ac) break; bool head = ac->piece[P_HEAD] != 0; cd[cdKey(CD_VOICE, ac->id)] = now + 6; bool boss = ac->body.kind >= AK_BOSS_BUTCHER;
        if (boss) { voice(*ac, S_ROAR, 1, .05f, .85f); voice(*ac, S_GURGLE, 1, 1.5f, .8f); mx.duck(.8f); }
        else if (!head || e.i == DC_DECAP) play(S_GURGLE, ac->pos + Vector3{0, 1.2f, 0}, .7f, 1.2f, .25f);       // air through an open windpipe
        else switch (e.i) {
            case DC_BRAIN: voice(*ac, S_GRUNT, .8f, 0, .85f); break;
            case DC_BLOOD: voice(*ac, S_GURGLE, 1, .05f); break;
            case DC_HEART: voice(*ac, S_PAIN, .8f, 0, .9f); voice(*ac, S_GURGLE, .8f, .45f); break;
            case DC_BISECT: case DC_FIRE: voice(*ac, S_SCREAM, .95f, .05f); voice(*ac, S_GURGLE, .8f, 1.3f); break;
            case DC_SPINE: case DC_CRUSH: voice(*ac, S_GRUNT, 1.1f, 0); break;
            default: voice(*ac, S_DEATH, 1); if (rng.chance(.4f)) voice(*ac, S_GURGLE, .6f, 1); break;
        }
        cheer(boss ? 1.f : .4f, ac->player >= 0); heat += .15f; break; }
    case EV_PAIN: {
        ac = st.actor(e.a); if (!ac || !ac->piece[P_HEAD]) break; bool boss = ac->body.kind >= AK_BOSS_BUTCHER;
        if (!ready(CD_VOICE, e.a, E > .7f ? 1.f : .45f)) break;
        if (boss && E > .7f) voice(*ac, S_ROAR, .8f); else voice(*ac, E > .8f ? S_SCREAM : E > .32f ? S_PAIN : S_GRUNT, std::clamp(.65f + .45f * E, .6f, 1.1f)); break; }
    case EV_PICKUP: { Vector3 p = e.pos; ac = st.actor(e.a); if (length(p) == 0 && ac) p = ac->pos; play(e.i == IK_GOLD ? S_GOLD : S_PICKUP, p + Vector3{0, 1, 0}, 1); if (e.i == IK_HEAL) musical(S_REVIVE, .35f); break; }
    case EV_WEAPON_BREAK: play(S_WEAPON_BREAK, e.pos, 1); mx.duck(.4f); cheer(.4f, true); break;
    case EV_EXPLOSION: { float s = std::clamp(E / 4, .35f, 1.3f); play(S_EXPLOSION, e.pos, .55f + .5f * s, std::clamp(1.25f - .25f * s, .8f, 1.3f)); mx.duck(.4f + .5f * std::min(1.f, s)); cheer(.5f * s, true); heat += .3f * s; break; }
    case EV_FIRE: if (ready(CD_FIRE, e.a * 31 + e.b, 2.5f)) play(S_IGNITE, e.pos, std::clamp(.4f + .6f * E, .4f, 1.1f)); break;
    case EV_KICK: play(S_KICK, e.pos, 1); if ((ac = st.actor(e.a)) && ready(CD_VOICE, e.a, .6f)) voice(*ac, S_GRUNT, .8f); break;
    case EV_REVIVE: musical(S_REVIVE); cheer(.7f); break;
    case EV_PLAYER_DOWN: musical(S_PLAYER_DOWN); mx.duck(.8f); cheer(.7f, true); break;
    case EV_WAVE_START: musical(S_HORN); cheer(.8f); break;
    case EV_WAVE_CLEAR: musical(S_WAVE_CLEAR); cheer(1, false); break;
    case EV_BOSS_INTRO: musical(S_BOSS_HIT); mx.duck(.9f); if ((ac = st.actor(e.a))) voice(*ac, S_ROAR, 1.1f, .75f); cheer(1, true); roarAt = now + 9; break;
    case EV_GAME_OVER: musical(S_GAME_OVER); mx.duck(.9f); flat(S_BOO, .8f, 1, 1.2f); break;
    case EV_VICTORY: musical(S_VICTORY); mx.duck(.8f); cheer(1); break;
    case EV_UI: ui(e.i); break;
    case EV_CROWD: if (E < 0 || e.i == 2) flat(S_BOO, 1); else cheer(E, e.i == 1); break;      // i: 0 cheer, 1 gasp, 2 boo
    default: break;
    }
}

void Soundscape::loosePieces(const GameState& st) {
    for (auto& kv : loose) kv.second.seen = false;
    auto track = [&](uint64_t id, Vector3 vel) {           // speed (m/s) lost in a collision since the last frame, or 0
        auto it = loose.find(id); if (it == loose.end()) { loose[id] = {vel, now + .12, true}; return 0.f; }
        Loose& l = it->second; float dv = length(vel - l.vel), was = length(l.vel); l.vel = vel; l.seen = true;
        if (now < l.quiet || was < 1.6f || dv < 1.7f) return 0.f;
        l.quiet = now + .2; return dv;
    };
    for (auto& p : st.pieces) if (!p.attached && p.age > 0) if (float dv = track(p.id, p.vel); dv > 0) {
        bool big = p.part <= P_CHEST; play(big ? S_BODYFALL : S_LIMB_FLOP, p.x.pos, std::clamp(.3f + dv * .11f, .3f, 1.1f), big ? 1.1f : p.part == P_HEAD ? .92f : 1.05f);
        if (p.armor && matIsMetal(armorDef(p.armor).mat)) play(S_PLATE_HIT, p.x.pos, std::clamp(dv * .1f, .2f, .8f), 1.2f);
    }
    for (auto& w : st.weapons) if (!w.holder) if (float dv = track(1ull << 40 | w.id, w.vel); dv > 0) {
        const WeaponDef& d = weaponDef(w.def); play(woody(&w, M_NONE) ? S_HIT_WOOD : S_WEAPON_DROP, w.x.pos, std::clamp(.25f + dv * .12f, .3f, 1.1f), std::clamp(std::pow(1.6f / std::max(.3f, d.mass), .25f), .75f, 1.4f));
    }
    for (auto it = loose.begin(); it != loose.end();) it = it->second.seen ? std::next(it) : loose.erase(it);
}

void Soundscape::ambience(const GameState& st, float dt) {
    // fires: the closest few burning fighters and braziers
    struct Src { float d; uint32_t key; Vector3 p; float g; }; std::vector<Src> f;
    for (auto& a : st.actors) if (a.status & ST_BURN) f.push_back({0, 0x30000000u | a.id, a.pos + Vector3{0, 1, 0}, 1.1f});
    for (auto& p : st.props) if (p.type == PROP_BRAZIER && !p.broken) f.push_back({0, 0x40000000u | p.id, p.x.pos, .75f});
    for (auto& s : f) s.d = place(s.p, 1).dist;
    std::sort(f.begin(), f.end(), [](const Src& a, const Src& b) { return a.d < b.d; });
    for (size_t k = 0; k < f.size() && k < 3; k++) if (f[k].d < 25) loop(f[k].key, S_FIRE_LOOP, f[k].p, f[k].g, .92f + .05f * (f[k].key % 4));
    int n = 0;
    for (auto& p : st.projectiles) {
        if (p.stuckPiece || length(p.vel) < 12 || n >= 4) continue;
        float vr = 0, best = 1e9f; for (auto& e : ears) { Vector3 to = e.pos - p.x.pos; float d = length(to); if (d < best) { best = d; vr = d > .1f ? dot(p.vel, to) / d : 0; } }
        if (best < 22) { n++; loop(0x20000000u | p.id, S_ARROW_FLY, p.x.pos, std::clamp(length(p.vel) / 40, .4f, 1.3f), std::clamp(1 + vr / 150, .75f, 1.4f)); }
    }

    // battle cries and boss roars
    bool fight = st.run.phase == RP_FIGHT; const Actor* boss = st.actor(st.run.bossActor);
    if (fight && now > cryAt) {
        int c = 0; const Actor* who = nullptr; for (auto& a : st.actors) if (a.alive && a.team == TEAM_ENEMIES && !(a.status & (ST_KNOCKED | ST_STUN)) && a.piece[P_HEAD] && a.body.kind < AK_BOSS_BUTCHER && place(a.pos, 1).dist < 18 && rng.i(++c) == 0) who = &a;
        cryAt = now + rng.range(3.5f, 8.f); if (who && ready(CD_VOICE, who->id, 1.2f)) voice(*who, who->body.kind == AK_FANATIC ? S_CACKLE : S_WARCRY, .85f);
    }
    if (boss && boss->alive) {
        float& h = bossHp.try_emplace(boss->id, boss->hp).first->second;
        bool stage = (h > .66f && boss->hp <= .66f) || (h > .33f && boss->hp <= .33f); h = boss->hp;
        if ((now > roarAt || stage) && ready(CD_VOICE, boss->id, 2)) { roarAt = now + rng.range(9, 15); voice(*boss, S_ROAR, stage ? 1.1f : .8f); }
    }
    for (auto& a : st.actors) {
        uint32_t& s = status[a.id]; uint32_t neu = a.status & ~s; s = a.status; if (!a.alive || !a.piece[P_HEAD]) continue;
        if ((neu & ST_ENRAGED) && ready(CD_VOICE, a.id, 1.5f)) voice(a, a.body.bulk > 1.3f ? S_ROAR : S_WARCRY, 1);
        if ((neu & ST_BURN) && ready(CD_VOICE, a.id, 1.5f)) { voice(a, S_SCREAM, .9f, .15f); play(S_IGNITE, a.pos + Vector3{0, 1, 0}); }
    }

    // the pulse in your own ears
    float worst = 1; for (auto& e : ears) if (const Actor* a = st.actor(e.actor)) if (a->alive) worst = std::min({worst, a->hp, a->status & ST_DOWN ? .1f : 1.f, saturate((a->blood - .35f) / .5f)});
    if (worst < .42f && now > beatAt) { float w = 1 - worst / .42f; beatAt = now + mixf(1.f, .5f, w); flat(S_HEARTBEAT, .45f + .65f * w, 1 + .15f * w); }

    // the crowd: a bed that swells with the violence and holds its breath when nothing happens
    crowdHeat = std::max(0.f, crowdHeat - dt * .09f);
    bool arena = st.run.phase != RP_LOBBY; float g = !arena ? .0f : (fight ? .55f : .35f) + 1.6f * crowdHeat; if (st.run.phase == RP_GAMEOVER) g *= .5f;
    for (int k = 0; k < 2; k++) {
        uint32_t key = 0x50000000u + k; bool on = std::find(keys.begin(), keys.end(), key) != keys.end(); if (g <= 0) break;
        PlayCmd c; c.id = S_CROWD_LOOP; c.prio = 9; c.key = key; c.l = k ? .25f * g : g; c.r = k ? g : .25f * g; c.rate = (k ? .97f : 1.02f) + .12f * crowdHeat; c.lp = 3500 + 9000 * crowdHeat;
        c.s = mx.bank.get(S_CROWD_LOOP, 0); if (!c.s) break; c.start = k * .47f;
        if (mx.push(c) && !on) { keys.push_back(key); played[S_CROWD_LOOP]++; }
        liveKeys.push_back(key);
    }
}

void Soundscape::mood(const GameState& st, float dt) {
    const RunState& r = st.run; const Actor* boss = st.actor(r.bossActor); int m = MU_CALM; float want = .25f;
    heat = std::max(0.f, std::min(1.2f, heat) - dt * .12f);
    switch (r.phase) {
    case RP_LOBBY: m = MU_MENU; want = .3f; break;
    case RP_FIGHT: {
        m = boss && boss->alive ? MU_BOSS : MU_FIGHT; float worst = 1; int combo = 0;
        for (auto& p : r.players) if (p.connected) { combo = std::max(combo, p.combo); if (const Actor* a = st.actor(p.actor)) worst = std::min(worst, a->alive ? a->hp : 0); }
        want = r.enemiesLeft <= 0 && m == MU_FIGHT ? .1f : .16f + .055f * std::min(r.enemiesLeft, 8) + .05f * std::min(combo, 7) + .28f * (1 - worst) + .3f * std::min(1.f, heat);
        if (m == MU_BOSS && boss) want = .45f + .35f * (1 - boss->hp) + .2f * (1 - worst) + .1f * heat; break; }
    case RP_GAMEOVER: m = MU_DEATH; break;
    case RP_VICTORY: want = .95f; break;
    default: break;
    }
    if (now > moodHold) mx.mood.store(m);
    mx.intensity.store(saturate(want)); mx.runSeed.store(r.seed); mx.holdMood.store(false);
    // Time bending
    float ts = saturate(st.timeScale); if (ts < .6f && prevScale >= .6f && ts > 0 && now - slowAt > 1.2) { slowAt = now; flat(S_SLOWMO, .9f); mx.duck(.5f); }
    prevScale = ts; mx.timeScale.store(ts);
}

void Soundscape::step(const GameState& st, const std::vector<Vector3>& pos, const std::vector<Vector3>& fwd, float dt) {
    now += dt; mx.heartbeat(); ears.clear(); liveKeys.clear(); dismembered.clear();
    for (size_t k = 0; k < pos.size(); k++) {
        Ear e{pos[k], {0, 0, 1}, {-1, 0, 0}, 0}; float best = 9; const Actor* me = nullptr;
        for (auto& a : st.actors) if (a.player >= 0) { float d = length(a.pos + Vector3{0, 1.5f, 0} - e.pos); if (d < best) { best = d; me = &a; } }
        if (me) { e.actor = me->id; e.fwd = yawForward(me->yaw); }
        if (k < fwd.size() && length(fwd[k]) > .1f) e.fwd = normalize(fwd[k]);
        e.right = normalize(cross(e.fwd, {0, 1, 0}), {-1, 0, 0}); ears.push_back(e);
    }
    if (st.run.phase != phase) { phase = st.run.phase; cryAt = now + 2; }
    if (cd.size() > 4000) for (auto it = cd.begin(); it != cd.end();) it = it->second < now ? cd.erase(it) : std::next(it);
    if (status.size() > 500) status.clear();
    for (auto& e : st.events) if (e.type == EV_DISMEMBER) dismembered.push_back(e.pos);
    for (auto& e : st.events) event(st, e);
    loosePieces(st); ambience(st, dt); mood(st, dt);
    for (size_t k = 0; k < keys.size();) {
        if (std::find(liveKeys.begin(), liveKeys.end(), keys[k]) != liveKeys.end()) { k++; continue; }
        PlayCmd c; c.type = PlayCmd::STOP; c.key = keys[k]; mx.push(c); keys[k] = keys.back(); keys.pop_back();
    }
}

void Soundscape::ui(int kind) { static const Sfx U[5] = {S_UI_HOVER, S_UI_CLICK, S_UI_DENY, S_UI_BUY, S_UI_START}; if (kind >= 0 && kind < 5) flat(U[kind], 1, rng.range(.97f, 1.03f)); }
void Soundscape::setMusic(int m) { moodHold = now + .5; mx.mood.store(std::clamp(m, 0, (int)MU_DEATH)); mx.holdMood.store(true); }
