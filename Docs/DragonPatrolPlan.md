# Dragon — sky patrol

Written 2026-11-07. Agreed with John before starting. First pass only: the
dragon flies a loose patrol over the map so its size and look can be judged in
game. No attacks, no hovering, no health.

Later passes, in rough order: fire-blast runs (a strafing pass at a target, like
a bombing run), hovering in place while attacking, then health, loot and spawn
rules for the production map. There are no landing animations, so the dragon
never touches the ground.

---

## Where things stand

Taken from `Content/Georgias_Work/Animals/dragon/` through the editor on
2026-11-07.

- **Five imports of one rig.** Each animation came in as its own skeletal
  mesh, skeleton and physics asset: `flying_idol_0-30`, `flying_attack_31-61`,
  `Flying_to_hover_62-92`, `Hover_Idol_92-123`, `hover_attack_123-183`. All five
  meshes share the same 119-bone hierarchy (`AllosaurPelvis` at the root,
  `Allosaur*` bones throughout), 17.7k vertices and two material slots
  (`blinn3`, `blinn4`).
- **All five animations are bound to `flying_idol_0-30_Skeleton`.** They
  were moved onto it with the editor's **Replace Skeleton** action, which
  keeps the keyed local bone transforms as they are. The source FBX files are
  not available for a clean re-import.
- **Compatible Skeletons does not work for these clips.** It was tried
  first. It corrects every bone's rotation by the difference between the two
  skeletons' rest poses (`FSkeletonRemapping`). Each import took its rest pose
  from its own clip, and the hover meshes' rest pose is far from the flying
  one, so the hover wings came out bent. The list is now empty.
- **Four spare imports remain.** The other meshes, skeletons and physics
  assets are referenced only by each other and can be deleted.
- **It is big.** At import scale the flying pose is about 61 m by 31 m by 16 m.
  Scale is set on `BP_Dragon` once it can be seen flying.
- **No animal code applies.** `AAnimalCharacter` and `AAnimalAIController`
  walk on navmesh with CharacterMovement. The dragon shares none of that.

---

## Design

### The class

`ADragon : APawn`. A sphere root (no collision this pass), a skeletal mesh, and
the patrol. No controller: `AutoPossessAI` is disabled. Tuning lives on the pawn
so each placed dragon can differ.

### The patrol

The dragon flies through a chain of waypoints around a centre: where it was
placed, or `PatrolCentre` if set.

- Each new waypoint is a random step of `MinLegLength`–`MaxLegLength` from the
  last, turned at most `MaxTurnAngle` off the current heading, at a random
  height between `MinAltitude` and `MaxAltitude` above the centre.
- A step that would leave `PatrolRadius` (measured flat) is replaced by one
  aimed at a random point in the inner half of the circle.
- The path between waypoints is a cubic Hermite curve. The velocity at each
  waypoint points from the waypoint before it to the one after, at
  `FlightSpeed`, so heading and speed are continuous through every waypoint.
  Each leg lasts its straight-line length divided by `FlightSpeed`.
- The pawn faces along the curve's velocity. It banks into turns with the roll
  a real flyer would need for that turn rate, `atan(speed × yawRate / g)`,
  clamped to `MaxBankAngle` and smoothed with `BankInterpSpeed`.

### Replication

The flight is deterministic given the waypoints and the server clock, so
movement is not replicated.

- The server replicates `FDragonFlightPath`: a window of six waypoints and
  the server time the leg from waypoint 1 to waypoint 2 began. It changes once
  per leg, every few seconds.
- Every machine evaluates the curve at `AGameStateBase::GetServerWorldTimeSeconds`
  each frame. A client can run two legs past the current one, so a late window
  update never stalls it.
- A late joiner receives the current window and starts in step.
- A large net cull distance (2 km, the actor's own `NetCullDistanceSquared`) keeps it visible
  from far off without making it always relevant.
- The dedicated server only needs the pawn's location for relevancy, so it
  ticks at 10 Hz. A listen server ticks every frame, as the host sees it.
- The mesh only ticks its pose when rendered, so the dedicated server does no
  animation work.

### Animation

`BP_Dragon` plays `flying_idol_0-30_Anim` on loop as a single-node animation.
An Anim Blueprint comes in the next pass, when hovering and attacks need
blending.

---

## Build steps

1. Fix the skeletons: Replace Skeleton on the four other `_Anim` assets,
   onto `flying_idol_0-30_Skeleton`. **Done** (first tried with Compatible
   Skeletons, which bent the hover clips; see above).
2. C++: `ADragon` with `FDragonFlightPath`, waypoint generation on the server,
   Hermite evaluation and banking on every machine. **Done.**
3. Build and fix every error. **Done.**
4. Editor: `BP_Dragon` in `Content/Georgias_Work/Animals/dragon/` with the
   `flying_idol_0-30` mesh, the flying loop, and the mesh rotated to face +X
   (the mesh's head points along +Y, so the mesh component has yaw −90).
   Place one in `L_Island`, at (0, 0, 80 m). **Done.**
5. Test with two PIE clients (dedicated server) and as listen server: smooth
   flight on host and clients, and it keeps to the circle. **Done.** Host,
   clients and the dedicated server agreed to within about 2 m (one frame of
   flight). The client is about 20 m off for its first moments, until its
   server clock syncs.
6. John tunes scale, speed and altitude. Heights are measured from the
   placed actor, so the one at 80 m flies 140–200 m above the ground.
