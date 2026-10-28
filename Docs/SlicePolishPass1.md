# Slice polish, pass 1

2026-10-29

The first pass over Rourke's playtest feedback. Everything here makes a system
that already exists feel better. Nothing adds a new one.

Five items, built in this order:

1. Hold to keep chopping
2. Wands come with runes
3. Rune ammo on the HUD
4. Drag out of the inventory to drop
5. Right-click to quick-move, with a radial timer

Not in this pass: numbers on the hotbar (six slots don't need them), tool hit
effects, campfire and altar progress bars, lighting the campfire with fire
magic, and the harvesting minigame.

---

## Where things stand

- A tool swing is one click, one swing. `UToolItemData::UsePrimary` calls
  `APlayerCharacter::SwingTool`, which already refuses a new swing while the
  last montage is still playing. `UEquippableItemData` already has a
  `HoldPrimary` hook that runs every frame the button is down. Wands use it,
  tools don't.
- Loot crates roll a `ULootTable` into their inventory on first open. A wand
  comes out on its own.
- Spells already cost runes (`UAttackTypeData::CostRune` and `RuneCost`), and
  `APlayerCharacter::CountCarriedRunes` counts them across the backpack and the
  hotbar. Nothing shows the count.
- Slots already drag and drop between inventories (`USlotWidget`,
  `UItemDragDropOperation`). A drag released anywhere that isn't a slot is
  cancelled and nothing happens.
- Right-click does nothing on a slot.
- Armour (`UArmourComponent`, Allan's) equips the item in the active hotbar
  slot. It keeps no slots of its own, doesn't take the item out of the hotbar,
  and has no unequip yet.

---

## 1. Hold to keep chopping

`UToolItemData` overrides `HoldPrimary` to call `SwingTool` again. `SwingTool`
already returns early while the swing montage plays, so holding the button
gives one swing per montage and no more. Releasing the button stops the next
swing from starting. The one already under way still lands.

Every hit still goes through `Server_ToolHit`, so the server's checks are
unchanged. The client can only swing as fast as the montage plays, which is
what a click-spammer gets today.

The hammer is not a `UToolItemData`, so it is unaffected.

---

## 2. Wands come with runes

A wand found in loot comes with a few of the runes its first spell costs.

- `UItemDefinition` gets `AppendLootExtras(TArray<FLootRollResult>&)`. The base
  version adds nothing.
- `UWandItemData` overrides it. It adds `LootRunesMin`–`LootRunesMax` of its
  default spell's `CostRune`. With both at zero, which is the default, it adds
  nothing.
- `ULootTable::RollLoot` asks every rolled item for its extras once the roll is
  done. Extras don't count against `MaxStacks`, so a wand never pushes another
  item out of the chest.

The behaviour lives on the item, not in the loot code. Any other item can bring
something with it the same way later.

Content: set `LootRunesMin`/`Max` on each wand's data asset.

---

## 3. Rune ammo on the HUD

A small panel in the bottom left, showing the rune icon and how many runes the
player carries for the selected spell.

- `URuneAmmoWidget`, made by the controller next to the other HUD widgets. It
  binds `RuneIcon` (Image) and `RuneCountText` (TextBlock).
- It reads the spell the left button would cast (`GetCastAttack(Primary)`),
  takes its `CostRune`, and counts with `CountCarriedRunes`.
- It is collapsed when the item in hand is not a wand, or the spell costs no
  rune.
- It re-reads on a short timer (0.1 s), like the cold warning. The timer runs
  only on the local player's own screen, and the count reads replicated slots,
  so there is no server cost and no RPC. The text and icon are only rewritten
  when they change.

The chat feed is also in the bottom left, so the WBP puts the ammo panel above
it.

---

## 4. Drag out of the inventory to drop

Dropping a dragged stack anywhere on screen that isn't a panel puts it on the
ground in a loot bag.

**Telling "on the ground" from "cancelled".** A drag released over nothing is
cancelled, and so is a drag the player escapes out of. They look the same from
inside the drag, so a cancel can't be what drops the item. Instead, a
full-screen, invisible `UWorldDropZoneWidget` sits in the viewport below the
hotbar and the inventory, and is only hit-testable while an inventory panel is
open. A drop that lands on it is a drop on the world. Drops over the hotbar and
the inventory slots never reach it, because those are above it.

The inventory panels' backgrounds have to be `Visible` (hit-testable) for this to
work. Otherwise a drop over a panel's background falls through to the zone. To
make that safe, `UInventoryWidget` swallows any item drop that reaches it
without landing on a slot.

**The server side.** `APlayerCharacter::Server_DropItem(Inventory, Slot)`:

- accepts the player's own backpack or hotbar, or a container the player has
  open (`CanBeAccessedBy`);
- takes the whole stack out of the slot;
- puts it in a loot bag at the player's feet.

To stop 64 players filling the map with bags, a drop goes into a bag the same
player dropped within `DropMergeRadius` if that bag has room. Otherwise it
makes a new bag with `DroppedBagSlots` slots. Dropped bags use the same
lifetime and empty-and-closed cleanup as death bags.

Tunables live in a new `UInventorySettings` (Project Settings → Game →
Inventory): `DroppedBagSlots` (default 12) and `DropMergeRadius` (default
300 uu).

Not in this pass: dropping half a stack, dropping one item, or a dropped item
showing its own mesh in the world.

---

## 5. Right-click to quick-move

Right-clicking an item starts a short countdown, drawn over the slot as a ring
that empties smoothly from a full circle to nothing. When the countdown
finishes, the item moves.

### Where the item goes

| Panel open | Item is in | Goes to |
| --- | --- | --- |
| A container | backpack or hotbar | the container |
| A container | the container | backpack, then hotbar if the backpack is full |
| Inventory only | backpack, armour | worn (see below) |
| Inventory only | backpack, anything else | hotbar |
| Inventory only | hotbar | backpack |

Inside a container, the item goes to the first slot that will take it
(`CanAcceptItemInSlot`), so a log right-clicked into a campfire finds the fuel
slot on its own. Existing stacks of the same item are filled before empty
slots are used.

**Armour is pending.** Armour has no slots to move into yet (see "Where things
stand"). Until it does, right-clicking armour treats it like any other item and
moves it to the hotbar.

### The countdown

- Client only. Nothing is sent until the countdown finishes, and then it is one
  RPC: `Server_QuickMoveItem(Inventory, Slot, ExpectedItem)`.
- The countdown is cancelled when the panel closes, when the slot's item
  changes or empties, or when the same slot is right-clicked again. Several
  slots can count down at once.
- The server works out the destination itself from its own state: which
  container the player really has open, and what the slots really hold. It
  refuses the move if the slot no longer holds `ExpectedItem`, so a slot that
  changed in flight doesn't move the wrong thing.
- `UInventorySettings::QuickMoveSeconds`, default 0.5 s.

### The ring

- `USlotWidget` binds an optional `QuickMoveRing` image. Its material has a
  scalar parameter `Percent`, from 1 (full circle) down to 0.
- The slot reads its progress from the countdown every frame, but only while
  it has one running.
- Content: one radial material (`M_RadialProgress`) and the image added to
  `WBP_Slot`.

The countdowns live in a `UQuickMoveComponent` on the controller, so every
panel's slots share them and closing any panel can cancel them all.

---

## Build steps

1. `UToolItemData::HoldPrimary`.
2. `AppendLootExtras` on `UItemDefinition` and `UWandItemData`, called from
   `ULootTable::RollLoot`. Set the rune ranges on the wands.
3. `URuneAmmoWidget`, made by the controller. Build its WBP and set the class on
   the controller Blueprint.
4. `UInventorySettings`, `UWorldDropZoneWidget`, the drop handling in
   `UInventoryWidget`, `APlayerCharacter::Server_DropItem` and the bag merge.
   Check the panel backgrounds are `Visible`.
5. `UQuickMoveComponent`, right-click on `USlotWidget`,
   `Server_QuickMoveItem`, and the ring. Build the material and add the image
   to `WBP_Slot`.
6. Test with two PIE clients (Play As Client) and as a listen server host:
   chop, loot a wand, cast until out of runes, drop things, quick-move into a
   chest and a campfire, and close the panel mid-countdown.
