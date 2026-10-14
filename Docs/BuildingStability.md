# Stability — Phase 7

Agreed design for structural stability and collapse. `BuildingSystemPlan.md`
sketched this as integer hops from ground; what follows replaces that with a
weighted model, and records why.

---

## What it is

Every piece carries a **stability**: 0 to 100, where 100 is a foundation and 0 is
a piece with nothing holding it up. A piece draws its stability from whichever
neighbour offers the best, minus what that particular joint costs:

```
stability(P) = 100                                        if P is ground
             = max over neighbours N of                   otherwise
                   ( stability(N) - loss(N -> P) )
```

clamped at zero. A piece below `MinStability` is not standing and goes on the
collapse queue.

Foundations are ground unconditionally — the asset's `bCanFreePlace` is the test,
as it is today. A foundation snapped out over a canyon is therefore still 100.
That is deliberate for now: it becomes a placement restriction when the art
lands, not a stability rule.

The shape this is meant to produce, with the numbers as a starting point rather
than a specification:

| Piece | Drawn through | Stability |
| --- | --- | --- |
| Foundation | ground | 100 |
| Wall on that foundation | `Foundation.Edge` | 100 |
| Floor on that wall | `Wall.Top` | 89 |
| Second-storey wall on that floor | `Floor.Edge` | 80 |
| Roof on that wall | `Wall.Top` | 75 |

---

## Why the loss lives on the socket

The obvious place for the number is the piece — "a floor costs 11" — and it does
not survive the table above. A wall on a foundation loses nothing; a wall on a
floor loses nine. Same piece, different cost, so the cost is not a property of
the piece receiving support.

It is a property of the **joint**. So `FBuildSocket` gains a `SupportLoss`, and
the loss of an edge is the loss of the socket that formed it. That puts the
number next to the transform it belongs with, in the asset the author is already
editing, and the debug draw labels sockets already.

It also gives the model its tuning surface for free. Making stone floors span
further is an edit to one socket, not a code change.

### Direction

Support has a direction, and the connection points already encode it. A piece
hangs off a socket **by a mount**, so:

- **The socket owner supports the mount owner**, at that socket's loss.
- **The mount owner does not support the socket owner.** A foundation does not
  lean on the wall standing on it.
- Where two *sockets* coincide — two foundations that came to rest against each
  other, a floor meeting a floor — neither is hanging off the other, so support
  runs **both ways**, each direction costing the loss of the socket that side
  contributed.

That last case is what makes a second-storey wall able to draw from the floor it
stands beside as well as the one it mounted to, which is the behaviour wanted.

Where two pieces touch at several points at once, the **cheapest** joint wins,
which follows from stability being a max.

### Which coincident points form a joint (2026-10-14)

Coincidence alone is not enough. A wall top carries `Wall.Top`, `Wall.Stack` and
`Wall.Roof` sockets on one point, and a floor's `Floor.Edge` sockets land on that
point too. If every coincident pair linked, the cheapest socket at a point would
carry everything touching it, and a roof would draw at the stacked wall's loss.
So `CanConnectionsJoin` decides:

- **Mount and socket:** only if the mount accepts that socket's type. This is the
  joint the piece could actually have hung by.
- **Socket and socket:** only if they are the same type **and** each piece has a
  mount that accepts it. That means two foundations or two floors meeting at a
  `Join`. Their coincident `Edge` sockets carry nothing between them, because
  neither piece could ever have stood on one.
- **Mount and mount:** never. Two pieces hanging from one point hold neither of
  each other up.

---

## Where the numbers go

`FBuildSocket::SupportLoss`, an integer 0–100, authored per socket. Suggested
starting values for the current kit:

| Socket | Loss | Reasoning |
| --- | --- | --- |
| `Build.Socket.Foundation.Edge` | 0 | a wall on a foundation is as solid as the foundation |
| `Build.Socket.Foundation.Join` | 0 | irrelevant while every foundation is ground, but 0 is the honest value |
| `Build.Socket.Foundation.Top` | 0 | a floor resting directly on a foundation |
| `Build.Socket.Wall.Top` | 11 | the first thing that is genuinely cantilevered |
| `Build.Socket.Wall.Side` | 15 | a wall held only by the wall beside it |
| `Build.Socket.Floor.Edge` | 9 | a wall standing on a floor, or floor to floor |

Authored values as of 2026-10-14, now the 3 m kit has roofs:

| Socket | Loss | What draws through it |
| --- | --- | --- |
| `Foundation.Edge` / `Foundation.Join` | 0 | walls on a foundation, foundation to foundation |
| `Wall.Top` | 11 | a floor on a wall |
| `Wall.Stack` | 10 | a wall on a wall |
| `Wall.Roof` | 30 | a roof on a wall |
| `Floor.Edge` | 9 | a wall on a floor |
| `Floor.Join` | 20 | a floor or roof off a floor's edge |
| `SlantedRoof.Top` | 25 | a roof continuing up the slope |

These give a roof on a ground-floor wall 70, then 45 and 20 for the next two
roofs up; a fourth collapses. A floor cantilevered out from a wall reaches four
tiles: 89, 69, 49, 29.

`MinStability` is one project setting, not per piece. Below it, a piece collapses.
A value around 10 leaves the table above comfortable and still kills anything
hanging off the end of a long span.

---

## The algorithm

Event-driven throughout. Nothing about stability ticks, and no pass ever walks
records it was not handed.

### On place

Cheap, and unchanged in character from what is there now. The new piece takes the
best its neighbours offer; then improvements propagate outward while values
actually change. Adding a piece can only ever *raise* stability, so the walk is
monotone and dies out in a hop or two.

