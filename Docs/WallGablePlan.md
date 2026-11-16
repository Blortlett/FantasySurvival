# Wall gables

*2026-11-16*

A wall standing in the storey under a slanted roof, on one of the roof's side
edges, shows a triangular gable mesh instead of the full square wall. The
triangle fills the gap under the slope without poking through the roof. The
wall is still `DA_Wall` at the same tier, with the same cost and health. Only
its mesh changes.

---

## Where things stand

- `Tier_One_Wall_Gable`, `Tier_Two_Wall_Gable` and `Tier_three_wall_Gable` are
  in `Content/Georgias_Work/Assets/`. Each is **only the triangle**, with the
  same height, thickness and pivot (bottom centre) as the matching wall mesh.
  The tall post is at mesh +X, so the gable can reuse the tier's `MeshOffset`.
- `DA_Wall` has one mount, at its origin (bottom centre). It accepts
  `Foundation.Edge`, `Wall.Stack` and `Floor.Edge`. Its sockets all sit at the
  top centre (0, 0, 300): `Wall.Top` ×2, `Wall.Stack` and `Wall.Roof` ×2. Its
  tier `MeshOffset` has yaw 90, so the wall runs along the piece's local **Y**.
- `DA_SlantedRoof` has one mount at (-150, 0, 0), its low edge, and one
  `SlantedRoof.Top` socket at (150, 0, 300). It rises along local +X. It has
  nothing on its side edges.
- A wall in a gable position therefore has its origin, and its mount, at the
  roof's side-edge midpoint, roof-local **(0, ±150, 0)**. That is the point the
  two pieces are matched on.
- There are no building saves yet, so nothing has to be persisted.

## Behaviour

| Situation | Wall shows |
| --- | --- |
| No roof has a gable socket at the wall's base | Full wall |
| One roof does | Gable, sloping the way that roof rises |
| Two roofs do (one each side) and they rise the same way | Gable |
| Two roofs do and they rise opposite ways | Full wall. One triangle cannot cover both slopes. |
| A wall stands on this wall's `Wall.Stack` socket | Full wall, whatever the roofs say |
| That top wall is removed | Worked out again, so back to gable if a roof is still there |
| The roof is removed | Worked out again, so back to full wall |
| The wall is upgraded | Same shape, in the new tier's gable mesh |
| The asset's tier has no `GableMesh` (half wall, window, doorway) | Unchanged. Only pieces with gable meshes are ever looked at. |

The rule is that the shape is always **derived from what is standing now**,
never set once when a roof arrives. The order things were built in makes no
difference, and placing, removing, collapsing and (later) loading all reach the
same answer through the same function.

### Matching a roof to a wall

The roof gets two new sockets of a new type, `Build.Socket.SlantedRoof.Gable`,
at (0, ±150, 0). Their yaw is the direction the roof rises (yaw 0, along roof
+X).

These sockets are **inert**. No mount lists the tag, so:

- the placement ghost never offers them as snap points, since
  `PlacementComponent` already skips sockets the held piece's mount does not
  accept;
- `CanConnectionsJoin` never makes them a structural joint, so stability,
  support loss and socket claims are untouched.

They exist only to be found in the connection grid: a wall whose mount point
coincides with one is in a gable position.

### Which way it slopes

The gable is a right triangle, so it has to face the right way. The wall's
tall end is its local +Y (mesh +X under the 90° `MeshOffset` yaw).

- Wall +Y points the way the roof rises (dot > 0): `GableRisingPositiveY`,
  mesh as authored.
- Otherwise: `GableRisingNegativeY`, mesh turned 180° about the piece's Z.
  The wall is symmetric through its own thickness, so the turn lands it in the
  same slot.

That the post is at mesh +X is read from the mesh bounds (it spans -204 to
+239, against ±238 for the full wall). It is the first thing to check in PIE.
If it is backwards, the fix is to swap the two cases in code. No art change is
needed.

### A wall on top cancels the gable

A wall stacked on a gable wall stands above the roof line, so the wall below it
should be full again. This is asked of the position, not of the socket claim. A
mount sitting on this wall's top point and able to join one of its
cancelling sockets counts, whether it got there by `Wall.Stack` or by a
neighbouring floor's edge. A floor beside the gable, hanging off `Wall.Top`,
does not count.

The cancelling socket types are a tag container in `UBuildingSettings`,
`GableCancellingSockets`, defaulting to `Build.Socket.Wall.Stack`.

## Cost at scale

- Work happens only on place and remove: one 27-cell connection-grid scan
  around the changed piece, and a refresh of the few walls it finds. No tick,
  nothing per player. A raid dropping fifty pieces does fifty small scans.
- One `uint8` per record, kept with the runtime caches (derivable, so never
  saved).
