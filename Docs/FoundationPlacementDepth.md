# Foundation placement depth — sinking a free-placed piece

Working document for giving free placement a vertical degree of freedom.
`BuildingSystemBuild.md` remains the build log; this is the reasoning behind one
change to it, and a sibling to `BuildingPlacementClearance.md`.

---

## The problem

A foundation cannot be placed deeper into the ground than the exact point the
player is looking at, and the foundation growing from 2 m to 4 m tall has made
that a real limit rather than a theoretical one.

It is not a limit being hit. It is that depth was never a variable.
`SolveRooted` is four lines of real work — camera trace, reject anything that is
not `ALandscape`, check the slope of `Hit.ImpactNormal`, then

```cpp
_Out.Transform = FTransform(FRotator(0, YawFromStep(RootYawStep), 0), Hit.ImpactPoint);
```

The piece's origin **is** the trace point. Aiming lower on the terrain slides the
foundation along the ground rather than pushing it into it, and there is no
input, field or clamp anywhere that says otherwise.

Two consequences that only show up once depth exists:

- `ServerValidateGround` re-probes from `Location + 100` to `Location - 100` and
  requires a landscape hit. A foundation sunk three metres has its origin buried,
  so that trace starts *inside* the landscape and misses. Every sunk placement
  would be silently refused server-side even with a perfect client solve.
- `ServerCanPlace` measures build distance to the origin the client sent.
  `ServerDistanceSlack` is 150 cm; sinking 400 cm eats it whole and legitimate
  placements start getting refused for being out of reach.

---

## The rule, as geometry

The rule asked for was:

> it should place as long as there is enough foundation to cover the bottom face

That single sentence is the whole solution, because it is simultaneously the
validity test, the clamp on the player's control, and the anti-exploit bound.

Sample the terrain under the piece's **own footprint** rather than at one point,
and take `GroundMinZ` and `GroundMaxZ` across the samples. With the origin at the
bottom face and the piece `PieceHeight` tall:

| Constraint | Expression | What it stops |
| --- | --- | --- |
| Bottom covered | `OriginZ <= GroundMinZ` | the lowest corner floating over a visible gap |
| Depth limit | `OriginZ >= GroundMinZ - MaxFreePlaceDepth` | the piece burying itself out of sight |
| Top clear | `OriginZ + PieceHeight >= GroundMaxZ + MinExposedHeight` | a short piece vanishing into a hill |

So the two bounds are

```
CoveringOriginZ = GroundMinZ + MaxFreePlaceLift
DeepestOriginZ  = max(GroundMinZ - MaxFreePlaceDepth,
                      GroundMaxZ + MinExposedHeight - PieceHeight)
```

and the piece sits wherever between them the player is aiming.

### The two bounds are not the same kind of thing

This is the distinction the first implementation missed, and missing it produced
both of the symptoms it was supposed to prevent.

- `DeepestOriginZ` is a **stop**. Aim further down and nothing moves; the piece
  reads as having bottomed out in the ground.
- `CoveringOriginZ` is a **validity bound**. Aim up and the ghost leaves the
  ground and follows the aim into the air, where it goes red and refuses to be
  built.

Clamping to both — which is what a single `FMath::Clamp` does — gets each one
exactly wrong. The ghost sticks to the surface when lifted, with nothing to say
why, and it sinks all the way to the *exposure backstop* when pushed down, which
on a 4 m piece is 3.75 m of burial: not a depth limit at all, and indistinguishable
from the ghost clipping through the terrain.

Hence the depth limit being authored as a **depth**. `MaxFreePlaceDepth` is how
far the bottom face may go under the lowest ground, and it means the same thing
whatever the piece's height — a taller foundation gets more room above the
ground, not more room under it. `MinExposedHeight` stays, demoted to what it was
always fit for: a backstop that keeps a piece too short to afford the full depth
from disappearing, and that never binds on a piece as tall as this one.

Three things fall out for free:

1. **The window's existence is the validity test.** It is non-empty exactly when
   `GroundMaxZ - GroundMinZ <= PieceHeight - MinExposedHeight`, which is the
   statement "this piece is tall enough to bridge this ground" — the same
   sentence the rule started as.
