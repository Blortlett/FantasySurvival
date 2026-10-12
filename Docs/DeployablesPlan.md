# Deployables — beds, campfires, and everything else put down from the hotbar

Phase 5 of `BuildingSystemPlan.md`, which scoped it but did not design it. This is
the design, and the record of two things the plan did not anticipate.

---

## What the plan already settled

`UPlaceableAsset` exists and its header already states the split:

> a building piece snaps to sockets and upgrades through tiers, a deployable
> free-places on a surface and rides on whatever it was put on

and the phasing document calls the unification the single highest-leverage
decision in it. Nothing here reopens that. One `UPlacementComponent`, one ghost,
one set of placement RPCs, one validation path, one persistence path.

---

## Naming a deployable: three references, three layers

The question this started from was whether the item should hold a direct pointer
to a deployable or an index into a list. The answer is that there are three
distinct references and they want three different answers.

| Layer | Reference | Why |
| --- | --- | --- |
| `UDeployableItemData` → asset | hard `TObjectPtr<UDeployableAsset>` | mirrors `UBuildingPlanItemData::Pieces`; the item is loaded already, so a hard pointer costs nothing |
| `UDeployableAsset` → actor | `TSoftClassPtr<AActor>` | soft, so cataloguing forty deployables does not pull forty Blueprints and their meshes into memory at once |
| record / wire / save | `uint16` index into the catalog | neither a save file nor a network packet can carry a pointer |

The third row is the load-bearing one and it is not a preference.
`FBuildingPieceRecord::AssetIndex` already set this contract and
`UBuildingCatalog`'s header spells out its cost: **append-only, retire with a
null hole, never reorder.** A deployable named by index in a six-month-old save
has to resolve after its Blueprint has been renamed and moved, and only an index
into an ordered list survives that.

### One catalog, two arrays

`UBuildingCatalog` gains a `Deployables` array beside `Pieces` rather than the
two being merged into one array of `UPlaceableAsset`. Merging would renumber
every piece already standing in every save. Separate arrays, separate index
spaces, no renumbering, and a record says which space it means by being a
deployable record rather than a piece record.

### The ghost mesh is a fourth reference, and it is hard

The ghost needs geometry before the actor exists, and reaching into a soft
Blueprint class to find its mesh means loading the Blueprint to draw a preview.
So `UDeployableAsset` carries a hard `GhostMesh` alongside the soft `ActorClass`.
They are authored as a pair and it is the author's job to keep them the same
shape; the alternative is a preview that costs a synchronous Blueprint load every
time the player scrolls the hotbar.

---

## What the plan did not anticipate

### 1. `ADeployable` cannot be a base class

The obvious shape is an `ADeployable : AActor` that every deployable derives
from. It does not survive contact with what already exists:

```
ACampfire : AInteractableContainer : AActor, IInteractionInterface
```

The campfire already has a base, and it is a good one — the container half of a
campfire is real and shared. An `ADeployable` base forces it to choose, and
forces the same choice on every future deployable that wants to be something else
first.

**`UDeployableComponent` instead.** An actor becomes a deployable by carrying the
component, not by descending from a class. The campfire keeps
`AInteractableContainer`, the bed is a plain `AActor` with the component on it,
and a future deployable that wants to be a `ACharacter` can be one.

The component owns what is actually deployable-specific: which record this actor
is the view of, which catalog entry it came from, what it is standing on, and the
save hooks.

### 2. Interactable versus not is already solved

Interaction is dispatched by `HitActor->Implements<UInteractionInterface>()` in
`APlayerCharacter::FindInteractable`. A bed implements the interface and offers
its prompt; a rug does not and is walked past. There is no flag to add, no branch
to write, and no reason for `UDeployableComponent` to know anything about it.

That is worth writing down because the instinct is to put a `bInteractable` on
the asset, and that bool would immediately be a second source of truth fighting
the interface.

---