- One replicated `uint8` per piece actor. It only changes when a neighbour is
  built or destroyed, and it flushes dormancy the way a tier change does.
  Late joiners and pieces hydrating get it in the initial bunch.

## Build steps

1. **Tag.** Add `Build.Socket.SlantedRoof.Gable` to
   `Config/DefaultGameplayTags.ini`.
2. **Types.** In `BuildingTypes.h`:
   - add `EBuildPieceShape : uint8 { Full, GableRisingPositiveY,
     GableRisingNegativeY }`;
   - add `TObjectPtr<UStaticMesh> GableMesh` to `FBuildingTier`. It is drawn
     with the tier's `MeshOffset` and `Material`, and null means the piece has
     no gable form at that tier.
3. **Settings.** `UBuildingSettings::GableCancellingSockets`
   (`FGameplayTagContainer`, default `Build.Socket.Wall.Stack`), and the gable
   socket tag itself (`GableSocketType`) so the code does not name it.
4. **Record.** `uint8 Shape` on `FBuildingPieceRecord`, in the runtime caches.
5. **Subsystem.**
   - `bool HasGableForm(const FBuildingPieceRecord&)`: any tier of the asset
     has a `GableMesh`.
   - `EBuildPieceShape SolveGableShape(const FBuildingPieceRecord&)`: scans
     the grid at the wall's mount point for gable sockets and reads each one's
     rise direction against the wall's +Y. It then scans at the wall's
     cancelling sockets for a mount that `CanConnectionsJoin` accepts. This is
     a pure function of what is standing.
   - `RefreshGableShape(uint32 _PieceId)`: solves, and if the answer changed,
     writes the record and pushes it to the live actor.
   - `RefreshGablesAround(const FBuildingPieceRecord&)`: collects every piece
     with a connection point coincident with this one's (the scan
     `LinkNeighbours` does, without the join filter) and refreshes those with
     a gable form.
   - `CommitPiece`: solve the new piece's own shape **before** `HydratePiece`,
     so the actor spawns right. Then `RefreshGablesAround` it, which covers a
     roof arriving next to walls and a wall arriving on top of a gable.
   - `RemovePiece`: collect the pieces around it **before** `UnindexConnections`,
     and refresh them after the record and its claims are gone. That covers a
     roof being destroyed and a top wall being removed. Collapses go through
     `RemovePiece`, so they are covered too.
   - `HydratePiece`: pass the record's shape into `InitialiseFromRecord`.
6. **Actor.** On `ABuildingPiece`:
   - `UPROPERTY(ReplicatedUsing = OnRep_PieceState) EBuildPieceShape Shape`;
   - `ApplyShape(EBuildPieceShape)`, which sets it, calls `RefreshVisuals` and
     `FlushNetDormancy`;
   - in `RefreshVisuals`, use `GableMesh` when the shape is a gable and the
     tier has one. For `GableRisingNegativeY`, compose a 180° yaw onto the
     `MeshOffset`.

   `ApplyTier` already calls `RefreshVisuals`, so upgrades pick the right mesh
   for free.
7. **Data (editor).**
   - `DA_SlantedRoof`: add the two gable sockets at (0, 150, 0) and
     (0, -150, 0), yaw 0, type `Build.Socket.SlantedRoof.Gable`, support loss 0.
   - `DA_Wall`: set `GableMesh` on Twig, Wood and Stone to the three
     `*_Wall_Gable` meshes.
8. **Build** with `./Scripts/Build.ps1` and fix everything.
9. **Test** with two PIE clients (Play As Client), then once as listen server:
   - foundation, four walls, roof on one wall's `Wall.Roof`, then stack a wall
     on a side wall: it shows a gable on both clients, sloping with the roof;
   - the same with the roof built from the other side, so it rises the other
     way;
   - stack a wall on the gable: it goes full. Remove that wall: gable again;
   - destroy the roof: full. Rebuild it: gable;
   - upgrade the gable wall twig → wood → stone: gable in each tier's mesh;
   - walk out of hydration range and back: still a gable;
   - join a third client late: it sees the gables.

## Not in this

- **The ghost does not preview the gable.** A wall being placed into a gable
  slot shows as a full wall until it is committed. The client could work it out
  from nearby roof actors later.
- **Snapping to the gable socket.** A wall cannot snap straight onto a roof's
  side; it gets there by `Wall.Stack` or `Floor.Edge`, as now. Allowing it would
  mean the wall hanging off the roof for stability.
- **Sockets on a gable's top.** A gable wall still offers `Wall.Top` and
  `Wall.Roof` at its top centre, which on a triangle is in the air. `Wall.Stack`
  has to stay, since stacking is how a gable is turned back into a wall.
- **Cost and health** stay those of the full wall.
