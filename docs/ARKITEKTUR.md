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
  Heavy weapons lag because force/mass is limited.
* `SimWorld::splitPiece` cuts mesh, hull, armour, joints and wounds by a plane and flood-fills what is still attached.
* Everything random is seeded; arenas and body meshes are rebuilt identically on clients from ids and seeds.
* Coordinates: metres, Y up, yaw 0 faces +Z, right hand is -X at yaw 0. Weapon space: grip at origin, blade +Y, edges ±X.

## Player controls and aim

- `Settings::style` 0 ("Klikk og hogg") runs the mouse through `sim/hand.h`: a click becomes a cut through the crosshair in the direction the mouse moved, a held button lets the blade follow the mouse. Style 1 ("Fri klinge") moves the blade target directly.
- Both styles set `B_AIMED`. The sim then finds what the player aims at (`bladeMark` in `sim/mark.h`) and helps: `control.cpp` steps in (`leap`), turns the body, shortens the grip on long weapons (`choke`) and sends the blade along the drawn path; `pose.cpp` stoops for low targets; `combat.cpp` puts more of the body behind light weapons and thrusts. Fighters without the flag (AI) get none of this.
- Damage still comes only from where the blade touches. The help moves the body and the weapon, never the result.
- `tests/test_haand.cpp` plays single clicks with eleven weapons and fails if too few of them hit.

## Browser version

- Same sources built with Emscripten. One thread, WebGL 2, no split screen. The page is `src/web/index.html`; `cmake/webpage.cmake` puts it together in `build-web/web`.
- `src/net/net_web.cpp` replaces ENet with WebRTC data channels (`src/web/nett.js`, PeerJS in `third_party/peerjs`). The host's browser runs the simulation. The public PeerJS broker only introduces the players; room `ABCDE` is the peer id `roedsnitt1-ABCDE`. Change the prefix when the protocol changes.
- The broker silently closes the socket on messages that lack PeerJS' own fields, so use the library and not hand-written signalling.
- `src/web/side.js` holds mouse capture, storage, clipboard and the worker timer that keeps a host in a hidden tab ticking. Sound is a separate `lyd.wasm`, rendered in a worker and mixed in an AudioWorklet.
- The front page shows real progress: bytes for the download, then the steps of `App::load()` in `main.cpp`, which report through `web::progress()` and give the page time to draw between them. The game is ready but silent behind the page until the player presses Start (`rs_start`), because browsers only allow sound after a click.
- On localhost only: `?arg=--bot&arg=--host` passes command-line flags, `?megler=127.0.0.1:9000` uses a broker of your own.
- `.github/workflows/nettleser.yml` builds, tests in node and publishes to GitHub Pages from the default branch.

## Test hooks
`roedsnitt --solo --bot --seed 3 --size 960 540 --shot a.png 1.5 --shot b.png 7` renders reproducible screenshots.
`tests/test_*.cpp` are headless executables run by `ctest`.
