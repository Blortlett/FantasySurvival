# Harvesting — trees, rocks, gather rates and respawn

Written 2026-09-18, revised the same day after three rounds of review with John.
A read of the existing tree code, what broke the fall, and the plan to pave it
over into one resource-node system that rocks drop into. Agreed; implementation
follows this document.

---

## How the trees work today

Five pieces, spread across C++ and two Blueprints.

**1. The foliage swap.** Trees on the map are not actors. They are painted
foliage instances in a `UInstancedStaticMeshComponent`. `APlayerCharacter::PerformToolHit`
(`PlayerCharacter.cpp:793`) line-traces from the camera; if it hits an ISM
component rather than an actor, it calls `ServerReplaceFoliageTree` →
`MulticastReplaceFoliageTree`, which reads the instance's transform, spawns a
`BP_Tree` there on the server, and removes the instance on every machine. So the
first swing converts foliage into an actor, and every swing after that hits the
actor. The instanced mesh is never chopped — it is replaced.

**2. `ATreeBase`** (`TreeBase.cpp`) — three meshes (full trunk, stump, skeletal
top) plus a `UHealthComponent`. It starts showing the full mesh only.

**3. `UHealthComponent`** — a replicated float pool with `OnHit` and `OnDeath`
multicast delegates. Server-authoritative; `DamageActor` refuses to run on a
client.

**4. `UHarvestableComponent`** — added on `BP_Tree` in the editor, not in C++,
with `HarvestItem = DA_Wood`. This is the good part of the existing design. It
binds to the sibling health component's `OnHit` **and** `OnDeath`, and on each
blow pays out against *cumulative progress*:

```
Progress      = 1 - (Health / MaxHealth)
TargetGranted = Floor(HarvestYield * Progress)
ToGrant       = TargetGranted - AlreadyGranted
```

Because it reads where the pool ended up rather than the damage number, the
total always lands on exactly `HarvestYield`, and it works on anything with a
health pool — `ACorpse` uses the same component for butchering. Keep this. Every
other decision below leans on it.

**5. The fall** — `BP_Tree` has a `TreeFall` BlueprintImplementableEvent that
casts the tree top's anim instance to `BP_TreeAnim` and sets a vector on it.
`BP_TreeAnim` runs the `CR_Tree` control rig through an alpha-blended
`ModifyBone`, so the fall is a control-rig animation, not physics.

---

## Why the fall is broken

Five faults, any one of which is enough. All in `ATreeBase::OnTreeDeath` /
`OnRep_TreeFall` (`TreeBase.cpp:61-84`).

**A. The host never falls.** `FallDirection` is `ReplicatedUsing =
OnRep_TreeFall`, and `OnRep_` functions do not fire on the machine that wrote
the value. The server sets it and never calls `TreeFall()` on itself. Testing in
PIE as listen-server host, the tree simply stands there.

**B. The mesh swap is server-only.** `SetVisibility` on the stump, the top and
the full trunk is called directly in `OnTreeDeath`, which only ever runs on the
server. Component visibility is not replicated. Clients keep seeing the intact
trunk with no stump and no skeletal top to animate.

**C. The direction probably never reaches the Blueprint.** C++ replicates
`FallDirection`. Both `BP_Tree` and `BP_TreeAnim` carry their own Blueprint
variable spelled `FellDirection` ("Fell Direction"). If `TreeFall` reads the
Blueprint variable, it is reading a vector nothing ever writes. Needs confirming
with the graph open, but the two spellings existing side by side is a strong
tell.

**D. The direction is backwards anyway.** `-_Attacker->GetActorForwardVector()`
— the player faces the tree, so forward points *at* it, and the negation points
back at the player. The tree falls on the chopper.

**E. `_Attacker` is dereferenced unchecked.** `DamageActor`'s attacker defaults
to `nullptr`, so anything that kills a tree without an instigator crashes the
server on that line.

Also: `ServerFellTree` is marked `UFUNCTION(Server, Reliable)` but is only ever
called from the server. A client could not call it if it wanted to — the tree
has no owning connection, so the RPC would be dropped.

---

