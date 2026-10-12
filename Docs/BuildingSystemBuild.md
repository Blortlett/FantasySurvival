# Building system — build log

Working document. `BuildingSystemPlan.md` is the agreed architecture and stays as
it is; this is where the build against it is recorded, including the places the
code had to depart from the plan and why.

Phases 1–4 are in the game and working: foundations free-place, walls snap to them and the radial menu drives the selection. Foundation-to-foundation joins and the menu grouping are written but need the asset work described below. The hammer is untested.

---

## Progress

| Phase | State |
| --- | --- |
| 1 — placement and sockets | working in game; foundation joins need authoring |
| 2 — records and adjacency | working in game |
| 3 — chunks and hydration | code complete, untested |
| 4 — plan and hammer | plan working; hammer untested |
| Foundation-to-foundation joins | code complete, needs the asset work below |
| Radial menu grouping | code complete, needs categories on the plan |
| 5 — deployables and build privilege | not started |
| 6 — persistence | not started |
| 7 — stability and decay | support levels computed; nothing collapses yet |

Phases 1 and 2 were built together. They are not separable as the plan implies:
server validation of an attached placement has to resolve the parent piece id
against a record, so the record layer has to exist before the placement RPC can
be written honestly.

---

## What was written

| File | What it is |
| --- | --- |
| `BuildingTypes.h` | `FBuildSocket`, `FBuildMount`, `FBuildingTier`, `FBuildingCost`, the `ECC_Building` channel alias |
| `PlaceableAsset.h` | Base for building pieces and, later, deployables |
| `BuildingPieceAsset.h` | One shape across all its tiers — sockets, mount, tier chain |
| `BuildingCatalog.h` | Append-only array a record's `AssetIndex` points into |
| `BuildingSettings.h` | Project Settings → Game → Building |
| `BuildingPieceRecord.h` | The record and `FBuildConnection`. Not a UObject, not reflected |
| `BuildingSubsystem.h/.cpp` | Records, connection index, chunk index, hydration, support |
| `BuildingPiece.h/.cpp` | The actor view onto a record |
| `PlacementComponent.h/.cpp` | Ghost, socket solve, the two placement RPCs, the upgrade RPC |
| `BuildingDebugDraw.h/.cpp` | `building.DebugDraw`, which draws sockets and mounts in the world |
| `BuildingPlanItemData.h/.cpp` | Held item that puts the ghost up |
| `HammerItemData.h/.cpp` | Held item that walks a piece up its tier chain |

`UHealthComponent` gained `InitialiseHealth`, because a piece's durability comes
from its tier rather than from a class default.

`APlayerCharacter` now carries a `UPlacementComponent` in place of the old
`UBuildingComponent`. The old `ABuilding`, `ABuildingReplicated`,
`UBuildableAsset` and `UBuildingComponent` are left compiled but unused, so the
three existing `DA_` assets in `Content/Buildings` still resolve. They can be
deleted once those assets are re-authored.

`ToggleBuildModeAction` became `CycleBuildPieceAction` — holding the plan is what
placement mode *is*, so there is no mode left to toggle and the key now walks the
piece list. A `PropertyRedirects` entry in `DefaultEngine.ini` preserves whatever
input asset was already assigned to it.

---

## Deviations from the plan

### 1. The server needs its own socket index (new)

The plan says the engine's overlap query is the spatial index and no second one
should be written. That holds for the **client's ghost**, which only ever snaps
to pieces near the player, and those are hydrated by definition — you can only
build within a few metres of yourself.

It does not hold on the **server**, which owns records for the whole map while
hydrating actors only near players. A physics overlap there can only see hydrated
pieces, so a piece placed at the far edge of the hydration radius would compute
its neighbour list against a partially visible world and silently record a wrong
graph. That is the stale-adjacency bug the plan warns about, arriving through the
back door.

