# Building system — architecture plan

Written 2026-09-16, revised the same day once the target scale was confirmed. A
review of John's chunk-grid proposal and a counter-proposal. No code written yet.
Nothing here is agreed.

## Target

**64-player PvP survival with persistent bases, Rust as the reference point.** Not
the four-player co-op the prototype was built for. That number drives most of what
follows: a populated map is tens of thousands of building pieces rather than
hundreds, and every network entry point is hostile and will be probed.

Runtime mutation of a base is deliberately narrow — **decay** (per-piece health)
and **stability**, with stability recomputed on the event of a piece being added
or removed rather than ticked. Nothing else about a placed base changes on its
own. That constraint is load-bearing: it is what lets a hundred thousand pieces
cost nothing between raids, and several decisions below lean on it.

---

## Verdict on the proposal

Two halves, and they land differently.

**The chunk grid is right.** It is a world partition for deciding what exists as a
live actor — load the bases in the chunks around the player, leave the rest as
data on disk, never walk every foundation on the map. That is the correct use of a
chunk and there is no argument with it. It is explicitly *not* the snap lattice:
the first foundation stays freely placeable at any position and any yaw.

**The foundation-owns-a-list graph is the part to change.** Not into something
bigger — into something smaller. Given that decay and stability are the only
runtime updates a base needs, all either of them wants is each piece's
**neighbours**. No ownership, no root, no per-base identity at all. That model
breaks in four specific places, listed below, and the replacement is one inline
array per piece.

Two things follow from keeping those separate. The chunk should hold plain
**records** rather than actors — that is where the C++ advantage you are after
actually lives. And "what is near here" is two questions, not one: the chunk
answers *what should exist at all*, while the engine's overlap query answers *what
is adjacent to this piece* for snapping and connectivity. Only the first needs
building.

---

## The three problems, separated

### 1. "What is near here" — snapping and placement

**Do not build a chunk grid for this.** `UWorld`'s physics scene is already a
spatial hash, it is already multithreaded, and it is already maintained for you
every time an actor moves. A hand-rolled `TMap<FIntPoint, TArray<...>>` answering
"which building pieces are within 3 metres" is a worse broadphase with a
synchronisation burden you have to remember to honour on every spawn, destroy and
level transition.

The call you want is one `OverlapMultiByChannel` on a dedicated collision channel.
That is it. That is the whole spatial system.

### 2. "What is attached to what" — the adjacency graph

This is the part worth building, and it is not a chunk and not a tree.

### 3. "What is loaded" — chunks and streaming

This is real, but it is a **persistence and streaming concern**, and it arrives in
Phase 5, not Phase 1. More below.

---

## The snap lattice — agreed, and worth writing down anyway

Since the chunk grid is a loading partition and nothing else, placement is never
world-aligned. Spelling that out because it is the one invariant the socket code
must not quietly break.

A foundation is placed at an **arbitrary position and arbitrary yaw** on the
terrain. Every subsequent piece snaps **relative to that foundation**. Two bases
50 metres apart sit on two unrelated lattices, which is also what lets foundations
conform to sloped ground — a world-aligned lattice cannot, without either terracing
the terrain or floating pieces.

Each structure carries its own implicit lattice, defined by whichever foundation
started it. Which chunk a piece falls in has no bearing on where it can go.

### Sockets, not grids

Each buildable asset authors, in local space:

- **Sockets** it *offers* — a square foundation offers four edge sockets and one
  top-face socket; a wall offers a top socket, two side sockets, and (if it is a
  doorway frame) a doorway socket.
- A **mount** it *needs* — the single connector used to work out its transform.
  A wall's mount says "I attach to a `Foundation.Edge` or a `Wall.Top`".

Placement then becomes:

1. Trace from the camera.
2. Overlap-sphere the hit point on the `BuildSocket` channel, gather candidate
   sockets from pieces found.
3. Filter to sockets whose type the held piece's mount accepts.
4. Score by distance to the trace point and angle to the camera, take the best.
5. Ghost snaps to `SocketWorldTransform * MountLocalTransform.Inverse()`.
6. No candidate socket and the piece is a foundation → fall back to free terrain
   placement with a slope check. No candidate and it is not a foundation → red
   ghost, cannot place.

