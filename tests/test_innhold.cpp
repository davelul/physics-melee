// The content tables make physical and economic sense, and the profile file round-trips.
#include <cstdio>
#include <cstring>
#include <set>
#include "rogue/items.h"
#include "rogue/meta.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s: ", #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main() {
    std::set<std::string> names;
    int perClass[WC_COUNT]{}, perTier[6]{};
    for (size_t k = 0; k < weaponDefs().size(); k++) {
        const WeaponDef& d = weaponDefs()[k];
        CHECK(d.id == k, "%zu", k);
        CHECK(d.name && *d.name && d.desc && *d.desc, "%zu", k);
        CHECK(names.insert(d.name).second, "duplicate %s", d.name);
        CHECK(d.mass > .1f && d.mass < 12 && d.length > .1f && d.length < 2, "%s", d.name);
        CHECK(fabsf(d.com) < d.length, "%s", d.name);
        CHECK(!d.zones.empty(), "%s", d.name);
        CHECK(d.speed > .4f && d.speed < 1.8f, "%s", d.name);
        CHECK(d.cls < WC_COUNT && d.mat != M_NONE, "%s", d.name);
        perClass[d.cls]++;
        for (auto& z : d.zones) {
            float len = length(z.b - z.a);
            CHECK(std::max(length(z.a), length(z.b)) < d.length + .35f, "%s zone outside weapon", d.name);
            CHECK(z.out.x == 0 && z.out.y == 0 && z.out.z == 0 ? true : fabsf(length(z.out) - 1) < .02f, "%s out", d.name);
            if (z.type == Z_BLUNT) CHECK(z.radius > .01f && z.radius < .25f, "%s blunt", d.name);
            else CHECK(len > .03f && z.sharp > .3f && z.sharp <= 2.f, "%s sharp zone", d.name);
        }
        bool shoots = d.cls == WC_BOW || d.cls == WC_CROSSBOW || d.cls == WC_THROWN;
        CHECK(shoots == (d.projSpeed > 0 && d.projMass > 0 && d.drawTime > 0), "%s", d.name);
        if (d.cls == WC_FLAIL) CHECK(d.zones[0].type == Z_BLUNT && fabsf(d.zones[0].a.y - d.length) < .01f, "%s ball", d.name);
        if (!k) continue;
        CHECK(d.tier >= 1 && d.tier <= 5 && d.cost > 0 && d.cost < 300, "%s", d.name);
        perTier[d.tier]++;
        static const int LO[] = {0, 3, 25, 60, 110, 200}, HI[] = {0, 30, 60, 100, 160, 260};
        CHECK(d.cost >= LO[d.tier] && d.cost <= HI[d.tier], "%s tier %d cost %d", d.name, d.tier, d.cost);
    }
    for (int c = 0; c < WC_COUNT; c++) CHECK(perClass[c] > 0, "no weapons of class %d", c);
    for (int t = 1; t <= 5; t++) CHECK(perTier[t] >= 5, "tier %d", t);
    CHECK(weaponDef(1).cls == WC_SWORD2H && weaponDef(2).cls == WC_SWORD1H, "ids 1 and 2");
    CHECK(weaponDef(WID_ARM).look == WeaponLook::MA_ARM && weaponDef(WID_LEG).look == WeaponLook::HA_LEG, "limb ids");
    CHECK(weaponDef(9999).id == 0, "fallback");

    uint32_t covered = 0;
    for (size_t k = 0; k < armorDefs().size(); k++) {
        const ArmorDef& d = armorDefs()[k];
        CHECK(d.id == k && d.name && *d.name, "%zu", k);
        CHECK(d.set < armorSets().size(), "%s", d.name);
        if (!k) continue;
        covered |= d.parts;
        CHECK(d.parts && d.parts < 1u << PART_COUNT && d.thickness > .001f && d.thickness < .03f && d.hardness > 0 && d.hp > 0 && d.weight > 0, "%s", d.name);
        CHECK(d.tier >= 1 && d.tier <= 5 && d.cost > 0 && d.cost < 300, "%s", d.name);
    }
    CHECK(covered == (1u << PART_COUNT) - 1, "some part cannot be armoured");
    for (size_t s = 1; s < armorSets().size(); s++) {
        int n = 0;
        for (auto& d : armorDefs()) n += d.set == s;
        CHECK(n >= armorSets()[s].need && *armorSets()[s].desc, "set %zu", s);
    }

    CHECK(relicDefs().size() == RL_COUNT, "relic table and enum");
    int rar[4]{};
    for (size_t k = 0; k < relicDefs().size(); k++) {
        const RelicDef& d = relicDefs()[k];
        CHECK(d.id == k && *d.name && (k == 0 || (*d.desc && d.maxStacks > 0)) && d.rarity >= 0 && d.rarity <= 3, "%zu", k);
        rar[d.rarity]++;
    }
    for (int r : rar) CHECK(r >= 5, "rarity spread");

    std::set<int> kinds;
    for (auto& e : enemyDefs()) {
        kinds.insert(e.kind);
        CHECK(e.name && *e.name && !e.weapons.empty() && e.threat > 0 && e.gold > 0 && e.skill >= 0 && e.skill <= 1, "%s", e.name);
        for (auto w : e.weapons) CHECK(w && w < weaponDefs().size() && weaponDef(w).cls != WC_SHIELD, "%s", e.name);
        for (auto w : e.offhand) CHECK(w && w < weaponDefs().size() && !weaponDef(w).twoHanded, "%s", e.name);
        for (auto a : e.armors) CHECK(a && a < armorDefs().size(), "%s", e.name);
    }
    CHECK(kinds.size() == AK_COUNT - 1, "all enemy kinds");
    CHECK(classDefs().size() >= 8, "classes");
    std::set<int> starts;
    for (auto& c : classDefs()) {
        CHECK(*c.name && *c.desc && c.weapon && c.weapon < weaponDefs().size() && c.offhand < weaponDefs().size(), "%s", c.name);
        CHECK(starts.insert(c.weapon).second, "%s starts like another class", c.name);
        for (auto a : c.armors) CHECK(a && a < armorDefs().size(), "%s", c.name);
    }

    CHECK(classUnlocked(9), "everything open before a profile is loaded");
    const char* path = "test_profil.txt";
    remove(path);
    CHECK(!loadProfile(path) && !classUnlocked(9) && classUnlocked(0) && *classUnlockHint(9), "fresh profile");
    profile().bestWave = 12; profile().kills = 77;
    CHECK(saveProfile(path), "save");
    profile() = {};
    CHECK(loadProfile(path) && profile().bestWave == 12 && profile().kills == 77 && classUnlocked(9) && classUnlocked(4) && !classUnlocked(7), "load");
    CHECK(weaponUnlocked(1) && !weaponUnlocked(61) && !weaponUnlocked(50), "weapon unlocks");
    remove(path);
    printf("%zu weapons, %zu armours, %zu relics, %zu classes, %d failures\n", weaponDefs().size() - 1, armorDefs().size() - 1, relicDefs().size() - 1, classDefs().size(), fails);
    return fails != 0;
}