So `UBuildingSubsystem` keeps a **connection position hash** —
`TMultiMap<FIntVector, FBuildConnection>` keyed on each socket and mount world
position, bucketed at 25 cm. It answers three questions physics cannot answer for
dehydrated pieces: whether a socket is occupied, which pieces share a connection
point (which *is* the adjacency), and whether the piece a client named really has
that socket.

It indexes points, not geometry, and is consulted only on place, destroy and
validate — never per frame.

### 2. Transforms are cached on the record

The plan stores parent + socket and derives the world transform. Deriving it
means walking to the root foundation on every read, which is deep for a tall base
and happens on every socket query. The record keeps a `WorldTransform` computed at
placement. It is a runtime cache in the same category as `LiveActor` — never
saved, always derivable.

### 3. Tiers carry a mesh offset

`FBuildingTier::MeshOffset` positions the art relative to the piece's origin.
Sockets are authored against the piece, not against the mesh, so a model whose
pivot is in a corner does not drag every socket around with it. It is also what
lets an engine cube stand in for a foundation while the real kit is being made —
see the setup below.

`ABuildingPiece` therefore has a bare `USceneComponent` root with the mesh
attached beneath it, rather than the mesh being the root.

### 4. Orphaned pieces are re-rooted, not destroyed

When a piece is removed, anything that hung off it keeps its position and drops
its parent link rather than being destroyed or left pointing at nothing. It does
**not** become ground-supported by this: support comes from the asset being a
rooted type, not from a record having no parent. A wall orphaned by its
foundation being blown out is left standing with no support level, for the
stability pass to judge once Phase 7 makes collapse real.

### 5. Occupancy moved from points to sockets — *superseded*

The first pass allowed one mount per world point. That came due as soon as
foundations could join: two adjacent foundations put a socket, a socket and a
mount at the same spot, and a wall on the seam between them then had nowhere to
go.

Occupancy is now a fact about a **named socket** — `SocketClaims`, keyed on the
owning piece and the socket index. A foundation edge offers two sockets at the
same position, `Foundation.Edge` for the wall that stands on it and
`Foundation.Join` for the foundation that joins to it, and the two are claimed
independently.

The position hash stays, but only for adjacency. Splitting the two jobs also
took a tolerance out of a correctness path: whether a socket is taken is now
exact rather than a distance comparison.

### 6. Mounts are plural

A wall attaches by one connector. A square foundation has four, one per edge, and
which one is used depends on the direction of approach — so `FBuildMount Mount`
became `TArray<FBuildMount> Mounts` and the record carries a `MountIndex`
alongside its parent and socket. Without it the transform cannot be re-derived on
load, because the same socket yields a different result per mount.

The solve now scores every **(socket × own mount)** pair, and scores it on where
the *piece* lands rather than where the socket is — with several mounts one
socket produces several results, and the one the player wants is the one nearest
their aim.

### 7. Free placement and snapping are separate permissions

`IsRooted()` used to be derived from "the mount accepts nothing", which made the
two mutually exclusive. A foundation has to be both: the first one starts the
lattice on open terrain, every one after snaps to a neighbour. So the asset
carries `bCanFreePlace` and `Mounts` independently, and the solve **prefers a
snap and falls back to free placement**.

`UBuildingPieceAsset::PostLoad` migrates assets authored before this: a piece
whose old mount accepted nothing becomes `bCanFreePlace`, one that accepted
something becomes its own first mount.

Ground support for stability now follows `bCanFreePlace` rather than "has no
parent". A foundation stands on the ground whether it was free-placed or
snapped; a wall orphaned by its foundation being blown out does not become
ground-supported just because its parent link went away.

### 8. The piece actor replicates its mount index

The client's ghost has to know whether a socket is already spoken for, and it
cannot read the server's claim table. It infers one from a neighbour whose *used*
mount both sits at that point and accepts that kind of socket — which needs the
mount index, so `ABuildingPiece` now replicates it. One int on an otherwise
dormant actor.