## Other faults in the blast radius

- **`UHealthComponent` ticks every frame doing nothing.** `bCanEverTick = true`
  with an empty `TickComponent`. Same for `ATreeBase::Tick`.
- **`MaxHealth` is not replicated.** `InitialiseHealth` sets it server-side only,
  so any client-side read is the class default.
- **Late joiners see doubled trees.** The foliage instance removal is a
  multicast, which reaches only the clients connected at the time. A player who
  joins later never had that instance removed but does receive the replicated
  tree actor, so they see both.
- **Instance indices are not stable.** `RemoveInstance(HitResult.Item)` reorders
  the remaining instances and rebuilds the HISM cull tree. Two players chopping
  in the same frame can remove the wrong one.
- **Three near-identical server RPCs.** `Server_ChopTree`, `Server_HarvestCorpse`
  and `Server_ToolHitActor` each re-fetch the tool, re-measure reach, and apply
  damage. ~150 lines differing in which cast they do first.

---

## The plan

### 1. One resource-node base, replacing `ATreeBase`

```
AResourceNode : AActor            // health + harvestable + replicated depletion
  ├─ ATreeBase : AResourceNode    // adds the fall
  └─ ARockNode : AResourceNode    // adds staged meshes
```

`AResourceNode` owns:

- `UHealthComponent` and `UHarvestableComponent` **created in C++**, not bolted
  on per-Blueprint. The tree's harvestable being an editor-added component is
  how a tree can silently ship with no `HarvestItem`.
- `UPROPERTY(ReplicatedUsing = OnRep_Depleted) bool bDepleted`. `OnRep_Depleted`
  and the server's own death handler both call one `ApplyDepletedState()`, so the
  visual change runs on every machine including the host. Fixes A and B at once,
  and it is the same shape `APlayerCharacter` already uses for `bIsDead` /
  `OnRep_IsDead` / `ApplyDeadState`.
- A `BlueprintImplementableEvent` off the same function, for anything a
  Blueprint wants to hang on the moment.
- `DespawnDelay` and `RespawnDelay`.

**Depletion sequence**, server-side: health reaches zero → `bDepleted = true` →
`ApplyDepletedState()` locally and via `OnRep_Depleted` everywhere else →
collision off → despawn timer for `DespawnDelay` → on expiry, hand the node to
the respawn subsystem and `Destroy()`.

Collision goes off at depletion for two reasons beyond tidiness: the dead trunk
still blocks `ECC_Visibility`, which is the channel the axe traces on, so it
would eat swings aimed at a live tree behind it; and the player can otherwise
stand inside a tree that is mid-fall.

`ATreeBase` adds the fall: direction computed on the server as
`(TreeLocation - AttackerLocation)` flattened and normalised, so it falls *away*
from whoever felled it (D), replicated alongside `bDepleted` so it is readable
by the time anything acts on it (C), with the attacker null-checked (E).
`DespawnDelay` is **6 seconds** — long enough for the fall to play out, after
which trunk and stump both go. The node has already paid out everything it is
worth, so there is nothing left to harvest from it.

> **Superseded in part, 2026-09-22.** The three-mesh arrangement described
> below (full trunk, stump, skeletal top) was collapsed to a single static
> mesh rotated in place. The replication, timing and easing below are all
> still accurate — only the mesh count changed. See
> [TreeFallSingleMesh.md](TreeFallSingleMesh.md).

**The fall itself is in C++, not in the graph.** Revised after John cleared out
BP_Tree's event graph. It was originally going to stay as a Blueprint event, on
the grounds that the control rig was already there — but the split across C++,
BP_Tree's graph and BP_TreeAnim's variable is precisely what broke it, and
rebuilding that split would have rebuilt the failure mode. The graph half was
only ever plumbing anyway: cast the top's anim instance, set a vector, enable
tick.

One direction replicates and every machine runs the same clock against it:

```
ApplyDepletedState  -> note the time, enable tick
Tick                -> angle = FallAngle * curve(elapsed / FallDuration)
                       applied to the upright pose, not to the last frame
angle reaches full  -> disable tick
```