Socket types are `FGameplayTag`s — you already have `DefaultGameplayTags.ini` and
`FGameplayTag` on `UItemDefinition`, so this costs nothing new.

**Snapping and connectivity are different questions.** The mount→socket match
decides *where the piece goes* and is always exactly one connection. *Which pieces
it is structurally attached to* is a separate overlap test run once after
placement, and can return many neighbours. This is the clean answer to your "a
wall touching two foundations — whose list is it on?" — the answer is both, and
that is fine, because the graph is not a tree.

---

## The graph

Not "the root foundation owns a list". That model breaks in four places:

- A wall bridging two foundations has two owners.
- A second foundation snapped to the first is touching something, so by your rule
  it is not a root — it goes on the first foundation's list, and now you have
  foundations owning foundations and the whole base's identity dies with the one
  the player happened to place first.
- Destroy a middle foundation and the base may split in two. A tree cannot
  represent that without a rebuild, so the tree buys you nothing.
- A base straddling a chunk boundary has its root in one chunk and half its
  pieces in another. This will happen immediately and constantly.

### What replaces it — adjacency, and nothing more

The first draft of this document said "connected components": a `FBuildingStructure`
owning a `PieceIds` array, merged on place, flood-filled on destroy. **Drop that.**
Your statement of what a base actually needs at runtime kills it:

> decay (per-piece health), and structural stability — and stability is an event
> update when a piece is added or removed.

Neither needs to know which base a piece belongs to.

- **Decay** is per piece, gated on tool-cupboard coverage. That is a radius test
  against nearby cupboards, not a graph walk. Rust works this way too.
- **Stability** is a propagation outward from ground-supported pieces over *local
  adjacency*. It needs each piece's neighbours. It never needs a component id.

So keep the adjacency and throw away the component. Each record carries its
neighbour ids and that is the entire graph:

```
// On FBuildingPieceRecord. Inline-allocated: a piece has a handful of
// neighbours, and 100k heap allocations for 100k TArrays is not acceptable.
TArray<uint32, TInlineAllocator<6>> Neighbours;
```

What this buys, and it is a lot at 64-player scale:

- **No merge on place.** Placing a piece writes a few neighbour ids. That is it.
- **No flood fill on destroy.** This was the one expensive operation in the plan,
  and during a raid it was the operation running most — fifty pieces dying in a
  few seconds, each triggering a component re-scan over a base of thousands. It
  simply does not exist now.
- **No split bug class.** Component identity that silently goes wrong after a
  partial raid is exactly the kind of bug that surfaces a month later as "my base
  stopped decaying".

The cost is that "select this whole base" becomes a graph walk rather than an
array read. Nothing in the stated requirements asks for that. If a hammer UI
later wants to highlight a connected base, walk the adjacency on demand, on the
server, bounded — it is a UI nicety on one player's screen, not a system.

### Stability, since it is now in scope

Event-driven, as you describe, and it falls straight out of adjacency:

- Each piece caches a `uint8 SupportLevel`. Ground-supported pieces (foundations)
  are 0. Any other piece is `min(neighbour support) + 1`, capped; above the cap it
  is unsupported and collapses.
- **On place**, compute the new piece's level from its neighbours. Done — adding a
  piece can only ever *improve* its neighbours' support, and only if it is lower
  than they are, so propagate outward only while values actually change. Usually
  that terminates in one or two hops.
- **On destroy**, re-derive the levels of the destroyed piece's neighbours and
  propagate outward, again only while values change. Pieces that rise above the
  cap collapse, which recurses — that is the cascade, and it is the behaviour you
  want.

Bounded by the region genuinely affected, not by base size. A wall removed from
the far side of a base touches nothing near the core.

One scale note: a raid destroys pieces in bursts, and each destruction kicks a
propagation. Mark affected pieces dirty and run the propagation once at end of
frame rather than once per destroyed piece — a rocket volley then costs one pass
instead of eight.

---

## Dangling pointers — yes, solved, and it is not the danger you think

The C++ answer first: **a `TObjectPtr` declared inside a `UPROPERTY()` cannot
dangle.** It is visible to the GC, so it either keeps the object alive or is
nulled. Raw memory is never freed underneath you. The footgun is a pointer in a
plain struct or container that is *not* reachable from a `UPROPERTY` — that one
will dangle, and it is easy to write by accident inside a non-UObject manager
class.

