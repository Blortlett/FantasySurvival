# Animals — bringing them back

Written 2026-10-13. Agreed with John before starting. Three parts, in build
order: the corpse fix, then the navmesh and spawner on `L_Island`, then a tuning
pass on the AI.

The state machine in `AAnimalAIController` is working well and is not being
redesigned. Part 3 starts as data tuning and only touches code where playtesting
says it has to.

---

## Where things stand

Taken from `L_Island` through the editor on 2026-10-13.

- **The island.** The landscape is 504 m square. The land above the ocean
  (z = 0) is about 330 × 340 m, mostly flat, with two hills of up to ~20 m to
  the west and east. It is a vertical-slice map for 3–4 player playtests. The
  production map will be much bigger (up to ~2 km square) and may be
  procedurally generated.
- **No animals in the island.** There is no `NavMeshBoundsVolume`, no
  `RecastNavMesh` and no `EnemySpawner` in the level, only the default
  `AbstractNavData`. Until now the animals have only lived in the dev levels.
- **The bear corpse is a one-bone mesh.** `BP_Bear` is the rigged
  `Bear_rig_idol` (`Panther*` bones, `Bear_rig_idol_PhysicsAsset`), but
  `BP_Corpse_Bear` uses `SKM_Bear`, whose skeleton `SK_Bear` has a single `Root`
  bone, with the debug clay material. However its physics asset is set up, it
  can only tip over as one block and roll. `PA_Deer` has ten bodies and is fine.
- **Every species has the default tuning.** `BP_Bear`, `BP_Deer` and `BP_Wolf`
  all have walk 150, run 700, sight 1800, reaction 0.75, attack range 200,
  windup 0.5, damage 35, cooldown 2. The bear and the deer behave differently
  only through `BehaviourType`. `BP_Wolf` has no corpse and is `PASSIVE`, so it
  is unfinished.

---

## Part 1 — corpses

### The problem

On death, `AAnimalCharacter::StartDeathPresentation` ragdolls the pawn's own
mesh on every machine. Ragdoll physics is not replicated, so the server and each
client end up with a different body. After `RagdollTime`, `SpawnCorpse` spawns
the corpse where the *server's* ragdolled mesh ended up, in its reference pose,
and the corpse starts its own physics again. Players see the body roll one way
and a corpse pop in somewhere else.

### The change

The pawn never ragdolls. The corpse takes over the moment the animal dies.

1. `HandleServerDeath` spawns the corpse straight away, at the pawn's mesh
   transform (the mesh's own position and facing, not the capsule's centre).
2. The corpse starts in the pose the animal died in. The pawn takes a
   `FPoseSnapshot` of its mesh, and the corpse applies it to its own mesh before
   physics takes over, so the body falls from the stride or the swing it was
   in. The snapshot rides to clients with the corpse's spawn, so every machine
   starts the fall from the same pose.
3. The pawn hides its mesh, turns off collision, and is destroyed shortly
   after. That gap only exists to let the corpse's first replication land on
   clients before the pawn disappears, so there is no frame with neither.
   `RagdollTime` becomes that gap, and its tooltip changes to say so.
4. A species with no `CorpseClass` (the wolf, for now) still ragdolls the pawn
   as it does today, so it does not simply vanish.

The corpse still settles under physics separately on each machine. It starts
from the same place and pose everywhere, so the drift is small. If harvesting
traces ever disagree with what the player sees, the corpse can freeze its
physics once it has settled. That is not part of this pass.

### Bear corpse mesh (editor)

Point `BP_Corpse_Bear`'s `CorpseMesh` at `Bear_rig_idol`, the mesh the live bear
uses, with the same material override as `BP_Bear`. The pose copy matches bodies
by bone name, so the corpse needs the same skeleton as the animal. Then check
`Bear_rig_idol_PhysicsAsset`: a body each on the pelvis, spine, ribcage, neck,
head and upper and lower legs, with joint limits, and no collision between
neighbouring bodies. Overlapping neighbours make a ragdoll explode or spin.