Nothing is sent per frame, no anim Blueprint is involved, and `FallDuration`,
`FallAngle` and an optional `FallCurve` are all exposed for tuning. The default
easing is squared rather than linear, because a trunk pivoting on its stump is a
falling weight — a straight line reads as the tree being shoved over rather than
giving way.

Tick is `bCanEverTick = true` with `bStartWithTickEnabled = false`, so it runs
for the two and a half seconds a tree is actually moving and a forest of
standing trees runs no tick functions at all. A dedicated server never enables
it — collision is off by then and nobody is looking at its copy.

The angle is applied with `SetWorldRotation` against a cached upright rotation
rather than as a per-frame delta: a delta accumulates error and never lands on
`FallAngle`, while this lands on it exactly and does not care if a frame is
skipped or doubled. World rather than relative, so a painted instance's random
yaw does not turn the fall with it.

`TreeFall` survives as a `BlueprintImplementableEvent` for anything worth
hanging on the moment — snapping branches, a puff of snow — but nothing about
the fall depends on it being implemented.

The rigid tip is all a tree gets. `CR_Tree` and `BP_TreeAnim` were never driving
anything the component rotation did not already overwrite, and both are out of
the picture along with the skeletal mesh — see
[TreeFallSingleMesh.md](TreeFallSingleMesh.md).

### 2. Rocks — staged meshes driven by health

`ARockNode` carries an ordered array of static meshes, largest first, and swaps
between them as the pool drains. With four meshes the bands fall out as:

| Health remaining | Progress | Stage | Mesh |
|---|---|---|---|
| 100% – 75% | 0.00 – 0.25 | 0 | largest |
| 75% – 50% | 0.25 – 0.50 | 1 | |
| 50% – 25% | 0.50 – 0.75 | 2 | |
| 25% – 0% | 0.75 – 1.00 | 3 | smallest |
| 0% | 1.00 | — | depleted, then respawn |

```cpp
Stage = Clamp(FloorToInt(NumStages * (1 - Health / MaxHealth)), 0, NumStages - 1)
```

Two things worth being deliberate about:

**Derive the stage from health; never count hits.** A hit counter desyncs the
moment damage varies — and gather rates guarantee it varies. A pickaxe at rate
1.0 and an axe at 0.15 land wildly different numbers of blows on the same rock,
so a counter would show a half-eaten rock at full health. The health fraction is
always right, and it is the *same fraction* `UHarvestableComponent` pays out
against, so what the rock looks like and what it has handed over cannot
disagree.

**The band count comes from the array length**, not a hardcoded four. Drop in
six meshes and you get six bands, no code change.

One `UStaticMeshComponent` whose mesh is swapped, rather than four components
toggled — cheaper, and collision follows the mesh for free. The stage index is a
replicated `uint8` with an `OnRep` that the server also calls directly, the same
trap as the tree fall.

This lives on `ARockNode` rather than `AResourceNode`. It is a clean fit for an
ore node or anything else with visible wear, and lifting it into the base class
later is a ten-minute job — but nothing else needs it today.

### 2b. Several resources from one node

A rock holds 1000 stone *and* 100 rune. `HarvestItem` and `HarvestYield` are
replaced by an array:

```cpp
USTRUCT(BlueprintType)
struct FHarvestYield
{
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UItemDefinition> Item;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Quantity = 10;
};

UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
TArray<FHarvestYield> Yields;
```

**The node is a bag that gets drawn from.** 1000 stone plus 100 rune is 1100
units, and a blow taking a tenth of the rock's health draws 110 of them. Which
110 is random, weighted by what is still in there.

That weighting is the whole trick, and it is what makes fixed totals free: a
resource that has run out is no longer in the bag to draw from, and a blow that
took more rune than its share leaves less rune to weight the next one. The ratio
corrects itself with nothing tracking it, and the last blow empties the bag
exactly, because progress hits 1 and the draw asks for everything left.

`YieldVariance` is the width of the randomness. **At 0 it pays out in strict
proportion every blow**, so the choice between "random mix" and "fixed
quantities" is one float rather than two implementations.

