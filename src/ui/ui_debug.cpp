#include "ui/ui_debug.h"
#include <cstring>
#include "anatomy/anatomy.h"
#include "ui/ui_impl.h"

static uint32_t g_piece = 1000;
static Actor& person(GameState& st, uint16_t id, int player, const char* name, Vector3 pos, const std::vector<uint16_t>& armors, PlayerSlot* slot) {
    Actor a; a.id = id; a.player = (int8_t)player; a.team = player >= 0 ? TEAM_PLAYERS : TEAM_ENEMIES; a.pos = pos; strncpy(a.name, name, sizeof a.name - 1);
    for (int p = 0; p < PART_COUNT; p++) {
        Piece q; q.id = g_piece++; q.actor = id; q.part = (PartId)p; q.x.pos = pos + partInfo((PartId)p).centre; q.armorHp = 1;
        for (uint16_t ar : armors) if (armorDef(ar).parts >> p & 1) { q.armor = ar; if (slot) slot->armor[p] = ar; }
        a.piece[p] = q.id; st.pieces.push_back(q);
    }
    st.actors.push_back(a); return st.actors.back();
}
static Piece* part(GameState& st, Actor& a, PartId p) { return st.piece(a.piece[p]); }
static void lose(Actor& a, PartId p) { a.piece[p] = 0; a.disabledParts |= 1u << p; }

