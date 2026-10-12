# Crafting system

A Rust-style crafting menu on **Q**. The left column lists categories, the middle shows the recipes in the selected one, the right is the detail panel with costs and the Craft button, and the bottom left is the crafting queue. When a rule isn't spelled out here, we do what Rust does.

---

## Behaviour

- **Q** opens and closes the crafting menu. **Tab** while it's open switches to the inventory, and Q while the inventory is open switches to crafting. **Escape** closes it. The hotbar stays visible.
- **Categories** are listed on the left with a recipe count each. **Common** comes first and holds the recipes flagged `bCommon`. The rest are the gameplay tags listed in the catalog, in the order given.
- **Recipe grid.** It shows the recipes in the selected category. Recipes the player can't currently afford are dimmed.
- **Search** ignores the selected category. It matches every recipe whose output item name contains the text, case-insensitive. Clearing the box goes back to the selected category.
- **Detail panel.** It shows the icon, name and description. The top right shows the craft time per unit and the output count per craft. Below that is a "Workbench Level N Required" badge when the level is above zero (displayed only, not enforced). Then comes the ingredient table:

  | Amount | Item Type | Total | Have |
  | --- | --- | --- | --- |
  | per craft | ingredient name | per craft × amount | carried (backpack + hotbar) |

  Under the table are the amount controls: **−**, a number field, **+**, and **>|** (set the amount to the most the player can afford), followed by **Craft**.
- **Queueing.** Pressing Craft takes the *whole* cost from the backpack and hotbar, backpack first, before the entry joins the queue. The craft is all or nothing. Amount N becomes one queue entry that makes N units in turn.
- **Queue panel.** One icon per entry with the units left, and a countdown on the entry being crafted. **Clicking an entry cancels it** and refunds the ingredients for every unit not yet made.
- **Output.** Each finished unit goes into the backpack with a pickup notification. If the backpack is full it goes into the hotbar. If that's full too, it drops at the player's feet in a loot bag.
- **Refunds** follow the same order: backpack, then hotbar, then a loot bag at the player's feet.
- **Death** cancels the whole queue and refunds it into the inventory *before* the death loot bag is filled, so the resources end up in the bag.
- **Pawn destroyed** (logout, travel) stops the timer. The inventory goes with the pawn, so there's nothing to refund into.
- Crafting continues while the menu is closed.

## Not in this pass

- **Workbench enforcement.** `WorkbenchLevel` is stored and shown but not checked.
- **Blueprint unlocks.** Every player knows every recipe.
- **Favourites.**

---

## Data

### `UCraftingRecipe` (`UPrimaryDataAsset`)

| Field | Purpose |
| --- | --- |
| `Output` | `UItemDefinition` produced |
| `OutputQuantity` | items per craft (the "+N") |
| `CraftTime` | seconds per craft |
| `Ingredients` | array of `FCraftingIngredient { Item, Quantity }` |
| `Category` | gameplay tag under `Craft.Category` |
| `bCommon` | also listed under Common |
| `WorkbenchLevel` | shown, not enforced |

### `UCraftingCatalog` (`UPrimaryDataAsset`)

- `Recipes`: an append-only array. Recipes go over the network as an index into it, like `UBuildingCatalog`.
- `Categories`: an array of `FCraftingCategory { Tag, DisplayName }`. The order here is the order of the left column.

### `UItemDefinition`

- A new multi-line `Description` field.

### Gameplay tags

The tags are `Craft.Category.Construction`, `Items`, `Resources`, `Clothing`, `Tools`, `Medical`, `Weapons`, `Ammo` and `Other`. They're added to `DefaultGameplayTags.ini`.

---

## Server: `UCraftingComponent` (on `APlayerCharacter`)

- **`Catalog`** is set on the pawn Blueprint. Every machine loads the same pawn, so the recipe indices agree.
- **`Server_QueueCraft(RecipeIndex, Amount)`:**
  1. Rejects the request if the player is dead, the index is bad, or the queue is at `MaxQueueEntries`.
  2. Clamps the amount to `1..MaxCraftAmount`.
  3. Checks every ingredient across the backpack and hotbar before taking anything, then spends.