Two details that are not obvious and were both wrong in the first cut:

- **Shares are computed against the whole blow and the whole weight**, not
  against what is left of either as the walk proceeds. Letting them shrink
  underpays every entry after the first, and the shortfall is large enough to
  swamp the mix — an early version handed all 100 rune over on the first of four
  swings.
- **Rounding is stochastic, not to-nearest.** A rock with a little rune in it is
  owed a fraction of a rune most blows. Rounding to nearest drops every one of
  them, and the rune only ever appears on the blow that empties the rock.

Verified by simulation over 20,000 randomly generated nodes: totals land exactly,
the mean rune share per blow is 0.0909 against a target of 100/1100, and a
single-resource node behaves exactly as it did before.

**It costs nothing.** The payout is server-only and replicates nothing — what
crosses the wire is the inventory the items land in, which would replicate the
same for one resource or three. Per blow it is one walk of a two- to
four-element array, against a line trace that costs more than all of it.

### 3. Gather rates on tools

Add to `UHarvestableComponent`:

```cpp
// What kind of resource this node is worked for. Harvest.Wood, Harvest.Stone.
UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Harvest")
FGameplayTag ResourceType;
```

Add to `UToolItemData`:

```cpp
// Damage multiplier per resource type. An axe lists Harvest.Wood at 1.0.
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
TMap<FGameplayTag, float> GatherRates;

// Applied to anything not listed above. Low, not zero — a wrong tool is slow
// rather than useless.
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool")
float DefaultGatherRate = 0.15f;
```

Damage per swing becomes `Tool->Damage * Tool->GetGatherRate(Node->ResourceType)`.

**The part worth noticing:** because the harvestable pays out against health
progress, the gather rate changes how many swings a node takes and nothing else.
A pickaxe on a tree takes seven times as long and yields exactly the same wood.
That is the intended behaviour and it falls out of the existing maths — no
separate yield multiplier, no rounding drift.

New tags: `Harvest.Wood`, `Harvest.Stone`, `Harvest.Flesh`, `Harvest.Ground`,
plus `Item.Resource.Stone` for the item. A tag-keyed map means adding ore or
fibre later is a data change.

### 4. Impact sounds — on the tool, keyed by the same tag

```cpp
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tool|Sounds")
TMap<FGameplayTag, TObjectPtr<USoundBase>> ImpactSounds;
```

Resolved at hit time from what the trace found: harvestable → its `ResourceType`;
else a health component → `Harvest.Flesh`; else → `Harvest.Ground`. Miss the map,
fall back to the existing `HitSound`.

Sound stays on the tool rather than the node because there are a handful of tools
and tens of thousands of nodes, so the data lives where there is least of it;
because the tool is what varies interestingly (a stone axe and a steel axe hitting
the same tree should differ, and only the tool knows that); because it shares a
key with `GatherRates`, so one tag drives both; and because `DA_Axe`'s existing
`HitSound` becomes the fallback, so nothing breaks with the map left empty.

The counter-argument — that impact sound is physically a property of the material
struck — is answered by the tag key: the tool is saying "when I hit wood, this."
A per-node override is a one-field addition if anything ever needs it, and is not
worth building speculatively.

`FellingSound` keeps its property name despite now meaning "node depleted" for
rocks too. Renaming it would orphan the value already set on `DA_Axe` unless a
`[CoreRedirects]` entry went in, and the name is not worth that.

The client-side prediction that picks felling-vs-hit sound becomes
`Health <= Damage * GatherRate`, or a pickaxe sounds like it is felling a tree on
every swing.

### 5. One hit path

Collapse `Server_ChopTree`, `Server_HarvestCorpse` and `Server_ToolHitActor` into
a single `Server_ToolHit(AActor* Target)` that fetches the tool and does the
bounds-based reach check once, then branches on what the target *has* rather than
what it *is*:

- has a `UHarvestableComponent` → harvest damage, scaled by gather rate
- else has a `UHealthComponent` → `CombatDamage`
- neither → nothing