## State, and why deployables are not building pieces

A building piece record is **fully derivable**. Parent id plus socket index
regenerates the transform, tier gives the mesh, and that is the whole piece. It
can be dropped from memory and rebuilt exactly, which is what makes dehydration
lossless and Phase 3 possible.

A deployable is not. A campfire is *lit*, and there is fuel in it, and something
half-cooked on it. None of that is derivable from anything.

**Decision: deployables are never dehydrated.** They stay live for the session.

The reasoning is scale, and it is the same reasoning that made hydration
necessary for pieces, pointing the other way. A populated map is a hundred
thousand building pieces and perhaps a few hundred deployables. Hydration exists
because actor count is the one hard scale constraint; a few hundred actors is not
a scale constraint, and paying a state round-trip to solve a problem that does
not exist is how the campfire's contents end up getting lost.

They still get a **record**, because persistence and parent attachment need one
and because a save path that covers pieces and misses deployables is two save
paths. The record is where the deployable lives; the actor is simply always
there.

`SaveState` / `LoadState` go on the component now and are called only from the
Phase 6 save path. If dehydration ever becomes worth having, the interface it
needs already exists and only the caller changes.

---

## Shared id space

`FDeployableRecord` lives in `UBuildingSubsystem` alongside the piece records,
drawing from the **same id allocator** and indexed by the **same chunk grid**.

This is the choice everything downstream leans on. A deployable put on a floor
stores that floor's `PieceId` in its own `ParentPieceId`, and the floor's
destruction finds its riders by that id without a second lookup path or a
translation between two numbering schemes. Two id spaces would mean every
cross-reference carries a discriminator, and the first place that gets forgotten
is the one that leaves a bed hovering over a hole.

---

## Placement

Deployables go through `UPlacementComponent`, unchanged in shape. What that buys,
already built and already working: the ghost, the footprint ground sampling, the
clearance overlap, the reach check, the rate limit, and an RPC whose illegal
placements cannot be expressed rather than merely rejected.

The generalisation is `SelectedAsset` moving from `UBuildingPieceAsset*` to
`UPlaceableAsset*`, with the solve branching on which kind it is. Everything
shared by the two kinds moves up to `UPlaceableAsset`:

| Field | Moves to | Why |
| --- | --- | --- |
| `FootprintExtent` | `UPlaceableAsset` | both sample the ground under themselves |
| `ClearanceExtent` | `UPlaceableAsset` | both refuse to be put inside something else |
| `MaxGroundSlopeDegrees` | `UPlaceableAsset` | both care how steep the ground is |
| `PieceHeight` | stays on `UBuildingPieceAsset` | the depth window is a foundation's problem |

Moving a `UPROPERTY` from a derived class to its base is serialisation-safe —
tagged properties resolve by name against the whole class chain — so the authored
values on `DA_Foundation` survive it.

### A deployable sits on the surface; it does not sink

The depth window exists because a foundation is a 4 m block that has to be buried
to sit level. A bed is furniture. It rests at `GroundMaxZ` — the **highest**
ground under its footprint — so it never clips into a rise, and the slope cap
refuses ground too uneven to stand it on.

So the deployable path reuses `SampleFootprintSupport` for the ground facts and
ignores the window entirely. To make that clean, the sampler stops computing the
window itself and returns ground facts only — `GroundMinZ`, `GroundMaxZ`,
`SlopeDegrees`, the samples — and the foundation path derives its window from
those. The sampler reports what the ground is; the caller decides what that means
for its own kind of thing.

### The highest ground, but only the ground it is aimed at

`GroundMaxZ` alone is not enough once a deployable may stand on a building piece,
and the hole it leaves is one you find the first time you furnish a house.

The sampler drops each of its nine columns from `FootprintProbeSpan` — 20 m —
above the reference point and takes the first surface the placeable may stand on.
A player standing inside their base and pointing at the foundation has a floor
over their head, that floor is an `ABuildingPiece`, and a bed accepts pieces as
ground, so every column accepted the roof and the bed was placed on it.

