# Doors and key locks

The rest of Phase 5. `DeployablesPlan.md` covers what free-places on a surface;
this covers the other half of what a hotbar item can put down — things that
snap into the base's own lattice.

---

## A door is a building piece, and interactability has nothing to do with it

The instinct is that a door is interactable and therefore a deployable. That is
the wrong axis, and this project already decided so: interaction is dispatched by
`HitActor->Implements<UInteractionInterface>()` in
`APlayerCharacter::FindInteractable`, on the **actor**. It is why
`UDeployableAsset` deliberately has no `bInteractable` on it. A rug is a
non-interactable deployable and a door is an interactable piece; neither is a
contradiction, because the interface is orthogonal to the category.

What actually separates the two:

| Axis | Piece | Deployable | A door |
| --- | --- | --- | --- |
| Positioning | snaps to a socket | free-places on a surface | must sit in the frame's opening — that *is* a socket |
| Occupancy | `SocketClaims` stops two things in one slot | no such concept | must stop two doors in one frame |
| Tiers | the hammer walks a chain | single tier | single tier, but see below |
| Lifetime | dehydrated when nobody is near | **never dehydrated** | belongs to a base |

Positioning alone nearly settles it. A deployable has no snapping mechanism at
all, so a door-as-deployable means writing socket snapping a second time, for the
category that was defined by not having it.

### The argument that did not exist when the original plan was written

`BuildingSystemPlan.md` reached the same verdict, but for reasons that were all
about the lattice. The strongest argument is now a different one, and it comes
from a decision made *after* that document: **deployables are never dehydrated.**

That was justified by scale — a few hundred deployables on a map, so actor count
is not a constraint. Doors belong to bases. At the 64-player target with hundreds
of bases, doors number in the thousands, and every one would be a permanently
live actor. Putting doors in the deployable bucket breaks the exact assumption
that made never-dehydrating safe.

There is a practical edge too. Pieces route damage through the record via
`DamagePiece`, so health survives dehydration. Deployables carry health on the
record but nothing routes damage into them yet. A door as a piece can be raided
today; a door as a deployable could not be destroyed at all.

### Where the deployable instinct is right

A door has state that is **not derivable** — whether it is open, and whether it
is locked. The piece-record invariant is that parent plus socket regenerates a
piece exactly, and that invariant is what makes dehydration lossless. A door
violates it. This is the same observation that justified never dehydrating
deployables, so the instinct is reading something real; it is the conclusion that
does not follow. The fix is a field, not a category.

Split by how much each matters:

- **Open or closed is not persisted.** A base that rehydrates comes back with its
  doors shut. Not a compromise — a door you left open being shut when you return
  is the better of the two behaviours, and it costs nothing.
- **Locked is persisted**, and it turns out to need no new state at all. See
  below.

---

## The key lock is also a piece, and it needs no new record field

A key lock mounts to a socket on the door. Every argument above applies again
unchanged: it snaps to a socket, only one may occupy that socket, it dies with
the door, and it lives in a base. It is a socket-mounted building piece.

Two things fall out, both of which make this much smaller than it looks.

**It needs no new record state.** `FBuildingPieceRecord::OwnerPlayerId` already
exists — it is written at placement and already drives the per-player piece
budget. Who placed the lock *is* who owns it, so the door asks the subsystem
which piece is on its lock socket, reads that piece's `OwnerPlayerId`, and
compares. No new field, no lock table, no parallel bookkeeping.

**It needs no actor class.** `ABuildingPiece` already renders the mesh of the
tier it was built in. A key lock is a mesh bolted to a door with an owner; it
does nothing, so the default piece actor is exactly right. The lock is pure data
and authoring.

### The lock swings with the door (added 2026-11-15)

The door's Blueprint swings it by rotating `Mesh`, not the actor, so a lock
spawned at its socket on the closed door stayed hanging in the air when the door
opened. The lock is now attached to the door's `Mesh`.

Attachment does not replicate for building pieces, because they have movement
replication off and turning it on for every piece is exactly the cost dormancy
avoids. Instead `ADoorPiece` replicates a `LockActor` reference, and each machine
attaches the lock itself, in `RefreshLockActor` on the server and `OnRep_LockActor`
on clients. The offset is taken against the mesh's **closed** pose (the tier's
`MeshOffset`), so a client that joins while the door is open still puts the lock
in the right place. This assumes the Blueprint's `ClosedRotation` matches that
offset.

Door and lock hydrate in no fixed order, so `HydratePiece` pairs them from
whichever comes up second: a new door looks for a live lock on its lock socket,
and any new piece whose parent is a live door tells that door to look again.