`SKM_Bear`, `SK_Bear` and `SKM_Bear_Physics` are unused once that is done.

---

## Part 2 — navmesh and spawning on the island

### Approach

**One baked navmesh over the whole island.** At this size it is a few MB of
server memory and no runtime cost. Splitting it into regions would save nothing.

| Decision | Why |
|---|---|
| One `NavMeshBoundsVolume` over the land, stopping at the waterline | No navmesh on the ocean floor. Height covers the beach to the hilltops plus headroom. |
| Baked in the editor, runtime generation **Dynamic Modifiers Only** | The terrain is built once. Nothing regenerates while the game runs. |
| Building pieces carve with a nav modifier, not their collision | Placing a piece only marks the area under it as no-walk, which is cheap. Animals path around bases instead of into walls. |
| Coarser cells than default (~25–30 cm cell, larger tiles) | Open terrain does not need fine detail. Rust found a lower resolution did not change animal behaviour and cut generation time to a quarter. |
| One agent, sized for the bear | The deer fits on a bear-sized mesh. One agent means one navmesh. |
| Server only | Animal decisions only run on the server. Client-side navigation stays off. Check whether the baked data still loads on clients, and strip it if it does. |

### Building pieces

Building pieces, deployables and doors stop affecting navigation through their
own collision (`CanEverAffectNavigation` off on their meshes). Each one carries a
`UNavModifierComponent` with the null area, sized to its bounds. In
modifiers-only mode the navigation system re-marks only the tiles under the
piece. A demolished piece removes its modifier the same way.

A door counts as no-walk whether it is open or closed. Animals do not go into
bases.

### Spawner

Animals spawn inland, never on the beach. Two `NavMeshBoundsVolume`s, in the
`Animals` outliner folder:

| Volume | Bounds (cm) | Job |
|---|---|---|
| `NavBounds_Island` | x −20000..20000, y −20000..22000, z −100..2300 | Navmesh over the whole island, beach included, so a chase can run onto the sand |
| `NavBounds_AnimalSpawn` | x −12000..10000, y −12000..14000, z −100..2300 | The spawner's only `SpawnVolumes` entry. Grass and snow, clear of the ~20 m beach ring. |

The Z floor of −100 keeps the navmesh off the sea bed. `AnimalSpawner` holds
two `BP_Deer` and one `BP_Bear`, with `MinPlayerDistance` 3000 and
`RespawnDelay` 120.

### Dormancy

The controller already slows its decisions when no player is near. That is
enough for 3–4 players. For the production map, an animal far from every player
should also stop perception and movement entirely, which is what Rust does.
That is noted here and deferred.

### Later: the production map

Recorded so it is not rediscovered:

- **A larger hand-made map** (up to ~2 km): the same approach still works. A
  baked whole-map navmesh with modifiers is tens of MB on the server. Add
  dormancy at that point.