Checking the socket **type** and not just the position is what keeps a wall
standing on an edge from making the join beside it look taken.


### 9. Costs come out of the backpack only

`ServerTryPayCost` spends from `UInventoryComponent`, not the hotbar. Worth
deciding deliberately later — Rust spends from everywhere.

---

## Two scale bugs found and fixed during the build

Both were written, spotted on re-reading, and fixed. Noting them because they are
the shape of mistake this system invites: an innocent-looking loop that is fine
at four players and fatal at sixty-four.

- **Finding a removed piece's children** scanned every record. A raid dropping
  fifty pieces would have walked a hundred thousand records fifty times. A child's
  mount always sits on its parent's socket, so a child is always a neighbour, and
  the scan is now over the former neighbour list alone.
- **The per-player piece budget** counted owned pieces on demand, on every
  placement attempt. Sixty-four players at eight placements a second against a
  hundred thousand records would have made the anti-abuse check the most expensive
  thing on the server. It is a running tally now.

---

## Authoring foundation-to-foundation joins

Not done yet, and it is the last thing standing between this kit and a 2×2.

The foundation currently joins to its neighbour through its
`Build.Socket.Foundation.Edge` sockets — the ones a wall is meant to stand on.
That works, and it costs a wall: the socket a joining foundation consumes is the
one the seam wall wanted, so a walled seam between two joined foundations cannot
be expressed at all. `Build.Socket.Foundation.Join` exists to separate the two,
and per-socket occupancy is what lets both sit on the same point.

The numbers below are for the **400 × 400** foundation in this project, whose
edge midpoints are at ±200. Earlier revisions of this document used ±150, which
was for a 300 kit and is wrong here.

**Four new sockets**, type `Build.Socket.Foundation.Join`, at the same four edge
positions and outward yaws as the existing `Foundation.Edge` sockets:

| Socket | Location | Yaw |
| --- | --- | --- |
| East edge | (200, 0, 0) | 0 |
| North edge | (0, 200, 0) | 90 |
| West edge | (-200, 0, 0) | 180 |
| South edge | (0, -200, 0) | 270 |

**The four mounts already on the asset** keep their transforms and change only
what they accept: `Build.Socket.Foundation.Edge` becomes
`Build.Socket.Foundation.Join`. Their locations and yaws should read:

| Mount on | Location | Yaw |
| --- | --- | --- |
| West edge | (-200, 0, 0) | 0 |
| East edge | (200, 0, 0) | 180 |
| South edge | (0, -200, 0) | 90 |
| North edge | (0, 200, 0) | 270 |

**The rule behind those yaws, because getting it backwards is the obvious
mistake:** a join mount carries the yaw of the socket it will *mate with*, which
for an edge join is the yaw of the **opposite** edge. The west mount carries the
east socket's yaw.

Author them the other way — mounts pointing outward like sockets — and the new
foundation lands exactly on top of the one it attached to, because both frames
end up facing the same direction instead of into each other. The debug draw
labels the span between a snap and its parent for exactly this: two joined
foundations should read 400 apart.

Also set **`bCanFreePlace` true** on the foundation. Migration sets it for assets
authored before the split, but it is worth confirming rather than assuming.

Nothing changes on the wall. Its mount goes on accepting
`Build.Socket.Foundation.Edge`, which is free again for it once foundations stop
consuming it.

---

## Seeing the sockets and mounts

`building.DebugDraw 1` on the console draws every socket and mount of the pieces
around the player, and of the ghost, so the numbers on an asset can be read
against where they actually land.

| Variable | Default | What it does |
| --- | --- | --- |
| `building.DebugDraw` | 0 | Off, on |
| `building.DebugDrawDistance` | 1500 | How far from the player a piece is still drawn, in cm |
| `building.DebugDrawLabels` | 1 | The text beside each frame |
| `building.DebugDrawClearance` | 1 | The box the placement clearance test works in |

