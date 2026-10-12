# Beds and respawning

A bed is a deployable — it free-places on a surface, rides what it was put on,
and is never dehydrated. `DeployablesPlan.md` already named it as the first one
built in 5a, and its catalog entry and hotbar item were authored then. This is
the actor behind that entry, and the one thing a bed does that no other
deployable does: decide where its owner comes back.

---

## The assignment is two weak pointers, not a table

`ACoopPlayerState` holds a `TWeakObjectPtr<ABed> HomeBed`; `ABed` holds a
`TWeakObjectPtr<ACoopPlayerState> OwningState` back.

The alternative was a `TMap<int32, uint32>` from player id to deployable id,
living on the game mode or the building subsystem. What rules it out is the
number of ways a bed can leave: destroyed by damage, removed through
`RemoveDeployable`, level unload, travel, PIE shutdown, and eventually taken down
with the floor it stands on when 5c lands. A map needs an explicit unregister on
every one of those, and the one that gets missed is a respawn at a bed that is
not there any more.

A weak pointer goes stale on all of them at once, and a stale pointer is exactly
what `Respawn` already reads as "no bed". The fallback needs no bookkeeping of
its own, and no path can forget to run.

`ABed::EndPlay` still clears the player state, but as tidying rather than as
correctness: it is what stops a dead bed's *player state* entry lingering, and it
covers every destruction path in one place because `EndPlay` is what all of them
run through.

### Orphaning, and the guard that makes it safe

Placing a second bed overwrites the pointer and leaves the first standing. That
is the decided behaviour — a player respawns at their latest bed, and an older
one is never reinstated, not even when the latest is destroyed.

The subtlety is that the orphaned bed still points *at the player state*. If its
destruction simply cleared `HomeBed`, an old bed burning down would silently
cancel the new bed's claim. So the clear is `ClearHomeBedIfCurrent`, which
touches the state only when it still names that bed. The failure this prevents is
invisible in testing unless you destroy the beds in the order nobody tries.

---

## Claiming happens once, at placement

`UDeployableComponent::InitialiseFromRecord` now carries the record's
`OwnerPlayerId` and broadcasts `OnPlaced` when it is done. `ABed` subscribes in
`PostInitializeComponents` — which runs during `SpawnActor`, before
`PlaceDeployable` reaches the initialise call — resolves that id to a player state
out of `AGameStateBase::PlayerArray`, and writes itself onto it.

By id rather than by being handed the `APlayerState*` down through
`PlaceDeployable`, because the id is what the record carries and what the save
file will carry after it. Phase 6 restoring a bed has nothing but the id, so
resolving it the same way in both places leaves one lookup to keep correct
instead of two.

The broadcast is fired after the record is in `Deployables` and indexed, so
anything it wakes can already look up the deployable it is being told about.

There is no interaction on the bed and nothing to press. Placing it is claiming
it.

---

## Health, and why deployables route damage the other way round

Nothing routed damage into a deployable before this. The record carried health
and the asset authored it, but no actor ever read either, so "destroy it" — the
only way to be rid of a deployable — did not work. `DeployablesPlan.md` listed
that as the first thing to write in 5c.

It is written on `UDeployableComponent`, so every deployable gets it, and it is
**opt-in by authoring**: the component binds a `UHealthComponent` if the actor has
one and does nothing if it does not. Neither `BP_SharedCrate` nor `BP_Campfire`
carries one today, so neither becomes destroyable by this — which matters for the
chest, where destroying it would take its contents with it and nothing yet
decides what should happen to them.

The direction is the opposite of a building piece's, on purpose:

| | Piece | Deployable |
| --- | --- | --- |
| Live truth | the record | the actor's health component |
| Why | it can be dehydrated mid-raid, so health has to survive the actor | it always has its actor |
| Write-through | `SetRecordHealth`, so damage survives dehydration | `SetDeployableRecordHealth`, so the save sees it |

`MaxHealth` comes from the catalog entry rather than the actor's class defaults,
so durability is one number in one place and two deployables can share a
Blueprint without sharing a health pool.

On death the component calls `RemoveDeployable`, which drops the record and
destroys the actor, so a deployable can never be left standing as a husk with no
record behind it.

---

## Respawning

`APlayerCharacter::Respawn` gains one branch ahead of the player start it already
looked for. The chain is **bed, then player start, then where the body fell**, the
last being the pre-existing behaviour for a level that has neither.

The bed reports where a player's *feet* go; the capsule is positioned by its
middle, so the pawn adds its own half-height. How tall a player is is the pawn's
fact and the bed does not need to know it.

`RespawnPoint` is a scene component on the bed rather than a computed offset, so
the height is authored against the art in the viewport. It defaults to 60 units
up, which is a guess at mattress height and the one thing to check first if a
player comes back inside the bed rather than on it.

The rest of `Respawn` is untouched, and the death screen needs no change at all:
it already calls `RequestRespawn`, which is a payloadless server RPC. The spawn
location is read off the server's own state, so there is nothing a client could
name and nothing to validate.

---

## What this does not cover

1. **Reconnecting.** `HomeBed` hangs off the `APlayerState`, which is destroyed
   on disconnect, and `OwnerPlayerId` is `APlayerState::GetPlayerId`, which is
   per-session. A player who rejoins has a new id and a new state, and their bed
   is gone. This is the same limitation `DoorsAndLocksPlan.md` records for the key
   lock's ownership check and the piece budget; all three want one fix, a stable
   account id, and none of them wants a local workaround in the meantime.
2. **Persistence.** Save and load is Phase 6. The record already carries
   `OwnerPlayerId`, so restoring a bed is reconnecting a weak pointer rather than
   new state.
3. **Seamless travel.** `APlayerState::CopyProperties` would have to carry
   `HomeBed` across. The project does not use seamless travel, so it is not
   overridden.
4. **Sleeping, and anything else a bed might do.** It is not interactable. No
   prompt, no fast-forwarding the night, no sharing a bed with a team-mate.
5. **Beds on floors.** `Server_PlaceDeployable` still passes `InvalidPieceId` as
   the parent, so a bed on a floor does not yet fall with it. That is 5c, and when
   it lands the bed's destruction path already clears the assignment.
6. **Two players on one bed.** Both respawn at the same point and push apart when
   their capsules come back on.

---

## Authoring

| | What |
| --- | --- |
| `BP_Bed` | from `ABed`; mesh set to `Fab/Medieval_Bed/bed`, `RespawnPoint` moved onto the mattress |
| `DA_Bed` | `ActorClass` to `BP_Bed`, `GhostMesh` to the same mesh, footprint and clearance to the bed's real shape, `MaxHealth`, `AllowedSurfaces` |

`DA_Bed` is already in `DA_BuildingCatalog`'s `Deployables` array and `DA_I_Bed`
already names it, so neither needs touching.
