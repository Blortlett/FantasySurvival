# Footprint overlap for floors and foundations

2026-10-14

Floors and foundations get a real shape, square or equilateral triangle, and
two of them are refused when those shapes overlap. This replaces the
origin-in-box test (`BuildingPlacementClearance.md`) for that pair of pieces
only. Every other pair keeps the box test it has now.

The same pass fixes the ghost refusing the second floor on a wall top.

---

## Where things stand

`WouldOverlapPlacedPiece` refuses a candidate when its origin is inside another
piece's `ClearanceExtent` box, or the other piece's origin is inside its own.
`BuildingPlacementClearance.md` chose this over a full shape test because, on a
square grid, pieces land either on top of each other or a whole cell apart.

Triangles break that assumption. Squares and triangles together build at
rotations 30° apart, and those overlaps are partial. The case found in testing:
two triangle floors sharing a corner but turned 30° from each other overlap by
about a third. Their origins are about (86.6, 23.2) cm apart, so neither origin is
inside a 67.5 cm box.

No square box works for the triangle floor:

- To catch that overlap, the box has to reach past 86.6 cm along both axes.
- The floor's edge sockets are at z = 0, so a wall standing on a shared edge has
  its origin at the edge midpoint. That is 75 cm off the centre on one axis. Any
  box past 75 cm swallows it and refuses a legitimate wall.

The triangle foundation gets away with a 105 cm box only because its edge
sockets are at z = 150, above the box. Square and triangle pieces mixed together
have the same gap: a triangle can overlap a square partially with neither origin
in the other's box.

Separately, `UPlacementComponent::IsSocketTakenLocally` compares socket
**position and type** only. A wall top offers two `Wall.Top` sockets at the same
point, facing 0° and 180°. Once a floor hangs off one, the ghost reports both
taken, and the second floor is refused even though the server would accept it.
On the data side, walls now stack on `Wall.Stack` and the triangle floor's mounts
face the square floor's way, so those two causes are already gone.

---

## The shape

`UBuildingPieceAsset` gains:

```
UENUM()
enum class EBuildFootprintShape : uint8
{
    None,       // not a slab; uses the origin-in-box test
    Square,
    Triangle    // equilateral, an edge facing local +Y
};

EBuildFootprintShape FootprintShape = EBuildFootprintShape::None;
```

The size comes from the `FootprintExtent` that already exists, which is true
geometry:

- **Square:** half-extents `FootprintExtent.X` × `FootprintExtent.Y`.
- **Triangle:** edge length `2 × FootprintExtent.X`. On the 3 m grid that is 300,
  the same number the square uses. The inradius is `X / √3` (86.6) and the
  vertices are at local angles −90°, 30° and 150°, opposite the edge midpoints the
  sockets are authored at.

Equilateral only, with one fixed orientation, so the triangle needs no further
authoring.

Vertically, the slab spans `origin.Z ± ClearanceExtent.Z`, the same interval the
box test already uses. Floors are ±15, foundations ±135.

## The test

When **both** pieces have a shape:

1. Build each footprint as a 2D polygon in world XY (3 or 4 points), each shrunk
   toward its centre by `UBuildingSettings::FootprintOverlapInset` (new, default
   10 cm). The inset makes pieces that only touch along an edge or at a corner
   pass, since they are 2 × inset apart once shrunk.
2. Refuse if the Z intervals overlap **and** the polygons overlap. The overlap is
   a separating-axis test on each polygon's edge normals, at most 7 axes. With
   one polygon of 3 or 4 points that is about forty lines.

When either piece has no shape, the existing origin-in-box test runs, unchanged.
That covers walls, doorframes, doors, roofs and deployables against anything.

Why not use the shape test for walls too: a wall straddles the seam between two
slabs by design. A full shape test would refuse every seam wall unless every
extent in the kit were re-authored around it. That is the reason
`BuildingPlacementClearance.md` gave, and it still holds for walls.

The broadphase sphere is unchanged. It is already `SocketSearchRadius` (450)
plus the clearance box, larger than any footprint's circumradius (212 for a
3 m square), so every slab whose outline could touch the candidate's is found.
It is still one overlap query per placement on the server, and one per frame
for the ghost.

The server and the ghost call the same `WouldOverlapPlacedPiece`, so they cannot
disagree. That is true today and stays true.

