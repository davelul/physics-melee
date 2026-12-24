// Words and numbers behind the pictures: item texts, comparable stats, body state for the figure, the broadside ballad.
#include <cstring>
#include "anatomy/anatomy.h"
#include "ui/ui_impl.h"

namespace ui {
bool rangedWeapon(uint16_t id) { WeaponClass c = weaponDef(id).cls; return c == WC_BOW || c == WC_CROSSBOW || c == WC_THROWN; }
static WStats rawStats(const WeaponDef& d) {
    WStats s{}; float arm = d.mass * std::max(.1f, d.com);
    for (auto& z : d.zones) {
        float at = std::max(z.a.y, z.b.y);
        if (z.type == Z_EDGE) s.cut = std::max(s.cut, z.sharp * powf(d.mass * d.length, .3f));
        if (z.type == Z_POINT) s.stab = std::max(s.stab, z.sharp * (d.cls == WC_SPEAR ? 1.15f : 1.f));
        if (z.type == Z_BLUNT && d.cls != WC_SHIELD && d.cls != WC_BOW && d.cls != WC_CROSSBOW) s.crush = std::max(s.crush, powf(at > d.length * .3f ? d.mass * at * d.speed : .12f, .7f));
    }
    s.reach = d.length; s.speed = d.speed / (.55f + arm * .55f);
    if (rangedWeapon(d.id)) { s.range = powf(.5f * d.projMass * d.projSpeed * d.projSpeed, .6f); s.stab = 0; s.cut = 0; s.speed = 1 / std::max(.2f, d.drawTime); }
    return s;
}
WStats weaponStats(uint16_t id) {
    static const WStats m = [] { WStats m{.01f, .01f, .01f, .01f, .01f, .01f}; for (auto& d : weaponDefs()) { if (!d.id) continue; WStats s = rawStats(d);
        m.cut = std::max(m.cut, s.cut); m.stab = std::max(m.stab, s.stab); m.crush = std::max(m.crush, s.crush); m.reach = std::max(m.reach, s.reach); if (!rangedWeapon(d.id)) m.speed = std::max(m.speed, s.speed); m.range = std::max(m.range, s.range); } return m; }();
    WStats s = rawStats(weaponDef(id));
    s.cut /= m.cut; s.stab /= m.stab; s.crush /= m.crush; s.reach /= m.reach; s.range /= m.range;
    s.speed = rangedWeapon(id) ? saturate(s.speed / 3.4f) : s.speed / m.speed;
    return s;
}
AStats armorStats(uint16_t id) {
    auto raw = [](const ArmorDef& d) { int n = 0; for (int k = 0; k < PART_COUNT; k++) n += d.parts >> k & 1; return AStats{powf(std::max(d.hardness, 0.f), .8f), d.hp, d.weight * n, n}; };
    static const AStats m = [&] { AStats m{.01f, 1, .01f, 1}; for (auto& d : armorDefs()) { AStats a = raw(d); m.guard = std::max(m.guard, a.guard); m.tough = std::max(m.tough, a.tough); m.weight = std::max(m.weight, a.weight); } return m; }();
    AStats a = raw(armorDef(id)); a.guard /= m.guard; a.tough /= m.tough; a.weight /= m.weight; return a;
}
const char* className(WeaponClass c) {
    static const char* n[] = {"never", "dolk", "sverd", "tohåndssverd", "øks", "tohåndsøks", "klubbe", "tohåndshammer", "sliul", "spyd", "stangvåpen", "ljå", "bue", "armbrøst", "skjold", "kastevåpen"};
    return c < WC_COUNT ? n[c] : "";
}
const char* partName(PartId p) { return partInfo(p).name; }
std::string roman(int n) {
    static const std::pair<int, const char*> t[] = {{100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"}};
    std::string o; for (auto& [v, s] : t) while (n >= v) { o += s; n -= v; } return o;
}
ItemText itemText(uint8_t kind, uint16_t id) {
    static const char* rar[] = {"vanlig", "uvanlig", "sjelden", "forbannet"};
    switch (kind) {
        case IK_WEAPON: { auto& d = weaponDef(id); return {d.name, className(d.cls), d.desc, d.tier, false}; }
        case IK_ARMOR: {
            auto& d = armorDef(id); static const std::pair<Mat, const char*> mats[] = {{M_CLOTH, "tøy"}, {M_LEATHER, "lær"}, {M_MAIL, "ringbrynje"}, {M_IRON, "jern"}, {M_STEEL, "stål"}, {M_GOLD, "gull"}, {M_BONE, "bein"}, {M_HORN, "horn"}, {M_WOOD, "tre"}};
            std::string m = "rustning"; for (auto& [k, n] : mats) if (d.mat == k) m = std::string("rustning · ") + n;
            std::string s; if (d.set && d.set < armorSets().size()) { auto& q = armorSets()[d.set]; s = std::string(q.name) + " (" + std::to_string(q.need) + " deler): " + q.desc; }
            return {d.name, m, s, d.tier, false}; }
        case IK_RELIC: { auto& d = relicDef(id); int r = std::clamp(d.rarity, 0, 3); return {d.name, std::string("relikvie · ") + rar[r], d.desc, r == 3 ? 4 : r + 1, r == 3}; }
        case IK_HEAL: return {"Blodkalk", "tjeneste", "Fyller deg halvveis opp. Ikke spør med hvem.", 1, false};
        case IK_ARROWS: return {"Pilbunt", "tjeneste", std::to_string(ARROWS_PER_BUNDLE) + " piler, de fleste rette.", 1, false};
        case IK_GOLD: return {"Pengepung", "gull", std::to_string(GOLD_PER_OFFER) + " gull. Fortsatt varm.", 1, false};
        case IK_REPAIR: return {"Smeden", "tjeneste", "Banker ut bulkene i rustning og våpen.", 1, false};
        case IK_LIMB: return {"Feltskjæreren", "tjeneste", "Syr på det du mangler. Det passer nesten.", 1, false};
    }
    return {"?", "", "", 1, false};
}
static uint8_t armorLook(uint16_t id) {
    if (!id) return 0;
    switch (armorDef(id).mat) { case M_CLOTH: case M_LEATHER: case M_HORN: case M_WOOD: return 1; case M_MAIL: return 2; case M_GOLD: return 4; default: return 3; }
}
void figureArmor(const uint16_t armor[PART_COUNT], FigPart out[PART_COUNT]) { for (int p = 0; p < PART_COUNT; p++) { out[p] = {}; out[p].armor = armorLook(armor[p]); } }
void figureFrom(const GameState& st, const Actor* a, FigPart out[PART_COUNT]) {
    for (int p = 0; p < PART_COUNT; p++) {
        FigPart& f = out[p]; f = {};
        const Piece* pc = a ? st.piece(a->piece[p]) : nullptr;
        if (!pc) { f.lost = true; continue; }
        f.disabled = a->partDisabled((PartId)p);
        f.armor = pc->armorHp > 0 ? armorLook(pc->armor) : 0;
        f.armorHp = (uint8_t)std::clamp((int)ceilf(pc->armorHp * 4), 0, 4);
        float k = 1.8f / a->body.height, kx = k / a->body.bulk;
        // the deepest few; positions snap to a coarse grid so that the picture is redrawn only when it matters
        std::vector<const Wound*> w; for (auto& x : pc->wounds) w.push_back(&x);
        std::sort(w.begin(), w.end(), [](auto* x, auto* y) { return x->depth > y->depth; });
        for (size_t i = 0; i < w.size() && i < 4; i++) {
            const Wound& x = *w[i]; auto q = [](float v) { return roundf(v * 80) / 80; };
            f.wounds.push_back({{q(-x.tip.x * kx), q(x.tip.y * k)}, roundf(atan2f(x.edge.y, -x.edge.x) * 4) / 4, q(std::clamp(x.halfLen, .02f, .09f)), (uint8_t)x.kind});
        }
    }
}
std::string joinNames(const RunState& r) {
    std::vector<std::string> n; for (auto& p : r.players) if (p.connected) n.push_back(p.name[0] ? std::string(p.name, strnlen(p.name, sizeof p.name)) : "Navnløs");
    std::string o; for (size_t k = 0; k < n.size(); k++) o += (k ? k + 1 == n.size() ? " og " : ", " : "") + n[k];
    return o.empty() ? "Ingen" : o;
}
std::vector<std::string> ballad(const RunState& r, bool victory) {
    int kills = 0, limbs = 0, n = 0; for (auto& p : r.players) if (p.connected) { kills += p.kills; limbs += p.dismembers; n++; }
    using V = std::vector<std::string>;
    static const std::vector<V> early = {
        {"Kom hit, gode folk, hør en vise så kort", "om {N} som gikk inn, og som straks ble båret bort.", "Med stålet i neven og hjelmen på skakke", "ble {H} bare flekker på Gropas bakke."},
        {"Det var seg {N} som sto opp en dag", "og mente at døden var lett å ta.", "Men døden sto klar med et smil og en ljå,", "og lettere seier har ingen fått få."},
        {"Så stille i sanden ligger {N} nå,", "der ravnene lander på lette tå.", "Det gikk ikke bra, og det gikk ikke pent,", "men ingen kan si at det endte for sent."}};
    static const std::vector<V> mid = {
        {"Med {K} i graven og sverdet på skrå", "sto {N} der ingen var ventet å stå.", "Men blodet er lite og viljen er stor,", "og nå ligger resten i Gropas jord."},
        {"Så syng for {N}, som hogg seg en vei", "der klokere folk hadde takket nei.", "I {W} bølger gikk alt etter plan,", "helt til det gikk som det går med en mann."},
        {"Da dagen var omme, lå {L} lemmer strødd,", "og {N} lå øverst og hadde forblødd.", "En kråke tok øyet, en rotte tok tå,", "og publikum klappet, før de måtte gå."}};
    static const std::vector<V> late = {
        {"Nå tier hver tunge og luen må av,", "for {N} går som konger den dag til sin grav.", "Så mange som {K} gikk foran på rad,", "og selv gamle Døden sto stille og glad."},
        {"I {W} bølger sto {N} på vakt,", "og ingen ved bordet har større makt.", "Men stålet blir sløvt, og det røde blir svart,", "og alt som har hode, mister det snart."}};
    static const std::vector<V> won = {
        {"Kong Ragnvald er død for den andre gang,", "så løft deres beger og syng denne sang.", "Det var {N} som vant, og tronen står fri –", "men den er litt våt, så la den bare bli."},
        {"Hør klokkene ringe og galgene le,", "for {N} står igjen der det ingen kan se", "at {K} har falt for den blanke egg,", "unntatt på gulvet, på tak og på vegg."}};
    auto& pool = victory ? won : r.wave <= 3 || kills < 6 ? early : r.wave <= 9 ? mid : late;
    V v = pool[(r.seed * 7 + r.wave) % pool.size()];
    for (auto& l : v) {
        auto rep = [&](const char* a, const std::string& b) { size_t k; while ((k = l.find(a)) != std::string::npos) l.replace(k, strlen(a), b); };
        rep("{N}", joinNames(r)); rep("{K}", std::to_string(kills)); rep("{L}", std::to_string(limbs)); rep("{W}", std::to_string(r.wave)); rep("{H}", n > 1 ? "heltene" : "helten");
    }
    return v;
}
}  // namespace ui
