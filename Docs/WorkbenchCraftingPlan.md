# Workbench crafting — recipes that need a workbench nearby

*2026-11-15*

Enforces `UCraftingRecipe::WorkbenchLevel`, which `CraftingSystemPlan.md` stored
and displayed but left unchecked. A recipe with a level above zero can only be
queued by a player standing within range of a workbench of that level or higher.

---

## Where things stand

- **The workbench exists as a deployable.** `BP_Workbench` (plain actor, one
  static mesh), `DA_Workbench` (catalog index 4), `DA_I_Workbench`. It places,
  replicates and is dormant from spawn. It does nothing yet.
- **Recipes already carry `WorkbenchLevel`.** The detail panel shows
  "Workbench Level N Required" for anything above zero. Nothing reads it on the
  server.
- **Ward stones already solve "which of these is near me?"** Each stone
  registers with `UBuildingSubsystem` in `BeginPlay` on every machine, and
  privilege is answered by a flat loop over that list. A map holds a few hundred
  stones at most, so a list beats a spatial index. Workbenches are the same
  shape of problem at the same scale, so they get the same answer.

---

## Behaviour

| Situation | Result |
| --- | --- |
| Recipe level 0 | Craftable anywhere, as now |
| Recipe level N, a workbench of level ≥ N in range | Craftable |
| Recipe level N, no such workbench in range | Tile dimmed, Craft button disabled, the "Workbench Level N Required" line turns red. A request that gets through anyway is refused by the server |
| Walk away with a workbench craft in the queue | It keeps going. The workbench is checked when the craft is **queued**, not while it runs |
| Workbench destroyed with crafts queued | Same: they keep going |

### Range

- `UWorkbenchComponent::Radius`, default **500 uu (5 m)**, measured as a 3D
  distance from the workbench's origin to the player's. A workbench on the floor
  above does not count from the floor below unless it is genuinely close.
- Per workbench, not global, so a later level 2 or 3 bench can have a larger
  reach without a second setting.

### Levels

- Recipe `WorkbenchLevel` runs **0 to 3**. 0 needs no workbench; 1, 2 and 3
  need a workbench of at least that level in range. The field is clamped to
  that range in the editor.
- `UWorkbenchComponent::Level`, default **1**, clamped 1 to 3. The table we
  have is level 1, so level 2 and 3 recipes stay locked until a bench of that
  level exists (or `BP_Workbench`'s level is raised for testing).
- A higher-level bench satisfies lower-level recipes, as in Rust.

---

## Design

### `UWorkbenchComponent`

A component, not an `AWorkbench` class, for the reason `DeployablesPlan.md`
gives for `UDeployableComponent`: an actor becomes a workbench by carrying it.
`BP_Workbench` stays a plain actor and gains the component; a future campfire
that also works as a cooking station is just another component.

- `Level` and `Radius`, `EditDefaultsOnly`. Neither replicates: both are class
  defaults, so every machine already has the same value.
- `BeginPlay` registers with the subsystem on **every machine**; `EndPlay`
  unregisters. Clients need the list to dim the UI, the server needs it to
  enforce.
- `bool CoversLocation(const FVector&)`.

### Registry

`UBuildingSubsystem` gains `RegisterWorkbench` / `UnregisterWorkbench` and
`GetWorkbenchLevelAt(Location)`: the highest `Level` among workbenches covering
the location, or 0. A `TArray<TWeakObjectPtr<UWorkbenchComponent>>`, beside the
ward stones and for the same reason.

### `UCraftingComponent`

- `GetAvailableWorkbenchLevel()`: asks the subsystem about the owner's location.
- `CanCraftHere(Recipe)`: `Recipe->WorkbenchLevel <= GetAvailableWorkbenchLevel()`.
- `Server_QueueCraft` refuses when `CanCraftHere` is false, before anything is
  spent. This is the only check that matters for cheating; everything on the
  client is display.

### `UCraftingWidget`

- Tiles: dimmed when unaffordable **or** `!CanCraftHere`.
- Craft button: disabled on the same condition.
- `WorkbenchText`: red when the requirement is not met, normal when it is. The
  colours are class defaults on the widget.
- Proximity changes without any inventory or queue event, so while the panel is
  open its tick recomputes the available level every **0.25 s**
  (`WorkbenchCheckInterval`) and repaints only when it changes. A widget only
  ticks while it is shown, so a closed menu costs nothing. Local only; the
  server never polls.
- The "met" colour of `WorkbenchText` is whatever the designer gave it; only
  `WorkbenchMissingColor` is a class default.

### Scale

- Server cost is one loop over the workbench list per craft request. Nothing
  ticks on the server.
- Client cost is the same loop four times a second, only while the crafting
  panel is open.
- No new replicated state and no new RPCs. Late joiners get the workbench
  actors through normal relevancy, and their `BeginPlay` registers them.
- Relevancy limit: a client only knows benches within the actor's net cull
  distance (150 m), far beyond any radius, so the client and server agree.

---

## Build steps

1. `UWorkbenchComponent` (`.h`/`.cpp`) with `Level`, `Radius`, registration
   and `CoversLocation`.
2. Registry and `GetWorkbenchLevelAt` on `UBuildingSubsystem`; clear the list
   with the others on deinitialise.
3. `GetAvailableWorkbenchLevel` / `CanCraftHere` on `UCraftingComponent`, and
   the refusal in `Server_QueueCraft`.
4. Widget: tile dimming, Craft button, `WorkbenchText` colour, 0.25 s
   proximity timer while visible. Update the comment on
   `UCraftingRecipe::WorkbenchLevel`.
5. Build.
6. Editor (MCP): add `UWorkbenchComponent` to `BP_Workbench`; set
   `WorkbenchLevel = 1` on the chosen recipes.
7. PIE as client: recipe refused away from the bench, allowed beside it, UI
   follows as you walk in and out; repeat as listen server host.
8. Update `CraftingSystemPlan.md`'s "Not in this pass" entry to point here.

---

## Not in this pass

- **Workbench levels 2 and 3.** The data supports them; there are no meshes.
- **Crafting the workbench itself.** It comes from the debug grant for now.
  A recipe for it is a data change whenever wanted.
- **Cancelling on leaving range.** Rust-faithful behaviour here is arguable and
  checking at queue time is the simpler rule. Revisit if it feels exploitable.
- **A range indicator** on the ground or HUD.