`PerformToolHit` loses its tree/corpse/other cascade for the same reason. Once
this is in, a rock needs no C++ at all to be hittable, and so does whatever the
next resource is. The corpse's destroy-on-stripped and lifespan refresh move to
an `OnDeath` handler on `ACorpse` itself.

### 6. The respawn loop — zero cost when nothing is due

A periodic sweep over pending respawns would be cheap enough in practice, but a
heap is barely more code and costs nothing at all while idle.

`UResourceRespawnSubsystem`, a server-only `UWorldSubsystem` following the
`UBuildingSubsystem` pattern exactly (started in `OnWorldBeginPlay`, cleared in
`Deinitialize`, gated to Game/PIE by `DoesSupportWorldType`). Pending respawns
live in a **min-heap ordered by due time**, and a single timer is armed for the
front element only. On enqueue, re-arm if the new entry is due sooner. When it
fires, pop everything now due and re-arm for the new front.

| | Periodic sweep (1Hz) | Front-of-heap timer |
|---|---|---|
| Nothing pending | a timer fires every second | nothing at all |
| N pending, idle | O(N) every second | nothing at all |
| Node depletes | — | O(log N) once |
| Respawn due | — | O(log N) once |

`TArray::HeapPush`/`HeapPop` take a predicate, so the structure is free, and the
engine's timer manager is itself a heap — this is piggybacking on the scheduler
already running.

Two refinements from the start:

- **Jitter the delay ±10% on enqueue**, or a player clearing a rock field
  produces a synchronised mass respawn minutes later that spikes one frame.
- **Re-check before spawning.** If somebody has built where the node was, push
  the due time out by a retry interval rather than spawning inside their base.
  One overlap query, only at the moment of respawn.

**The record, and the door left open for crates.** Nothing stores an actor
pointer — the tree is destroyed after its 6 seconds, so there is nothing to point
at. The public interface knows nothing about resources:

```cpp
void ScheduleActorRespawn(TSubclassOf<AActor> _Class, const FTransform& _Transform, float _Delay);
```

A loot crate calls that later with zero changes to the subsystem. That is the
whole of the door being left open, and it costs nothing because the signature is
already general. Nothing crate-specific goes in now.

Pending respawns do not survive a server restart. They should eventually
serialise with `GameSlotSaveGame`, or a restart resurrects everything at once or
never. Flagged, not scoped.

### 7. Rocks are instanced too, and the swap moves out of the pawn


An earlier draft of this document said rocks should be placed as plain actors.
That was wrong at the density John is describing. A quarter of a tree population
on a Rust-scale map is on the order of five thousand rocks, and the cost that
bites first is not rendering — it is five thousand replicated actors being
relevancy-checked for sixty-four clients every net update.

**Rule of thumb for the next resource after this one: under ~500 placed
instances, actors are fine; past that, instance them.**

So rocks take the same foliage→actor route as trees, which makes the swap logic
a shared mechanism with a second caller — the right moment to lift it out of
`APlayerCharacter` and fix it rather than duplicate it. Moving it into the
respawn subsystem:

- **Suppress the instance, don't remove it.** Zero the scale via
  `UpdateInstanceTransform` instead of `RemoveInstance`. The index stays
  permanently valid, and the HISM skips a cull-tree rebuild on every chop — the
  more expensive of the two operations. (Whether a zero-scaled instance reliably
  drops its collision body needs verifying in the editor; if not, the instance
  gets sunk below the world as well.)
- **Respawning a foliage-backed node is restoring its transform**, not spawning
  anything. Cheaper than the actor path, and it falls straight out of the index
  being stable.
- **Suppression becomes replicated state rather than a multicast**, so a late
  joiner sees the same world as everyone else. The subsystem owns the logic and a
  small replicated proxy actor carries the suppressed-instance list as its
  replication surface.

### 8. Cleanups taken along the way

