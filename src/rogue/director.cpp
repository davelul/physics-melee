#include "rogue/director.h"
#include <cstring>
#include "rogue/director_impl.h"
#include "rogue/meta.h"

namespace {
constexpr ModifierDef MODS[MOD_COUNT] = {
    {"", "", 0, 1},
    {"BLODMÅNE", "Alle sår blør dobbelt. Dine også.", 3, 1.f},
    {"STORMLØP", "De kommer løpende, og de kommer samtidig.", 3, 1.05f},
    {"BUESKYTTERNES KVELD", "Noen har delt ut piler til feil folk.", 4, 1.f},
    {"RUSTNINGSPRØVE", "Alle har vært hos smeden. Gullet også.", 6, .95f},
    {"BONDEOPPRØR", "Hele bygda, med redskap.", 4, 1.15f},
    {"RISENES NATT", "Færre, men fryktelig mye større.", 7, .9f},
    {"UNDER BORDET", "De er små, raske og sikter lavt.", 5, 1.f},
    {"KJØKKENKRIG", "Noen brøt seg inn på feil lager.", 3, 1.1f},
    {"MESTERNES DUELL", "Få motstandere. Ingen av dem er nybegynnere.", 6, .9f},
    {"KRUTTRØYK", "De har svelget krutt. Stå ikke for nær når de dør.", 5, 1.f},
    {"GULLFEBER", "Lommene deres klirrer.", 4, 1.1f},
    {"FIMBULVINTER", "Alt fryser litt, og de fryser mest.", 7, 1.15f},
};
struct Spawnable { ActorKind k; int minWave; float weight; };
constexpr Spawnable POOL[] = {
    {AK_PEASANT, 1, 3.f}, {AK_RAIDER, 2, 3.f}, {AK_FANATIC, 3, 1.6f}, {AK_ARCHER, 3, 1.5f}, {AK_SWORDSMAN, 4, 2.6f},
    {AK_SHIELDBEARER, 6, 1.6f}, {AK_BRUTE, 7, 1.1f}, {AK_KNIGHT, 9, 2.f},
};
const char* const ACT_NAMES[] = {"Første akt: Slakteren venter", "Andre akt: To blad, én sjel", "Tredje akt: Kongen sover ikke"};
constexpr ActorKind BOSSES[] = {AK_BOSS_BUTCHER, AK_BOSS_TWINBLADE, AK_BOSS_KING};
constexpr const char* BOSS_LINES[] = {
    "MESTER ROLF, SLAKTEREN\n«Heng fra deg skjorta, så går det fortere.»",
    "TVILLINGEN\n«Vi er én mann. Det er det som er så trist.»",
    "KONG RAGNVALD DEN DØDE\n«Knel. Eller bli kortere.»",
};
constexpr int WAVES_PER_ACT = 5, LAST_WAVE = 15;
// The king is always met in his own hall (5); the way there differs from run to run.
uint16_t arenaForAct(int act, uint32_t seed) {
    static constexpr uint16_t FIRST[] = {0, 1, 3}, SECOND[] = {2, 4, 6, 7};
    if (act == 1) return FIRST[Rng(seed).i(3)];
    if (act == 2) return SECOND[Rng(seed + 1).i(4)];
    if (act % 3 == 0) return 5;
    return (uint16_t)((Rng(seed + 2).i(5) + act) % 5);
}
float rarityWeight(int rarity, int act, bool rich) {
    if (rich) return rarity == 0 ? 10.f : rarity == 1 ? 45.f : rarity == 2 ? 34.f : 11.f;
    return rarity == 0 ? 54.f : rarity == 1 ? 32.f : rarity == 2 ? 5.f + 2.5f * act : 7.f;
}
}  // namespace
const ModifierDef& modifierDef(Modifier m) { return MODS[m < MOD_COUNT ? m : 0]; }