If the new piece lands below `MinStability` it is placed anyway and queued for
collapse. Players may build unsupported; it simply does not last, and it does not
refund.

### On destroy

This is the part the current code gets wrong, and the reason for the rewrite.

Removing a piece makes stability *fall*, and `max(neighbour) - loss` reads
neighbours that still hold values derived **through the piece just deleted**. A
foundation under a two-wall stack, removed, makes the two walls read each other
in turn and climb down one step at a time — the same ping-pong the existing hop
version has, where `MaxSupportRelaxations = 20000` is the guard and the walk
simply gives up partway on anything large. A raid is exactly the case that
produces it, and giving up partway leaves pieces standing that should have
fallen.

Three phases instead, one pass, no oscillation:

**1. Invalidate.** The removed piece `P` had stability `Sp`. Flood outward from
its former neighbours, taking a piece `N` into the dirty set `S` when

```
N is not ground   and   stability(N) <= Sp - loss(P -> N)
```

that is, when `N` is no better off than the route through `P` could have made it.
Anything better supported than that did not depend on `P` and is a boundary.
Ground pieces are never invalidated — they are unconditionally 100 and act as
sources. Everything entering `S` has its stability cleared.

**2. Re-seed.** For each piece in `S`, look at its neighbours **outside** `S`,
whose values are still trustworthy, and take the best they offer. Ground pieces
inside the region seed at 100 directly.

**3. Propagate.** Relax outward in order of decreasing stability. Because
stability is a bounded integer, this is a bucket queue — one bucket per value,
0 to 100 — rather than a heap, so each step is O(1) and the pass is linear in the
size of the affected region. Exploration stops once stability would fall below
`MinStability`, since everything past that is collapsing regardless.

Whatever is left unassigned never reached ground. That is the collapse set.

### Cost

For a severed region of *N* pieces at around six neighbours each, this is roughly
`6N` edge visits plus a fixed 101-bucket sweep. The existing relaxation is up to
`100 x 6N` and aborts at twenty thousand steps. On a three thousand piece base
that is tens of microseconds against several milliseconds, and correct instead of
truncated.

The worst case — a foundation removed from under everything — genuinely does
invalidate the structure above it. That is inherent, it is linear, and it happens
once per removal rather than once per piece.

---

## Collapse

The propagation must not destroy anything while it is walking the graph it is
mutating, so the collapse set goes into a queue and is drained afterwards, a
bounded number of pieces per timer step.

Draining is just `RemovePiece`, which already unlinks neighbours, frees the
socket claims and re-runs stability — so the cascade is not special-cased
anywhere. A tower coming down is the queue feeding itself.

Pacing it buys three things at once: no frame spike when something large goes, a
collapse that reads as *falling* rather than vanishing, and a natural ceiling on
what sixty-four players can make the server do at once.

Nothing is refunded and nothing is dropped.

---

## What changes in the code

| File | Change |
| --- | --- |
| `BuildingTypes.h` | `FBuildSocket::SupportLoss` |
| `BuildingPieceRecord.h` | `SupportLevel` becomes `Stability`; `Neighbours` carries a per-edge loss |
| `BuildingSubsystem.h/.cpp` | the three-phase recompute, the collapse queue, the drain timer |
| `BuildingSettings.h` | `MinStability`, `CollapsePerStep`, `CollapseInterval` |
| `BuildingDebugDraw.cpp` | stability and per-edge loss drawn on each piece |

### The record

`Neighbours` stops being a bare list of ids. Each entry carries the id and the
stability lost drawing support **from** that neighbour, resolved once when the
edge is made and never looked up again during a walk:

```
struct FBuildNeighbour
{
    uint32 PieceId;
    uint8  SupportLoss;   // BlockedSupport when this neighbour cannot hold us up
};
```

Eight bytes an entry after padding against four, so the inline six grow from 24
bytes to 48 and a record goes from about eighty bytes to about a hundred. At a
hundred thousand pieces that is roughly two and a half megabytes more, spent to
keep the propagation a flat subtraction with no asset lookups in the inner loop.

The loss is filled in both directions when the edge is linked, because the two
directions genuinely differ: a socket-to-mount edge supports one way only, and
a socket-to-socket edge supports both ways at each side's own cost.

### Semantics inverted

Today 0 is ground and 255 means unsupported. Now 100 is solid and 0 is dead. The
`UnsupportedLevel` sentinel disappears. The field is renamed rather than
repurposed so that nothing reads it the old way by accident.

---

## Order of work

1. `SupportLoss` on the socket; `Stability` and `FBuildNeighbour` on the record;
   edges resolve their loss at link time. Mechanical, and everything rests on it.
2. The three-phase recompute replacing `RecomputeSupport`. The careful one.
3. `MinStability`, the collapse queue and the drain timer. Things start falling
   down here.
4. Placement queues an unsupported piece; the ghost tints to say so.
5. Frame batching, so a rocket volley costs one pass rather than one per piece.

Steps 1 and 2 are behaviour-neutral on their own — support values become correct
and fast, and nothing collapses until 3.

The debug draw grows alongside rather than afterwards. "Why is this 80 and not
89" is the question this system will generate constantly, and the answer is a
per-edge number that is invisible otherwise.

---

## Not in this

- **Terrain under foundations.** Every foundation is ground. Restricting where
  one may be placed is a placement rule for when the art arrives, not a stability
  rule, and nothing here assumes it.
- **Tier affecting stability.** Loss is per socket, so a stone wall currently
  spans exactly as far as a twig one. Making the cost vary by tier is a natural
  extension and is not wanted yet.
- **Decay.** Needs tool cupboards, which is Phase 5.
- **Anything falling as a rigid body.** Collapse destroys in place.
- **Refunds or debris.** Nothing is handed back.