But the real hazard in a building system is not a dangling pointer, it is **stale
bookkeeping**: a destroyed piece leaves a hole in its structure's list, and now
"is this structure empty" is wrong forever. Four rules kill the whole class of
problem:

1. **The graph is stored as `uint32` ids, not pointers.** Ids cannot dangle, they
   survive save/load, they survive an actor being streamed out and back, and they
   replicate in four bytes.
2. **Actor pointers are a cache, held as `TWeakObjectPtr`.** Null means "not
   currently spawned", which is a normal state, not an error.
3. **A piece unregisters itself in `EndPlay`, not in whatever destroyed it.**
   `EndPlay` covers `Destroy()`, level unload, travel and PIE shutdown; relying on
   the caller covers only the case you remembered.
4. **Adjacency is symmetric and must be kept so.** A piece removing itself clears
   its id from each of its neighbours' lists as well as dropping its own. A
   one-sided edge is a stability propagation that walks into a piece that no
   longer exists.

Point 1 is the one that matters most, and it is the one that makes streaming safe
later — when a chunk unloads, its actors go away but the graph is untouched,
because the graph never knew about actors.

---

## Reality check on "C++ means no GC problems"

Half true, and worth being honest about before it shapes decisions.

`AActor` and `UObject` are garbage collected in Unreal exactly as in Unity.
Writing the system in C++ does not exempt you. A hundred thousand `ABuilding`
actors would put a hundred thousand objects in front of the mark phase, and the
reachability pass would hurt exactly the way it hurts in Unity. The language is
not what saves you here — the representation is.

What actually wins is **not making every piece an actor**, and this is where C++
genuinely helps, because you can hold the non-actor tier as plain structs:

- **Record tier** — `FBuildingPieceRecord`, a `USTRUCT` in a `TArray`. Not a
  UObject, not GC-traversed, contiguous in memory. This is the save format and
  the authority for persistence.
- **Actor tier** — `ABuildingPiece`, spawned only where it needs collision,
  damage and interaction. This is a view onto the record.

```
FBuildingPieceRecord
    uint32                               PieceId
    uint16                               AssetIndex    // into a registry; an
                                                       // FPrimaryAssetId is two
                                                       // FNames and 16 bytes
    uint8                                Tier          // twig/wood/stone/metal
    uint8                                SupportLevel  // hops from ground
    uint16                               Health        // quantised, not float

    // Placement. A socket-attached piece stores where it hangs, never a
    // transform — the transform is derived from the parent's socket, which is
    // both smaller and unspoofable. Only a free-placed foundation carries one.
    uint32                               ParentId      // INDEX_NONE if rooted
    uint8                                ParentSocket
    FVector, float                        RootLocation, RootYaw  // foundations only

    TArray<uint32, TInlineAllocator<6>>  Neighbours
    TWeakObjectPtr<ABuildingPiece>       LiveActor     // runtime only, never saved
```

Two things that only matter at this scale, both of which the co-op version could
have ignored:

**Derive transforms, do not store them.** A piece attached to a socket is fully
described by its parent and socket index; the world transform is computed by
walking to the root foundation. That shrinks the record, makes saves exactly
reproducible, and — see the next section — means there is no transform field for a
cheating client to put a number into.

**Watch the allocations.** `TArray<uint32> Neighbours` looks innocent and is a
heap allocation per piece. At a hundred thousand pieces that is a hundred thousand
small allocations fragmenting the heap and a pointer chase per neighbour lookup
during every stability pass. `TInlineAllocator<6>` keeps the common case in the
record and in cache.

**This tier is now mandatory, not a seam for later.** The earlier draft suggested
spawning an actor per record and leaving the split as future-proofing. At 64
players that is not available: bounded actor count is the hard constraint, so
records are the authority and hydration is chunk-driven from day one. The saving
grace is that the record *is* the save format, and you need a save system
regardless — `UGameSlotSaveGame` is an empty class today.

---

## Chunks at 64 players: the server holds everything

The earlier draft worried about a base straddling a chunk boundary and being half
loaded, and proposed loading whole structures atomically to avoid computing the
graph over a partial base. At this scale there is a simpler and stronger answer,
and it is what Rust does.

