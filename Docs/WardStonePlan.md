# Ward Stone — building privilege

A deployable that does what Rust's Tool Cupboard does: it claims a radius around
itself, and only players on its authorisation list may build inside it.

Decay and upkeep are **not** part of this pass. The stone's slots are plain
storage for now; upkeep consumes them later.

---

## Behaviour

| Situation | Result |
| --- | --- |
| Stone placed | The placer is on the list. Nobody else is. |
| Interact, not on the list | Added to the list. No panel opens. |
| Interact, on the list | The stone's panel opens: slots, **Clear Authorization**, **Deauthorize Me**. |
| Clear Authorization | Everyone is removed, including the clearer. Every open panel on the stone closes. |
| Deauthorize Me | Only the caller is removed. Their panel closes. |
| Stone destroyed | The zone is gone, and so is whatever was in its slots. |

### The zone

- Radius `UBuildingSettings::WardRadius`, default **1000 uu (10 m)**.
- Measured **flat**, ignoring height, like the campfire's warmth. A tower or a
  basement is still inside the zone.

### The privilege rule

A location is **blocked** for a player if *any* ward stone covering it does not
have that player on its list. Where zones overlap, the player needs to be on
every list.

| Privilege | Meaning |
| --- | --- |
| `None` | No ward stone covers the location |
| `Authorized` | Covered, and on every covering stone's list |
| `Blocked` | Covered by at least one stone whose list they are not on |

### What privilege gates

- Placing foundations, attached pieces and deployables. All three go through
  `UPlacementComponent::ServerCanPlace`, so one check there covers them.
- Upgrading a piece (`Server_UpgradePiece`).

Not gated: doors (that is the lock's job), looting, interacting.

### Placing a ward stone

A ward stone may not go where its zone would overlap a stone the placer is not
authorised on. That is, the placement is refused if an unauthorised stone lies
within `2 × WardRadius` (flat). Without this, a raider could plant a stone just
outside a base and block half of it. Any number of stones may be placed within
zones the player is authorised on.

The solve knows it is placing a ward stone because `DA_WardStone` is a
`UWardStoneAsset`, an otherwise empty subclass of `UDeployableAsset`. The
asset's class can be checked without loading the soft `ActorClass`.

---

## Identity

The list is keyed on the player's **Steam ID**:
`APlayerState::GetUniqueId()` turned into a string. In PIE this is the null
subsystem's id, which behaves the same within a session.

`APlayerState::GetPlayerId` is not used here. It is per-session, so a
reconnecting player would lose privilege on their own base.

---

## Architecture

### `AWardStone : AInteractableContainer`

- Built like `ACampfire`: mesh, `UContainerInventoryComponent`, plus a
  `UDeployableComponent` and a `UHealthComponent`.
- `AuthorizedIds : TArray<FString>`, **server only, not replicated.**
- `OnPlaced` (from the deployable component) authorises the placer.
- `OnInteract` authorises the instigator or calls `Super::OnInteract`, which
  opens the panel.
- `SaveAuthorization` / `LoadAuthorization` write and read the list. No
  deployable save path exists yet, so nothing calls them; the save pass wires
  them in. `LoadAuthorization` also pushes the loaded list to players already
  connected.
- Registers with `UBuildingSubsystem` on `BeginPlay` and unregisters on
  `EndPlay`.

### `UBuildingSubsystem`

- `RegisterWardStone` / `UnregisterWardStone`. Keeps a flat list of live stones.
  A few hundred stones on a 64-player map is a cheap linear scan.
- `GetBuildPrivilege(PlayerState, Location) → EBuildPrivilege`, server side,
  checking the real lists.
- `IsWardPlacementBlocked(PlayerState, Location)`, the `2 × WardRadius` overlap
  rule.

If the scan ever shows in a profile, it moves onto the existing chunk grid.

### Client knowledge, without leaking ownership

Replicating each stone's list to everyone would let a cheater see whose base
is whose. Instead:

- `ACoopPlayerState::AuthorizedWardStones`: the stones *this* player is on the
  list of, replicated **owner only**.
- The server keeps it current on authorise, deauthorise, clear and stone
  destruction. It rebuilds it from every stone in `OnSetUniqueId`, the moment
  the player's Steam id becomes known on login.
- The Steam id string comes from `FUniqueNetIdRepl::ToString`, which needs the
  `CoreOnline` module in `CoopSurvival.Build.cs`.
- The client then computes privilege exactly at any point from replicated
  stone positions plus that set. It drives both:
  - **the HUD indicator**, at the player's position
  - **the placement ghost**, at the ghost's position. It goes red with a
    "Building Blocked" reason. The server check stays authoritative.

The same `EBuildPrivilege` computation is shared between the client and server
paths; only the source of "am I on this stone's list" differs.

### UI

- `UWardStoneWidget : UInventoryWidget`, the pattern of `UCampfireWidget`:
  slots plus **Clear Authorization** and **Deauthorize Me**.
- `APlayerCharacterController::Server_ClearWardAuthorization(AWardStone*)` and
  `Server_DeauthorizeWard(AWardStone*)`. Both check that the caller is on the
  list and within reach.
- `UBuildPrivilegeWidget`, bottom right, modelled on `UColdIndicatorWidget`:
  0.25 s refresh, collapsed for `None`, green **Building Privilege** for
  `Authorized`, red **Building Blocked** for `Blocked`. Since 2026-11-15 the red
  line shows only while a building plan or hammer is in hand; the green one
  shows whatever is held (see `BuildRestrictionVolumePlan.md`).

---

## Work split

**C++ (Claude)**

1. `EBuildPrivilege`, `WardRadius` setting
2. `AWardStone`
3. Subsystem registry and privilege queries
4. `ACoopPlayerState::AuthorizedWardStones` and its maintenance, including login rebuild
5. Placement and upgrade gates, the ghost's blocked state
6. Controller RPCs, `UWardStoneWidget`
7. `UBuildPrivilegeWidget` and its HUD hookup

**Editor (user / Unreal-MCP)**

- `BP_WardStone` (mesh, slot count around 6, widget class)
- `DA_WardStone` as a **`WardStoneAsset`** (not a plain `DeployableAsset`),
  appended to the catalog's `Deployables` (append only)
- Ward stone item: a `PlaceableItemData` whose `Placeable` is `DA_WardStone`
- `WBP_WardStone` (slots, `ClearButton`, `DeauthorizeButton`)
- `WBP_BuildPrivilege` (`PrivilegeText`), assigned on the controller

---

## Out of scope

- Decay and upkeep (a later pass; it will consume the stone's slots)
- Locking the stone itself with a code lock
- Gating the hammer's demolish or rotate, which do not exist yet
