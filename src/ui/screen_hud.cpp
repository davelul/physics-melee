#include <cstring>
#include "sim/mark.h"
#include "sim/pose.h"
#include "ui/ui_impl.h"
static bool alone(const GameState& st) { int n = 0; for (auto& p : st.run.players) n += p.connected; return n < 2; }
using namespace ui;

static std::string nameOf(const Actor& a) {
    if (a.name[0]) return std::string(a.name, strnlen(a.name, sizeof a.name));
    return a.body.kind == AK_PLAYER ? "Navnløs" : enemyDef(a.body.kind).name;
}
void Ui::Impl::stamp(int view, const std::string& w) {
    auto& v = hud[view].stamps; if (v.size() > 2) v.erase(v.begin());
    static const V2 spots[] = {{.24f, -.17f}, {-.25f, -.12f}, {.20f, .03f}, {-.21f, .06f}, {.02f, -.25f}};
    int k = stampSeed++; v.push_back({w, 0, spots[k % 5], (hash1(k * 91) - .5f) * .34f, k});
}
void Ui::Impl::events(const GameState& st) {
    auto viewOf = [&](int slot) { for (size_t k = 0; k < c->views.size() && k < hud.size(); k++) if (c->views[k].player == slot) return (int)k; return -1; };
    auto slotOf = [&](uint32_t actor) { const Actor* a = st.actor(actor); return a ? (int)a->player : -1; };
    for (auto& e : st.events) switch (e.type) {
        case EV_CUT: case EV_STAB: case EV_CRUSH: {
            const Piece* p = st.piece(e.a); const WeaponEntity* w = st.weapon(e.b); if (!p) break;
            int by = w && w->holder ? slotOf(w->holder) : -1;
            if (by >= 0 && w->holder != p->actor) { lastHitter[p->actor] = by; int v = viewOf(by); if (v >= 0) hud[v].hitPop = 1; }
            int v = viewOf(slotOf(p->actor)); const Actor* me = st.actor(p->actor);
            if (v >= 0 && me && p->attached && length(e.dir) > .1f && e.mag > 2) {        // where did that come from
                Vector3 from = w && w->holder && st.actor(w->holder) ? st.actor(w->holder)->pos - me->pos : e.dir * -1.f;
                const Camera3D& cam = c->views[v].cam; Vector3 f = cam.target - cam.position; float yaw = atan2f(f.x, f.z), a = wrapAngle(yaw - atan2f(from.x, from.z));
                auto& h = hud[v].hits; bool dup = false; for (auto& q : h) if (fabsf(wrapAngle(q.ang - a)) < .4f) { q.t = 0; q.mag = std::max(q.mag, saturate(e.mag / 120)); dup = true; }
                if (!dup) { if (h.size() > 5) h.erase(h.begin()); h.push_back({a, 0, saturate(e.mag / 120)}); }
            }
            break; }
        case EV_DISMEMBER: {
            const Actor* a = st.actor(e.a); if (!a) break; int by = lastHitter.count(e.a) ? lastHitter[e.a] : -1, v = viewOf(by); PartId p = (PartId)e.i;
            if (a->player >= 0) { int m = viewOf(a->player); if (m >= 0) stamp(m, p >= P_THIGH_L ? "DU MISTET ET BEIN!" : p >= P_UARM_L ? "DU MISTET EN ARM!" : "UTE AV DEG SELV!"); break; }
            if (v < 0 || !a->alive) break;
            if (p == P_HEAD) stamp(v, "HALSHOGD!"); else if (p <= P_CHEST) stamp(v, "KLØYVD!");
            else if (p == P_HAND_L || p == P_HAND_R) stamp(v, "FINGERNEM!"); else if (p <= P_HAND_R) stamp(v, "ARMLØS!"); else stamp(v, p == P_FOOT_L || p == P_FOOT_R ? "FOTLØS!" : "BEINLØS!");
            break; }
        case EV_ORGAN_SPILL: {
            const Piece* p = st.piece(e.a); if (!p) break; int by = lastHitter.count(p->actor) ? lastHitter[p->actor] : -1, v = viewOf(by); if (v < 0 || slotOf(p->actor) >= 0) break;
            if (e.i == M_GUT) stamp(v, "TARMSLYNG!"); else if (e.i == M_BRAIN) stamp(v, "TANKESPREDT!"); else if (e.i == M_HEART) stamp(v, "HJERTELØS!");
            break; }
        case EV_DEATH: {
            const Actor* a = st.actor(e.a); if (!a) break; int by = slotOf(e.b); if (by < 0 && lastHitter.count(e.a)) by = lastHitter[e.a]; lastHitter.erase(e.a);
            static const char* word[] = {"TØMT!", "SKALLEKNUST!", "HJERTESTUKKET!", "HALSHOGD!", "RYGGBRUKKET!", "KLØYVD!", "MOST!", "STUPT!", "STEKT!", "FELT!"};
            static const char* verb[] = {"tømte", "knuste skallen på", "stakk hjertet ut av", "halshogde", "brakk ryggen på", "kløyvde", "moste", "dyttet utfor", "stekte", "felte"};
            int cause = std::clamp((int)e.i, 0, 9), v = viewOf(by);
            if (v >= 0 && a->player < 0) { auto& s2 = hud[v].stamps; bool same = false; for (auto& q : s2) same |= q.word == word[cause] && q.t < .5f; if (!same && cause != DC_OTHER && cause != DC_BLOOD) stamp(v, word[cause]); }
            if (by >= 0 || a->player >= 0) {
                std::string n = nameOf(*a), t = by >= 0 && by != a->player ? std::string(st.run.players[by].name, strnlen(st.run.players[by].name, 24)) + " " + verb[cause] + " " + n : n + " falt";
                feed.push_front({t, 0}); if (feed.size() > 4) feed.pop_back();
            }
            break; }
        case EV_ARMOR_BREAK: {
            const Piece* p = st.piece(e.a); if (!p) break; int me = slotOf(p->actor); if (me >= 0) { int v = viewOf(me); if (v >= 0) stamp(v, "RUSTNINGEN BRAST!"); } break; }
        case EV_WEAPON_BREAK: { const WeaponEntity* w = st.weapon(e.a); int v = viewOf(w ? slotOf(w->holder) : -1); if (v >= 0) stamp(v, "VÅPENET BRAST!"); break; }
        case EV_PLAYER_DOWN: { const Actor* a = st.actor(e.a); if (a) { feed.push_front({nameOf(*a) + " ligger nede!", 0}); if (feed.size() > 4) feed.pop_back(); } break; }
        case EV_REVIVE: { const Actor* a = st.actor(e.a); if (a) { feed.push_front({nameOf(*a) + " er på beina igjen", 0}); if (feed.size() > 4) feed.pop_back(); } break; }
        default: break;
    }
}
void Ui::Impl::banner(const Dc& d) {
    const RunState& r = c->st->run; std::string t(r.banner, strnlen(r.banner, sizeof r.banner));
    if (r.phase == RP_GAMEOVER || r.phase == RP_VICTORY) return;
    if (t != bannerText) { bannerText = t; bannerT = 0; }
    if (t.empty()) { return; }
    float in = easeOut(bannerT / .45f), out = 1 - saturate((bannerT - 6) / .5f), y = r.phase == RP_FIGHT ? (d.W < 1150 ? 270.f : r.bossActor ? 196.f : 150.f) : 60; if (out <= 0) return;
    size_t nl = t.find('\n'); std::string a = t.substr(0, nl), b = nl == std::string::npos ? "" : t.substr(nl + 1);
    float size = d.W > 1100 ? 74 : 60, w = std::min(d.W - 210, std::max(d.textW(F_BLACK, size * .56f, a) + 90, 320.f));
    Dc q = d; q.a *= std::min(in * 2, 1.f) * out;
    if (!b.empty()) {
        std::vector<std::string> ls = wrap(F_ITALIC, (float)d.fpx(22), b, std::min(d.W - 200, 620.f) * d.S); float bw = 0; for (auto& l : ls) bw = std::max(bw, d.textW(F_ITALIC, 22, l));
        float k = easeOut((bannerT - .35f) / .4f), h = ls.size() * 28 + 24.f; Dc z = q; z.a *= k; z.sheet({d.W / 2 - bw / 2 - 30, y + 22 - (1 - k) * 20, bw + 60, h + 24}, 11);
        for (size_t i = 0; i < ls.size(); i++) z.text(F_ITALIC, 22, {d.W / 2, y + 70 + i * 28 - (1 - k) * 20}, ls[i], INK, AL_CENTER);
    }
    q.ribbon({d.W / 2, y}, w * in, size, in > .8f ? a : "");
}
void Ui::Impl::relicRow(const Dc& d, V2 at, float w, const std::vector<uint16_t>& relics, float size, bool right, Pane* tip) {
    std::vector<std::pair<uint16_t, int>> u; for (uint16_t r : relics) { bool f = false; for (auto& q : u) if (q.first == r) q.second++, f = true; if (!f) u.push_back({r, 1}); }
    int per = std::max(1, (int)(w / (size + 5))), k = 0;
    for (auto& [id, n] : u) {
        V2 p{right ? at.x - (k % per + .5f) * (size + 5) : at.x + (k % per + .5f) * (size + 5), at.y + (k / per) * (size + 5) * (right ? -1.f : 1.f)}; k++;
        d.relic(id, p, size); if (n > 1) { d.disc({p.x + size * .36f, p.y + size * .34f}, size * .22f, INK); d.text(F_BOLD, size * .36f, {p.x + size * .36f, p.y + size * .47f}, std::to_string(n), PAPER_LT, AL_CENTER); }
        if (tip && tip->mouse && Vector2Distance(tip->m, p) < size / 2) { auto t = itemText(IK_RELIC, id); auto ls = wrap(F_ITALIC, (float)d.fpx(18), t.desc, 280 * d.S); Rectangle b{std::clamp(p.x - 160, 10.f, d.W - 330), p.y - size * .7f - 62 - ls.size() * 23.f, 320, 56 + ls.size() * 23.f}; d.sheet(b, 12); d.text(F_BLACK, 24, {b.x + 20, b.y + 32}, t.name); d.para(F_ITALIC, 18, {b.x + 20, b.y + 56}, 280, t.desc); }
    }
}
// The crosshair, and around it a small dial that mirrors the blade.
void Ui::Impl::drawDial(const Dc& d, int view, const ViewCam& vc) {
    const GameState& st = *c->st; if (vc.player < 0 || vc.player >= MAX_PLAYERS) return;
    const PlayerSlot& me = st.run.players[vc.player]; const Actor* a = st.actor(me.actor); auto& v = hud[view]; const float dt = g.dt, W = d.W, H = d.H;
    const WeaponEntity* w0 = a ? st.weapon(a->weapon[0]) : nullptr; const WeaponEntity* w1 = a ? st.weapon(a->weapon[1]) : nullptr;
    if (a && a->alive && !(a->status & ST_DOWN)) {
        V2 o{W / 2, H / 2}; bool bow = w0 && (weaponDef(w0->def).cls == WC_BOW || weaponDef(w0->def).cls == WC_CROSSBOW || weaponDef(w0->def).cls == WC_THROWN);
        v.hitPop = std::max(0.f, v.hitPop - dt * 5);
        if (bow) {
            float dr = saturate(a->draw), gap = Lerp(24, 7, dr); Color k = me.arrows > 0 ? INK : BLOOD;
            for (int i = 0; i < 4; i++) { float q = i * PI / 2 + PI / 4; V2 u{cosf(q), sinf(q)}; d.curve({o + u * gap, o + u * (gap + 14)}, 6, alpha(PAPER_LT, .8f)); d.curve({o + u * gap, o + u * (gap + 14)}, 3, k, 3, 1); }
            d.disc(o, 3.4f, alpha(PAPER_LT, .9f)); d.disc(o, 2, dr >= 1 ? BLOOD : k);
            if (dr > .02f) { d.ring(o, 34, 5, alpha(PAPER_LT, .6f), -90, 360 * dr - 90); d.ring(o, 34, 2.6f, dr >= 1 ? BLOOD : INK, -90, 360 * dr - 90); }
        } else {
            const float R = 27; V2 b{a->blade.x * R, -a->blade.y * R};
            v.trail.push_front(b); while (v.trail.size() > 12) v.trail.pop_back();
            float sp = v.trail.size() > 4 ? Vector2Distance(v.trail[0], v.trail[4]) / R : 0;
            // the ring closes when a cut from here would land, step included; with the notches it lands without the step
            const WeaponEntity* e = w0 ? w0 : w1; float near = 0, sure = 0;
            if (e && isMelee(weaponDef(e->def))) {
                const Vector3 look = normalize(vc.cam.target - vc.cam.position); const WeaponDef& wd = weaponDef(e->def);
                if (const BladeMark m = bladeMark(st, *a, atan2f(look.x, look.z), asinf(std::clamp(look.y, -1.f, 1.f))); m.actor) {
                    const float r0 = standingReach(*a, wd, m.at.y - a->pos.y) + .05f; near = m.dist < r0 + lungeReach(wd); sure = m.dist < r0;
                }
            }
            v.near += (near - v.near) * std::min(1.f, dt * 16); v.sure += (sure - v.sure) * std::min(1.f, dt * 16);
            const float R2 = R + 4 * (1 - v.near);
            d.ring(o, R2, 2.8f + 2.6f * v.near, alpha(PAPER_LT, .32f + .5f * v.near)); d.ring(o, R2, 1.2f + 1.5f * v.near, alpha(INK, .34f + .56f * v.near));
            if (v.sure > .05f) for (int i = 0; i < 4; i++) { const float q = i * PI / 2 + PI / 4; const V2 u{cosf(q), sinf(q)}; for (int k = 0; k < 2; k++) d.curve({o + u * (R2 + 3), o + u * (R2 + 3 + 9 * v.sure)}, k ? 2.8f : 5.6f, k ? INK : alpha(PAPER_LT, .8f), 3, 1); }
            d.disc(o, 2.6f, alpha(PAPER_LT, .85f)); d.disc(o, 1.5f, INK);
            if (v.trail.size() > 2 && sp > .05f) { Pts p; for (auto& q : v.trail) p.push_back(o + q); d.curve(p, 5 + 3 * v.hitPop, alpha(v.hitPop > 0 ? BLOOD : INK, .3f + .5f * saturate(sp)), 6, 0); }
            d.disc(o + b, 5.2f, alpha(PAPER_LT, .75f)); d.disc(o + b, 3.5f + 1.5f * v.hitPop, v.hitPop > 0 ? BLOOD : alpha(INK, .85f));
        }
    }
}
void Ui::Impl::drawHud(const Dc& d, int view, const ViewCam& vc) {
    const GameState& st = *c->st; const RunState& r = st.run; int slot = vc.player; if (slot < 0 || slot >= MAX_PLAYERS) return;
    const PlayerSlot& me = r.players[slot]; const Actor* a = st.actor(me.actor); auto& v = hud[view]; float dt = g.dt; const float W = d.W, H = d.H; bool narrow = W < 1150;
    const WeaponEntity* w0 = a ? st.weapon(a->weapon[0]) : nullptr; const WeaponEntity* w1 = a ? st.weapon(a->weapon[1]) : nullptr;
    // ---- directions of incoming harm
    for (auto& h : v.hits) { h.t += dt; float k = 1 - h.t / 1.1f; if (k <= 0) continue; float rr = 150; Pts p; for (int i = 0; i <= 12; i++) { float q = h.ang + (i / 12.f - .5f) * (.5f + .4f * h.mag) - PI / 2, j = rr + (i % 3) * 3; p.push_back({W / 2 + cosf(q) * j, H / 2 + sinf(q) * j}); } d.curve(p, 15 + 14 * h.mag, alpha(BLOOD, k), 0, 0); }
    std::erase_if(v.hits, [](auto& h) { return h.t > 1.1f; });
    drawDial(d, view, vc);
    // ---- comrades
    Vector3 fw = normalize(vc.cam.target - vc.cam.position), rt = normalize(cross(fw, vc.cam.up)), up = cross(rt, fw); float th = tanf(vc.cam.fovy * DEG2RAD / 2), asp = W / H;
    const Actor* helpable = nullptr; float ay = narrow ? 156.f : 120.f;
    for (int k = 0; k < MAX_PLAYERS; k++) {
        const PlayerSlot& q = r.players[k]; if (k == slot || !q.connected) continue; const Actor* b = st.actor(q.actor); std::string n(q.name, strnlen(q.name, sizeof q.name));
        FigPart f[PART_COUNT]; figureFrom(st, b, f); float y = ay; ay += 102; bool down = b && (b->status & ST_DOWN), dead = !b || !b->alive;
        d.art(key("allyplate"), {W - 218, y - 14, 206, 104}, [](Canvas& c2) { drawSheet(c2, c2.w / 206.f, 21); }, alpha(WHITE, .93f));
        if (!dead || down) d.figure(f, {W - 56, y + 74}, 70); else d.motif(MO_SKULL, {W - 56, y + 40}, 46);
        d.fit(F_BLACK, 21, {W - 192, y + 29}, 104, n); d.bar({W - 192, y + 37, 96, 13}, b ? b->blood : 0, BLOOD); d.text(F_ITALIC, 17, {W - 192, y + 69}, dead && !down ? "død" : down ? "blør ut!" : b->blood < .5f ? "ille ute" : "på beina", down ? BLOOD : INK);
        if (!b || dead) continue;
        if (down && a && length(b->pos - a->pos) < 2.4f) helpable = b;
        Vector3 dv = b->pos + Vector3{0, 2.15f * b->body.height / 1.8f, 0} - vc.cam.position; float z = dot(dv, fw), sx = dot(dv, rt), sy = dot(dv, up);
        float nx = z > .1f ? sx / (z * th * asp) : 0, ny = z > .1f ? sy / (z * th) : 0;
        if (z > .1f && fabsf(nx) < .96f && fabsf(ny) < .94f) {
            V2 p{W / 2 * (1 + nx), H / 2 * (1 - ny)}; float al_ = z < 3 ? .5f : 1; Dc q2 = d; q2.a *= al_;
            q2.text(F_BLACK, 20, {p.x, p.y - 12}, n, down ? BLOOD : INK, AL_CENTER, 2.5f); q2.bar({p.x - 30, p.y - 4, 60, 8}, b->blood, BLOOD); if (down) d.motif(MO_HOURGLASS, {p.x, p.y - 52}, 38, WHITE, sinf(g.time * 4) * .2f);
        } else {
            float an = atan2f(z > 0 ? -sy : -sy + 1, sx); if (z < 0) an = atan2f(fabsf(sy) + .3f, sx); V2 p{W / 2 + cosf(an) * (W / 2 - 46), H / 2 + sinf(an) * (H / 2 - 210)}; V2 u{cosf(an), sinf(an)}, m{-u.y, u.x};
            d.disc(p, 17, PAPER_LT); d.ring(p, 17, 2.4f, INK); d.curve({p + u * 20 + m * 9, p + u * 34, p + u * 20 - m * 9}, 5, down ? BLOOD : INK, 4, 4); d.text(F_BLACK, 21, {p.x, p.y + 8}, utf8enc(utf8(n.empty() ? "?" : n)[0]), down ? BLOOD : INK, AL_CENTER);
        }
    }
    // ---- wave, act, what is left
    float x = 26;
    d.text(F_BLACK, 40, {x, 54}, "Bølge " + std::to_string(r.wave), INK, AL_LEFT, 3); float bw = d.textW(F_BLACK, 40, "Bølge " + std::to_string(r.wave));
    d.text(F_ITALIC, 21, {x + bw + 14, 53}, roman(std::max(1, r.act)) + ". akt", INK, AL_LEFT, 2.5f);
    d.motif(MO_SKULL, {x + 15, 84}, 30); d.text(F_BOLD, 24, {x + 38, 92}, std::to_string(r.enemiesLeft) + (r.enemiesLeft == 1 ? " fiende igjen" : " fiender igjen"), INK, AL_LEFT, 2.5f);
    float fy = 128; for (auto& f : feed) { f.t += view == 0 ? dt : 0; float k = 1 - saturate((f.t - 4) / .8f); if (k > 0) d.text(F_ITALIC, 19, {x, fy}, f.text, alpha(INK, k), AL_LEFT, 2); fy += 25; }
    // ---- gold
    if (v.gold >= 0 && me.gold != v.gold) v.goldPop = 1; v.gold = me.gold; v.goldPop = std::max(0.f, v.goldPop - dt * 3);
    std::string gs = std::to_string(me.gold); float gw = d.textW(F_BLACK, 34, gs); d.motif(MO_COIN, {W - 44, 42}, 42, WHITE, 0, 1 + .25f * v.goldPop); d.text(F_BLACK, 34, {W - 72, 54}, gs, INK, AL_RIGHT, 3); (void)gw;
    // ---- chain of kills
    if (me.combo > v.combo) v.comboPop = 1; v.combo = me.combo; v.comboPop = std::max(0.f, v.comboPop - dt * 4);
    if (me.combo > 1) {
        float cy = narrow ? H * .42f : 0, cx = W - 84; if (!narrow) cy = H * .5f; std::string t = "×" + std::to_string(me.combo);
        Dc q = d; q.emblem(key("splat", 40), {cx, cy - 12}, 150 + 30 * v.comboPop, [](Canvas& c2) { drawSplat(c2, 40); }, alpha(WHITE, .9f)); q.text(F_BLACK, 56 + 16 * v.comboPop, {cx, cy + 6}, t, PAPER_LT, AL_CENTER, 3, INK);
        q.text(F_BLACK, 21, {cx, cy + 72}, me.combo >= 12 ? "Uhellig!" : me.combo >= 8 ? "Slakteri!" : me.combo >= 5 ? "Blodrus" : "på rad", INK, AL_CENTER, 2.5f);
        q.ring({cx, cy - 14}, 58, 5, INK, -90, -90 + 360 * saturate(me.comboTime / 6));
    }
    // ---- boss
    if (const Actor* b = st.actor(r.bossActor)) if (b->alive) {
        float w = std::min(620.f, W - (narrow ? 490 : 640)), bx = W / 2 - w / 2, by = 74.f; std::string n = nameOf(*b);
        d.fit(F_BLACK, 34, {W / 2, by - 12}, w + 30, n, INK, AL_CENTER, 3); d.bar({bx, by, w, 24}, std::min(b->hp, b->blood), BLOOD);
        for (float s : {-1.f, 1.f}) d.motif(MO_SKULL, {W / 2 + s * (w / 2 + 8), by + 12}, 50);
    }
    banner(d);
    // ---- words of praise
    for (auto& q : v.stamps) {
        q.t += dt; float in = saturate(q.t / .09f), sc = Lerp(1.9f, 1, in * in) + .06f * (1 - saturate((q.t - .09f) / .12f)) * (in >= 1), o = saturate(q.t * 12) * (1 - saturate((q.t - 1.15f) / .35f)); if (o <= 0) continue;
        float size = narrow ? 50.f : 62.f, tw = measure(F_BLACK, size * d.S, q.word) / d.S, bx = tw + 40, by = size * 1.5f; V2 p{W / 2 + q.at.x * W, H / 2 + q.at.y * H}; p.x = std::clamp(p.x, tw / 2 + 24, W - tw / 2 - 24);
        d.emblem(key("splat", q.seed % 6), p, tw * .8f, [&](Canvas& c2) { drawSplat(c2, q.seed % 6); }, alpha(WHITE, o * .85f), q.rot * 3, sc);
        d.art(key(("stamp" + q.word).c_str()), {p.x - bx / 2, p.y - by / 2, bx, by}, [&](Canvas& c2) {
            float s = size * d.S, y = c2.h * .5f + s * .35f; for (auto& k : layout(F_BLACK, s, q.word)) { c2.T = {s / 1000, 0, 0, -s / 1000, 20 * d.S + k.x, y}; c2.fill(glyphPath(F_BLACK, k.glyph), INK); }
            for (int yy = 0; yy < c2.h; yy++) for (int xx = 0; xx < c2.w; xx++) { uint8_t& al_ = c2.px[((size_t)yy * c2.w + xx) * 4 + 3]; if (al_) al_ = (uint8_t)(al_ * saturate(.74f + vnoise(xx * .11f, yy * .11f) * .8f)); }   // uneven inking
            c2.halo(3.2f * d.S, PAPER_LT);
        }, alpha(WHITE, o), q.rot, sc);
    }
    std::erase_if(v.stamps, [](auto& q) { return q.t > 1.5f; });
    if (!a) {
        d.sheet({W / 2 - 250, H - 190, 500, 92}, 8); d.text(F_BLACK, 34, {W / 2, H - 146}, "Du er død", INK, AL_CENTER); d.text(F_ITALIC, 20, {W / 2, H - 116}, alone(st) ? "Publikum var i det minste fornøyd" : "De andre får avgjøre om det var forgjeves", INK, AL_CENTER); return;
    }
    // ---- the wound man, blood and breath
    v.bloodShown += (a->blood - v.bloodShown) * (1 - expf(-6 * dt)); v.staminaShown += (a->stamina - v.staminaShown) * (1 - expf(-14 * dt));
    float fh = narrow ? 172.f : 196.f, sw = fh * .86f; Rectangle sh{16, H - fh - 38, sw, fh + 24}; bool dying = a->status & ST_DOWN;
    d.sheet(sh, 9); FigPart f[PART_COUNT]; figureFrom(st, a, f); V2 feet{sh.x + sw / 2, sh.y + sh.height - 14}; d.figure(f, feet, fh);
    float us = fh / 1.86f;
    for (int p = 0; p < PART_COUNT; p++) {      // open stumps and bleeding parts drip
        const Piece* pc = st.piece(a->piece[p]); PartId par = (PartId)p; bool stump = !pc && !f[p].lost ? false : f[p].lost; if (stump && !(p == P_UARM_L || p == P_UARM_R || p == P_THIGH_L || p == P_THIGH_R || p == P_HEAD)) { static const int up_[] = {-1, 0, 1, 2, 2, 4, 5, 2, 7, 8, 0, 10, 11, 0, 13, 14}; stump = up_[p] >= 0 && !f[up_[p]].lost; }
        float bl = pc ? pc->bleed : 0; if (!stump && bl < .004f) continue;
        V2 o = stump ? figStump(par) : V2{figPartXf(par).e, figPartXf(par).f}; V2 q{feet.x + o.x * us, feet.y - o.y * us};
        if (stump) { d.disc(q, fh * .022f, BLOOD); d.disc(q, fh * .009f, PAPER_LT); }
        for (int j = 0; j < 2; j++) { float ph = fmodf(g.time * (1.1f + bl * 6) + j * .5f + p * .37f, 1); d.disc({q.x + (j - .5f) * 3, q.y + ph * 24}, 2.5f * (1 - ph * .5f), alpha(BLOOD, 1 - ph)); }
    }
    float px0 = sh.x + sw + 10, pw = narrow ? 52.f : 58.f, phh = pw * 1.9f, py = H - 48 - phh; float beat = a->blood < .55f ? .05f * fabsf(sinf(g.time * (3 + 6 * (.55f - a->blood)))) : 0;
    Rectangle fl{px0, py, pw, phh}; fl = {fl.x - pw * beat / 2, fl.y - phh * beat, pw * (1 + beat), phh * (1 + beat)};
    Texture2D t0 = g.art(key("phial", 0), (int)(pw * d.S), (int)(phh * d.S), [](Canvas& c2) { drawPhial(c2, 0); }), t1 = g.art(key("phial", 1), (int)(pw * d.S), (int)(phh * d.S), [](Canvas& c2) { drawPhial(c2, 1); }), t2 = g.art(key("phial", 2), (int)(pw * d.S), (int)(phh * d.S), [](Canvas& c2) { drawPhial(c2, 2); });
    d.tex(t0, fl);
    {   // surface with a slow slosh
        float lv = saturate((v.bloodShown - .0f)), top = Lerp(phialBottom(), phialTop() - .06f, lv); Rectangle q = d.px(fl); const int n = 8;
        for (int k = 0; k < n; k++) { float u0 = (float)k / n, u1 = (float)(k + 1) / n; auto wv = [&](float u) { return top + .012f * sinf(u * 6 + g.time * 2.2f) * (lv < .98f); }; V2 P[4] = {{q.x + q.width * u0, q.y + q.height * wv(u0)}, {q.x + q.width * u1, q.y + q.height * wv(u1)}, {q.x + q.width * u1, q.y + q.height}, {q.x + q.width * u0, q.y + q.height}}, U[4] = {{u0, wv(u0)}, {u1, wv(u1)}, {u1, 1}, {u0, 1}}; g.quad(t1, P, U, WHITE); }
    }
    d.tex(t2, fl);
    d.bar({sh.x, H - 24, sw + 10 + pw, 14}, v.staminaShown, a->stamina < .15f ? BLOOD_DK : INK);
    float sx = px0 + pw + 12, sy = H - 62; static const uint32_t bits[] = {ST_BLEED, ST_BURN, ST_POISON, ST_STUN, ST_FROZEN, ST_ENRAGED, ST_BLIND};
    int nst = 0; for (uint32_t b : bits) if (a->status & b) { V2 p{sx + 20 + (nst % 3) * 44, sy - (nst / 3) * 44}; d.disc(p, 20, PAPER_LT); d.ring(p, 20, 2, INK); d.emblem(key("status", b), p, 30, [&](Canvas& c2) { drawStatus(c2, b); }); nst++; }
    // ---- weapons
    float rx = W - 22, ry = H - 24, big = narrow ? 104.f : 122.f, small = narrow ? 62.f : 70.f;
    if (v.slot != me.activeSlot) { v.slot = me.activeSlot; v.slotT = 0; } v.slotT += dt;
    float cx = rx; std::string wn;
    for (int k = 2; k >= 0; k--) {
        bool on = k == me.activeSlot; float s = on ? big : small; Rectangle q{cx - s, ry - s, s, s}; cx -= s + 8; uint16_t id = me.weapons[k];
        bool inLeft = !on && w1 && id && w1->def == id;
        d.rect(q, alpha(PAPER_LT, id ? .92f : .5f)); d.frame(q, on ? 1 : 0, on ? 34.f : 22.f, WHITE);
        if (id) { d.weapon(id, {q.x + s / 2, q.y + s / 2}, s * .84f, weaponDef(id).cls == WC_BOW ? .4f : .79f); if (on) wn = weaponDef(id).name; }
        d.disc({q.x + 13, q.y + s - 13}, 11, INK); d.text(F_BOLD, 17, {q.x + 13, q.y + s - 7}, std::to_string(k + 1), PAPER_LT, AL_CENTER);
        if (inLeft) d.emblem(key("motif", MO_HAND), {q.x + s - 14, q.y + 15}, 21, [](Canvas& e) { drawMotif(e, MO_HAND); });
        const WeaponEntity* we = on ? w0 : inLeft ? w1 : nullptr; if (we && we->durability < .6f) d.bar({q.x + 28, q.y + s - 17, s - 36, 9}, we->durability, we->durability < .25f ? BLOOD : INK);
    }
    float ny = ry - big - 12; if (!wn.empty()) d.fit(F_BLACK, 27, {rx, ny}, 330, wn, INK, AL_RIGHT, 3);
    bool shoots = false; for (uint16_t id : me.weapons) shoots |= id && rangedWeapon(id);
    if (shoots) { ny -= 34; d.motif(MO_ARROWS, {rx - 16, ny - 8}, 34); d.text(F_BLACK, 30, {rx - 38, ny + 2}, std::to_string(me.arrows), me.arrows > 0 ? INK : BLOOD, AL_RIGHT, 3); }
    if (!me.relics.empty()) relicRow(d, {narrow ? rx : cx, narrow ? ny - 50 : H - 48}, narrow ? 260.f : std::min(420.f, cx - W * .34f - 60), me.relics, narrow ? 32.f : 36.f, true);
    // ---- things to do right here
    Pane fake; fake.dc = d; fake.pad = panes[view].pad && !panes[view].mouse; float ay2 = H * .69f;
    if (dying) {
        d.ribbon({W / 2, H * .62f}, 300, 66, "Du blør ut"); d.text(F_ITALIC, 22, {W / 2, H * .62f + 62}, alone(st) ? "Ingen her kan dra deg opp" : "Hold ut til noen drar deg opp", INK, AL_CENTER, 2.5f);
    } else if (helpable) {
        std::string t = "Hold for å dra opp " + nameOf(*helpable); float tw = d.textW(F_TEXT, 22, t); d.sheet({W / 2 - tw / 2 - 58, ay2 - 32, tw + 116, 64}, 13);
        if (fake.pad) d.padBtn({W / 2 - tw / 2 - 18, ay2}, 28, 'X'); else d.keycap({W / 2 - tw / 2 - 18, ay2}, 28, "E"); d.text(F_TEXT, 22, {W / 2 - tw / 2 + 8, ay2 + 7}, t);
    } else {
        const WeaponEntity* best = nullptr; float bd = 1.7f; for (auto& w : st.weapons) if (!w.holder && w.def) { Vector3 q = w.x.pos - a->pos; q.y = 0; float l = length(q); if (l < bd) { bd = l; best = &w; } }
        // Out of the way while someone is trying to kill you, unless you have nothing to fight with
        bool busy = false; for (auto& e : st.actors) busy |= e.alive && e.team != a->team && length(e.pos - a->pos) < 4;
        if (busy && me.weapons[me.activeSlot]) best = nullptr;
        if (best) { ay2 = H * .80f;
            const WeaponDef& wd = weaponDef(best->def); uint16_t mine = me.weapons[me.activeSlot]; WStats n = weaponStats(best->def), o = weaponStats(mine);
            float bw2 = 430; Rectangle q{W / 2 - bw2 / 2, ay2 - 46, bw2, 96}; d.sheet(q, 14); d.weapon(best->def, {q.x + 52, q.y + 48}, 72, .79f);
            if (fake.pad) d.padBtn({q.x + 112, q.y + 34}, 26, 'X'); else d.keycap({q.x + 112, q.y + 34}, 26, "E"); d.fit(F_BLACK, 27, {q.x + 134, q.y + 43}, 270, wd.name);
            struct D { const char* n; float a, b; } ds[] = {{"kutt", n.cut, o.cut}, {"stikk", n.stab, o.stab}, {"knus", n.crush, o.crush}, {"fart", n.speed, o.speed}, {"lengde", n.reach, o.reach}, {"skudd", n.range, o.range}};
            float tx = q.x + 100; int shown = 0; std::sort(std::begin(ds), std::end(ds), [](const D& x, const D& y) { return fabsf(x.a - x.b) > fabsf(y.a - y.b); });
            for (auto& e : ds) { float df = e.a - e.b; if (fabsf(df) < .06f || shown >= 4) continue; shown++; bool better = df > 0; tx += d.text(F_BOLD, 18, {tx, q.y + 74}, better ? (df > .3f ? "↑↑" : "↑") : (df < -.3f ? "↓↓" : "↓"), better ? INK : alpha(INK, .55f)) + 3; tx += d.textW(F_BOLD, 18, better ? (df > .3f ? "↑↑" : "↑") : (df < -.3f ? "↓↓" : "↓")) + 2; d.text(F_TEXT, 18, {tx, q.y + 74}, e.n, better ? INK : alpha(INK, .6f)); tx += d.textW(F_TEXT, 18, e.n) + 14; }
            if (!shown) d.text(F_ITALIC, 18, {tx, q.y + 74}, "omtrent som ditt eget");
        }
    }
    // ---- first steps
    if (r.wave == 1 && r.phase == RP_FIGHT && r.phaseTime > 5.5f && r.phaseTime < 18 && view < 2) {   // after the banner
        Dc q = d; q.a *= saturate(r.phaseTime - 5.5f) * saturate((18 - r.phaseTime) / 1.5f); std::string t = s->style ? (fake.pad ? "Høyre stikke er klingen. Sving den!" : "Musa er klingen. Sving den!") : fake.pad ? "Trykk RT for å hogge der du sikter." : "Klikk for å hogge der du sikter. Dra musa for å velge retning."; float tw = q.textW(F_TEXT, 23, t);
        q.sheet({W / 2 - tw / 2 - 74, H * .24f - 34, tw + 116, 66}, 15); float s = sinf(g.time * 4) * 8; q.emblem(key("mouse", 9), {W / 2 - tw / 2 - 34 + s, H * .24f - 1}, 48, [](Canvas& c2) { drawMouse(c2, -1); }); q.text(F_TEXT, 23, {W / 2 - tw / 2 + 2, H * .24f + 7}, t);
    }
}