2. **It scales itself.** A short piece gets a small window and a tall piece gets
   a large one, with no per-piece tuning beyond the piece's real dimensions.
3. **The floor is the anti-exploit bound.** Burying a foundation until it cannot
   be shot is the standard raid-proofing trick, and `MaxFreePlaceDepth` is what
   forbids it. Because the server recomputes both bounds from its own landscape,
   a client can send whatever `Z` it likes and still not get one.

---

## The control is the aim ray, and there is no key

The depth does not need an input of its own, because the one that would drive it
already exists and the player is already using it.

`MaxBuildDistance` fixes how far in front of the camera a piece may go. Take the
aim ray's **endpoint at that distance** rather than the point where the ray met
the ground, and pitch does everything:

| Looking | Endpoint | Where the foundation lands |
| --- | --- | --- |
| level | 5 m out, near eye height | above the ground, clamped down to rest on it |
| down a little | nearer, at about ground height | on the surface |
| down steeply | nearer still, below the surface | sunk, by however far below |
| straight down | at the player's feet, `MaxBuildDistance` below the camera | as deep as `MaxFreePlaceDepth` allows, then stopped |
| up | out in front, above eye height | in the air, red, showing a placement that will not commit |

One movement the player is making anyway, and it gives position and depth
together. Nothing is stored between frames, nothing has to be reset when the
selected piece changes, and there is no second control to explain.

The arithmetic on flat ground, with the camera at 160 and `MaxBuildDistance` at
500: pitching down 45° puts the endpoint 354 out and 194 **under** the surface,
and straight down puts it 340 under. At the default `MaxFreePlaceDepth` of 100
the piece therefore bottoms out well before the player runs out of neck, which is
the intent — the last stretch of downward pitch does nothing, and the foundation
sits at a depth that still reads as a foundation.

`MaxFreePlaceDepth` is the one number to turn here. It is the whole of how much
burying leeway a foundation gets, and it is worth setting by eye against the
terrain rather than by argument.

Two consequences of taking the endpoint rather than the hit:

- The piece is always `MaxBuildDistance` along the view ray, not at the spot
  under the crosshair. `MaxBuildDistance` therefore stops being purely a limit
  and becomes a **feel knob** — it is how far in front of themselves the player
  builds. At 500 that is a little over one foundation's width ahead.
- The ray is no longer stopped by the ground, so aiming into an upslope puts the
  endpoint inside the hill and aiming down a drop puts it out past the edge. Both
  are harmless, because the footprint is re-sampled at wherever the endpoint
  landed and the window re-grounds the height against the terrain that is really
  there. The ray proposes; the window disposes.

A ray that hits something which is **not** landscape — a rock, a placed piece —
still refuses outright, as it does today. A ray that hits nothing at all does
not: that is the player looking out past the ground rather than at nothing, and
the footprint under the endpoint decides.

### Lifting a piece clear of the ground

"Further out of the ground" and the covering rule are in direct conflict: above
`GroundMinZ` the bottom face stops being covered by definition. Rather than pick
one, `MaxFreePlaceLift` is a setting that defaults to **0**, which is the rule
exactly as stated. Raising it buys deliberate leeway for a piece standing proud
of the terrain, at the cost of a gap under the low corner. It is a dial, not a
decision baked into the solve.

---

## Slope, and a measurement that was always wrong

`MaxGroundSlopeDegrees` reads `Hit.ImpactNormal.Z` at the single point under the
crosshair. That normal describes one landscape triangle. It says nothing about
whether the piece's corners are supported, and it is entirely possible to have a
flat triangle under the cursor and a cliff under the north edge.

It is tempting to conclude the window subsumes the slope cap and delete the
field. It does not, quite. They answer different questions:

- the window asks *can this piece cover its own footprint*
- the slope cap asks *do we want bases here at all*

The second is a game-feel decision, and a 4 m piece can bridge ground far steeper
than a base should probably sit on. So the field stays and the **measurement**
changes: slope is now the steepest rise between any pair of footprint samples,
which is the real steepness of the ground the piece is standing on.