The foundation path never had this problem, and the reason is worth writing down:
it passes `EPlaceableSurface::Landscape` only, so a roof is rejected and the probe
carries on down. Deployables are the only things that accept a piece as ground,
which makes "which surface?" a question only they have to answer.

So `SampleFootprintSupport` takes an `EFootprintProbe`, and the deployable paths —
client solve and server validation both — pass `AimedSurface`. A column may then
accept ground no higher than

    Centre.Z + run * tan(MaxGroundSlopeDegrees)

which is **the slope cap re-expressed as a height**. The centre sample sits at the
aimed point, so for the placement to be legal at all a sample at run `d` can be no
more than `d * tan(cap)` above it — otherwise that sample paired with the centre
fails the slope test. The ceiling can therefore only discard ground that was going
to be refused anyway, and it needs no tuning per asset.

### The ceiling has to move the trace, not filter it

The first attempt applied the ceiling to the *hits*: drop the columns from 20 m up
as before, and skip any accepted hit above the ceiling in the hope that the loop
would carry on down to the foundation. It refused every placement instead, and the
reason is one line of the engine's own documentation for
`LineTraceMultiByChannel`:

> Only the single closest blocking result will be generated, **no tests will be
> done after that**

`ABuildingPiece` sets `SetCollisionResponseToAllChannels(ECR_Block)`, so the roof
is a blocking hit for `ECC_Visibility` and the column's hit array *ends* there.
The foundation beneath it was never tested and is not in the array to be found.
Filtering the roof out therefore leaves the column holding nothing, and one column
with no ground refuses the whole placement.

So the ceiling is **where the column starts**, not a filter on what it returns:
each column traces from its own ceiling down, and the roof is simply never in the
trace. That cannot lose legal ground, because the ceiling is by construction the
highest ground that column could stand on.

Two consequences worth keeping in mind:

- **A column may now begin inside geometry.** Where the footprint overlaps a wall,
  the column starts just above the aimed surface and therefore inside that wall. A
  trace beginning in geometry reports either nothing or a hit at its own origin,
  so hits flagged `bStartPenetrating` are dropped and the column falls through to
  what the wall is standing on.
- **Aiming at the side of a wall now refuses** rather than placing the deployable
  on top of that wall, which is the intended reading of "put it where I am
  looking".

This is also the reason the sampler's aside about a rock under one corner has
never been true for a *blocking* rock: the trace stops at the rock and the terrain
underneath is never tested, so the placement is refused rather than reading past
it. Fixing that means object-type queries, which have no blocking semantics to
stop at, and it is not done here.

### The rest of what the ceiling buys

- **It is derivable on the server, which has no aim ray.** The server is handed a
  location, not a look direction, so a rule of the form "the actor I was pointing
  at" could not be re-checked. Its reference Z is the height the client says the
  thing rests at — at most the legal rise above the aimed surface — so every
  server ceiling is the same or a little looser, and the server cannot refuse a
  placement the ghost showed as good. Where the geometry is tight enough for the
  two to pick different surfaces they disagree about `GroundMaxZ` and the height
  check refuses the placement. Wrong in the safe direction.
- **The resting rule is untouched.** Still the highest ground under the footprint,
  which is what keeps furniture out of a rise. Taking the lowest instead would
  have fixed the roof and sunk the bed into every bump.
- **It needs no authoring.** No field was added to `UDeployableAsset`, so nothing
  already authored has to be revisited.

The ceiling is only ever as tight as the asset's own slope cap, and the angle is
clamped at 85° before `tan`. A deployable authored to stand on near-vertical
ground has effectively no ceiling and would still find a low roof — which is
self-consistent, since it has declared that almost anything is ground for it, but
it is the thing to check first if one of them starts climbing again.

### Telling the two refusals apart