void copyText(char* dst, size_t cap, const std::string& s) {
    size_t n = std::min(s.size(), cap - 1);
    while (n > 0 && n < s.size() && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    memcpy(dst, s.data(), n);
    memset(dst + n, 0, cap - n);
}

Director::Director(uint32_t seed) : im(new Impl{seed}) {}
Director::~Director() = default;
void Director::playerJoin(SimWorld& w, int s, const char* name) {
    if (s < 0 || s >= MAX_PLAYERS) return;
    im->begin(w);
    auto& p = im->slot(s);
    if (p.connected) return;
    p = {};
    im->px[s] = {};
    p.connected = true;
    copyText(p.name, sizeof p.name, name && *name ? name : "Navnløs");
    im->applyClass(s);
    p.gold = 8 * im->run().wave;       // latecomers are not beggars
    im->spawnPlayer(s, w.arena()->playerSpawns[s % w.arena()->playerSpawns.size()], 0, 1);
    if (im->run().phase == RP_INTERMISSION || im->run().phase == RP_REWARD) im->rollShop(s, false);
}
void Director::playerLeave(SimWorld& w, int s) {
    if (s < 0 || s >= MAX_PLAYERS) return;
    im->begin(w);
    if (uint16_t a = im->slot(s).actor) w.removeActor(a);
    im->slot(s) = {};
    im->px[s] = {};
}
void Director::meta(SimWorld& w, int s, const MetaCommand& c) {
    if (s < 0 || s >= MAX_PLAYERS) return;
    im->begin(w);
    if (im->slot(s).connected) im->meta(s, c);
}
void Director::step(SimWorld& w, float dt) {
    im->begin(w);
    im->events();
    im->tick(dt);
    im->events();
}
void Director::observe(SimWorld& w) {
    im->begin(w);
    im->afterSim();
    im->events();
}

void Director::Impl::begin(SimWorld& world) {
    w = &world;
    if (started) return;
    started = true;
    run().seed = seed;
    if (!w->arena()) w->loadArena(0, seed);
    run().phase = RP_LOBBY;
}
int Director::Impl::playerCount() { int n = 0; for (auto& p : run().players) n += p.connected; return n; }
bool Director::Impl::everybodyReady() {
    int n = 0;
    for (auto& p : run().players) if (p.connected) { if (!p.ready) return false; n++; }
    return n > 0;
}
void Director::Impl::banner(const std::string& text, float seconds) { copyText(run().banner, sizeof run().banner, text); bannerT = seconds; }
void Director::Impl::slowmo(float scale, float seconds) {   // seconds of game time
    slowScale = slowT > 0 ? std::min(slowScale, scale) : scale;
    slowT = std::max(slowT, seconds);
}
void Director::Impl::crowd(float mag) {
    if (crowdCd > 0 && mag < 1) return;
    crowdCd = .6f;
    w->emit({EV_CROWD, M_NONE, 0, 0, 0, {}, {}, {}, mag});
}

// ------------------------------------------------------------------------------- phases
void Director::Impl::toLobby(uint32_t newSeed) {
    RunState old = run();
    seed = newSeed; warmed = 0;
    run() = RunState{};
    run().seed = seed;
    queue.clear(); ex.clear(); fuses.clear(); missiles.clear(); pickupAge.clear();
    mod = lastMod = MOD_NONE; clearT = overT = -1; slowT = 0; st().timeScale = 1;
    for (auto& t : dummyT) t = 0;
    w->loadArena(0, seed);
    for (int s = 0; s < MAX_PLAYERS; s++) {
        px[s] = {};
        const PlayerSlot& o = old.players[s];
        if (!o.connected) continue;
        auto& p = slot(s);
        p.connected = true; memcpy(p.name, o.name, sizeof p.name);
        p.startClass = o.startClass;
        applyClass(s);
        spawnPlayer(s, w->arena()->playerSpawns[s % w->arena()->playerSpawns.size()], 0, 1);
    }
}

void Director::Impl::startWave() {
    RunState& r = run();
    r.wave++;
    int act = (r.wave - 1) / WAVES_PER_ACT + 1, loop = (r.wave - 1) / LAST_WAVE;
    bool boss = r.wave % WAVES_PER_ACT == 0, newAct = act != r.act || r.wave == 1;
    r.act = act; r.phase = RP_FIGHT; r.phaseTime = 0; r.bossActor = 0;
    calm = 0; clearT = -1; overT = -1; gate = rng.i(97); pack = 0;

    uint16_t arena = arenaForAct(act, r.seed);
    if (arena != r.arena) {     // everything in the old arena is gone, players step through the gate as they are
        Scars sc[MAX_PLAYERS];
        for (int s = 0; s < MAX_PLAYERS; s++) if (slot(s).connected && slot(s).actor) { stowWeapons(s); sc[s] = scars(s); }
        w->loadArena(arena, r.seed);
        ex.clear(); fuses.clear(); missiles.clear(); pickupAge.clear();
        const auto& sp = w->arena()->playerSpawns;
        for (int s = 0; s < MAX_PLAYERS; s++) {
            if (!slot(s).connected) continue;
            spawnPlayer(s, sp[s % sp.size()], 0, sc[s].blood);
            applyScars(s, sc[s], 0);
        }
    }
    int n = std::max(1, playerCount());
    for (int s = 0; s < MAX_PLAYERS; s++) {
        auto& p = slot(s); auto& x = px[s];
        if (!p.connected) continue;
        p.ready = false; p.offers.clear(); p.rerollCost = 0;
        if (newAct) x.grit = 1;
        x.hits = 0; x.lost.clear(); x.bellT = 18; x.die = relic(s, RL_DEVIL_DIE) ? 1 + rng.i(3) : 0;
        if (hasRanged(s)) p.arrows += 10 * relic(s, RL_QUIVER);
    }

    // modifiers never fall on a boss or twice in a row
    mod = MOD_NONE;
    if (!boss && r.wave >= 3 && rng.chance(.42f + .02f * r.wave)) {
        for (int tries = 0; tries < 12 && mod == MOD_NONE; tries++) {
            Modifier m = (Modifier)(1 + rng.i(MOD_COUNT - 1));
            if (m != lastMod && MODS[m].minWave <= r.wave) mod = m;
        }
    }
    lastMod = mod;

    int greed = 0;
    for (int s = 0; s < MAX_PLAYERS; s++) greed += relic(s, RL_BAD_BARGAIN);
    float budget = (2.8f + 1.5f * r.wave + .07f * r.wave * r.wave) * (1 + .6f * (n - 1)) * (1 + .3f * loop) * (1 + .3f * greed) * MODS[mod].budget;
    queue.clear();
    if (boss) {
        budget *= .4f;
        queue.push_back({BOSSES[(act - 1) % 3], false});
        if (loop > 0) queue.push_back({BOSSES[act % 3], false});          // endless mode: they have met each other
        if (loop > 1) queue.push_back({BOSSES[(act + 1) % 3], false});
    }
    int elites = boss ? 0 : (r.wave >= 4 ? 1 : 0) + r.wave / 8 + (mod == MOD_DUEL ? 2 : 0) - (r.wave < 6 && rng.chance(.5f) ? 1 : 0);
    while (budget >= 1 && queue.size() < 48) {
        float total = 0, weight[std::size(POOL)];
        for (size_t k = 0; k < std::size(POOL); k++) {
            const Spawnable& e = POOL[k];
            const EnemyDef& d = enemyDef(e.k);
            float x = e.minWave <= r.wave && d.threat <= budget && d.minAct <= act ? e.weight : 0;
            if (e.k == AK_PEASANT) x /= 1 + r.wave * .15f;
            if (mod == MOD_ARCHERS) x *= e.k == AK_ARCHER ? 14.f : .5f;
            if (mod == MOD_PEASANTS) x *= e.k == AK_PEASANT ? 60.f : .1f;
            if (mod == MOD_GIANTS) x *= e.k == AK_BRUTE ? 5.f : 1.f;
            if (mod == MOD_DUEL) x *= e.k == AK_SWORDSMAN || e.k == AK_KNIGHT ? 4.f : .15f;
            if (mod == MOD_STORM) x *= e.k == AK_FANATIC || e.k == AK_RAIDER ? 3.f : .6f;
            total += weight[k] = x;
        }
        if (total <= 0) break;
        float pick = rng.f() * total; size_t k = 0;
        while (k + 1 < std::size(POOL) && (pick -= weight[k]) >= 0) k++;
        bool elite = elites > 0 && enemyDef(POOL[k].k).threat >= std::min(3, r.wave / 3);
        elites -= elite;
        budget -= enemyDef(POOL[k].k).threat * (elite ? 2.2f : 1.f) * (mod == MOD_GIANTS ? 1.8f : mod == MOD_DUEL ? 1.7f : mod == MOD_DWARFS ? .6f : 1.f);
        queue.push_back({POOL[k].k, elite});
    }
    spawnT = r.wave == 1 ? 2.5f : 1.8f;
    r.enemiesLeft = (int)queue.size();
    w->emit({EV_WAVE_START, M_NONE, (int16_t)r.wave, 0, 0, {}, {}, {}, 1});
    std::string t = "BØLGE " + std::to_string(r.wave);
    if (mod) t = std::string(MODS[mod].name) + "\n" + MODS[mod].desc;
    else if (newAct && !boss) t += std::string("\n") + (loop ? "Endeløs natt. Ingen har spurt om dette." : ACT_NAMES[(act - 1) % 3]);
    banner(t, 4.5f);
    profile().bestAct = std::max(profile().bestAct, std::min(act, 3));
}

void Director::Impl::fight(float dt) {
    RunState& r = run();
    r.phaseTime += dt; calm += dt;
    int alive = 0, up = 0, n = std::max(1, playerCount());
    for (auto& [id, x] : ex) alive += !x.dead && !x.dummy;
    for (int s = 0; s < MAX_PLAYERS; s++) up += slot(s).connected && (px[s].life == Life::UP || (px[s].life == Life::DOWN && px[s].grit > 0 && n == 1));
    r.enemiesLeft = alive + (int)queue.size();

    int cap = std::min({3 + r.wave / 2 + 2 * (n - 1), 10, 14 - n}) + (mod == MOD_DWARFS || mod == MOD_PEASANTS ? 1 : 0);
    if ((spawnT -= dt) <= 0 && !queue.empty() && alive < cap) {
        if (pack <= 0) { pack = mod == MOD_STORM ? 5 : 1 + rng.i(r.wave < 4 ? 2 : 3); gate++; }
        auto [kind, elite] = queue.front();
        queue.erase(queue.begin());
        uint16_t id = spawnEnemy(kind, elite, gatePos(gate));
        alive++; pack--;
        if (ex[id].boss) {
            if (!r.bossActor) r.bossActor = id;
            w->emit({EV_BOSS_INTRO, M_NONE, (int16_t)kind, id, 0, st().actor(id)->pos, {}, {}, 1});
            banner(BOSS_LINES[kind - AK_BOSS_BUTCHER], 5.5f);
            pack = 0;           // bosses enter alone
        }
        // a new body costs some milliseconds: never two in the same frame
        spawnT = pack > 0 ? .16f : mod == MOD_STORM ? rng.range(4, 6) : rng.range(1.6f, 4.2f) / (1 + .1f * (n - 1));
    }
    if (alive == 0 && !queue.empty()) spawnT = std::min(spawnT, .8f);
    // The last ones standing around with no arms bleed out so the wave can end.
    if (queue.empty() && alive > 0 && alive <= 2 && calm > 40)
        for (auto& [id, x] : ex) if (!x.dead && !x.boss) bleed(id, .05f * dt, -1);

    if (up == 0 && n > 0) {
        if (overT < 0) { overT = 2.6f; slowmo(.35f, 1.2f); }
    } else overT = -1;
    if (overT >= 0 && (overT -= dt) < 0) {
        r.phase = RP_GAMEOVER; r.phaseTime = 0;
        for (int s = 0; s < MAX_PLAYERS; s++) { slot(s).ready = false; slot(s).offers.clear(); }
        w->emit({EV_GAME_OVER, M_NONE, (int16_t)r.wave, 0, 0, {}, {}, {}, 1});
        banner("Sanden drikker. Publikum går hjem.", 1e9f);
        profile().runs++; profile().dirty = true;
        return;
    }
    if (r.enemiesLeft == 0 && clearT < 0) {
        clearT = 2.8f;
        slowmo(.4f, .5f);
        w->emit({EV_WAVE_CLEAR, M_NONE, (int16_t)r.wave, 0, 0, {}, {}, {}, 1});
        crowd(1);
        banner("BØLGE " + std::to_string(r.wave) + " ER OVER", 3);
        for (int s = 0; s < MAX_PLAYERS; s++) if (slot(s).connected) setGold(s, 8 + 2 * r.wave);
        Profile& pf = profile();
        pf.bestWave = std::max(pf.bestWave, r.wave); pf.dirty = true;
    }
    if (clearT >= 0 && (clearT -= dt) < 0) {
        clearT = -1;
        if (r.wave == LAST_WAVE) {
            r.phase = RP_VICTORY; r.phaseTime = 0;
            for (auto& p : r.players) p.ready = false;
            w->emit({EV_VICTORY, M_NONE, (int16_t)r.wave, 0, 0, {}, {}, {}, 1});
            banner("KONGEN ER DØD\nTronen er ledig. Den er litt våt.", 1e9f);
            profile().victories++; profile().runs++; profile().dirty = true;
        } else enterReward();
    }
}

void Director::Impl::enterReward() {
    RunState& r = run();
    bool boss = r.wave % WAVES_PER_ACT == 0;
    r.phase = RP_REWARD; r.phaseTime = 45; r.enemiesLeft = 0; r.bossActor = 0;
    mod = MOD_NONE;
    if (slowT > 0) { slowT = 0; st().timeScale = 1; }
    std::vector<Pickup> loot;
    std::swap(loot, st().pickups);
    pickupAge.clear();
    int gold = 0;
    for (auto& p : loot) if (p.kind == IK_GOLD) gold += p.amount;
    for (int s = 0; s < MAX_PLAYERS; s++) {
        auto& p = slot(s); auto& x = px[s];
        if (!p.connected) continue;
        setGold(s, gold);
        p.ready = false; p.combo = 0; p.comboTime = 0; x.variety = 0; x.rerolls = 0;
        const auto& sp = w->arena()->playerSpawns;
        if (x.life == Life::DEAD || !p.actor) {      // back from the dead, minus a fee
            setGold(s, -(p.gold * 3 / 10));
            for (float& hp : x.lo.armorHp) hp *= .5f;
            spawnPlayer(s, sp[s % sp.size()], 0, .8f);
        } else {
            Actor* a = st().actor(p.actor);
            float mend = x.life == Life::DOWN ? .15f : .35f;
            mend *= 1 + .2f * relic(s, RL_PORRIDGE);
            uint32_t regrow = 0, hurt = damagedParts(s);
            int spare = setCount(s, 3) >= armorSets()[3].need ? 4 : relic(s, RL_SPARE_PART);
            for (uint32_t g : {ARM_R, ARM_L, LEG_L, LEG_R}) if (spare > 0 && (hurt & g)) { regrow |= g; spare--; }
            rebuildPlayer(s, saturate((x.life == Life::DOWN ? .6f : a->blood) + mend), regrow);
        }
        x.life = Life::UP;
        for (auto& [id, k] : x.lost) if (auto* e = st().weapon(id); e && !e->holder && !p.weapons[k]) {      // he finds what he dropped
            p.weapons[k] = e->def; x.lo.dur[k] = e->durability; x.lo.bloody[k] = e->bloody;
            w->removeWeapon(id);
        }
        x.lost.clear();
        bool armed = false;
        for (auto d : p.weapons) armed |= d && weaponDef(d).cls != WC_SHIELD;
        if (!armed) placeWeapon(s, p.startWeapon, .7f, .5f);
        p.offers.clear();
        if (boss) {
            for (int k = 0; k < 3; k++) for (int t = 0; t < 8; t++) {
                Offer o = rollOffer(s, IK_RELIC, true);
                bool dup = false;
                for (auto& q : p.offers) dup |= q.kind == o.kind && q.item == o.item;
                if (!dup) { p.offers.push_back(o); break; }
            }
        } else {
            p.offers.push_back(rollOffer(s, IK_WEAPON, false));
            p.offers.push_back(rollOffer(s, IK_ARMOR, false));
            p.offers.push_back(rollOffer(s, IK_RELIC, false));
        }
        if (relic(s, RL_JANUS)) p.offers.push_back(rollOffer(s, IK_RELIC, true));
        for (auto& o : p.offers) o.cost = 0;
    }
    banner(boss ? "Sjefen ligger. Velg ett klenodium." : "Velg én gave. Giveren er død.", 4);
}
void Director::Impl::enterShop() {
    run().phase = RP_INTERMISSION; run().phaseTime = 60;
    for (int s = 0; s < MAX_PLAYERS; s++) {
        if (!slot(s).connected) continue;
        slot(s).ready = false;
        px[s].rerolls = 0; px[s].freebie = relic(s, RL_SKELETON_KEY) > 0;
        rollShop(s, false);
    }
    banner("Kremmeren åpner luka. Han teller fingrene dine.", 4);
}
void Director::Impl::leaveShop() {
    for (int s = 0; s < MAX_PLAYERS; s++) { slot(s).ready = false; slot(s).offers.clear(); slot(s).rerollCost = 0; }
    startWave();
}

// ------------------------------------------------------------------------------- offers
Offer Director::Impl::rollOffer(int s, ItemKind kind, bool rich) {
    const PlayerSlot& p = slot(s);
    Offer o; o.kind = kind;
    float want = std::min(5.f, 1.2f + run().wave * .27f + (rich ? 1.f : 0.f));
    auto tierWeight = [&](int tier) { float d = tier - want; return tier < 1 ? 0.f : expf(-d * d * .9f); };
    std::vector<float> weight;
    if (kind == IK_WEAPON) {
        for (auto& d : weaponDefs()) {
            float x = d.id == WID_FIST || d.id == WID_ARM || d.id == WID_LEG ? 0 : tierWeight(d.tier);
            if (d.cls == WC_SHIELD) x *= .5f;
            for (auto own : p.weapons) if (own == d.id) x = 0;
            weight.push_back(x);
        }
    } else if (kind == IK_ARMOR) {
        for (auto& d : armorDefs()) {
            float x = d.id ? tierWeight(d.tier) : 0;
            bool better = false, worn = d.id != 0;
            for (int k = 0; k < PART_COUNT; k++) if (d.parts >> k & 1) {
                const ArmorDef& cur = armorDef(p.armor[k]);
                worn &= p.armor[k] == d.id;
                better |= !p.armor[k] || cur.hp * cur.hardness < d.hp * d.hardness;
                if (d.set && setCount(s, d.set)) x *= 1.15f;
            }
            weight.push_back(worn ? 0 : better ? x : x * .15f);
        }
    } else {
        for (auto& d : relicDefs()) {
            int have = relic(s, (RelicId)d.id);
            float x = d.id && have < d.maxStacks ? rarityWeight(d.rarity, run().act, rich) : 0;
            if (d.id == RL_BLOOD_BOND && playerCount() < 2) x = 0;
            if ((d.id == RL_SPLIT_ARROW || d.id == RL_QUIVER) && !hasRanged(s)) x = 0;
            if (d.id == RL_WIND_CLOAK && run().wave < 2) x = 0;
            if (have) x *= 1.4f;
            weight.push_back(x);
        }
        // the weights are per rarity class, not per relic
        int count[4]{};
        for (size_t k = 0; k < weight.size(); k++) if (weight[k] > 0) count[std::clamp(relicDefs()[k].rarity, 0, 3)]++;
        for (size_t k = 0; k < weight.size(); k++) if (weight[k] > 0) weight[k] /= count[std::clamp(relicDefs()[k].rarity, 0, 3)];
    }
    float total = 0;
    for (float x : weight) total += x;
    if (total <= 0) return {IK_GOLD, 0, 0, false};
    float pick = rng.f() * total; size_t k = 0;
    while (k + 1 < weight.size() && (pick -= weight[k]) >= 0) k++;
    while (k > 0 && weight[k] <= 0) k--;
    o.item = (uint16_t)k;
    float inflate = 1 + .02f * run().wave;
    if (kind == IK_WEAPON) o.cost = weaponDef(o.item).cost;
    else if (kind == IK_ARMOR) o.cost = armorDef(o.item).cost;
    else { static constexpr int C[] = {32, 60, 110, 45}; o.cost = C[std::clamp(relicDef(o.item).rarity, 0, 3)]; }
    o.cost = (int)(o.cost * inflate * rng.range(.85f, 1.15f) + .5f);
    return o;
}
void Director::Impl::rollShop(int s, bool keepServices) {
    auto& p = slot(s); auto& x = px[s];
    std::vector<Offer> services;
    if (keepServices) for (auto& o : p.offers) if (o.kind >= IK_HEAL) services.push_back(o);
    p.offers.clear();
    ItemKind kinds[] = {IK_WEAPON, IK_WEAPON, IK_ARMOR, IK_ARMOR, IK_RELIC, IK_RELIC};
    for (ItemKind k : kinds) for (int t = 0; t < 6; t++) {
        Offer o = rollOffer(s, k, false);
        bool dup = false;
        for (auto& q : p.offers) dup |= q.kind == o.kind && q.item == o.item;
        if (!dup) { p.offers.push_back(o); break; }
    }
    if (keepServices) p.offers.insert(p.offers.end(), services.begin(), services.end());
    else {
        int wv = run().wave;
        p.offers.push_back({IK_HEAL, 0, 14 + wv, false});
        bool worn = false;
        for (int k = 0; k < PART_COUNT; k++) worn |= p.armor[k] && x.lo.armorHp[k] < .95f;
        if (worn) p.offers.push_back({IK_REPAIR, 0, 16 + 2 * wv, false});
        if (hasRanged(s)) p.offers.push_back({IK_ARROWS, 0, 10 + wv / 2, false});
        if (damagedParts(s)) p.offers.push_back({IK_LIMB, 0, 30 + 2 * wv, false});
    }
    p.rerollCost = x.rerolls == 0 && relic(s, RL_JANUS) ? 0 : 6 + run().wave / 2 + 6 * x.rerolls;
}
bool Director::Impl::take(int s, Offer o) {
    auto& p = slot(s); auto& x = px[s];
    Actor* a = st().actor(p.actor);
    switch (o.kind) {
        case IK_WEAPON: placeWeapon(s, o.item, 1, 0); if (hasRanged(s) && p.arrows < 12) p.arrows = 12; break;
        case IK_ARMOR: wearArmor(s, o.item); break;
        case IK_RELIC:
            p.relics.push_back(o.item);
            if (o.item == RL_DWARF || o.item == RL_GIANT) { if (a) rebuildPlayer(s, a->blood, 0); }
            break;
        case IK_HEAL: if (!a || a->blood > .97f) return false; heal(s, .5f); break;
        case IK_ARROWS: p.arrows += ARROWS_PER_BUNDLE; break;
        case IK_GOLD: setGold(s, GOLD_PER_OFFER); break;
        case IK_REPAIR:
            for (int k = 0; k < PART_COUNT; k++) if (p.armor[k]) {
                x.lo.armorHp[k] = 1;
                if (a) w->setArmor(p.actor, (PartId)k, p.armor[k]);
            }
            for (float& d : x.lo.dur) d = 1;
            for (auto h : x.held) if (auto* e = st().weapon(h)) e->durability = 1;
            break;
        case IK_LIMB: {
            uint32_t hurt = damagedParts(s), g = 0;
            for (uint32_t t : {ARM_R, ARM_L, LEG_L, LEG_R, HEAD_BIT | TORSO}) if (!g && (hurt & t)) g = t;
            if (!g || !a) return false;
            rebuildPlayer(s, a->blood, g);
            break;
        }
        default: return false;
    }
    w->emit({EV_PICKUP, M_NONE, (int16_t)o.kind, p.actor, o.item, a ? a->pos : Vector3{}, {}, {}, 1});
    return true;
}

// ------------------------------------------------------------------------------- commands
void Director::Impl::ready(int s, int mode) {
    auto& p = slot(s);
    if (run().phase == RP_FIGHT) return;
    if (run().phase == RP_REWARD && !p.offers.empty()) return;     // choose or skip first
    p.ready = mode == 1 ? true : mode == 2 ? false : !p.ready;
}
void Director::Impl::meta(int s, const MetaCommand& c) {
    auto& p = slot(s); auto& x = px[s];
    RunPhase ph = run().phase;
    switch (c.type) {
        case MC_READY: ready(s, c.a); break;
        case MC_SET_NAME: if (c.text[0]) { std::string t(c.text, strnlen(c.text, sizeof c.text)); copyText(p.name, sizeof p.name, t); if (Actor* a = st().actor(p.actor)) memcpy(a->name, p.name, sizeof a->name); } break;
        case MC_SET_CLASS:
            if (ph != RP_LOBBY || c.a < 0 || c.a >= (int)classDefs().size()) break;
            if (!classUnlocked(c.a)) { banner(std::string("LÅST\n") + classUnlockHint(c.a), 3); break; }
            p.startClass = (uint8_t)c.a;
            applyClass(s);
            if (Actor* a = st().actor(p.actor)) { Vector3 at = a->pos; rebuildPlayer(s, 1, ~0u, &at); }
            break;
        case MC_SET_WEAPON:
            if (ph != RP_LOBBY) break;
            if (!weaponUnlocked((uint16_t)c.a) && c.a != classDefs()[p.startClass].weapon) { banner("Våpenet er låst.\nKom lenger, så løsner kjettingen.", 3); break; }
            stowWeapons(s);
            p.startWeapon = p.weapons[0] = (uint16_t)c.a; x.lo.dur[0] = 1; x.lo.bloody[0] = 0; p.activeSlot = 0;
            if (hasRanged(s)) p.arrows = std::max(p.arrows, 24);
            break;
        case MC_TAKE_OFFER: {
            if (c.a < 0 || c.a >= (int)p.offers.size()) break;
            Offer o = p.offers[c.a];
            if (o.taken) break;
            if (ph == RP_REWARD) { take(s, o); p.offers.clear(); p.ready = true; }
            else if (ph == RP_INTERMISSION) {
                int cost = x.freebie && o.kind <= IK_RELIC ? 0 : o.cost;
                if (p.gold < cost || !take(s, o)) break;
                if (cost != o.cost) x.freebie = false;
                setGold(s, -cost);
                p.offers[c.a].taken = o.kind != IK_ARROWS && !(o.kind == IK_LIMB && damagedParts(s));
            }
            break;
        }
        case MC_REROLL:
            if (ph != RP_INTERMISSION || p.gold < p.rerollCost) break;
            setGold(s, -p.rerollCost); x.rerolls++;
            rollShop(s, true);
            break;
        case MC_SKIP:
            if (ph == RP_REWARD) p.offers.clear();
            if (ph == RP_REWARD || ph == RP_INTERMISSION) p.ready = true;
            break;
        case MC_EQUIP:
            if (c.a < 0 || c.a > 2) break;
            if (c.b == 1) {
                if (ph != RP_INTERMISSION || !p.weapons[c.a]) break;
                int value = weaponDef(p.weapons[c.a]).cost / 3;
                stowWeapons(s);
                p.weapons[c.a] = 0; setGold(s, value);
                w->emit({EV_PICKUP, M_NONE, IK_GOLD, p.actor, 0, {}, {}, {}, (float)value});
            } else if (p.weapons[c.a]) p.activeSlot = (uint8_t)c.a;
            break;
        case MC_RESTART: {
            bool lone = playerCount() < 2;
            if (ph == RP_GAMEOVER || ph == RP_VICTORY || ph == RP_LOBBY || lone) toLobby(rng.next() | 1u);
            break;
        }
        default: break;
    }
}

// ------------------------------------------------------------------------------- tick
void Director::Impl::tick(float dt) {
    RunState& r = run();
    if (bannerT > 0 && (bannerT -= dt) <= 0) r.banner[0] = 0;
    if (slowT > 0) { slowT -= dt; st().timeScale = slowT > 0 ? std::min(st().timeScale, slowScale) : 1; }
    crowdCd -= dt;
    for (int s = 0; s < MAX_PLAYERS; s++) {
        if (!slot(s).connected) continue;
        buttons(s, dt);
        playerLife(s, dt);
        refreshStats(s, dt);
        syncWeapons(s, dt);
        relicTick(s, dt);
    }
    if (r.phase != RP_FIGHT) prewarm();
    projectiles();
    enemyTick(dt);
    pickups(dt);
    tidy(dt);
    switch (r.phase) {
        case RP_LOBBY: {
            const auto& sp = w->arena()->playerSpawns;
            for (int s = 0; s < MAX_PLAYERS; s++) {
                bool have = false;
                for (auto& [id, x] : ex) have |= x.dummy && !x.dead && x.gold == s;
                if (!slot(s).connected || have || (dummyT[s] -= dt) > 0) continue;
                dummyT[s] = 2.5f;
                Vector3 p = sp[s % sp.size()], in = normalize(Vector3{-p.x, 0, -p.z}, {0, 0, 1});
                static constexpr ActorKind MODELS[] = {AK_PEASANT, AK_SWORDSMAN, AK_PEASANT, AK_KNIGHT};     // something to try the armour on
                uint16_t id = spawnEnemy(MODELS[dummies++ % 4], false, p + in * 3.2f);
                EnemyX& x = ex[id];
                x.dummy = true; x.gold = s; x.speed = 0; x.force = 0;
                Actor* a = st().actor(id);
                a->yaw = atan2f(-in.x, -in.z);
                w->actorSim(id)->damageMul = .02f;
                copyText(a->name, sizeof a->name, "Øvingsdukke");
                for (int h = 0; h < 2; h++) if (a->weapon[h]) w->removeWeapon(a->weapon[h]);
            }
            r.enemiesLeft = 0;
            if (everybodyReady()) {
                std::vector<uint16_t> gone;
                for (auto& [id, x] : ex) gone.push_back(id);
                for (auto id : gone) w->removeActor(id);
                ex.clear();
                for (int s = 0; s < MAX_PLAYERS; s++) if (slot(s).connected) {
                    slot(s).kills = slot(s).dismembers = slot(s).gold = 0;
                    applyClass(s, true);
                    if (Actor* a = st().actor(slot(s).actor)) { Vector3 at = a->pos; rebuildPlayer(s, 1, ~0u, &at); }
                }
                startWave();
            }
            break;
        }
        case RP_FIGHT: fight(dt); break;
        case RP_REWARD:
        case RP_INTERMISSION: {
            r.phaseTime = std::max(0.f, r.phaseTime - dt);
            bool shop = r.phase == RP_INTERMISSION;
            if (playerCount() && (everybodyReady() || r.phaseTime <= 0)) shop ? leaveShop() : enterShop();
            break;
        }
        case RP_VICTORY: if (everybodyReady()) { bannerT = .01f; enterReward(); } break;
        case RP_GAMEOVER: r.phaseTime += dt; if (everybodyReady() && r.phaseTime > 1) toLobby(rng.next() | 1u); break;
    }
}

// Corpses lie for the wave; between waves the sand is raked, a bit at a time.
void Director::Impl::tidy(float dt) {
    if ((tidyT -= dt) > 0) return;
    bool fighting = run().phase == RP_FIGHT || run().phase == RP_VICTORY || run().phase == RP_GAMEOVER;
    tidyT = fighting ? .5f : .35f;
    int dead = 0; uint16_t oldest = 0; float age = -1; size_t loose = 0;
    for (auto it = ex.begin(); it != ex.end();) {
        if (!st().actor(it->first)) { it = ex.erase(it); continue; }
        if (it->second.dead) { dead++; if (it->second.deadT > age) { age = it->second.deadT; oldest = it->first; } }
        ++it;
    }
    for (auto& p : st().pieces) loose += !p.attached || !st().actor(p.actor) || !st().actor(p.actor)->alive;
    int keep = run().phase == RP_LOBBY ? 2 * playerCount() : fighting ? 12 : 2;
    if (oldest && (dead > keep || loose > 230) && age > (fighting ? 2.f : 6.f)) { w->removeActor(oldest); ex.erase(oldest); }
    // limbs from living owners outlive nobody
    uint32_t limb = 0; float limbAge = fighting ? 60.f : 15.f;
    for (auto& p : st().pieces) if (!p.attached && p.age > limbAge && st().actor(p.actor) && st().actor(p.actor)->alive) { limb = p.id; limbAge = p.age; }
    if (limb) w->removePiece(limb);
    // loose weapons: the cheapest go first
    int lying = 0; uint32_t cheap = 0; int cost = 1 << 30;
    auto owned = [&](uint32_t id) { for (auto& x : px) if (x.held[0] == id || x.held[1] == id) return true; return false; };
    for (auto& e : st().weapons) if (!e.holder && !owned(e.id)) { lying++; if (weaponDef(e.def).cost < cost) { cost = weaponDef(e.def).cost; cheap = e.id; } }
    if (lying > (fighting ? 14 : 6)) w->removeWeapon(cheap);
}
