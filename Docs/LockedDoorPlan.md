# Locked doors in ruins

2026-11-16

A door placed by hand in a level, such as one in a static ruin, that opens for a
player carrying a key. It is **not part of the building system**: it has no
record, no socket and no health, and it is never dehydrated. The building
system's own door is `ADoorPiece`, covered in `DoorsAndLocksPlan.md`.

---

## Where things stand

`ALockedDoor` and `BP_LockedDoor` survived from the original prototype. The C++
rule was sound and is kept unchanged:

- the server checks the interacting player's backpack and hotbar for
  `RequiredKey`, and an unset key means an unlocked door;
- opening is one way and lasts for the session, so nobody needs the key again to
  get back through;
- a locked attempt multicasts so the Blueprint can play a rattle;
- `OpenedEventTag` (`Quest.Event.DoorUnlocked`) is reported last, and nothing
  depends on it.

The Blueprint was the broken half. It still used the old metal door mesh, had no
key set, snapped the mesh to 80° in one frame, and carried an empty Tick node
that made every placed door tick for nothing.

## The key is used up (added 2026-11-16)

Opening takes one `RequiredKey` from the opener with `ConsumeItem`, from the
backpack first and the hotbar only if the backpack has none, so a key held in
hand is taken only when it is the last one. The take happens before the door
opens; if it fails the door stays shut, so it can never open without paying. A
held key that vanishes is dropped from the hand by
`UHotbarComponent::HandleSlotChanged`. Quest item goals keep their high-water
mark, so a "find the key" goal stays ticked after the key is gone.

Every locked door uses up its key. A door that should keep its key would need
a per-door switch, which is not built.

## The mesh

`Ruined_building/Single_door` has the frame and the leaf modelled as one mesh.
The frame is not separated: the whole mesh swings, and the ruin it is placed in
supplies the real frame. The pivot sits on the hinge edge, so turning the mesh
about its own Z axis reads as a swing.

## The swing moves to C++

The Blueprint used to own the movement. It now lives in `ALockedDoor`, because:

- **The collision has to move on a dedicated server.** A Blueprint timeline that
  only exists for looks would leave the server's door shut and the player blocked
  by a door they can see is open.
- **Late joiners.** The server replicates `OpenedAtServerTime` alongside
  `bIsOpen`. A client compares it with `GetServerWorldTimeSeconds` and starts
  the swing however far through it should already be. Someone who joins a minute
  later sees the door open, not swinging.

Tick is off until the door opens and turns itself off when the swing finishes.
`OpenYaw` (default 90°, negative for the other way) and `SwingDuration` (default
1.2 s) are per-door, set on the placed instance, since every ruin door hangs
differently.

`OnDoorStateChanged` stays as a Blueprint event for sound or effects only.

## Networking

Not dormant. A dormant actor has no open channel, so the locked-handle multicast
would not reach anyone. A ruin has one or two of these doors, not the thousands a
base has, so instead the door replicates at 1 Hz and `ForceNetUpdate`s when it
opens. Movement replication is off; every machine swings the mesh itself.

---

## Build steps

1. `ALockedDoor`: replicated `OpenedAtServerTime`, the swing in `Tick`, closed
   pose captured in `PostInitializeComponents`, net settings above.
2. `BP_LockedDoor`: `DoorMesh` set to `Single_door`, `RequiredKey` set to
   `DA_Key`, the snap node and the empty BeginPlay, Overlap and Tick events
   removed.
3. Test: two PIE clients (Play As Client) and Play As Listen Server. Locked with
   no key, opens with the key in the backpack and in the hotbar, swing seen on
   both machines, collision clear on the server.

## Not covered

- Closing the door again, or re-locking it.
- Saving the open state across server restarts.
- Placing it in a ruin. That is level work.