Every frame is an arrow along **+X**, with thin green and blue stubs for Y and
Z, because +X is the axis the convention is about: a socket's points out of the
piece that owns it, and a mount's points back into the socket it will mate with.

| Colour | What it is |
| --- | --- |
| white | the piece's own origin — not the mesh pivot, which sits a `MeshOffset` away |
| green | a free socket |
| red | a socket something is already hanging off |
| yellow | a socket whose occupancy is unknown, which is every socket on a client |
| cyan | a mount |
| blue | the mount the piece actually hangs by |
| magenta | the ghost's origin and its mounts |
| orange | the mount the solve picked, and the line back to the parent |
| amber box | the piece's `ClearanceExtent`, drawn as the half-extent box it is |

Each label carries the local transform in the form it is typed into the asset —
`S0  Foundation.Edge  (150, 0, 0) yaw 0  [free]` — so a frame in the world can be
matched to the field that put it there. Frames stacked on one point, which is
what a foundation edge is by design, each get their own line of label and an
arrow slightly shorter than the one before, leaving the origin and the direction
exact.

The orange line between the ghost and the piece it snapped to is labelled with
how far apart the two origins are. That is the direct readout for the yaw
mistake the join authoring above warns about: two joined foundations should read
300 apart, and a mount authored facing outward like a socket reads nearly 0.

Occupancy colour is only honest where the claims live, so a listen server or
standalone PIE shows green and red while a client shows yellow throughout.

The amber box is the one thing here with no appearance of its own in the game.
`ClearanceExtent` is a half-extent, so a box that looks about twice the size of
the piece is a piece that will refuse its own neighbours, and the only symptom
without the box drawn is a placement being quietly declined where it looks
legal.

The drawing runs off the placement component's tick, which is now kept alive for
a local player whether or not a plan is in hand, so a standing base can be read
with the plan put away. All of it compiles out with the rest of the engine's
debug drawing in shipping.

---

## Placement clearance

The piece that closes an L of foundations into a square consumes one socket and
comes to rest against another, and that second socket stays unclaimed. Nothing
then stopped a further piece being placed on it, inside the one already
standing. `PlaceAttached` and the ghost both ask
`UBuildingSubsystem::WouldOverlapPlacedPiece` before accepting a snap now.

`BuildingPlacementClearance.md` carries the reasoning: why the adjacency graph
was innocent, why reciprocal socket claiming was dropped rather than built
alongside it, and why `ClearanceExtent` now matters on every piece rather than
only on the ones that free-place.

---

## Known gaps

Ordered by how likely each is to bite.

1. **No content exists.** No catalog, no piece assets, no plan or hammer items,
   no ghost materials. Nothing can be placed until the setup below is done.
2. **Nothing persists.** Records live in memory and die with the server. That is
   Phase 6 and it is the single biggest remaining hole.
3. **No build privilege.** Rate limiting and the per-player piece budget are in,
   but with no tool cupboard yet anyone can build anywhere, including inside
   someone else's base. That arrives with Phase 5.
4. **The server does not check that a piece is in the held plan.** It checks the
   piece is in the *catalog*, which is enough while there is one plan offering
   everything. The day a plan gates content — an advanced plan unlocking better
   pieces — that is a free unlock for a modified client. The fix is to read the
   held item server-side in the placement RPC and check membership.
4. **Stability computes but does not collapse.** Support levels propagate
   correctly on place and destroy; no piece falls down yet.
5. **No decay.** Needs cupboards first.
6. **Deployables are not built.** `UPlaceableAsset` exists as the shared base;
   `UDeployableAsset` does not.
7. **Hydration is by chunk square, not radius.** Cheap and coarse. Fine for now;
   worth measuring once there is a real map.

---

## Setup needed before this can be tested

About twenty minutes in the editor. Engine primitives are enough to prove the
system works — the real kit can replace them later without touching any code.

### 1. Piece assets

Right-click → Miscellaneous → Data Asset → `BuildingPieceAsset`.

**DA_Foundation** — origin is the centre of its top face.