**The server keeps every record resident, always.** Records are not UObjects —
around 40 bytes each, so 100,000 pieces is roughly 4 MB. There is no version of
this game where holding the whole map's building data in server memory is the
constraint. The server's knowledge of the world is therefore never partial, the
adjacency graph is always complete, stability is always correct, and the entire
half-loaded-base problem evaporates. Delete that worry.

What the chunk grid is for, then — and it is doing more work than before, not
less:

- **Actor hydration.** Which records get an `ABuildingPiece` spawned. Only chunks
  near a player, or recently under attack. This is now mandatory rather than an
  optimisation: 100k actors is not a thing you can have, and this is the single
  hard scale constraint in the system.
- **Network relevancy.** Which pieces a given client is told about at all.
- **Save partitioning.** Write dirty chunks, not the whole world.
- **Decay sweeps.** Walk one chunk's records per pass on a slow rotation rather
  than the whole map.

### Replication at this scale

Worth stating because it is where a Rust-like diverges from vanilla UE
replication, and getting it wrong shows up as a server that dies on a full wipe
day.

A building piece is completely static for its entire life except when damaged or
upgraded. That is precisely what **net dormancy** is for. Spawn hydrated pieces
`DORM_Initial`, and `FlushNetDormancy` only when health or tier changes. A base of
three thousand pieces then costs the replication graph nothing at all while
nobody is shooting it.

Pair that with the chunk-driven hydration above so a client is never even sent
pieces it cannot see. If replication load is still a problem later, the next lever
is merging undamaged pieces into instanced static meshes for distant rendering and
keeping actors only for pieces at full-detail range — but do not reach for that
until dormancy has been measured and found wanting.

---

## Hostile clients

At four players this was hygiene. At 64 on a PvP server it is the difference
between a game and a grief tool, so it gets its own section.

### Shape the RPC so cheating is not expressible

The strongest anti-cheat here is not validation, it is an API with no room to lie
in. Do not send a transform. Two placement RPCs, and neither can express an
arbitrary position:

```
Server_PlaceAttached(uint16 AssetIndex, uint32 ParentPieceId, uint8 SocketIndex)
Server_PlaceFoundation(uint16 AssetIndex, FVector_NetQuantize Location, uint8 YawStep)
```

For everything that snaps, the client names a piece and a socket on it, and the
**server derives the transform** from its own copy of that piece. A client cannot
place a wall a hundred metres away or a foot inside a rock, because there is no
field in which to say so. Only free-placed foundations carry a position at all,
and those get the full geometric check.

This is the same discipline the codebase already uses elsewhere — `Server_UseSlot`
takes an index, not an item — so it will not look foreign.

### What the server checks anyway

On every placement, from the server's own state and never from anything the client
asserted:

- **Build privilege.** Is the player authorised in the nearest tool cupboard's
  radius? This is the check that stops players building inside someone else's
  base, and it is the one that will be attacked hardest.
- **Distance and line of sight** from the server's copy of the player's position,
  not a client-supplied one.
- **Socket is free**, exists on that asset, and accepts this piece's mount type.
- **Overlap**, for foundations: terrain slope within tolerance, no intersection
  with world geometry or another piece. Clipping a foundation into a rock to make
  an unraidable base is a standard Rust exploit and it belongs on the checklist
  from the first day, not after someone posts a video.
- **Cost**, checked and deducted **in one atomic server-side step**. A check-then-
  deduct with any gap between them is two placements for one stack's worth of
  materials, and 64 players means someone will find the timing.
- **Rate limit.** A cap on placements per second per player. Without it, a
  scripted client spam-placing pieces is a denial of service against the server's
  stability propagation and the save system at once.
- **Piece budget.** A cap per tool cupboard or per player, so one group cannot
  make the map unplayable with a million twig foundations.

### Never predict the commit

The ghost is a local visual and nothing else. The client does not spawn the real
piece, does not deduct its own materials, and does not play the build sound until
the server confirms — the current `PlaceBuilding` plays the sound before the RPC
even goes out, so a rejected placement still goes *thunk*. Piece ids are allocated
by the server alone.

---

## Deployables: campfires, furnaces, doors

These are three different things and lumping them together will hurt.

- **Doors** are not deployables. A door occupies a *socket* on a doorway frame.
  It is a socket-mounted building piece that happens to be placed from a hotbar
  item instead of the building plan, and it should go through the same snapping
  and the same graph.
