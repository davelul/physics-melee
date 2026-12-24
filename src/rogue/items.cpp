#include "rogue/items.h"
// SKELETON content; the content agent fills these tables.
const std::vector<WeaponDef>& weaponDefs() {
    static const std::vector<WeaponDef> d = {
        {0, "Never", "", WC_FIST, .4f, .15f, .05f, false, M_BONE, {{Z_BLUNT, {0, 0, 0}, {0, .1f, 0}, {}, .05f, 0}}, 1, 0, 0},
        {1, "Langsverd", "Pålitelig stål.", WC_SWORD2H, 1.6f, 1.1f, .15f, true, M_STEEL,
            {{Z_EDGE, {0, .12f, 0}, {0, 1.05f, 0}, {}, 0, 1}, {Z_POINT, {0, .9f, 0}, {0, 1.1f, 0}, {}, 0, 1}}, 1, 1, 0},
        {2, "Kortsverd", "Raskt.", WC_SWORD1H, 1.0f, .8f, .12f, false, M_STEEL,
            {{Z_EDGE, {0, .1f, 0}, {0, .75f, 0}, {}, 0, 1}, {Z_POINT, {0, .6f, 0}, {0, .8f, 0}, {}, 0, 1}}, 1, 1, 0},
    };
    return d;
}
const std::vector<ArmorDef>& armorDefs() { static const std::vector<ArmorDef> d = {{0, "Ingen", 0, M_NONE, 0, 0, 0, 0, 0, 0, 0}}; return d; }
const std::vector<RelicDef>& relicDefs() { static const std::vector<RelicDef> d = {{0, "Ingen", "", 0, 0}}; return d; }
const std::vector<EnemyDef>& enemyDefs() { static const std::vector<EnemyDef> d = {{AK_PEASANT, "Bonde", 1.75f, 1, 1, 2.4f, .2f, .5f, {2}, {}, {}, 0, 5, 1, 1}}; return d; }
const std::vector<ClassDef>& classDefs() { static const std::vector<ClassDef> d = {{"Sverdmann", "", 1, 0, {}, 0}}; return d; }
template <class T> static const T& pick(const std::vector<T>& v, uint16_t id) { return id < v.size() ? v[id] : v[0]; }
const WeaponDef& weaponDef(uint16_t id) { return pick(weaponDefs(), id); }
const ArmorDef& armorDef(uint16_t id) { return pick(armorDefs(), id); }
const RelicDef& relicDef(uint16_t id) { return pick(relicDefs(), id); }
const EnemyDef& enemyDef(ActorKind k) { for (auto& e : enemyDefs()) if (e.kind == k) return e; return enemyDefs()[0]; }
