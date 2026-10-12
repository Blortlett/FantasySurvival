# Placement clearance — pieces placed inside pieces

Working document for the fix to the socket occupancy hole found while aligning
the sockets with the debug draw. `BuildingSystemBuild.md` remains the build log;
this is the reasoning behind one change to it.

---

## The bug

Place three foundations in an L, then close it into a 2×2 with a fourth. The
fourth snaps to one of the two foundations it ends up touching — say it takes the
north join socket of the foundation to its south. The socket it consumed is
recorded in `SocketClaims`. The socket it merely came to rest against, on the
foundation to its west, is not.

Nothing then stops a fifth foundation being placed on that second socket:

- The client's `IsSocketTakenLocally` looks for a nearby piece whose **used
  mount** sits on the socket. The fourth foundation's used mount is on its south
  edge, not its west, so nothing reports the socket taken and the ghost shows
  green.
- The server's `IsSocketClaimed` is keyed on the piece and socket index that were
  actually consumed, so it agrees.
- `PlaceAttached` has no geometric check at all. `ServerValidateGround` exists
  only on the free-placement path.

The fifth foundation is placed, and its solved transform is the cell the fourth
one is already standing in. Two foundations, one cell.

The same shape of hole lets two walls occupy the seam between joined
foundations, one mounted from each side.

---

## What is *not* wrong: the adjacency graph

Worth recording, because it is the obvious suspect and it is innocent.

The parent link and the structural graph are separate things. `ParentId`,
`ParentSocket` and `MountIndex` exist to re-derive the transform and are
necessarily singular. `Neighbours` is computed independently by `LinkNeighbours`,
which walks the connection grid and links **any** coincident pair of connection
points, socket-to-socket included.

So the fourth foundation does link to both neighbours: its west sockets are
coincident with the western foundation's east sockets, and both records get each
other added symmetrically. The stability pass will walk that correctly. Nothing
about closing an L into a square needs fixing in the graph.

---

## What was decided

A piece is refused if the space it would land in is already occupied by another
piece. The test is:

> the candidate's origin lies inside another piece's clearance box, **or** that
> piece's origin lies inside the candidate's clearance box

with the piece it is attaching to excluded, since attaching to something is
deliberately touching it.

Both directions are needed because the two pieces may be very different sizes: a
small piece placed inside a large one fails the first test, a large one dropped
over a small one fails the second.

The clearance box is `UBuildingPieceAsset::ClearanceExtent`, centred on the
piece's own origin and oriented with it. The field already exists and already
means this; it was simply only ever consulted on the free-placement path.

---

## Two things that were considered and dropped

### Reciprocal socket claiming — dropped, subsumed

The first instinct was to claim both ends: when a piece lands, mark every
coincident socket of the same type on the pieces it touches as claimed too.

It does not survive contact with the geometry. Two coincident sockets of the same
type do not lead to the same place. The west join socket of the fourth foundation
and the east join socket of the western one sit on the same point with opposite
yaws, and a foundation mounting to them lands in **opposite cells** — one on the
fourth foundation, one on the western one. Claiming them as a pair is wrong in one
direction whichever way it is written.

Coincident `Foundation.Edge` sockets are worse: a wall belongs on that seam, and
claiming both ends the moment two foundations join would mean a seam could never
be walled at all.

What the two sockets actually have in common is not the socket, it is where the
*resulting piece* ends up — which is asset-dependent and mount-dependent, and is
therefore a question only the candidate transform can answer. That is the
clearance test. It subsumes the claim fix rather than complementing it, so
building both would mean a second bookkeeping path — claims placed on other
pieces' sockets, released again on removal — that can only ever drift out of step
with the first.

`SocketClaims` keeps its current meaning: *a piece is hanging off this named
socket*. That is true, cheap and exact, and it stays the guard against two pieces
sharing one parent socket.

### A physics box against the meshes — dropped, wrong result

`ServerValidateGround` overlaps a box against the world, and mirroring it here
looks like the obvious move. It cannot work on the attached path.

Two joined foundations touch exactly: the 300-wide slabs meet at the seam, and
the seam is where the wall socket is. A wall placed there overlaps the mesh of
one foundation or the other by construction, whatever its extent, so a mesh
overlap refuses every legitimate seam wall.

`ClearanceExtent` is authored deliberately smaller than the mesh, which is what
makes a comparison between two *extents* work where a comparison against geometry
cannot.

### A note on why the test is point-in-box and not a full box intersection