- **Campfires and furnaces** are free-placed on ground or on a floor piece. They
  are not structural — they do not carry load and the hammer does not upgrade
  them — but they do need a chunk record for persistence and a **parent piece
  reference**, so that destroying the floor a furnace sits on destroys or drops
  the furnace rather than leaving it hovering.

The unification worth having: **everything placeable is a placeable, and the
differences are data.**

```
UPlaceableAsset  (UPrimaryDataAsset)
  ├── UBuildingPieceAsset   — sockets, mount, tier chain, structural
  └── UDeployableAsset      — surface rule, parent attachment, spawns an actor class
```

One `UPlacementComponent` on the player runs ghost → trace → validate → commit for
both. One networking path, one validation path, one persistence path. This is the
single highest-leverage decision in the document and it is cheap right now,
because `UBuildingComponent` is already 80% of that loop and nothing else depends
on it yet. It also matches the idiom you already use everywhere else — virtual
dispatch on the data asset, as in `UEquippableItemData::UsePrimary`.

---

## What exists today, and what has to change

`ABuilding`, `ABuildingReplicated`, `UBuildableAsset` and `UBuildingComponent` are
a working skeleton. Specific findings:

**Must fix — `UBuildingComponent::PlaceBuilding` validates on the client.** The
overlap check runs locally and then `ServerSpawnBuilding` takes an arbitrary
asset, location and rotation and spawns it unconditionally. A modified client
places any piece anywhere on the map for free. The server has to re-run the whole
check: distance from the player, surface legality, overlap, socket validity, and
resource cost. Client-side validation stays, but only as a UI hint.

**`SelectedBuildingAsset` is `EditDefaultsOnly` and never changes at runtime** —
there is no way to pick a piece yet. That is the building plan's job.

**Placement only accepts `ALandscape`**, so nothing can ever be stacked. The
socket system replaces this entirely.

**The ghost is a full `ABuilding`** — it carries a `UHealthComponent`, juggles
collision profiles, and is spawned in `BeginPlay` on every machine including the
server and other clients. Make it a plain `UStaticMeshComponent` owned by the
placement component, created only when `IsLocallyControlled()`. A ghost that
cannot be damaged or saved is one fewer class of bug. `ABuildingReplicated` then
disappears with it.

**The place sound plays locally before the server confirms**, so a rejected
placement still goes *thunk*.

**`UBuildableAsset` derives from `UDataAsset`, not `UPrimaryDataAsset`** — unlike
`UItemDefinition`. Saving a reference to a building asset needs a stable id, and
`FPrimaryAssetId` is that id. Change the base class before there are assets in the
wild to migrate.

**`UHealthComponent` is reusable as-is** for piece health, and `DamageActor` being
the universal entry point means raiding works the day a piece has health. Tier
upgrades are then `MaxHealth` plus mesh plus material off the tier's asset.

**`SnapRotateAngleIncrement = 5.0f`** stops being meaningful under sockets —
rotation becomes cycling between candidate sockets, or 90° flips for free-placed
foundations.

---

## Level streaming — the answer is "later, separately, and with World Partition"

Three things to know before this becomes a decision.

**Your maps are not World Partition.** There is no `__ExternalActors__` folder for
`L_MainLevel` or `L_BartLevel2`, and `L_BartLevel2` is a 42 MB monolithic map.
Converting is a commandlet run and mostly mechanical, but it gets more painful the
more hand-placed actors accumulate. At the old target this was "not urgent". At a
Rust-scale map it is not really optional — a monolithic level at those dimensions
is unworkable in the editor before it is unworkable at runtime, and a 42 MB map
that several people edit is already a merge hazard. Convert before authoring the
real map, not after.

**Do not hand-roll streaming levels.** World Partition's runtime grid gives you
cells, HLODs and Data Layers without you maintaining a chunk loader. If you build
the manual version first you will throw it away.

**In multiplayer, World Partition server streaming is off by default** — the
server holds the whole static world loaded and only clients stream. Leave it that
way. It is the same posture as keeping every building record resident: the server
knows everything, always, and no authoritative state is ever unloaded underneath
a query. Rust's server holds its whole map too. The cost is server memory, which
is the resource you have most of.