- Category: `Build.Category.Foundation`
- Mount: leave `AcceptedSockets` **empty**. That is what makes it rooted and
  free-placeable at any position and any yaw.
- Sockets — four edges plus a top face:

  | Type | Location | Rotation (yaw) |
  | --- | --- | --- |
  | `Build.Socket.Foundation.Edge` | (150, 0, 0) | 0 |
  | `Build.Socket.Foundation.Edge` | (0, 150, 0) | 90 |
  | `Build.Socket.Foundation.Edge` | (-150, 0, 0) | 180 |
  | `Build.Socket.Foundation.Edge` | (0, -150, 0) | 270 |
  | `Build.Socket.Foundation.Top` | (0, 0, 0) | 0 |

- Tiers — add at least two so the hammer has somewhere to go. For each, set Mesh
  to `/Engine/BasicShapes/Cube` and MeshOffset to **location (0, 0, -10), scale
  (3, 3, 0.2)**. That makes a 300 × 300 × 20 slab whose top face sits at the
  piece origin. Tier 0 MaxHealth 100, Tier 1 MaxHealth 500, and give tier 1 a
  cost of a few Wood so the upgrade actually charges.

**DA_Wall** — origin at bottom centre, thickness along X, width along Y.

- Category: `Build.Category.Wall`
- Mount: LocalTransform identity, AcceptedSockets
  `Build.Socket.Foundation.Edge` and `Build.Socket.Wall.Top`.
- Socket: `Build.Socket.Wall.Top` at (0, 0, 300), yaw 0.
- Tiers: Mesh `/Engine/BasicShapes/Cube`, MeshOffset **location (0, 0, 150),
  scale (0.1, 3, 3)** — a 10 × 300 × 300 slab standing on the origin.

The socket convention that makes these line up: **a socket's +X points outward
from the piece it belongs to, and a wall is authored with its width along Y.** A
wall dropped on the +X edge socket then spans that edge rather than cutting
across it.

### 2. Catalog

Data Asset → `BuildingCatalog`. Add DA_Foundation then DA_Wall.

**The order is permanent.** A record names its piece by index into this array, so
reordering it rewrites what every already-placed piece is. Retire a piece by
leaving a null hole, never by closing the gap.

### 3. Project settings

Project Settings → Game → **Building**:

- Catalog → the asset from step 2
- Piece Actor Class → `BuildingPiece` (or a BP subclass of it)
- Ghost Valid / Invalid Material → any two translucent materials.
  `M_BuildingBlueprintOverlay` in `Content/Buildings` will do for one of them.

### 4. Items

Two Data Assets:

- `BuildingPlanItemData` — put DA_Foundation and DA_Wall in its `Pieces` array,
  in the order the cycle key should walk them. Set the equippable mesh fields as
  for any other held item.
- `HammerItemData` — Reach 300 is fine.

Give both to the player on spawn, or drop them in a crate.

### 5. Playing it

- Select the plan on the hotbar → the ghost appears. There is no build-mode key.
- The `CycleBuildPiece` input (whatever `ToggleBuildMode` was bound to) walks the
  piece list.
- `RotateBuilding` spins a free-placed foundation; it does nothing for a piece
  that snapped, since a snapped piece takes its rotation from the socket.
- Primary click places. Select the hammer and click a placed piece to upgrade it.

### 6. What to actually check

In this order, because each depends on the last:

1. A foundation goes down on terrain at an arbitrary angle, and refuses to on a
   steep slope.
2. A wall snaps to a foundation edge and faces along it.
3. A second wall refuses the same edge.
4. A wall snaps to the top of a wall.
5. **Two clients.** Everything above, with a second player watching — and pieces
   appearing correctly for a player who arrives after they were built, which is
   the dormancy path.
6. Walk 200 m away and back. Pieces should despawn and come back identical — that
   is the hydration path, and it is where a wrong neighbour list or a lost health
   value will show up first.