One consequence worth flagging before it is discovered in-engine. The current
default of 30° across a 4 m square's 5.66 m diagonal is a 3.26 m drop, against a
window of `400 - MinExposedHeight` ≈ 3.75 m. The slope cap, correctly measured,
is now the binding constraint almost everywhere and 30° will feel *tighter* than
the old broken check did, not looser. **`DA_Foundation` wants
`MaxGroundSlopeDegrees` raised to around 45**, and the number should be chosen by
how steep a hill a base ought to sit on, since it no longer has anything to do
with whether the geometry works.

---

## Where the test lives

On `UBuildingSubsystem`, beside `WouldOverlapPlacedPiece`, for the reason given
there: it is asked on the server when committing and on the client every frame
while the ghost is up, and the two must not be able to disagree about what is
buildable. A client-side copy of this math that drifted from the server's would
show a green ghost over a placement that silently never happens.

```cpp
FFootprintSupport SampleFootprintSupport(
    const UBuildingPieceAsset* _Asset, const FVector& _Centre,
    float _Yaw, const AActor* _IgnoreActor) const;
```

Nine samples: the centre, the four corners, and the four edge midpoints, rotated
into the piece's yaw. The corners find the drop, the edge midpoints find a ridge
running under an edge, and the centre finds a bump or a hollow the perimeter
misses. Nine traces per frame while the ghost is up, which is the same order of
cost as the socket search that already runs there.

Each sample is a `LineTraceMulti` straight down, and the **first landscape hit**
is taken rather than the first hit of any kind — a rock or a placed piece under
one corner is not ground, and letting it count would be the same class of bug as
measuring one triangle's normal. A sample that finds no landscape at all marks
the support unsupported outright, which is what makes a foundation half over a
cliff edge or off the end of the map refuse rather than hang.

The probe starts at `PieceHeight + 1000` above the reference point, derived from
the piece rather than a constant, so it clears a fully sunk origin on the server
where the reference `Z` arrives already buried.

---

## What changes

| File | Change |
| --- | --- |
| `BuildingTypes.h` | `FFootprintSupport`, the sampled result and the window it implies |
| `BuildingSubsystem.h/.cpp` | `SampleFootprintSupport` |
| `BuildingPieceAsset.h` | `FootprintExtent`, `PieceHeight`; `MaxGroundSlopeDegrees` re-documented |
| `BuildingSettings.h` | `MaxFreePlaceDepth`, `MinExposedHeight`, `MaxFreePlaceLift` |
| `PlacementComponent.cpp` | `SolveRooted` rewritten, `ServerValidateGround` rewritten |
| `BuildingDebugDraw.cpp` | `building.DebugDrawFootprint` |

No input changes, and no new state on the placement component. The depth comes
out of the aim ray the solve already had in its hands.

### The wire is unchanged

`Server_PlaceFoundation` already carries a full `FVector_NetQuantize`. Depth
rides in the `Z` it was always sending, so there is no new field, no new RPC and
no version skew. What changes is only that the server stops trusting that `Z`:

```
Support = SampleFootprintSupport(...)     // from the server's own landscape
refuse unless Support.bSupported
refuse unless Support.bHasWindow
refuse unless Support.SlopeDegrees <= Asset->MaxGroundSlopeDegrees
refuse unless Location.Z is inside [DeepestOriginZ, CoveringOriginZ] ± tolerance
```

The client sends an answer and the server independently derives the range that
answer had to fall in. The tolerance covers `FVector_NetQuantize` rounding and
any difference in landscape collision between the two machines, and is small
enough that it buys a cheat nothing.

### The clearance box tests the exposed volume only

This was the second thing depth broke, and it broke it silently: the ghost went
green and the click did nothing.

`ServerValidateGround` sweeps a box for the space the piece will occupy, to catch
a foundation clipped into a rock to make a base that cannot be raided. The box is
anchored at the origin and runs upward, which described the piece exactly while
the origin was always on the surface.

Once the piece can sink, that box sweeps the **buried** volume — and the buried
volume is by construction full. The terrain is skipped explicitly, but nothing
else in it is: the sunk half of every rock resting on the ground, the base of a
foliage instance, anything an artist pushed into the hillside. The deeper the
placement, the more of that the box finds, so the legal band collapsed to the
shallow sliver where the box was still clear of everything. The player sees a
green ghost — the client never ran this test — and a click that builds nothing.