**Therefore: the building chunk and the streaming grid are not the same grid, and
must not be coupled.** Your building chunk is a hydration, relevancy and save
partition — 64 m or 128 m cells, sized so a hydration radius is a handful of
chunks and a dirty-chunk save write is small. World Partition's runtime grid is a
rendering partition tuned for draw distance. They will want different numbers, and
coupling them turns every streaming tweak into a save format migration.

Order of work: building system first, World Partition conversion on its own track
before the real map is authored. Nothing in the building code breaks when the
conversion happens, *provided* the graph is stored as ids rather than pointers.

---

## Phasing

Reordered from the first draft: records and chunks move up, because bounded actor
count is a scale constraint rather than an optimisation.

**Phase 1 — placement and sockets.** `BuildSocket` collision channel. Socket and
mount authoring on `UBuildingPieceAsset`. Ghost moved off `ABuilding` onto the
placement component, local-only, never predicted. The two placement RPCs in their
final shape, with the server deriving every snapped transform. Foundations
free-place on terrain with a slope check. No records, no cost yet. Done when two
clients can snap a wall onto a foundation and a modified client cannot express an
illegal placement.

**Phase 2 — records and adjacency.** `UBuildingSubsystem` owning
`FBuildingPieceRecord` by id, with neighbour lists written on place and cleared on
destroy. Records become the authority; actors become the view, still one per
record at this stage. Server-only and unreplicated. Done when the subsystem's
graph and the spawned actors agree after a hundred random places and destroys.

**Phase 3 — chunks and hydration.** The chunk grid arrives, indexing records for
hydration and relevancy. Actors spawn only for chunks near a player, despawn
behind them, and come up `DORM_Initial` with a flush on damage. This is the phase
that decides whether the game runs at 64 players, so it is worth a synthetic test
— 50,000 generated records and a player driving across the map.

**Phase 4 — building plan and hammer.** Building plan as a `UEquippableItemData`
subclass cycling categories and pieces; hammer upgrades the piece under the cursor
through its tier chain. Resource cost, atomic deduction, rate limiting and the
piece budget all land here.

**Phase 5 — deployables and build privilege.** `UDeployableAsset` through the same
placement component. Campfire and furnace get parent-piece attachment; the door
becomes a socket-mounted piece. `ACampfire` already derives from
`AInteractableContainer`, so nothing about the container half changes. The tool
cupboard arrives here, which is what finally makes build privilege enforceable.

**Phase 6 — persistence.** Per-chunk save payloads, dirty-chunk writes, and a
load path that rebuilds adjacency and derives every transform from the roots. Test
the piece that always breaks: save, restart, load, raid, save again.

**Phase 7 — stability and decay.** Support levels propagated on place and destroy,
collapse cascades, and per-piece decay gated on cupboard coverage. Stability
depends only on adjacency, so it can land any time after Phase 2 if it is more fun
to build than chunk hydration — decay genuinely needs Phase 5 first.

**Separate track — World Partition** conversion, whenever the map starts to hurt.
Nothing above depends on it.

---

## The short version

- Chunks are a hydration and relevancy partition, not a snap lattice. Sockets place
  pieces relative to each base's own freely-placed foundation, at any angle.
- The server holds every record resident — 100k pieces is about 4 MB, so its view
  is never partial and the half-loaded-base problem does not exist.
- Chunks decide which records get an actor. Bounded actor count is the one hard
  scale constraint; everything else is comfortable.
- **Adjacency only — no connected components.** Decay is per piece by cupboard
  radius and stability is a local propagation, so nothing needs to know which base
  a piece belongs to. This deletes merge-on-place and flood-fill-on-destroy
  outright, and the latter was the one operation that ran hottest during a raid.
- Stability is event-driven support levels over that adjacency, propagating only
  while values change, batched to end of frame during a volley.
- The graph holds ids. Ids do not dangle, survive save/load and despawn, and
  replicate in four bytes.
- Records are the authority, actors are the view, transforms are derived from
  parent sockets rather than stored.
- Make cheating inexpressible before validating it: the placement RPC names a
  piece and a socket, never a transform.
- Dormancy, not cleverness, is the first answer to replication load.
- One placement pipeline for building pieces and deployables; differences are data.
- World Partition stays a separate track and blocks nothing.
