# World pickups

2026-10-29

Dropping an item leaves it on the ground as a pickup. Looking at it and
pressing E takes it straight into the player's backpack or hotbar, with no
panel. A wand looks like a wand on the ground. Anything without a mesh of its
own, such as wood and stone, shows as the burlap sack
(`/Game/Fab/Burlap_Bag_Cloth_Sack/dropbag`).

Not in this pass: the death bag. Dying still leaves an `ALootBag` holding the
player's backpack and hotbar slot for slot, opened with E like a chest.

---

## Where things stand

- Every drop spawns an `ALootBag` sized to a few slots, and players open it like
  a chest. That covers:
  - dragging an item out of the inventory (`Server_DropItem`);
  - crafting output and refunds that don't fit (`DropItemsAtFeet`).
- `Server_DropItem` tops up the player's last bag when they're still standing
  near it (`LastDroppedBag`, `DropMergeRadius`). This keeps one player emptying
  their pockets from leaving a dozen actors behind.
- Interaction is a camera trace on `ECC_Visibility` for anything implementing
  `IInteractionInterface`. The server checks reach again, then calls
  `OnInteract`.
- `StowItem` is the single way to hand items to a player, and announces them
  with a pickup notification (SlicePolishPass3).

---

## How it works

### `AItemPickup`

A new actor that implements `IInteractionInterface`. It holds one item type
and a quantity. The quantity can be more than one stack's worth: StowItem
splits it across as many slots as it needs.

**Interact (server).** `StowItem(Item, Quantity, /*announce*/ true)`.
- Everything fits: the pickup is destroyed.
- Not everything fits: the pickup keeps the remainder and stays.

The pickup follows the same routing as everything else: a wand goes to the
first free hotbar slot, and wood tops up the stacks the player already has.

**Looks.**
- One `UStaticMeshComponent` as the root. It blocks the Visibility channel so
  the interact trace finds it, and ignores pawns so nobody trips on loot.
- The mesh comes from the item: `UItemDefinition::GetPickupMesh()`.
- `ItemDef` replicates. Its OnRep sets the mesh on clients, so the mesh itself
  never has to be replicated.

**Where it lands: thrown, as in Rust.**
- The server traces the throw's arc with `PredictProjectilePath`:
  - it starts from just below the player's eyes;
  - the velocity is the view direction × `ThrowSpeed`, plus `ThrowLift`
    upwards;
  - a few degrees of random yaw and ±10% speed keep several drops from landing
    in one pile.
- A throw that hits a wall drops to the floor beneath that point.
- The actor is placed at the landing point straight away.
- The flight is cosmetic. The throw origin, velocity, start time and duration
  replicate once (`COND_InitialOnly`). Each client then flies the *mesh* along
  that arc with a tumble and settles it on the actor. Only the mesh moves, so
  the server's reach check is against the landing spot.
- A late joiner arrives after the landing and sees no flight.
- No physics simulation. Rolling items would need replicated movement on
  every pickup, which is bandwidth we don't want spent on loot.

### Which mesh

New on `UItemDefinition`:
- `TSoftObjectPtr<UStaticMesh> PickupMesh`: optional, for items that want a
  ground mesh different from their hand mesh, or that only have a skeletal
  mesh.
- `FTransform PickupMeshTransform`: lays the mesh flat and sizes it. A wand's
  hand mesh is oriented for the grip, so it will probably need rotating to lie
  on its side.
- `virtual UStaticMesh* GetPickupMesh() const` picks the mesh in this order:
  1. `PickupMesh` if set;
  2. otherwise `UEquippableItemData` falls back to `TPStaticMesh`;
  3. otherwise the sack.

The sack lives in `UInventorySettings::PickupFallbackMesh`, so it's
swappable in Project Settings.

### One pickup per item type

Each dropped stack becomes its own pickup. Dropping more of the same item near
a pickup of that item tops the existing pickup up instead of spawning another.
This replaces `LastDroppedBag`: it's a sphere query within `DropMergeRadius`
for an `AItemPickup` holding the same item.

`DropItemsAtFeet` (crafting overflow) makes one pickup per item type the same
way.

### At 64 players

- **Dormant (`DORM_Initial`).** The pickup only flushes when its quantity
  changes, so a field of loot costs nothing per frame.
- **Late joiners** get the item and quantity in the initial replication.
- **Net cull distance** comes from settings (`PickupNetCullDistance`, default
  about 50 m). Nobody needs to see a sack of wood 300 m away.
- **Lifetime timer** (`PickupLifetime`, default 5 minutes), after which the
  pickup is destroyed so dropped loot can't pile up forever. The timer is
  server side, so there's no Tick.
- **No owner.** Anyone can pick it up, the same as the loot bag.
- **Cost of one pickup:** one reliable server RPC (the existing
  `Server_Interact`) and one actor destroy.

---

## Build steps

1. On `UInventorySettings`, add:
   - `PickupClass`
   - `PickupFallbackMesh`
   - `PickupLifetime`
   - `PickupNetCullDistance`

   Remove `DroppedBagSlots`.
2. On `UItemDefinition`, add `PickupMesh`, `PickupMeshTransform` and
   `GetPickupMesh()`, with the override on `UEquippableItemData`.
3. Write `AItemPickup`: mesh, replicated item and quantity, dormancy, lifetime,
   and `OnInteract`.
4. `APlayerCharacter::SpawnPickup(Item, Quantity)`:
   - places it on the ground in front of the player;
   - merges into a nearby pickup of the same item if there is one.

   `Server_DropItem` and `DropItemsAtFeet` use it. Remove `LastDroppedBag`.
5. Build.
6. Set `PickupFallbackMesh` to the sack in DefaultGame.ini.
   - `PickupClass` is optional: left empty, the native `AItemPickup` is
     spawned. A Blueprint subclass only needs to exist if we want to add
     things like a pickup sound in Blueprint.
   - Set `PickupMeshTransform` on `DA_Wand` / `DA_Staff` so they lie flat,
     once we've seen them on the ground.
7. Test with two PIE clients:
   - drop wood: a sack appears, and both clients see it;
   - drop more wood near it: the same sack grows;
   - press E: the wood stacks into your existing wood;
   - drop a wand: it shows as the wand mesh, and picking it up puts it on the
     hotbar;
   - pick up with a full inventory: the remainder stays on the ground;
   - a late joiner sees existing pickups.
