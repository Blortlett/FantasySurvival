# Slice polish, pass 3: processing arrows and loot quick-move

2026-10-29

Two changes:

1. The campfire and rune altar panels get an arrow between the input and the
   output slots. It is dark while nothing is happening. As each item is
   processed it fills left to right in white, then empties and starts again for
   the next item.
2. Right-clicking a weapon, tool, building plan, hammer or deployable in a loot
   crate or chest sends it to the first free hotbar slot. If the hotbar is
   full, it goes to the inventory.

Not in this pass: processing sounds (the `FireAudio` and `InfusionAudio`
components already play and stop with the fire and altar; they only need
sounds assigned), and fire spells lighting the campfire.

---

## Where things stand

**Campfire.** Lighting the fire starts a looping `CookIntervalSeconds` timer
that runs for as long as the fire burns, whether or not anything is in the
input slot. An item dropped into a fire that is 4.9 s into its cycle cooks
0.1 s later. A bar fed from that timer would appear already part full, so the
timer has to change to count from when an item starts cooking.

**Rune altar.** Pressing Start begins a looping `InfuseIntervalSeconds` timer,
and the altar switches itself off as soon as a whole batch can't be completed.
Here a cycle already lines up with a batch, so the bar can be fed from it
directly.

**Quick-move out of a container.** `Server_QuickMoveItem` tries the inventory
first and then the hotbar, whatever the item is.

---

## How it works

### Processing progress

Each station replicates one float: the server time at which the current item
started, or -1 when nothing is processing (`CookStartTime` on `ACampfire`,
`InfuseStartTime` on `ARuneAltar`). Each client works out the fill itself:

    (GetServerWorldTimeSeconds() - StartTime) / Interval

So the server sends one small update each time an item starts, about every 5 s
per busy station, and never streams a progress value. Containers aren't
dormant, so nothing extra needs flushing. A late joiner gets the current start
time with the rest of the actor and sees the bar part full, as it should be.

**Campfire cooking becomes per item.** The cook timer runs only while the fire
is lit, the input slot holds something with a recipe, and the output has room
for the result. The server checks this again whenever the fire lights or goes
out and whenever one of its slots changes:

- Conditions now hold and nothing is cooking: start the timer and set
  `CookStartTime` to now.
- Conditions no longer hold: clear the timer and set it to -1.
- The same item is still cooking: leave it alone, so topping up the stack
  doesn't restart the bar.

After each cook the next item starts straight away if the conditions still
hold. The burn timer for fuel stays exactly as it is.

**The altar** sets `InfuseStartTime` when it starts and again after each
batch, and sets it to -1 when it stops.

### The arrow

- A new UI material, `M_ProcessArrow`, draws an arrow shape. Its `Percent`
  parameter (0–1) colours the part left of that point `FillColor` (white) and
  the rest `EmptyColor` (dark grey). This is the same approach as
  `M_RadialProgress`.
- `UInventoryWidget` gets an optional `ProcessArrow` image and a virtual
  `GetProcessFraction()`. While the panel is open, it sets `Percent` every
  frame from that fraction. `UCampfireWidget` and `URuneAltarWidget` override
  the fraction to read their station. Any other panel has no arrow and does
  nothing, and a closed panel costs nothing.
- In `WBP_Campfire` and `WBP_RuneAltar` the arrow image goes between the input
  and output slot boxes. I'll add it through the editor MCP; you can resize or
  move it afterwards.

### Loot quick-move

A new item-data hook: `virtual bool PrefersHotbar() const` on
`UItemDefinition`, false by default and true on `UEquippableItemData`. That
covers wands, staffs, tools, weapons, building plans, the hammer and
deployables, and keeps the decision on the item rather than in a `Cast<>`
chain.

In `Server_QuickMoveItem`, taking from a container tries the hotbar first and
then the inventory when the item prefers the hotbar. Everything else still
goes inventory first. `MoveSlotInto` already fills the first empty slot in
order, so "first free hotbar slot" comes for free. A hotbar with no room just
passes the item on to the inventory.

---

## Build steps

1. `PrefersHotbar` on `UItemDefinition` / `UEquippableItemData`, and the
   destination order in `Server_QuickMoveItem`.
2. `ARuneAltar::InfuseStartTime`: replicated, set on start, after each batch,
   and on stop. Add `GetProcessFraction()`.
3. `ACampfire`: per-item cooking driven by slot changes, plus `CookStartTime`
   and `GetProcessFraction()`.
4. The `ProcessArrow` hook on both panels.
5. Build.
6. Through the MCP: create `M_ProcessArrow` and add the arrow image to
   `WBP_Campfire` and `WBP_RuneAltar`.
7. Test with two PIE clients:
   - Both see the same fill on one fire.
   - Adding raw meat to a lit fire starts the bar from empty.
   - A full output stops the bar.
   - The altar's bar wraps once per batch.
   - Right-clicking a wand in a crate puts it on the hotbar, or in the
     inventory when the hotbar is full.

---

## Addendum: one rule for where items land (proposed)

### Where things stand

Items reach a player's backpack or hotbar by four routes, each with its own
rule:

| Route | Called from | Order today |
|---|---|---|
| `GrantItem` | harvesting | backpack only. A full backpack loses the harvest even when the hotbar has room. |
| `StowItem` | crafting output, craft refunds | backpack, then hotbar |
| `Server_QuickMoveItem` from a container | right-click in a chest or crate | hotbar first for held items (pass 3), otherwise backpack first |
| Drag and drop, debug loadout, corpse restore | the player or the game puts it in a named slot | exact slot, no routing |

### The rule

Anything handed to the player without a named slot goes through
`APlayerCharacter::StowItem`, which uses the same order every time:

1. **Top up existing stacks**: same item, not full. Preferred side first,
   then the other side.
2. **Fill empty slots**: preferred side first, then the other side.

The preferred side is the hotbar when `ItemDefinition::PrefersHotbar()` is
true (held items: wands, staffs, tools, weapons, building plans, the hammer,
deployables), and the backpack otherwise.

Topping up first, across both sides, means 20 wood arrives on the wood stack
already on the hotbar rather than starting a new stack in the backpack.

### How it is built

- `UInventoryComponent::AddItem` and `MoveSlotInto` already run in two passes
  (merge, then empty). They each gain an optional argument to run only one of
  those passes, so the player can do merge-both, then empty-both.
- `StowItem(Item, Qty, bAnnounce)` becomes the single way in:
  - it does the two passes above;
  - it shows the pickup notification when `bAnnounce` is set;
  - it returns what didn't fit, as now.
- `GrantItem` is removed. Harvesting calls `StowItem(..., true)` and gains the
  hotbar as overflow.
- Crafting needs no change; it already calls `StowItem`.
- Quick-move out of a container uses the same two passes, through a small
  helper (`GetStowOrder(Item)`) that both share.
- Unchanged:
  - quick-move between your own backpack and hotbar, and into an open
    container, which are explicit "send it to the other side" gestures;
  - drag and drop;
  - the debug loadout;
  - the corpse-bag restore.

This is all server-side and adds no replication.