A proper oriented-box intersection would be the general answer, and it is about
sixty lines of separating-axis code. It is not worth it here, and it is measurably
worse in one respect: it is sensitive to `ClearanceExtent` being authored well on
every piece, and an unauthored piece carrying the 140 × 140 × 20 default would
start refusing legitimate placements.

Point-in-box is insensitive to that. Running the real numbers on the kit in the
setup guide, a wall on a seam clears the adjacent foundation by 10 cm on one test
and 150 cm on the other even with both pieces left on the default extent, while
two pieces sharing a cell are caught by an exact origin match. It buys the fix
without making the fix depend on authoring that has not happened yet.

What it gives up is partial overlaps where neither origin is inside the other's
box. On the attached path every result is lattice-constrained by the sockets it
snapped to, so pieces land either on top of each other or a whole cell apart;
there is no continuum of partial overlaps to catch. Free placement, which does
have that continuum, keeps the full physics box it already had.

---

## What changes

| File | Change |
| --- | --- |
| `BuildingSubsystem.h/.cpp` | `WouldOverlapPlacedPiece`, and the point-in-box helper behind it |
| `BuildingSubsystem.cpp` | `PlaceAttached` refuses a candidate that fails it |
| `PlacementComponent.cpp` | `SolvePlacement` drops a snap that fails it, so the ghost goes red |

The test lives on the subsystem beside `SolveAttachedTransform`, for the reason
that one does: it is asked on the server when committing and on the client when
drawing the ghost, and the two must not be able to disagree.

It is answered from **actors**, not records, which is the one place this departs
from the record-first rule. It is safe here for a reason the rest of the system
cannot rely on: hydration is a square of chunks two cells deep around every
player, a chunk is 128 m, and `MaxBuildDistance` is 5 m. Everything inside a
candidate's clearance box is within a few metres of the player who asked for it
and is therefore hydrated by definition. The same argument the ghost already runs
on, now applied on both sides of the wire.

A broadphase sphere finds the candidates and the box test settles them, so the
cost is one overlap query per placement on the server and one per frame on the
client — the winning candidate only, never the whole socket search.

### Behaviour

- A snap whose piece would land inside another piece is no longer offered. The
  ghost turns red and stays on the player's aim rather than silently snapping to
  a spot the server will refuse.
- A foundation that has a blocked snap falls through to free placement, which is
  the existing behaviour for a foundation with no snap on offer.
- A wall with a blocked snap has nowhere to fall through to, so it stays invalid.

---

## Authoring

`ClearanceExtent` now matters on every piece rather than only on the ones that
free-place, and it is a **half-extent** centred on the piece's origin. A value
that reads like the piece's full size describes a box twice as wide as the
piece, which then refuses every neighbour except the parent.

That is not hypothetical. The kit was authored with the foundation's extent at
400 × 400 × 20 — its full footprint — and the result was that foundations could
only be placed in a straight line. The first piece off a parent was fine, the
parent being exempt; anything perpendicular had a diagonal neighbour 400 away on
both axes, which is inside a 400 half-extent, and was refused. A line was the one
shape whose next piece was 800 away and therefore clear.

For the 400 kit in this project:

| Piece | Extent | Why |
| --- | --- | --- |
| Foundation | 180, 180, 20 | inside the 400 slab, so the seam at ±200 falls outside |
| Floor | 180, 180, 20 | a 400 × 400 slab, as the foundation is |
| Wall | 25, 180, 180 | thin along X; Z under 400, or a wall stacked on `Wall.Top` blocks itself |
| Doorframe | 25, 180, 180 | wall-shaped, and mounts to the sockets the wall does |

The rule is the one the field already had: **smaller than the piece**, and
smaller than half the spacing between neighbours. `building.DebugDrawClearance`
draws the box, which is the quickest way to see a value that is wrong.

---

## What this does not cover

1. **Terrain.** The attached path tests against building pieces only, not against
   world static. A wall snapped into a hillside is still allowed, as it is today.
   Making attached placement respect terrain is a separate decision about how the
   game feels on a slope, and it is not this fix.
2. **Ground support.** Every piece that can free-place still counts as
   ground-supported, so a run of foundations chained out over a canyon reads as
   level 0 and would survive a collapse pass. That belongs to Phase 7 and is
   listed there rather than here.
3. **Socket colour in the debug draw.** A socket that is unusable because the
   space beyond it is occupied still draws green, because it genuinely has no
   piece hanging off it. Two different facts; the ghost going red is the one that
   answers "can I build here".
