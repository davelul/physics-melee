#include "rogue/meta.h"
#include <cstdio>
#include <cstring>
#include "rogue/items.h"

namespace {
struct Field { const char* key; int Profile::*v; };
constexpr Field FIELDS[] = {
    {"runs", &Profile::runs}, {"victories", &Profile::victories}, {"bestWave", &Profile::bestWave}, {"bestAct", &Profile::bestAct},
    {"kills", &Profile::kills}, {"dismembers", &Profile::dismembers}, {"bossKills", &Profile::bossKills}, {"bestCombo", &Profile::bestCombo},
};
struct Rule { int Profile::*v; int need; const char* hint; };
// Indexed like classDefs(); need 0 = free.
constexpr Rule CLASS_RULES[] = {
    {&Profile::kills, 0, ""}, {&Profile::kills, 0, ""}, {&Profile::kills, 0, ""}, {&Profile::kills, 0, ""},
    {&Profile::kills, 50, "Fell 50 fiender"},
    {&Profile::kills, 0, ""},
    {&Profile::bestWave, 5, "Nå bølge 5"},
    {&Profile::dismembers, 60, "Hogg av 60 lemmer"},
    {&Profile::bossKills, 1, "Fell en sjef"},
    {&Profile::bestWave, 10, "Nå bølge 10"},
};
}  // namespace

Profile& profile() { static Profile p; return p; }

bool loadProfile(const std::string& path) {
    Profile p;
    p.loaded = true;
    FILE* f = fopen(path.c_str(), "r");
    bool ok = false;
    if (f) {
        char line[128], key[64]; int v;
        ok = fgets(line, sizeof line, f) && !strncmp(line, "roedsnitt-profil", 16);
        while (ok && fgets(line, sizeof line, f))
            if (sscanf(line, "%63s %d", key, &v) == 2)
                for (auto& fd : FIELDS) if (!strcmp(fd.key, key)) p.*fd.v = v < 0 ? 0 : v;
        fclose(f);
    }
    profile() = p;
    return ok;
}
bool saveProfile(const std::string& path) {
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "w");
    if (!f) return false;
    bool ok = fprintf(f, "roedsnitt-profil 1\n") > 0;
    for (auto& fd : FIELDS) ok = ok && fprintf(f, "%s %d\n", fd.key, profile().*fd.v) > 0;
    ok = fclose(f) == 0 && ok;
    if (!ok) { remove(tmp.c_str()); return false; }
    remove(path.c_str());                       // rename() does not replace files on Windows
    if (rename(tmp.c_str(), path.c_str()) != 0) return false;
    profile().dirty = false;
    return true;
}
bool classUnlocked(int c) {
    if (c < 0 || c >= (int)classDefs().size()) return false;
    const Profile& p = profile();
    return !p.loaded || c >= (int)(sizeof CLASS_RULES / sizeof *CLASS_RULES) || p.*CLASS_RULES[c].v >= CLASS_RULES[c].need;
}
const char* classUnlockHint(int c) { return c >= 0 && c < (int)(sizeof CLASS_RULES / sizeof *CLASS_RULES) ? CLASS_RULES[c].hint : ""; }
bool weaponUnlocked(uint16_t id) {
    if (!id || id >= weaponDefs().size() || id == WID_ARM || id == WID_LEG) return false;
    const WeaponDef& d = weaponDef(id);
    if (d.cls == WC_SHIELD) return false;
    const Profile& p = profile();
    int tier = !p.loaded || p.bestWave >= 5 ? 2 : 1;
    if (p.bestWave >= 15) tier = 3;
    return d.tier <= tier;
}