A deployable with no ground looks identical from outside the solve — an empty
`FFootprintSupport` — whether the aim ray met nothing at all or a footprint column
found nothing it could stand on. They want opposite things done about them: the
first is the player pointing at the sky, the second is a footprint too big for
where they are pointing. `FPlacementSolution::bAimHitSurface` separates them so
`deployable.DebugDraw` can say which, since a debug draw that cannot tell those
apart sends you looking at the wrong thing — as it did once already.

### Surface rule

A foundation demands landscape under all nine samples. A deployable may also
stand on a building piece, so `UDeployableAsset` carries a surface mask and the
sampler's landscape-only filter honours it. Landing on a piece records that
piece's id as `ParentPieceId` — which is what 5c then uses to take the bed down
with the floor.

---

## Decided behaviour

- **Placing consumes the item, out of the hotbar.** One bed in the bag, one bed
  on the ground.

  The container matters and it is the one thing that went wrong first time.
  `ServerTryPayCost` spends from the **backpack**, which the build log records as
  deliberate — materials come out of the backpack only. But the deployable
  itself is the item in the player's hand, and what puts it there is being in the
  **active hotbar slot**; the two are separate `UInventoryComponent` instances on
  the character. Spending the held item from the backpack finds nothing, and the
  placement is refused after the ghost has already gone green.

  It is taken by slot index rather than by item, since the slot is already known
  — it is what makes this the held item — and searching by item would let a
  second stack of the same thing elsewhere in the hotbar pay for this one.
- **No pickup and no refund.** A deployable has health and the only way to be rid
  of it is to destroy it. Pickup can come later; designing for it now would put a
  refund reference on the asset that nothing reads.
- **Yaw is the foundation's key.** `RootYawStep` already exists and already
  quantises to what the RPC carries; deployables use it unchanged.
- **The ghost is the foundation's ghost.** Same component, same materials, same
  valid/invalid rules.

---

## Phasing

| | Work | Done when |
| --- | --- | --- |
| **5a** | Shared fields lifted to `UPlaceableAsset`. `UDeployableAsset`, catalog array, `UDeployableItemData`. Placement generalised. Bed, terrain only. | the bed ghosts, places, and costs the item |
| **5b** | `FDeployableRecord` in the subsystem on the shared id space, `UDeployableComponent`, health | the bed is a record with an actor as its view, and late joiners see it |
| **5c** | Surface mask, `ParentPieceId`, destruction cascade | a bed on a floor dies with the floor |
| **5d** | Campfire becomes a deployable | it is placed from the hotbar rather than dropped into the level |
| **6** | Persistence, covering pieces and deployables in one pass | save, restart, load, and the fire is still lit |

5a and 5b are being built together, for the same reason phases 1 and 2 were: a
placement RPC that cannot name what it created has nothing honest to return, and
the record layer is what gives it a name.

---

## What this does not cover

1. **Doors.** The plan is explicit that a door is a socket-mounted building
   piece, not a deployable, and nothing here changes that.
2. **Build privilege.** The tool cupboard is the other half of Phase 5 and is
   untouched. Anyone may put a bed anywhere.
3. **Deployables on deployables.** A candle on a table is a surface rule nothing
   currently expresses. The mask has room for it; the ground sampler does not
   look for it yet.
4. **Stability.** A deployable neither carries load nor draws it. It rides its
   parent piece and that is the whole of its structural existence.
5. **The per-player budget.** `ServerCanPlace` counts building pieces, and
   deployables are not added to that count, so they are effectively unbudgeted.
   The rate limit still covers them, so this is a hoarding problem rather than a
   denial-of-service one, but it wants its own count before release.
6. **Health.** The record carries it and the asset authors it, but nothing routes
   damage into a deployable yet, so in practice nothing can be destroyed. That is
   the first thing to write in 5c, because "destroy it" is currently the only way
   to be rid of one and it does not work.