- **A procedural map**: baking is no longer possible, because the map does not
  exist until the server generates it. Rust is in this position. It generates
  its navmesh at server startup, and its animals live and move inside navmesh
  patches. At that point: navmesh generated at startup, patches per habitat
  (the spawner's multiple-volume support already fits), and dormancy.

### Settings applied (2026-10-13)

In `DefaultEngine.ini`:
- `RecastNavMesh`: `RuntimeGeneration=DynamicModifiersOnly`, `TileSizeUU=2000`,
  default resolution `CellSize=25`.
- `NavigationSystemV1`: one supported agent, `Animal`, radius 100 and height
  200. The deer's capsule (r 100) is larger than the bear's (r 70).
- `RecastNavMesh` already defaults to `bNetLoadOnClient=false`, so clients
  never load the navmesh.

Check: Build → Build Paths, then **P** in the viewport. The green should cover
the island and stop at the water.

---

## Part 3 — AI feel

Data first. Code only where play shows it is needed.

### Tuning to try

| Value | Now | Direction |
|---|---|---|
| `TurnSpeed` (controller, turning to face) | 6 | Higher, especially for the bear facing its target before a swing |
| `RotationRate` yaw (movement, turning while running) | 180°/s | Higher for the deer, so a bolt changes direction convincingly |
| Bear `RunSpeed` | 700 | Close to the player's sprint, so outrunning a bear is possible but tight |
| Bear `AttackWindup` / `AttackRange` / `AttackAngleTolerance` | 0.5 / 200 / 45° | Tune so the swing is readable and dodging it is a skill |
| Deer `SightRadius` / `ReactionTime` / `PeripheralVisionAngle` | 1800 / 0.75 / 90° | A wider cone and a quicker reaction. A deer should be hard to approach. |
| Bear `ReactionTime` | 0.75 | Possibly longer, with the `ROAR` state as the warning before a charge |

`TurnSpeed` and `RotationRate` are currently one value for every species. If
they need to differ, they move onto `AAnimalCharacter` beside `WalkSpeed`, so
each species sets its own.

### Possible code, decided after playing

- A short lunge on the bear's swing, so the hit closes the last step rather than
  landing from a standstill.
- A roar before the first charge at a newly seen target, using the existing
  `ROAR` state.
- Getting stuck on rocks or fleeing into dead ends, if it shows up on the island
  navmesh.

---

## Build order

1. **Corpse handover** (C++). The pawn spawns the corpse on death with its pose,
   then hides and is removed. *Built 2026-10-13.*
2. **Bear corpse mesh** (editor). Can run in parallel with step 1.
3. **Navmesh settings and bounds** (editor and config). Build paths and check
   coverage. *Placed 2026-10-13; paths not yet built.*
4. **Building pieces carve the navmesh** (C++ for the modifier component on
   pieces, deployables and doors).
5. **Spawner in the island** (editor). Playtest. *Placed 2026-10-13.*
6. **Tuning pass** (data), then any of the code above that the playtest asks
   for.

## Testing — 2-client PIE listen server

- An animal killed mid-run leaves its corpse where it fell, in the pose it fell
  in, on both clients. Nothing rolls away and no corpse pops in later.
- The bear's corpse folds like a body rather than tipping over as a block.
- A corpse lands in the pose the animal died in, and a running kill keeps
  tumbling forward.
- A corpse is harvestable straight after the kill.
- A wolf, with no corpse class, still ragdolls and goes away.
- Viewing the navmesh (**P**) shows the whole island covered and none of the
  ocean.
- A foundation placed in the open shows a hole in the navmesh, and a deer
  patrolling past paths around it. Demolishing it closes the hole.
- Animals spawn out of sight of the players and wander. None stand still
  forever off the navmesh.

## Ground rules

- **Never use git worktrees.** Work directly in the main checkout.
- **Never commit.** Leave the tree dirty; John commits his own work.
- **Comments describe the algorithm, never defend the change.**
- Build after every change:
  `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" CoopSurvivalEditor Win64 Development -Project="C:\Users\John\source\repos\WinterCoopSurvival\CoopSurvival.uproject" -WaitMutex`
  Close the editor first, because Live Coding holds the module lock.

## Sources on Rust

- [Friday Devblog 16](https://rust.facepunch.com/news/friday-devblog-16): the
  old hand-made island's baked navmesh was 400 MB. Procedural maps forced a move
  to runtime generation.
- [Devblog 157](https://rust.facepunch.com/news/devblog-157): a lower resolution
  did not change behaviour, and generation got 4x faster.
- [Devblog 166](https://rust.facepunch.com/news/devblog-166?category=devblog):
  navmesh was poor around monuments, so animals were kept to open areas.
- [Devblog 170](https://rust.facepunch.com/news/devblog170): animals stay in
  their navmesh patch, and player proximity decides active or dormant.