- **`Server_CancelCraft(EntryId)`** refunds `Ingredients × UnitsRemaining` and removes the entry. If the head entry was cancelled, the next one starts.
- **The queue** is a `TArray<FCraftingQueueEntry>` holding `EntryId`, `Recipe`, `UnitsRemaining` and `UnitEndTime`. It replicates `COND_OwnerOnly`. `UnitEndTime` is in server world time, so the client counts down against `AGameStateBase::GetServerWorldTimeSeconds()`.
- **One timer** runs for the head unit. When it fires, the output is delivered, `UnitsRemaining` goes down by one, finished entries are removed, and the next unit starts.
- **`CancelAll()`** is called from `APlayerCharacter::OnDeath` before `DropLootBag`.

### Supporting changes on `APlayerCharacter`

- `CountCarriedItem` and `SpendCarriedItem` are general backpack + hotbar versions of the rune helpers. `CountCarriedRunes` and `SpendRunes` now call them.
- `DropItemsAtFeet(stacks)` spawns a loot bag holding overflow. The bag-spawning code is shared with `DropLootBag`.

---

## UI

The C++ base classes are listed here. The `WBP_` layouts are built in the editor.

### `UCraftingWidget` (`WBP_Crafting`)

**Required widgets:**

- `CategoryList` (panel)
- `RecipeGrid` (`UUniformGridPanel`, inside a scroll box)
- `SearchBox` (`UEditableTextBox`)
- `IngredientList` (panel)
- `QueueList` (panel)
- `AmountBox` (`UEditableTextBox`)
- `DecreaseButton`, `IncreaseButton`, `MaxButton`, `CraftButton`

**Optional widgets:**

- `DetailPanel` (hidden when nothing is selected)
- `SelectedIcon`, `SelectedName`, `SelectedDescription`
- `CraftTimeText`, `OutputAmountText`, `WorkbenchText`

**Class defaults:**

- `CategoryWidgetClass`, `RecipeTileClass`, `IngredientRowClass`, `QueueEntryClass`
- `RecipeColumns`
- `CommonCategoryName`
- `UnaffordableOpacity`

**Refresh:** the widget listens to both inventories' `OnSlotChanged` and the component's `OnQueueChanged`, and refreshes on the next tick while visible.

### Child widgets

| Class | Widget names | Role |
| --- | --- | --- |
| `UCraftingCategoryWidget` (`WBP_CraftingCategory`) | `Button`, `NameText`, `CountText` | one category row. `OnSelectionChanged` is a Blueprint event for the highlight |
| `UCraftingRecipeTileWidget` (`WBP_CraftingRecipeTile`) | `Button`, `Icon` | one recipe. Dimmed when unaffordable. `OnSelectionChanged` is a Blueprint event |
| `UCraftingIngredientRowWidget` (`WBP_CraftingIngredientRow`) | `AmountText`, `ItemNameText`, `TotalText`, `HaveText` | one ingredient line. `HaveText` turns red when short |
| `UCraftingQueueEntryWidget` (`WBP_CraftingQueueEntry`) | `Button`, `Icon`, `CountText`, optional `TimeText` | one queue entry. Click cancels it |

### `APlayerCharacterController`

- **`EUIPanel::Crafting`**, plus `ToggleCraftingAction` and `CraftingWidgetClass`.
- **Tab and Q switch** between the inventory and crafting panels.
- **While the search box has focus,** Q, Tab, interact, the hotbar keys and movement are ignored, so typing a search doesn't trigger them.

---

## Editor work (not C++)

- An `IA_ToggleCrafting` action mapped to **Q** in the mapping context, assigned to `ToggleCraftingAction` on the controller Blueprint.
- `WBP_Crafting` and its four child widgets, reparented to the classes above, with `CraftingWidgetClass` set on the controller.
- A `DA_CraftingCatalog` asset (category order plus recipes), assigned to the pawn's Crafting component.
- `DA_Recipe_*` assets.
- Descriptions on the item definitions.
