#pragma once
// Progress that survives between runs. One profile per process; the host's profile decides what the lobby allows.
#include <cstdint>
#include <string>

struct Profile {
    bool loaded = false;     // until loadProfile() has been called everything is unlocked
    bool dirty = false;      // set by the director when something worth saving happened
    int runs = 0, victories = 0, bestWave = 0, bestAct = 1;
    int kills = 0, dismembers = 0, bossKills = 0, bestCombo = 0;
};
Profile& profile();
bool loadProfile(const std::string& path);   // false if the file is missing or unreadable (a fresh profile is used then)
bool saveProfile(const std::string& path);   // writes a temporary file first; clears dirty

bool classUnlocked(int classIndex);
bool weaponUnlocked(uint16_t weaponDef);     // may it be chosen as start weapon in the lobby?
const char* classUnlockHint(int classIndex); // Norwegian, "" when it is free from the start