## Socket-taken check on the ghost

`IsSocketTakenLocally` also takes the socket's world rotation. It counts an
occupant only when the occupant's used mount sits on the socket **and faces the
same way** (forward vectors within about 1°). The solve always lines the mount's
frame up with the socket's exactly, so a matching yaw is what distinguishes the
two wall-top sockets.

---

## Multiplayer

No new state, nothing replicated, no new RPCs. The cost is a few dot products
per nearby slab, inside a query that already runs. The footprint shape is
authored data, identical on server and clients.

---

## Build steps

Steps 1–5 are done.

1. `EBuildFootprintShape` (in `BuildingTypes.h`) and `FootprintShape` on
   `UBuildingPieceAsset`, with `GetFootprintPolygon` building the inset outline
   in world XY. `FootprintOverlapInset` on `UBuildingSettings`.
2. `HasSeparatingAxis` and `DoSlabsOverlap` in `BuildingSubsystem.cpp`'s
   anonymous namespace. `WouldOverlapPlacedPiece` takes the shape path when both
   pieces have a shape.
3. `IsSocketTakenLocally` takes the socket's world transform and requires the
   mount to face the same way.
4. `building.DebugDrawClearance` draws the inset outline for a slab, as a prism
   over its height. The box is still drawn, since it still applies against walls.
5. Build. Then, in the editor: set `FootprintShape` on DA_Foundation and DA_Floor
   (Square) and on DA_TriangleFoundation and DA_FloorTriangle (Triangle).
6. Test in PIE as client and as listen server:
   - two triangle floors 30° apart refused;
   - a triangle partly over a square refused;
   - a hexagon of six triangles allowed;
   - walls on every triangle seam allowed;
   - a square and a triangle floor on opposite sides of one wall, both allowed;
   - a wall stacked on a wall with floors on both sides.

---

## Not in this

- Free placement keeps its physics box against world geometry. A triangle
  foundation's terrain check is still square. That is conservative, not wrong.
- Ground sampling under a free-placed triangle foundation still samples the
  square `FootprintExtent`. This also is conservative.

---

## Addendum: slopes (2026-10-14)

The 45° roof (`DA_SlantedRoof`) needed its own shape. Its origin is the cell
centre at the height of the wall top it stands on, so the box test had it the
wrong way round:

- It refused a floor on the same wall tops, a ceiling under the roof, which the
  roof only touches along its low edge.
- It allowed a floor on a half wall stacked on the wall, which cuts through the
  middle of the slope.

What players expect is that the space under a roof is empty. A floor is refused
only where the slope actually passes through it.

### The shape

`EBuildFootprintShape::Slope` has a square outline, the same as `Square`. Its
surface climbs along local +X:

- at the low edge, x = −`FootprintExtent.X`, it is at origin height;
- at the high edge it is `PieceHeight` higher. For the roof that is 300 over a
  300 run.

### The test

**A slope against a level slab:** cut the slope at the slab's mid-height. The
part of the outline lying at that height is a strip across the run. Widen it by
the inset either side, clip it to the inset outline, and compare it with the
slab's outline using the same 2D separating-axis test.

| Slab | Strip | Result |
| --- | --- | --- |
| level with the low edge (a ceiling under the roof) | pinched to nothing at the edge | allowed |
| level with the high edge | pinched to nothing at the edge | allowed |
| halfway up | across the middle of the cell | refused |
| below the low edge or above the high one | none | allowed |
| in the next cell along, at any height | separated | allowed |

**Two slopes:** the origin-in-box test, as before. On the storey lattice two
roofs either share a low edge and an origin, which is refused, or sit a whole
cell or storey apart, which is allowed.

**A slope against a wall or anything else without a shape:** the origin-in-box
test, unchanged. A wall whose top meets the roof's high edge is therefore
allowed. Walls on the cell edges never have their origin inside the roof's box,
and the roof's origin is never inside a wall's.

`PieceHeight` doubles as the rise. A roof never free-places, so the field had no
other meaning on it.

`building.DebugDrawClearance` draws a slope as its sloped surface.

### Data

`DA_SlantedRoof`: `FootprintShape = Slope`. `FootprintExtent` (150, 150) and
`PieceHeight` (300) are already right.