bool uiDebugState(int n, GameState& st, UiContext& uc, float W, float H) {
    bool split = n >= 100; n %= 100; if (n < 0 || n >= UI_DEBUG_SCREENS) return false;
    st = {}; st.actors.reserve(32); st.pieces.reserve(512); g_piece = 1000;
    uc.lanGames = {"Karis kamp|192.168.1.44", "Olas slakteri|192.168.1.61"};
    if (n < 4) { uc.screen = UiContext::MENU; uc.st = nullptr; return true; }
    uc.screen = UiContext::GAME; uc.st = &st;
    RunState& r = st.run; r.seed = 7; r.act = 2; r.wave = 7; r.enemiesLeft = 5; r.phaseTime = 38;
    auto arm = [](int want) { return (uint16_t)std::min<int>(want, (int)armorDefs().size() - 1); }; auto wep = [](int want) { return (uint16_t)std::min<int>(want, (int)weaponDefs().size() - 1); }; auto rel = [](int want) { return (uint16_t)std::min<int>(want, (int)relicDefs().size() - 1); };
    PlayerSlot& p0 = r.players[0]; p0.connected = true; strcpy(p0.name, "Spiller 1"); p0.gold = 86; p0.kills = 41; p0.dismembers = 67; p0.combo = 7; p0.comboTime = 4; p0.weapons[0] = wep(13); p0.weapons[1] = wep(50); p0.weapons[2] = wep(18); p0.arrows = 17; p0.actor = 1; p0.startClass = 0; p0.startWeapon = 1; p0.rerollCost = 9;
    p0.relics = {rel(1), rel(1), rel(6), rel(18), rel(24), rel(31), rel(44)};
    PlayerSlot& p1 = r.players[1]; p1.connected = true; strcpy(p1.name, "Kari Ødegård"); p1.gold = 23; p1.kills = 29; p1.dismembers = 38; p1.combo = 2; p1.comboTime = 2; p1.weapons[0] = wep(42); p1.weapons[1] = wep(4); p1.arrows = 5; p1.actor = 2; p1.startClass = 2; p1.startWeapon = wep(41); p1.ready = true; p1.rerollCost = 9; p1.relics = {rel(8), rel(22)};
    Actor& a = person(st, 1, 0, "Spiller 1", {0, 0, 0}, {arm(16), arm(21), arm(7), arm(13)}, &p0); a.blood = .82f; a.stamina = .7f; a.blade = {.6f, .4f};
    Actor& b = person(st, 2, 1, "Kari Ødegård", {1.6f, 0, 3.5f}, {arm(5), arm(12)}, &p1); b.blood = .45f; b.stamina = .4f;
    auto hold = [&](uint16_t actor, uint16_t def, int hand) { WeaponEntity w; w.id = (uint32_t)st.weapons.size() + 1; w.def = def; w.holder = actor; w.hand = (uint8_t)hand; st.actor(actor)->weapon[hand] = w.id; st.weapons.push_back(w); };
    hold(1, p0.weapons[0], 0); hold(2, p1.weapons[0], 0);
    auto wound = [&](Actor& q, PartId p, Wound::Kind k, Vector2 at, float len) { if (Piece* pc = part(st, q, p)) { Wound w; w.kind = k; w.tip = {at.x, at.y, .05f}; w.edge = normalize({1, .4f, 0}); w.depth = .05f; w.halfLen = len; pc->wounds.push_back(w); } };
    wound(a, P_THIGH_L, Wound::GASH, {0, .05f}, .05f); wound(a, P_BELLY, Wound::GASH, {.03f, 0}, .07f); part(st, a, P_CHEST)->armorHp = .6f; part(st, a, P_THIGH_L)->bleed = .02f;
    lose(b, P_HAND_L); lose(b, P_LARM_L); a.status = ST_BLEED;
    auto offers = [&](PlayerSlot& p) {
        if (n == 7) p.offers = {{IK_WEAPON, wep(26), 0, false}, {IK_ARMOR, arm(31), 0, false}, {IK_RELIC, rel(18), 0, false}};
        if (n == 8) p.offers = {{IK_WEAPON, wep(40), 212, false}, {IK_WEAPON, wep(54), 12, false}, {IK_ARMOR, arm(20), 74, false}, {IK_RELIC, rel(41), 45, false}, {IK_RELIC, rel(30), 60, true}, {IK_HEAL, 0, 21, false}, {IK_REPAIR, 0, 30, false}, {IK_ARROWS, 0, 13, false}, {IK_LIMB, 0, 44, false}};
    };
    offers(p0); offers(p1); if (n == 8) std::reverse(p1.offers.begin(), p1.offers.begin() + 5);
    r.phase = RP_FIGHT;
    switch (n) {
        case 4: r.phase = RP_LOBBY; r.wave = 0; r.act = 1; uc.netInfo = "Vennene dine skriver 192.168.1.20 for å bli med"; strcpy(r.players[2].name, "Øystein"); r.players[2].connected = true; break;
        case 5: strcpy(r.banner, "PILREGN\nBare bueskyttere. Skjoldet ditt har en god dag i vente."); { WeaponEntity w; w.id = 90; w.def = wep(38); w.x.pos = {.5f, 0, .6f}; st.weapons.push_back(w); } break;
        case 6: {
            a.blood = .31f; a.stamina = .1f; a.status = ST_BLEED | ST_BURN | ST_POISON | ST_STUN; lose(a, P_HAND_L); lose(a, P_LARM_L); lose(a, P_FOOT_R); a.disabledParts |= 1u << P_SHIN_R; part(st, a, P_HEAD)->armorHp = .2f; part(st, a, P_CHEST)->armorHp = .2f; part(st, a, P_UARM_L)->bleed = .06f;
            wound(a, P_CHEST, Wound::STAB, {.08f, .05f}, .02f); wound(a, P_THIGH_R, Wound::CRUSH, {0, .05f}, .06f); wound(a, P_HEAD, Wound::GASH, {0, .02f}, .05f); b.status = ST_DOWN; b.blood = .2f; b.pos = {1.2f, 0, .8f}; r.wave = 5; r.act = 1; r.enemiesLeft = 1; r.bossActor = 9;
            Actor& boss = person(st, 9, -1, "Mester Rolf, Slakteren", {-1, 0, 5}, {arm(37), arm(38)}, nullptr); boss.body.kind = AK_BOSS_BUTCHER; boss.hp = boss.blood = .64f; break; }
        case 7: r.phase = RP_REWARD; break;
        case 8: r.phase = RP_INTERMISSION; break;
        case 9: r.phase = RP_GAMEOVER; break;
        case 10: r.phase = RP_VICTORY; r.wave = 15; r.act = 3; break;
        case 12: p0.weapons[0] = wep(42); st.weapons[0].def = p0.weapons[0]; a.draw = .7f; r.wave = 1; r.act = 1; r.phaseTime = 5; break;
        case 13: a.status = ST_DOWN; a.blood = .12f; break;
        default: break;
    }
    Camera3D cam{}; cam.position = {.45f, 1.9f, -2.3f}; cam.target = {.2f, 1.4f, 4}; cam.up = {0, 1, 0}; cam.fovy = 68; uc.views.clear();
    if (split) uc.views = {{cam, {0, 0, W / 2, H}, 0}, {cam, {W / 2, 0, W / 2, H}, 1}}; else uc.views = {{cam, {0, 0, W, H}, 0}};
    return true;
}
void uiDebugPage(Ui& ui, int n) {
    auto& u = *ui.im; u.debugNoInput = true; u.ink = 0; n %= 100;
    if (n < 4) u.page = (Ui::Impl::Page)n; if (n == 11) u.pause = true;
}
void uiDebugEvents(int n, GameState& st, float t, float dt) {
    st.events.clear(); n %= 100; if (n != 5 && n != 6) return;
    auto at = [&](float s) { return t >= s && t - dt < s; };
    Actor* foe = st.actor(20); if (!foe) { person(st, 20, -1, "", {0, 0, 3}, {}, nullptr).body.kind = AK_KNIGHT; foe = st.actor(20); }
    if (at(.4f)) { Event c{EV_CUT}; c.a = foe->piece[P_BELLY]; c.b = 1; c.dir = {5, 0, 0}; c.mag = 90; st.events.push_back(c); Event d{EV_DEATH}; d.a = 20; d.b = 1; d.i = DC_BISECT; st.events.push_back(d); }
    if (at(.8f)) { Event c{EV_CUT}; c.a = foe->piece[P_BELLY]; c.b = 1; c.dir = {5, 0, 0}; c.mag = 90; st.events.push_back(c); Event e{EV_ORGAN_SPILL}; e.a = foe->piece[P_BELLY]; e.i = M_GUT; st.events.push_back(e); }
    if (at(1.f)) { Event h{EV_CUT}; h.a = st.actor(1)->piece[P_CHEST]; h.dir = {6, 0, -1}; h.mag = 80; st.events.push_back(h); }
}