The box now spans from `max(OriginZ, GroundMaxZ)` to the top of the clearance
extent: the part of the piece standing above ground and nothing below it. That
gives the full depth back without weakening what the box was written for, because
the exploit it guards is clipping *sideways* into a rock face, and a rock face is
above the ground where the box still reaches it.

The general lesson is the one the ghost keeps teaching: a test the server runs and
the client does not is a test that will eventually say no to something the player
was shown as legal. Each refusal now logs which gate turned it down, so the next
one of these is a line in the output log rather than a session of guessing.

### Reach is measured from the ground, not the origin

`ServerCanPlace` now runs *after* the support sample and is given
`(Location.XY, GroundMaxZ)` rather than the sunk origin, so a deeply placed
foundation is judged on where its footprint is rather than on how far down it
went. The reorder is safe: the rate limit already runs first and on its own, and
the piece budget does not care what order it is asked in.

### Behaviour

- Aiming level or up carries the ghost off the ground into the air, red, where it
  cannot be committed. It is visible the whole way, which is the point.
- Aiming down brings it to the surface, where it goes green, and then sinks it
  smoothly until it bottoms out at `MaxFreePlaceDepth` under the lowest ground
  beneath its footprint.
- Ground the piece cannot bridge — a step or a cliff edge crossing the footprint
  — has no window at all, and the ghost goes red rather than offering a placement
  with a hole under one corner.
- Snapped placement is untouched. `SolveSnapped` derives its transform from the
  parent's socket, so a neighbouring foundation joins flush at whatever depth the
  first one was placed at — one deliberate placement and the rest of the lattice
  inherits it, which is the behaviour wanted.

---

## Authoring

Two new fields on `UBuildingPieceAsset`, and they are **true geometry**, unlike
`ClearanceExtent` which is deliberately undersized. Driving the footprint sample
off `ClearanceExtent` would sample a box smaller than the piece and so miss the
corner that is actually floating — which is the exact bug being fixed, in
miniature.

| Field | For the 400 kit | Meaning |
| --- | --- | --- |
| `FootprintExtent` | 200, 200 | half-extent of the bottom face in XY, the real slab |
| `PieceHeight` | 400 | origin to top face |

Both are read only on the free-placement path, so they matter on the foundation
and on nothing else in the kit today.

`PieceHeight` assumes **the origin is the bottom face**. That is already the
assumption `ServerValidateGround` encodes, centring its clearance box at
`origin + ClearanceExtent.Z`, and `DA_Foundation`'s `(176, 176, 176)` against a
400 slab is consistent with it. If a piece is ever authored with a centred
origin, this is the field that breaks first.

`building.DebugDrawFootprint 1` draws the nine samples, the ground band between
`GroundMinZ` and `GroundMaxZ`, and the window the piece may sit in — which is the
quickest way to see a `FootprintExtent` that does not match the mesh.

---

## What this does not cover

1. **Stability still does not know about depth.** A sunk foundation is exactly as
   ground-supported as a proud one, which is right, but the chain-of-foundations
   -over-a-canyon hole noted in `BuildingPlacementClearance.md` is untouched and
   still belongs to Phase 7.
2. **Pieces buried in the ground at authoring time.** The clearance box now tests
   only the exposed volume (below), so a piece deliberately half-sunk into the
   terrain by hand is no longer protected from having a foundation put through
   its buried part. Nothing in the kit is authored that way.
3. **Non-landscape ground.** Free placement still requires landscape under every
   sample, so a foundation cannot be started on a rock or on another player's
   roof. That is the existing rule, unchanged.
4. **Pieces shorter than the aim ray reaches below the camera.** The window's
   floor is a guard and the arithmetic above shows it going unused on a 4 m piece
   at `MaxBuildDistance` 500. A shorter free-placing piece, or a longer build
   distance, brings it into play — and when it binds, the ghost stops sinking
   while the player keeps pitching down, which reads as the control going dead
   rather than as a limit. Nothing to fix until a second piece free-places, but
   it is the shape of the next complaint.
