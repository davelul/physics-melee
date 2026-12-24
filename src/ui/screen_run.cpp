// Lobby, reward, shop and the final broadside: everything a player does between the fights, inside their own pane.
#include <cstring>
#include "rogue/meta.h"
#include "ui/ui_impl.h"
using namespace ui;

static std::string slotName(const PlayerSlot& p) { return p.name[0] ? std::string(p.name, strnlen(p.name, sizeof p.name)) : "Navnløs"; }
static int frameOf(int tier, bool cursed) { return cursed ? 3 : tier <= 1 ? 0 : tier <= 3 ? 1 : 2; }

void Ui::Impl::readyRow(const Dc& d, V2 at, float w) {
    const RunState& r = c->st->run; int n = 0; for (auto& p : r.players) n += p.connected; if (!n) return;
    float cw = std::min(230.f, w / n), x = at.x - cw * n / 2;
    for (int k = 0; k < MAX_PLAYERS; k++) {
        auto& p = r.players[k]; if (!p.connected) continue; std::string nm = slotName(p); if (cw < 170) nm = nm.substr(0, nm.find(' ')); float s = d.fit(F_BLACK, 23, {x + 48, at.y + 8}, cw - 52, nm); (void)s;
        d.disc({x + 24, at.y}, 19, PAPER_LT); d.ring({x + 24, at.y}, 19, 2, INK);
        float t = anim(key("ready", k), p.ready ? 1.f : 0.f, 9); if (t > .02f) d.emblem(key("thumb"), {x + 24, at.y}, 34, drawThumb, alpha(WHITE, t), -.3f + k * .25f, 1.8f - .8f * t);
        x += cw;
    }
}
void Ui::Impl::itemStats(const Dc& d, Rectangle r, uint8_t kind, uint16_t id, const PlayerSlot& me, bool names) {
    struct Row { const char* n; float v, cmp; }; std::vector<Row> rows;
    if (kind == IK_WEAPON) {
        const WeaponDef& w = weaponDef(id); uint16_t mine = me.weapons[me.activeSlot]; if (w.cls == WC_SHIELD) { mine = 0; for (uint16_t q : me.weapons) if (q && weaponDef(q).cls == WC_SHIELD) mine = q; }
        WStats s = weaponStats(id), o = weaponStats(mine); auto cm = [&](float v) { return mine && mine != id ? v : -1; };
        if (w.cls == WC_SHIELD) { rows = {{"Dekning", saturate(w.length / .68f), cm(saturate(weaponDef(mine).length / .68f))}, {"Fart", s.speed, cm(o.speed)}}; }
        else if (rangedWeapon(id)) rows = {{"Skudd", s.range, cm(o.range)}, {"Trekk", s.speed, cm(o.speed)}, {"Lengde", s.reach, cm(o.reach)}};
        else rows = {{"Kutt", s.cut, cm(o.cut)}, {"Stikk", s.stab, cm(o.stab)}, {"Knus", s.crush, cm(o.crush)}, {"Fart", s.speed, cm(o.speed)}, {"Lengde", s.reach, cm(o.reach)}};
    } else if (kind == IK_ARMOR) {
        AStats s = armorStats(id); uint16_t mine = 0; for (int p = 0; p < PART_COUNT; p++) if (armorDef(id).parts >> p & 1 && me.armor[p]) mine = me.armor[p]; AStats o = armorStats(mine); auto cm = [&](float v) { return mine && mine != id ? v : -1; };
        rows = {{"Vern", s.guard, cm(o.guard)}, {"Seighet", s.tough, cm(o.tough)}, {"Vekt", s.weight, cm(o.weight)}};
        if (r.height > 60 && r.width > 150) {      // which parts it covers
            FigPart f[PART_COUNT]; for (int p = 0; p < PART_COUNT; p++) { f[p].armor = armorDef(id).parts >> p & 1 ? 3 : 0; }
            uint16_t ar[PART_COUNT]; for (int p = 0; p < PART_COUNT; p++) ar[p] = armorDef(id).parts >> p & 1 ? id : 0; figureArmor(ar, f);
            float h = std::min(r.height, 116.f), fw = h * .62f; d.figure(f, {r.x + r.width - fw * .5f, r.y + h}, h); r.width -= fw + 14;
        }
    } else return;
    float rh = std::min(23.f, r.height / rows.size()), y = r.y; float lw = names ? 62.f : 0;
    for (auto& q : rows) { if (names) d.text(F_TEXT, 17, {r.x, y + rh * .5f + 6}, q.n); d.bar({r.x + lw, y + rh * .5f - 5.5f, r.width - lw, 11}, q.v, INK, q.cmp); y += rh; }
}
void Ui::Impl::itemCard(Pane& p, Rectangle r, uint8_t kind, uint16_t id, int cost, bool afford, bool taken, bool showCost, float hot, const PlayerSlot& me, bool compact) {
    ItemText t = itemText(kind, id); Dc d = p.dc; float up = hot * 8; Rectangle q{r.x, r.y - up, r.width, r.height}; if (taken) d.a *= .55f;
    int st = frameOf(t.tier, t.cursed); bool service = kind >= IK_HEAL;
    d.rect({q.x + 5 + up * .5f, q.y + 7 + up, q.width, q.height}, alpha(INK, .3f));
    d.art(key("cardbg", t.cursed), q, [&](Canvas& c2) {
        static const Canvas tile = [] { Canvas k(256, 256); drawPaperTile(k); return k; }();
        for (int y = 0; y < c2.h; y++) for (int x = 0; x < c2.w; x++) { const uint8_t* s_ = &tile.px[((size_t)(y % 256) * 256 + x % 256) * 4]; uint8_t* o = &c2.px[((size_t)y * c2.w + x) * 4]; float k = t.cursed ? .82f : 1.03f; for (int j = 0; j < 3; j++) o[j] = (uint8_t)std::min(255.f, s_[j] * k); o[3] = 255; }
    });
    float cr = std::min(58.f, q.width * .28f); d.frame(q, st, cr); if (hot > .02f) { Dc g2 = d; g2.a *= hot; g2.frame({q.x - 5, q.y - 5, q.width + 10, q.height + 10}, 0, 24, BLOOD); }
    float cx = q.x + q.width / 2;
    if (service && !compact) {       // broad, low ticket
        d.item(kind, id, {q.x + 48, q.y + q.height / 2}, 62); float w = q.width - 100; d.fit(F_BLACK, 24, {q.x + 90, q.y + 38}, w, t.name); d.para(F_ITALIC, 17, {q.x + 90, q.y + 60}, w, t.desc, INK, AL_LEFT, 3);
        if (showCost) { d.motif(MO_COIN, {q.x + q.width - 30, q.y + q.height - 24}, 26); d.text(F_BLACK, 24, {q.x + q.width - 48, q.y + q.height - 15}, std::to_string(cost), afford ? INK : BLOOD, AL_RIGHT); }
    } else if (compact) {     // half-width pane: picture left, words right; the rest is explained in the panel below
        float ic = std::min(q.height * .74f, q.width * .38f), tx = q.x + ic + 20, tw = q.width - ic - 34; d.item(kind, id, {q.x + 12 + ic / 2, q.y + q.height / 2}, ic, WHITE, 1 + .05f * hot);
        float sz = service ? 19.f : 22.f, y = q.y + 30; if (service) d.fit(F_BLACK, sz, {tx, y}, tw, t.name); else y = d.para(F_BLACK, sz, {tx, q.y + 38}, tw, t.name, INK, AL_LEFT, 2);
        if (!service) d.fit(F_TEXT, 17, {tx, y - 3}, tw, t.kind.substr(0, t.kind.find(" · ")) + (kind == IK_WEAPON || kind == IK_ARMOR ? " · " + roman(t.tier) : ""), t.cursed ? BLOOD_DK : alpha(INK, .75f));
        if (!service && !showCost && tw > 170) d.para(F_ITALIC, 17, {tx, y + 21}, tw, t.desc, INK, AL_LEFT, std::max(1, (int)((q.y + q.height - 10 - y - 21) / 20)));
        if (showCost) { std::string s2 = cost ? std::to_string(cost) : "gratis"; d.motif(MO_COIN, {tx + 12, q.y + q.height - 22}, 24); d.text(F_BLACK, 23, {tx + 29, q.y + q.height - 14}, s2, afford ? INK : BLOOD); }
    } else {
        float ic = std::min(q.width * .72f, q.height * .36f), y = q.y + 22 + ic / 2;
        d.item(kind, id, {cx, y}, ic, WHITE, 1 + .05f * hot); y += ic / 2 + 30;
        if (d.textW(F_BLACK, 24, t.name) > q.width - 46 && t.name.find(' ') != std::string::npos) y = d.para(F_BLACK, 23, {cx, y - 8}, q.width - 40, t.name, INK, AL_CENTER, 2) - 4;
        else { d.fit(F_BLACK, 28, {cx, y}, q.width - 40, t.name, INK, AL_CENTER); y += 24; }
        d.fit(F_TEXT, 17, {cx, y}, q.width - 30, t.kind + (kind <= IK_ARMOR ? " · " + roman(t.tier) : ""), t.cursed ? BLOOD_DK : alpha(INK, .75f), AL_CENTER);
        float foot = showCost ? 44.f : 16.f;
        y += 12; d.line({q.x + 34, y}, {q.x + q.width - 34, y}, 1.3f, alpha(INK, .6f)); y += 23; float statH = kind == IK_WEAPON ? 108.f : kind == IK_ARMOR ? 92.f : 0; float room = q.y + q.height - foot - statH - y;
        d.para(F_ITALIC, 18, {q.x + 20, y}, q.width - 40, t.desc, INK, AL_LEFT, std::max(1, (int)(room / 22) ));
        if (statH) itemStats(d, {q.x + 20, q.y + q.height - foot - statH, q.width - 40, statH - 4}, kind, id, me);
        if (showCost) { std::string s2 = cost ? std::to_string(cost) : "gratis"; float w = d.textW(F_BLACK, 27, s2); d.motif(MO_COIN, {cx - w / 2 - 6, q.y + q.height - 26}, 30); d.text(F_BLACK, 27, {cx - w / 2 + 14, q.y + q.height - 16}, s2, afford ? INK : BLOOD); }
    }
    if (taken) {        // sold: a clean cut across the card
        Dc g2 = p.dc; Pts s2; for (int k = 0; k <= 12; k++) s2.push_back({q.x - 8 + (q.width + 16) * k / 12, q.y + q.height * (.34f + .3f * k / 12)}); g2.curve(s2, 12, BLOOD, 0, 2);
        float w = g2.textW(F_BLACK, 34, "Solgt") + 34; g2.rect({cx - w / 2, q.y + q.height * .5f - 24, w, 46}, PAPER_LT); g2.frame({cx - w / 2, q.y + q.height * .5f - 24, w, 46}, 0, 20); g2.text(F_BLACK, 34, {cx, q.y + q.height * .5f + 11}, "Solgt", INK, AL_CENTER);
    }
}
void Ui::Impl::loadout(Pane& p, Rectangle r, int slot, bool sell) {
    const Dc& d = p.dc; const PlayerSlot& me = c->st->run.players[slot]; const Actor* a = c->st->actor(me.actor); bool tall = r.height > r.width;
    d.sheet(r, 20 + slot); FigPart f[PART_COUNT]; if (a) figureFrom(*c->st, a, f); else figureArmor(me.armor, f);
    float x = r.x + 22, w = r.width - 44, fh, y;
    if (tall) {
        fh = std::min(r.height - 420, 300.f); d.text(F_BLACK, 30, {x, r.y + 44}, slotName(me)); d.motif(MO_COIN, {r.x + r.width - 36, r.y + 34}, 32); d.text(F_BLACK, 29, {r.x + r.width - 58, r.y + 44}, std::to_string(me.gold), INK, AL_RIGHT);
        d.figure(f, {r.x + r.width * .42f, r.y + 62 + fh}, fh); d.bar({r.x + r.width - 46, r.y + 76, 0, 0}, 0, BLOOD);
        // blood beside the figure
        Rectangle ph{r.x + r.width - 78, r.y + 62 + fh - 110, 54, 102}; Texture2D t0 = g.art(key("phial", 0), (int)(ph.width * d.S), (int)(ph.height * d.S), [](Canvas& c2) { drawPhial(c2, 0); }), t1 = g.art(key("phial", 1), (int)(ph.width * d.S), (int)(ph.height * d.S), [](Canvas& c2) { drawPhial(c2, 1); }), t2 = g.art(key("phial", 2), (int)(ph.width * d.S), (int)(ph.height * d.S), [](Canvas& c2) { drawPhial(c2, 2); });
        d.tex(t0, ph); float top = Lerp(phialBottom(), phialTop() - .06f, a ? a->blood : 1), k = std::min(1.f, top); Rectangle q = d.px(ph); DrawTexturePro(t1, {0, t1.height * k, (float)t1.width, t1.height * (1 - k)}, {q.x, q.y + q.height * k, q.width, q.height * (1 - k)}, {0, 0}, 0, d.al(WHITE)); d.tex(t2, ph);
        y = r.y + 62 + fh + 34;
    } else { fh = r.height - 28; d.figure(f, {r.x + 22 + fh * .36f, r.y + r.height - 12}, fh); x += fh * .74f + 10; w -= fh * .74f + 10; y = r.y + 30; }
    // weapon slots
    float s = std::min((w - 16) / 3, tall ? 92.f : 78.f);
    d.fit(F_ITALIC, 18, {x, y}, tall ? w : 3 * s + 16, sell ? "Velg for å bytte, " + std::string(p.pad ? "Y" : "F") + " for å selge" : "Velg for å bytte våpen", alpha(INK, .8f));
    y += 12; int hotW = -1;
    for (int k = 0; k < 3; k++) {
        Rectangle q{x + k * (s + 8), y, s, s}; char id[16]; snprintf(id, sizeof id, "eq%d", k); uint16_t wd = me.weapons[k]; Hit h = hit(p, key(id), q, wd != 0); bool on = k == me.activeSlot && wd;
        d.rect(q, on ? PAPER_LT : alpha(PAPER_LT, .55f)); d.frame(q, on ? 1 : 0, on ? 30.f : 22.f); if (h.h > .02f) { Dc g2 = d; g2.a *= h.h; g2.frame({q.x - 3, q.y - 3, q.width + 6, q.height + 6}, 0, 20, BLOOD); }
        if (wd) d.weapon(wd, {q.x + s / 2, q.y + s / 2}, s * .82f, .79f); if (h.hot && wd) hotW = k;
        if (h.press) meta(slot, MC_EQUIP, k); if (h.hot && wd && sell && p.nav.y) { meta(slot, MC_EQUIP, k, 1); sound(3); }
    }
    y += s + (tall ? 24 : 20); int sh = hotW >= 0 ? hotW : me.activeSlot; if (me.weapons[sh]) { std::string n = weaponDef(me.weapons[sh]).name; if (sell && hotW >= 0) n += "  (selges for " + std::to_string(weaponDef(me.weapons[sh]).cost / 3) + ")"; d.fit(F_BLACK, 23, {x, y}, w, n); }
    y += 24; bool shoots = false, bow = false; for (uint16_t q : me.weapons) if (q && rangedWeapon(q)) { shoots = true; bow |= weaponDef(q).cls != WC_THROWN; } if (shoots) { float ax = tall ? x : x + 3 * (s + 8) - 96, ay = tall ? y : y - 30; d.motif(MO_ARROWS, {ax + 13, ay - 1}, 26); d.text(F_BOLD, 19, {ax + 34, ay + 6}, std::to_string(me.arrows) + (bow ? " piler" : " kast")); y += 26; }
    if (!tall) {
        float rx = r.x + 22 + fh * .74f + 10 + 3 * (s + 8) + 14, rw = r.x + r.width - 22 - rx; if (rw < 120) return;
        if (!me.relics.empty()) relicRow(d, {rx, r.y + 44}, rw, me.relics, 36, false, &p); else d.para(F_ITALIC, 18, {rx, r.y + 44}, rw, "Ingen relikvier ennå", alpha(INK, .7f)); return;
    }
    // worn armour by name, without repeats
    std::vector<uint16_t> seen; for (uint16_t q : me.armor) if (q && std::find(seen.begin(), seen.end(), q) == seen.end()) seen.push_back(q);
    std::string ar; for (uint16_t q : seen) ar += (ar.empty() ? "" : ", ") + std::string(ar.empty() ? armorDef(q).name : armorDef(q).name); if (ar.empty()) ar = "Ingen rustning. Modig.";
    y = d.para(F_TEXT, 18, {x, y + 4}, w, ar, INK, AL_LEFT, 3) + 14;
    if (!me.relics.empty() && y < r.y + r.height - 30) relicRow(d, {x, y + 8}, w, me.relics, 38, false, &p);
}
void Ui::Impl::rewardOrShop(Pane& p, int view) {
    const RunState& r = c->st->run; int slot = p.player; const PlayerSlot& me = r.players[slot]; bool shop = r.phase == RP_INTERMISSION; bool wide = p.dc.W >= 1300;
    beginPane(p, key(shop ? "shop" : "reward")); const Dc& d = p.dc; d.rect({0, 0, d.W, d.H}, alpha(INK, .42f * easeOut(p.open * 3)));
    float e = easeOut(p.open * 2.2f); auto& h = hud[view];
    float x0 = wide ? std::max(40.f, d.W / 2 - 760) : 24, x1 = d.W - x0, top = 92 + (1 - e) * 60; p.dc.a = saturate(p.open * 4);
    std::string head = shop ? "Kremmerens bod" : "Velg ditt bytte"; if (!shop && me.offers.empty()) head = "Byttet er tatt";
    float bandW = std::min(d.W - 200, wide ? 560.f : 440.f); d.ribbon({d.W / 2, 44}, bandW * e, wide ? 72.f : 62.f, e > .7f ? head : "");
    int left = (int)ceilf(r.phaseTime); std::string tl = (shop ? "Luka lukkes om " : "Sanden rakes om ") + std::to_string(left) + " s";
    if (wide) { d.sheet({x1 - 236, 18, 236, 48}, 31); d.motif(MO_HOURGLASS, {x1 - 214, 42}, 28, WHITE, left <= 10 ? sinf(g.time * 8) * .25f : 0); d.text(F_TEXT, 19, {x1 - 194, 48}, tl, left <= 10 ? BLOOD : INK); }
    float lx = x0, lw = wide ? 340.f : 0; Rectangle area{x0, top, x1 - x0, d.H - top - 104};
    if (wide) { loadout(p, {lx, top, lw, d.H - top - 104}, slot, shop); area.x += lw + 26; area.width -= lw + 26; }
    // ---- goods
    std::vector<int> goods, serv; for (int k = 0; k < (int)me.offers.size(); k++) (me.offers[k].kind >= IK_HEAL && shop ? serv : goods).push_back(k);
    int focusOffer = -1; float cardH; auto card = [&](int k, Rectangle q, bool compact) {
        const Offer& o = me.offers[k]; char id[16]; snprintf(id, sizeof id, "of%d", k); bool aff = !shop || me.gold >= o.cost; Hit z = hit(p, key(id), q, !o.taken && aff); if (z.hot) focusOffer = k;
        float in = easeOut((p.open - .1f - k * .06f) * 3.2f); Dc keep = p.dc; p.dc.a *= in; Rectangle c2 = q; c2.y += (1 - in) * 70; itemCard(p, c2, o.kind, o.item, o.cost, aff, o.taken, shop, z.h, me, compact); p.dc = keep;
        if (z.press) { meta(slot, MC_TAKE_OFFER, k); sound(3); }
    };
    if (wide) {
        float servH = serv.empty() ? 0 : 122.f; int n = std::max(1, (int)goods.size()); float gap = 18, cw = std::min(270.f, (area.width - gap * (n - 1)) / n); int rows = 1; if (cw < 172) { rows = 2; int per = (n + 1) / 2; cw = std::min(270.f, (area.width - gap * (per - 1)) / per); }
        int per = (n + rows - 1) / rows; cardH = std::min(rows == 1 ? 470.f : 258.f, (area.height - servH - (serv.empty() ? 0 : 20) - gap * (rows - 1)) / rows); float oy = area.y + (serv.empty() ? std::max(0.f, (area.height - cardH * rows) * .4f) : 4);
        for (int k = 0; k < (int)goods.size(); k++) { int row = k / per, nn = std::min(per, n - row * per); float ox = area.x + (area.width - nn * cw - (nn - 1) * gap) / 2; card(goods[k], {ox + (k % per) * (cw + gap), oy + row * (cardH + gap), cw, cardH}, rows > 1); }
        if (!serv.empty()) { int m = (int)serv.size(); float sw = std::min(330.f, (area.width - gap * (m - 1)) / m), ox = area.x + (area.width - m * sw - (m - 1) * gap) / 2; for (int k = 0; k < m; k++) card(serv[k], {ox + k * (sw + gap), oy + rows * (cardH + gap) + 6, sw, servH}, false); }
    } else {
        // half-width pane: compact cards on top, the focused one explained below
        int n = (int)goods.size(), per = n <= 4 && !shop ? 2 : 3; float gap = 14, cw = (area.width - gap * (per - 1)) / per; int rows = std::max(1, (n + per - 1) / per); cardH = shop ? 130.f : 150.f;
        for (int k = 0; k < n; k++) { int row = k / per, nn = std::min(per, n - row * per); float ox = area.x + (area.width - nn * cw - (nn - 1) * gap) / 2; card(goods[k], {ox + (k % per) * (cw + gap), area.y + row * (cardH + gap), cw, cardH}, true); }
        float y = area.y + rows * (cardH + gap); if (!serv.empty()) { int m = (int)serv.size(); float sw = (area.width - gap * (m - 1)) / m; for (int k = 0; k < m; k++) card(serv[k], {area.x + k * (sw + gap), y, sw, 72}, true); y += 72 + gap; }
        float lh = 158, ih = area.y + area.height - lh - 14 - y; Rectangle inf{area.x, y, area.width, ih};
        if (focusOffer >= 0) h.offerFocus = focusOffer; int fo = std::min(h.offerFocus, (int)me.offers.size() - 1);
        if (ih > 90) { d.sheet(inf, 33); if (fo >= 0) { const Offer& o = me.offers[fo]; ItemText t = itemText(o.kind, o.item); d.text(F_BLACK, 28, {inf.x + 24, inf.y + 40}, t.name); bool stats = o.kind <= IK_ARMOR; float tw = stats ? inf.width * .5f - 30 : inf.width - 48; d.para(F_ITALIC, 19, {inf.x + 24, inf.y + 68}, tw, t.desc.empty() ? "Dekker det som er tegnet inn." : t.desc, INK, AL_LEFT, std::max(1, (int)((ih - 70) / 24))); if (stats) itemStats(d, {inf.x + inf.width * .5f + 14, inf.y + 24, inf.width * .5f - 38, std::min(116.f, ih - 40)}, o.kind, o.item, me); }
            else d.text(F_ITALIC, 22, {inf.x + inf.width / 2, inf.y + ih / 2 + 7}, "Vent på de andre", INK, AL_CENTER); }
        loadout(p, {area.x, area.y + area.height - lh, area.width, lh}, slot, shop);
        d.motif(MO_COIN, {d.W - 44, 40}, 34); d.text(F_BLACK, 28, {d.W - 66, 50}, std::to_string(me.gold), INK, AL_RIGHT, 2.5f);
    }
    // ---- footer
    float fy = d.H - 78, bw = wide ? 250.f : 196.f; if (p.nav.x && shop) { if (me.gold >= me.rerollCost) { meta(slot, MC_REROLL); sound(3); } else sound(2); }
    if (shop) {
        if (button(p, "reroll", {area.x, fy, bw + 50, 54}, "Nye varer: " + (me.rerollCost ? std::to_string(me.rerollCost) : std::string("gratis")), me.gold >= me.rerollCost, false, p.pad ? "X" : "R")) { meta(slot, MC_REROLL); sound(3); }
    } else if (!me.offers.empty()) { if (button(p, "skip", {area.x, fy, bw, 54}, "Ikke noe til meg")) meta(slot, MC_SKIP); }
    if (shop || me.offers.empty()) if (button(p, "ready", {x1 - bw, fy, bw, 54}, me.ready ? "Vent litt" : shop ? "Til sanden" : "Videre", true, !me.ready)) meta(slot, MC_READY, me.ready ? 2 : 1);
    float ra = area.x + bw + 70, rb = x1 - bw - 20; int np = 0; for (auto& q : r.players) np += q.connected; if (np > 1 && rb - ra > 150) { if (wide) { d.sheet({(ra + rb) / 2 - std::min(rb - ra, 230.f * np) / 2 - 10, fy + 1, std::min(rb - ra, 230.f * np) + 20, 52}, 34); readyRow(d, {(ra + rb) / 2, fy + 27}, std::min(rb - ra, 230.f * np)); } else { d.sheet({ra, fy + 1, rb - ra, 52}, 34); readyRow(d, {(ra + rb) / 2, fy + 27}, rb - ra); } }
    p.dc.a = 1; endPane(p);
}
void Ui::Impl::lobby(Pane& p, int view) {
    const RunState& r = c->st->run; int slot = p.player; const PlayerSlot& me = r.players[slot]; auto& h = hud[view]; const auto& cl = classDefs(); int nc = (int)cl.size(); h.cls = std::clamp((int)me.startClass, 0, nc - 1);
    bool wide = p.dc.W >= 1150; beginPane(p, key("lobby")); const Dc& d = p.dc;
    if (h.practise) {
        d.sheet({d.W / 2 - 260, 16, 520, 62}, 40); d.text(F_TEXT, 22, {d.W / 2 + 26, 54}, "Øv deg på dukkene. Tilbake til forrommet", INK, AL_CENTER); if (p.pad && !p.mouse) d.padBtn({d.W / 2 - 220, 46}, 30, 'Y'); else d.keycap({d.W / 2 - 218, 46}, 28, "Tab");
        if ((size_t)view < c->views.size()) drawDial(d, view, c->views[view]);
        const bool pad = p.pad && !p.mouse;
        const char* tips[3] = {pad ? "RT hogger der du sikter" : "Klikk hogger der du sikter", pad ? "Høyre stikke fører klingen" : "Dra musa mens du klikker for å velge retning", pad ? "Tykk ring: du når fram" : "Hold inne og dra for å føre klingen selv"};
        if (s->style) tips[0] = pad ? "Høyre stikke er klingen" : "Musa er klingen, sving den", tips[1] = pad ? "RT gir kraft i hugget" : "Hold venstre knapp for mer kraft", tips[2] = "Tykk ring: du når fram";
        const float tw = 430, ty = d.H - 132; d.sheet({d.W / 2 - tw / 2, ty, tw, 112}, 41); for (int k = 0; k < 3; k++) d.fit(F_TEXT, 20, {d.W / 2, ty + 36 + k * 28}, tw - 40, tips[k], INK, AL_CENTER);
        if (p.nav.y || p.nav.back || (p.mouse && IsKeyPressed(KEY_TAB))) h.practise = false; endPane(p); return;
    }
    d.rect({0, 0, d.W, d.H}, alpha(INK, .38f * easeOut(p.open * 3))); float e = easeOut(p.open * 2.2f); p.dc.a = saturate(p.open * 4);
    d.ribbon({d.W / 2, 44}, (wide ? 460.f : 380.f) * e, wide ? 72.f : 62.f, e > .7f ? "Forrommet" : "");
    const ClassDef& k = cl[h.cls]; float x0 = wide ? std::max(36.f, d.W / 2 - 750) : 24, x1 = d.W - x0, top = 96 + (1 - e) * 50, bot = d.H - 176;
    auto setClass = [&](int q) { if (classUnlocked(q)) { meta(slot, MC_SET_CLASS, q); sound(1); } else sound(2); };
    // starting weapons that are allowed, grouped as in the table
    std::vector<uint16_t> ws; for (auto& w : weaponDefs()) if (w.id && (weaponUnlocked(w.id) || w.id == k.weapon)) ws.push_back(w.id);
    Rectangle mid; float gx, gy, gw, gh;
    if (wide) {
        Rectangle L{x0, top, 300, bot - top}; d.sheet(L, 41); d.text(F_BLACK, 30, {L.x + 26, L.y + 46}, "Hvem er du?"); float step = std::min(46.f, (L.height - 80) / nc);
        for (int q = 0; q < nc; q++) {
            char id[16]; snprintf(id, sizeof id, "cl%d", q); Rectangle b{L.x + 14, L.y + 62 + q * step, L.width - 28, step - 3}; bool open = classUnlocked(q), on = q == h.cls; Hit z = hit(p, key(id), b, open); if (z.press) setClass(q);
            if (on) { d.rect(b, INK); } else if (z.h > .01f) d.rect(b, alpha(INK, .13f * z.h));
            d.fit(F_BLACK, step * .6f, {b.x + 14 + z.h * 5, b.y + b.height * .5f + step * .2f}, b.width - 50, cl[q].name, on ? PAPER_LT : open ? INK : alpha(INK, .45f));
            if (!open) { d.motif(MO_KEY, {b.x + b.width - 18, b.y + b.height / 2}, step * .66f, alpha(WHITE, .75f)); if (z.h > .3f) { const char* hint = classUnlockHint(q); float w = d.textW(F_ITALIC, 18, hint) + 40; d.sheet({b.x + b.width - 4, b.y - 4, w, b.height + 8}, 44); d.text(F_ITALIC, 18, {b.x + b.width + 16, b.y + b.height / 2 + 6}, hint); } }
        }
        mid = {L.x + L.width + 24, top, 470, bot - top}; gx = mid.x + mid.width + 24; gy = top; gw = x1 - gx; gh = bot - top;
    } else {
        mid = {x0, top, x1 - x0, 340}; gx = x0; gy = top + 354; gw = x1 - x0; gh = bot - gy;
    }
    // ---- the chosen fighter
    d.sheet(mid, 42); FigPart f[PART_COUNT]; uint16_t ar[PART_COUNT]{}; for (uint16_t q : k.armors) for (int pt = 0; pt < PART_COUNT; pt++) if (armorDef(q).parts >> pt & 1) ar[pt] = q; figureArmor(ar, f);
    float fh = wide ? std::min(330.f, mid.height - 250) : 268, fx = wide ? mid.x + mid.width * .36f : mid.x + 128, fy = wide ? mid.y + 118 + fh : mid.y + mid.height - 26; d.figure(f, {fx, fy}, fh);
    float tx = wide ? mid.x + 30 : mid.x + 256, tw = wide ? mid.width - 60 : mid.width - 280;
    d.fit(F_BLACK, wide ? 46.f : 38.f, {tx, mid.y + (wide ? 62 : 58)}, tw, k.name); d.para(F_ITALIC, 20, {tx, mid.y + (wide ? 90 : 88)}, tw, k.desc, INK, AL_LEFT, 3);
    float ix = wide ? mid.x + mid.width * .66f : tx, iy = wide ? mid.y + 168 : mid.y + 150; uint16_t wsel = me.startWeapon ? me.startWeapon : k.weapon; int ni = 0;
    auto thing = [&](uint8_t kind, uint16_t id) { if (!id) return; float s = wide ? 66.f : 64.f; Rectangle q{ix + (ni % 2) * (s + 8), iy + (ni / 2) * (s + 8), s, s}; if (!wide) q = {ix + (ni % 5) * (s + 8), iy + (ni / 5) * (s + 8), s, s}; ni++; d.rect(q, alpha(PAPER_LT, .8f)); d.frame(q, 0, 20); d.item(kind, id, {q.x + s / 2, q.y + s / 2}, s * .82f); };
    thing(IK_WEAPON, wsel); thing(IK_WEAPON, k.offhand); for (uint16_t q : k.armors) thing(IK_ARMOR, q); if (k.arrows) d.text(F_TEXT, 19, {wide ? ix : ix, iy + (wide ? (ni + 1) / 2 : 1) * 74 + 18}, std::to_string(k.arrows) + " piler");
    if (!wide) {      // class carousel
        float y = mid.y + mid.height - 74; bool prev = button(p, "cprev", {tx, y, 100, 46}, "«"), next = button(p, "cnext", {tx + 112, y, 100, 46}, "»"); if (prev || next) { int q = h.cls; for (int n = 0; n < nc; n++) { q = (q + (next ? 1 : nc - 1)) % nc; if (classUnlocked(q)) break; } setClass(q); }
        d.text(F_ITALIC, 19, {tx + 230, y + 30}, std::to_string(h.cls + 1) + " av " + std::to_string(nc));
    } else { std::string a2; for (uint16_t q : k.armors) a2 += (a2.empty() ? "" : ", ") + std::string(armorDef(q).name); if (k.offhand) a2 = std::string(weaponDef(k.offhand).name) + (a2.empty() ? "" : ", " + a2); d.para(F_TEXT, 19, {tx, fy + 40}, tw, a2.empty() ? "Bare skinnet på kroppen" : a2, INK, AL_LEFT, 3); }
    // ---- weapon rack
    Rectangle G{gx, gy, gw, gh}; d.sheet(G, 43); d.text(F_BLACK, 30, {G.x + 26, G.y + 46}, "Våpenstativet"); float infoH = wide ? 190 : 124; int n = (int)ws.size(); float s = 74; int per = 1;
    for (; s > 36; s -= 2) { per = std::max(1, (int)((G.width - 44) / (s + 6))); if (((n + per - 1) / per) * (s + 6) <= G.height - 66 - infoH) break; }
    per = std::max(1, (int)((G.width - 44) / (s + 6))); uint16_t show = wsel; float ox = G.x + (G.width - per * (s + 6) + 6) / 2;
    for (int q = 0; q < n; q++) {
        char id[16]; snprintf(id, sizeof id, "ws%d", ws[q]); Rectangle b{ox + (q % per) * (s + 6), G.y + 62 + (q / per) * (s + 6), s, s}; Hit z = hit(p, key(id), b); bool on = ws[q] == wsel; if (z.hot) show = ws[q]; if (z.press) meta(slot, MC_SET_WEAPON, ws[q]);
        d.rect(b, on ? PAPER_LT : alpha(PAPER_LT, .45f)); d.frame(b, on ? 1 : 0, s * .34f); if (z.h > .02f) { Dc g2 = d; g2.a *= z.h; g2.frame({b.x - 3, b.y - 3, b.width + 6, b.height + 6}, 0, 18, BLOOD); } d.weapon(ws[q], {b.x + s / 2, b.y + s / 2}, s * .82f, .79f);
    }
    {   ItemText t = itemText(IK_WEAPON, show); float y = G.y + G.height - infoH; d.line({G.x + 24, y + 2}, {G.x + G.width - 24, y + 2}, 1.4f, alpha(INK, .6f)); float w2 = wide && G.width < 560 ? G.width - 48 : G.width * .5f - 30; bool stack = wide && G.width < 560;
        d.fit(F_BLACK, 27, {G.x + 24, y + 34}, w2, t.name); if (stack) { d.para(F_ITALIC, 18, {G.x + 24, y + 58}, w2, t.desc, INK, AL_LEFT, 1); itemStats(d, {G.x + 24, y + 70, w2, 108}, IK_WEAPON, show, me); } else { d.para(F_ITALIC, 18, {G.x + 24, y + 58}, w2, t.kind + ". " + t.desc, INK, AL_LEFT, wide ? 4 : 3); itemStats(d, {G.x + G.width * .5f + 10, y + 14, G.width * .5f - 34, infoH - 26}, IK_WEAPON, show, me); } }
    // ---- footer: who is here, address, ready
    Rectangle F{x0, d.H - 158, x1 - x0, 136}; d.sheet(F, 45); readyRow(d, {F.x + F.width / 2, F.y + 38}, F.width - 60);
    float by = F.y + 68, bw = wide ? 280.f : 210.f; if (button(p, "prac", {F.x + 20, by, bw, 52}, "Øv på dukkene", true, false, p.pad ? "Y" : "")) h.practise = true; if (p.nav.y && p.pad) h.practise = true;
    if (button(p, "ready", {F.x + F.width - bw - 20, by, bw, 52}, me.ready ? "Angre" : "Sett blodmerket", true, !me.ready)) { meta(slot, MC_READY, me.ready ? 2 : 1); sound(4); }
    if (!c->room.empty() && view == 0) {      // browser: the code to pass on, and a button that copies the link
        float ix2 = F.x + bw + 40, iw = F.width - 2 * bw - 80, cw = std::min(iw * .48f, 220.f); d.text(F_ITALIC, 18, {ix2 + iw / 2 - 12, by + 10}, "Romkode", INK, AL_RIGHT); d.fit(F_BOLD, 38, {ix2 + iw / 2 - 12, by + 46}, iw / 2 - 12, c->room, BLOOD_DK, AL_RIGHT);
        if (button(p, "cpy", {ix2 + iw / 2 + 12, by, cw, 52}, "Kopier lenke")) out->copyLink = true;
    } else if (!c->netInfo.empty() && view == 0) { float ix2 = F.x + bw + 40, iw = F.width - 2 * bw - 80; auto ls = wrap(F_TEXT, (float)d.fpx(18), c->netInfo, iw * d.S); float yy = by + 32 - (std::min<size_t>(ls.size(), 3) - 1) * 11; for (size_t q = 0; q < ls.size() && q < 3; q++) d.text(F_TEXT, 18, {ix2 + iw / 2, yy + q * 22}, ls[q], INK, AL_CENTER); }
    p.dc.a = 1; endPane(p);
}
void Ui::Impl::endScreen(Pane& p, int view) {
    const RunState& r = c->st->run; bool won = r.phase == RP_VICTORY; int slot = p.player; const PlayerSlot& me = r.players[slot]; beginPane(p, key(won ? "won" : "lost")); const Dc& d = p.dc; bool wide = d.W >= 1150; (void)view;
    float t = p.open - (won ? 1.2f : .6f); d.rect({0, 0, d.W, d.H}, alpha(INK, .55f * saturate(p.open))); if (t < 0) { p.cur.clear(); endPane(p); return; }
    float w = wide ? 800 : d.W - 40, hh = std::min(d.H - (wide ? 40 : 112), 860.f), e = easeBack(t * 1.8f), x = wide ? d.W / 2 - w / 2 - 130 : 20, y = (wide ? d.H : d.H - 78) / 2 - hh / 2 + (1 - e) * 160; p.dc.a = saturate(t * 4);
    d.sheet({x, y, w, hh}, 50); Rectangle in{x + 24, y + 24, w - 48, hh - 48}; d.frame(in, 4, 70); float cx = x + w / 2, yy = y + 84;
    d.text(F_ITALIC, 20, {cx, yy - 18}, won ? "En ny og nesten utrolig vise om" : "En ny og sandferdig vise om", INK, AL_CENTER);
    d.fit(F_BLACK, wide ? 58.f : 48.f, {cx, yy + 38}, w - 180, joinNames(r), INK, AL_CENTER); yy += 74;
    d.text(F_ITALIC, 21, {cx, yy}, won ? "som slo Kong Ragnvald i hjel for andre gang" : "som falt i " + roman(std::max(1, r.act)) + ". akt, bølge " + std::to_string(r.wave), INK, AL_CENTER);
    // the print: a skull between crossed arms, or the crown
    int np = 0; for (auto& q : r.players) np += q.connected;
    float ph = 158 + 22.f * (4 - std::max(1, np)), pw = ph * 2.75f; Rectangle pr{cx - pw / 2, yy + 22, pw, ph}; d.art(key("endprint", won), pr, [&](Canvas& k) {
        float W = (float)k.w, H = (float)k.h, u = H / 100; k.fill(Path().rect(0, 0, W, H), INK); k.fill(Path().rect(2.5f * u, 2.5f * u, W - 5 * u, .9f * u).rect(2.5f * u, H - 3.4f * u, W - 5 * u, .9f * u), PAPER); Path ry; for (int q = 0; q < 90; q++) { float a = q * 2 * PI / 90, j = hash1(q * 5); ry.line({{W / 2 + cosf(a) * H * .5f, H / 2 + sinf(a) * H * .5f}, {W / 2 + cosf(a) * W * .6f, H / 2 + sinf(a) * W * .6f}}, (1 + j) * u, .2f * u, 1.8f * u); }
        k.setClip(Path().rect(5 * u, 5 * u, W - 10 * u, H - 10 * u)); k.fill(ry, PAPER); k.clearClip();
        auto put = [&](Motif m, float x_, float y_, float s, float rot) { Canvas z(k.w, k.h); z.T = Aff::move(x_, y_) * Aff::rot(rot) * Aff::scl(s, s); drawMotif(z, m); z.halo(1.8f * u, INK); for (int b = 0; b < k.h; b++) for (int a = 0; a < k.w; a++) { uint8_t* q = &z.px[((size_t)b * k.w + a) * 4]; if (q[3]) k.blend(a, b, {q[0], q[1], q[2], 255}, q[3] / 255.f); } };
        if (won) { put(MO_CROWN, W / 2, H * .5f, H * .36f, 0); put(MO_DROP, W / 2 - H * .95f, H * .5f, H * .2f, 0); put(MO_DROP, W / 2 + H * .95f, H * .5f, H * .2f, 0); } else { put(MO_SKULL, W / 2, H * .5f, H * .38f, 0); put(MO_HOURGLASS, W / 2 - H * .95f, H * .5f, H * .32f, 0); put(MO_CANDLE, W / 2 + H * .95f, H * .5f, H * .34f, 0); } });
    yy += ph + 58; int ln = 0; for (auto& l : ballad(r, won)) { Dc q = d; q.a *= saturate((t - .5f - ln * .35f) * 2.5f); q.fit(F_TEXT, 24, {cx, yy}, w - 110, l, INK, AL_CENTER); yy += 31; ln++; }
    d.fleuron({cx, yy + 2}, 300); yy += 38;
    // tally
    float nx = x + 60, c1 = x + w * .52f, c2 = x + w * .68f, c3 = x + w - 60; d.text(F_ITALIC, 19, {nx, yy}, "Navn"); d.text(F_ITALIC, 19, {c1, yy}, "Drepte", INK, AL_RIGHT); d.text(F_ITALIC, 19, {c2, yy}, "Lemmer", INK, AL_RIGHT); d.text(F_ITALIC, 19, {c3, yy}, "Relikvier", INK, AL_RIGHT); d.line({nx, yy + 9}, {c3, yy + 9}, 1.6f, INK); yy += 34;
    float room = y + hh - 74 - yy; float rh = std::min(44.f, room / std::max(1, np));
    for (auto& q : r.players) if (q.connected) {
        d.fit(F_BLACK, 27, {nx, yy}, w * .38f, slotName(q)); d.text(F_BOLD, 24, {c1, yy}, std::to_string(q.kills), INK, AL_RIGHT); d.text(F_BOLD, 24, {c2, yy}, std::to_string(q.dismembers), INK, AL_RIGHT);
        if (q.relics.empty()) d.text(F_ITALIC, 19, {c3, yy}, "ingen", INK, AL_RIGHT); else { std::vector<uint16_t> u; for (uint16_t z : q.relics) if (std::find(u.begin(), u.end(), z) == u.end()) u.push_back(z); float s = std::min(34.f, rh - 4); int mx = (int)((c3 - c2 - 30) / (s + 3)); size_t from = u.size() > (size_t)mx ? u.size() - mx : 0; for (size_t z = from; z < u.size(); z++) d.relic(u[z], {c3 - s / 2 - (z - from) * (s + 3), yy - 8}, s); }
        yy += rh;
    }
    d.text(F_ITALIC, 17, {cx, y + hh - 46}, "Trykt i Gropa. Pris: to skilling og en finger.", alpha(INK, .8f), AL_CENTER);
    // ---- what now
    float bw = wide ? 270.f : (w - 40) / 2, bx = wide ? x + w + 34 : x + 10, byy = d.H / 2 - 60; Dc keep = p.dc; p.dc.a = saturate((t - 1) * 2);
    if (t > .6f) {
        if (wide) {
            if (won && button(p, "endless", {bx, byy - 74, bw, 58}, me.ready ? "Venter" : "Slåss videre", true, true)) meta(slot, MC_READY, me.ready ? 2 : 1);
            if (button(p, "again", {bx, byy, bw, 58}, won ? "Nytt løp" : "Prøv igjen", true, !won)) { if (won) meta(slot, MC_RESTART); else { meta(slot, MC_READY, 1); if (c->ping < 0) meta(slot, MC_RESTART); } sound(4); }
            if (button(p, "tomenu", {bx, byy + 74, bw, 58}, "Til hovedmenyen")) go(UiActions::TO_MENU);
        } else {
            if (button(p, "again", {bx, d.H - 74, bw, 54}, won ? "Slåss videre" : "Prøv igjen", true, true)) { meta(slot, MC_READY, 1); if (!won && c->ping < 0) meta(slot, MC_RESTART); sound(4); }
            if (button(p, "tomenu", {bx + bw + 20, d.H - 74, bw, 54}, "Til hovedmenyen")) go(UiActions::TO_MENU);
        }
    }
    p.dc = keep; p.dc.a = 1; endPane(p);
}
