#pragma once
#include <cstdint>

// ---- body --------------------------------------------------------------------
// L parts sit at +X in the bind pose, R parts at -X (character faces +Z).
enum PartId : uint8_t {
    P_PELVIS, P_BELLY, P_CHEST, P_HEAD,
    P_UARM_L, P_LARM_L, P_HAND_L,
    P_UARM_R, P_LARM_R, P_HAND_R,
    P_THIGH_L, P_SHIN_L, P_FOOT_L,
    P_THIGH_R, P_SHIN_R, P_FOOT_R,
    PART_COUNT, P_NONE = 255
};

// What a point in space is made of. Shared by C++ and the cross-section shader (anatomy.glsl) - keep in sync.
enum Mat : uint8_t {
    M_NONE = 0,
    M_SKIN, M_FAT, M_MUSCLE, M_BONE, M_MARROW,
    M_BRAIN, M_EYE, M_LUNG, M_HEART, M_LIVER, M_STOMACH, M_GUT, M_KIDNEY, M_ARTERY, M_SPINE,
    M_CLOTH, M_LEATHER, M_MAIL, M_IRON, M_STEEL, M_GOLD, M_WOOD, M_STONE, M_DIRT, M_HORN, M_OBSIDIAN,
    MAT_COUNT
};
inline bool matIsMetal(Mat m) { return m == M_MAIL || m == M_IRON || m == M_STEEL || m == M_GOLD; }
inline bool matIsFlesh(Mat m) { return m >= M_SKIN && m <= M_SPINE; }

// ---- creatures ----------------------------------------------------------------
enum ActorKind : uint8_t {
    AK_PLAYER,
    AK_PEASANT, AK_RAIDER, AK_SWORDSMAN, AK_ARCHER, AK_KNIGHT, AK_BRUTE, AK_FANATIC, AK_SHIELDBEARER,
    AK_BOSS_BUTCHER, AK_BOSS_TWINBLADE, AK_BOSS_KING,
    AK_COUNT
};
enum Team : uint8_t { TEAM_PLAYERS = 0, TEAM_ENEMIES = 1 };

// ---- weapons ------------------------------------------------------------------
enum WeaponClass : uint8_t {
    WC_FIST, WC_DAGGER, WC_SWORD1H, WC_SWORD2H, WC_AXE1H, WC_AXE2H, WC_MACE1H, WC_HAMMER2H,
    WC_FLAIL, WC_SPEAR, WC_POLEARM, WC_SCYTHE, WC_BOW, WC_CROSSBOW, WC_SHIELD, WC_THROWN, WC_COUNT
};
enum ZoneType : uint8_t { Z_EDGE, Z_POINT, Z_BLUNT };

// ---- status effects (bit mask in Actor::status) ------------------------------
enum Status : uint32_t {
    ST_BLEED = 1, ST_BURN = 2, ST_POISON = 4, ST_STUN = 8, ST_FROZEN = 16, ST_ENRAGED = 32,
    ST_DOWN = 64,      // player bleeding out, can be revived
    ST_KNOCKED = 128,  // on the ground, ragdolling
    ST_BLIND = 256,
};