### First-pass limits, stated plainly

`OwnerPlayerId` is `APlayerState::GetPlayerId`, which is **per-session**. A
player who reconnects gets a different id and will not be able to open their own
lock. That is fine for a first pass and unacceptable for release; the fix is a
stable account id, and it is the same fix the piece budget and build privilege
will need, so it wants solving once for all three rather than here.

---

## The real blocker: hydration spawns one actor class for everything

Nothing above is the hard part. This is:

```cpp
ABuildingPiece* Actor = World->SpawnActor<ABuildingPiece>(PieceActorClass, ...);
```

`HydratePiece` spawns the single `PieceActorClass` named in project settings for
every record on the map, and `ABuildingPiece` implements no interfaces. A door
needs its own actor — the interaction interface, a replicated open state, a
swing — and today it would come up as a plain wall that happens to look like a
door.

So `UBuildingPieceAsset` gains an `ActorClassOverride`, soft, null meaning the
settings default. This is **parity rather than novelty**: the deployable path
already loads a per-asset actor class exactly this way. It also unlocks the tool
cupboard, which is the other Phase 5 item and has the same requirement.

### Dormancy

`ABuildingPiece` is spawned `DORM_Initial` and flushes only on damage and tier
change — a base of three thousand pieces should cost the replication graph
nothing while nobody is shooting it. A door opening is a third thing that
changes, so `ADoorPiece` flushes on it. Miss this and the door swings on the
server and stays shut on every client.

---

## Placing a piece from an item

`SetSelectedAsset` already takes a `UPlaceableAsset*` and the solve already
branches on kind, so an item naming a **piece** gets snapping for free. What
changes is small:

- `UDeployableItemData` becomes `UPlaceableItemData`, holding a
  `UPlaceableAsset*` rather than a `UDeployableAsset*`. Core redirects carry the
  existing campfire item across.
- Payment is unified. The building plan places pieces and pays **materials**; an
  item places one piece and costs **the item**. The server decides which by
  looking at what the player is actually holding — never at a flag on the RPC,
  which a client could set to "from the plan" to avoid being charged.

Socket occupancy already enforces the rule that a door must be destroyed before
another goes in the same frame: `PlaceAttached` refuses a claimed socket, and a
lock on a door's lock socket is refused the same way.

---

## Authoring

Two new socket types:

| Tag | On | Taken by |
| --- | --- | --- |
| `Build.Socket.Doorway` | `DA_Doorframe`, at the opening's centre | the door's mount |
| `Build.Socket.Door.Lock` | `DA_Door`, where the lock sits | the key lock's mount |

`DA_Doorframe` currently carries `Foundation.Edge`, `Floor.Edge` and `Wall.Top` —
a wall's connectors — and no doorway socket at all, so this is new authoring
rather than a change.

The mount convention is the one recovered while fixing the triangle foundation
and it has not changed: a **socket** faces outward along its own edge, and a
**mount** carries the yaw of the socket it will mate with. For a door in a frame
the two face each other, so the door's mount carries the doorway socket's yaw
turned by 180°.

### Future-proofing, kept cheap

Double doors and garage doors are wanted eventually and are not built here. The
one decision that costs nothing now and would be expensive later: a wider frame
should offer **the same `Build.Socket.Doorway` type** rather than a new one, so
that what fits a doorway is decided by the piece's own geometry rather than by a
proliferation of socket tags. Nothing else is designed for them.

---

## What is built

| | Work |
| --- | --- |
| 1 | `ActorClassOverride` on `UBuildingPieceAsset`; `HydratePiece` honours it |
| 2 | `GetSocketOccupant` on the subsystem — which piece claims a named socket |
| 3 | `ADoorPiece` — interaction, replicated open state, dormancy flush, lock check |
| 4 | `UPlaceableItemData` and unified payment |
| 5 | The two socket tags |

The key lock is entirely absent from that list, which is the point: it is
`ABuildingPiece` with a mount, an owner it already records, and a mesh.

---

## What this does not cover

1. **Code locks.** Wanted later. They need real new state — a code, and who has
   entered it — and that is the first thing here that will actually want a record
   field.
2. **Removing or picking up a door or lock.** No refunds, no pickup. Destroying
   it is the only way to be rid of one, as with deployables.
3. **Reconnect-stable ownership.** See the first-pass limit above.
4. **Door tiers.** Single tier by decision. The tier chain still exists on the
   asset, so adding sheet and armoured doors later is authoring rather than code.
5. **Open state across dehydration.** Doors come back shut, by decision.