- **`UHealthComponent` tick off; `UVitalsComponent` opts back in.** The base
  class enables tick for every owner — trees, rocks, corpses, animals, and the
  ~100k building pieces the building plan says should cost nothing between raids
  — to serve one subclass that actually needs it, `UVitalsComponent`, which
  drains hunger and temperature per frame. Two lines: `false` in the base
  constructor, `true` in the subclass's. Tick becomes opt-in, which is what it
  should always have been.

  If health regeneration is wanted later, it should be a server timer at ~1Hz
  started on damage and stopped when the pool refills — regen does not need
  per-frame resolution, and an undamaged actor should cost nothing, which is the
  common case by a wide margin.
- Replicate `MaxHealth`.
- Kill `ATreeBase::Tick` and `ServerFellTree`'s RPC decoration.

---

## Split of work

**C++ — done.** `AResourceNode`, `ATreeBase` rewrite, `ARockNode`,
`UResourceRespawnSubsystem`, `AFoliageSuppressionState`, `UHarvestSettings`,
`UHarvestableComponent` resource tag, `UToolItemData` gather rates and impact
sounds, the unified hit path, the tick and replication cleanups, the new
gameplay tags. Builds clean against UE 5.8.

**Editor — John.** In rough dependency order:

1. **Nothing to rebuild in `BP_Tree`'s event graph.** The fall is in C++ now, so
   the cleared graph is the correct state. One leftover to tidy: delete the
   orphaned `FellDirection` Blueprint variable. `BP_TreeAnim` is no longer
   referenced at all.
2. **Check the harvestable's `ResourceType`.** The package looks like it holds
   `Item.Resource.Wood` where the gather rates expect **`Harvest.Wood`**. Those
   are different tags — `Item.Resource.*` is what an item *is*, `Harvest.*` is
   what a node is *made of*. With the wrong one set, the axe finds no entry and
   falls back to `DefaultGatherRate`, so trees take about seven times too long.
3. **Check the trunk mesh's pivot.** The fall rotates `TreeFull` about its own
   component origin, so the mesh wants its pivot at the base. A pivot at the
   mesh's centre will sink half the tree through the ground as it goes over.
   Foliage painting needs a base pivot anyway, so a painted mesh is already
   right.
4. **Project Settings → Game → Harvesting**: map the painted tree mesh
   (`Tree_OnePiece`, going by what `BP_Tree` references) to `BP_Tree`. Without
   an entry here, swinging at painted foliage does nothing at all — that map is
   what replaced the pawn's single `TreeBaseActor`.
5. **`DA_Stone`** — an item definition with `ItemType = Item.Resource.Stone`.
6. **`BP_Rock`** parented to `ARockNode`: four static meshes in `StageMeshes`
   largest first, `ResourceType = Harvest.Stone`, and `Yields` holding
   `DA_Stone` and `DA_RawRune` at whatever totals you want.
   `Content/Assets/Rocks` already has `ProcRock_Live` variants to use.
8. **Re-fill `Yields` on `BP_Tree` and the corpse.** `HarvestItem` and
   `HarvestYield` are gone, so their old values are dropped rather than
   migrated — a tree will pay out nothing until its single `Yields` entry is
   filled in, and logs a warning at BeginPlay saying so.
7. **`DA_Pickaxe`**, and the two maps on both tools:

   | | `DA_Axe` | `DA_Pickaxe` |
   |---|---|---|
   | `GatherRates` | `Harvest.Wood: 1.0` | `Harvest.Stone: 1.0` |
   | `DefaultGatherRate` | 0.15 | 0.15 |
   | `ImpactSounds` | `Harvest.Wood: <axe on tree>` | `Harvest.Stone: <pick on rock>` |

   Leaving `ImpactSounds` empty is fine — every hit falls back to `HitSound`,
   exactly as it sounds today.

**Untagged nodes are not penalised.** `GetGatherRate` returns 1.0 for a node
with no `ResourceType` set, so a corpse being butchered and any node not yet
tagged work at full speed. The penalty applies only when a node says what it is
made of and the tool has no entry for it. Setting `Harvest.Flesh` on a corpse's
harvestable and listing it on the tools is optional tuning, not a fix.

## Deliberately out of scope

Tree regrowth beyond the respawn queue (stump-to-sapling states), crate-specific
respawn behaviour, and save-file persistence of the respawn queue. All three are
additive on top of the above rather than things that need designing into it.
