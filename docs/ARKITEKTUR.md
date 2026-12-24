# RØDSNITT – architecture

"Tresnitt" is Norwegian for woodcut; *rødsnitt* is a red cut. A co-op physics melee arena roguelike.
The world is an ink woodcut on parchment. **Blood and innards are the only saturated colour.**

```
input -> Intent -> Host { Director, AI, SimWorld(Jolt) } -> GameState + Events -> Renderer / Gore / Audio / Ui
                                                   \-> NetServer ~~ENet~~ NetClient -> GameState + Events -> (same)
```

* `core/state.h` is the contract. Presentation reads `GameState` only; it never touches Jolt or `SimWorld`.
* `rs_sim` (core, anatomy, cut, sim, rogue, world, net) never calls raylib functions, only uses its math types.
* The sim ticks at 120 Hz. Presentation interpolates `prevX -> x`.
* Bodies: 16 parts (`PartId`), each a rigid `Piece` with a closed mesh in *part-local* space.
  All parts have identity rotation in the bind pose, so `local + partInfo(part).centre` is a point in the body's
  **bind space**, and one anatomy function (`tissueAt` / `anatomy.glsl`) describes the entire inside of the body.
  Any cut through any part therefore shows the right cross-section, per pixel, with no authored textures.
* Active ragdoll: `computePose()` gives target transforms; `drive()` steers body velocities toward them with a
  per-part `strength` that hits reduce and time restores. Dead or knocked down = no drive.
* Weapons are real rigid bodies steered toward `weaponTarget()` with limited force; the arms follow the weapon by IK.
  Moving the mouse moves the blade target. Heavy weapons lag because force/mass is limited.
* `SimWorld::splitPiece` cuts mesh, hull, armour, joints and wounds by a plane and flood-fills what is still attached.
* Everything random is seeded; arenas and body meshes are rebuilt identically on clients from ids and seeds.
* Coordinates: metres, Y up, yaw 0 faces +Z, right hand is -X at yaw 0. Weapon space: grip at origin, blade +Y, edges ±X.

## Test hooks
`roedsnitt --solo --bot --seed 3 --size 960 540 --shot a.png 1.5 --shot b.png 7` renders reproducible screenshots.
`tests/test_*.cpp` are headless executables run by `ctest`.
