#pragma once
// Recognisable things built from the toolkit: bones, statues, trees, gallows, crowds... Origin at the base unless noted.
#include "world/build.h"

namespace mk {
CpuMesh skull(float size, int detail, bool jaw = true);            // origin at the centre, face +Z, size = height
CpuMesh stoneHead(float size);                                     // carved bearded face with crown/halo ring, face +Z, centred
CpuMesh statue(int kind, float h, bool headless, uint32_t seed);   // 0 praying monk, 1 knight leaning on a sword, 2 hooded reaper
CpuMesh spectator(uint32_t seed);                                  // ~1.6 m, very low poly
CpuMesh crow(uint32_t seed);
CpuMesh deadTree(float h, uint32_t seed);
CpuMesh gravestone(int kind, uint32_t seed);
CpuMesh banner(float w, float h, int emblem, uint32_t seed);       // hangs down from the origin, face +Z, closed thin cloth
CpuMesh column(float r, float h, bool capital, float brokenTo, uint32_t seed);   // brokenTo > 0: snapped at that height
CpuMesh arch(float innerHalf, float springY, float thick, float depth, bool pointed, uint32_t seed, float keep = 1);  // columns + voussoirs, keep < 1: collapsed on +X side
CpuMesh carcass(float h, uint32_t seed);                           // hangs down from the origin by a hook
CpuMesh torch();                                                   // wall torch, wall behind at -Z
CpuMesh plank(float len, float w, float t, Rng& r);                // along X, centred
CpuMesh beam(V3 a, V3 b, float w, float h, uint8_t surf = SURF_WOOD);   // timber between two points
CpuMesh wheel(float r, int spokes);                                // in the XY plane, centred
CpuMesh ribcage(float h, uint32_t seed);                           // standing spine with ribs, base at the origin
CpuMesh flame(float h, uint32_t seed);                             // SURF_GLOW tongues
CpuMesh gridBars(float w, float h, int nx, int ny, float r);       // portcullis in XY, base centre at the origin
CpuMesh candle(float h);
}  // namespace mk
