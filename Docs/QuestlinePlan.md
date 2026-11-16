# Main questline — from first axe to the dragon

2026-11-16

Reworks `DA_MainQuest` so it teaches the game in order: gather, craft an axe,
craft a pickaxe, build a house, build a workbench, make a wand, kill a rock
golem, make an earth staff, kill the dragon. Killing the dragon wins the game,
and the players can carry on playing afterwards.

The quest system itself (`UQuestComponent`, `UQuestChapter`, `UQuestLine`) stays
as it is. It still observes and never gates. Progress stays shared across the
whole server, which is fine for now. The only additions are two new kinds of
report (pieces placed, creatures killed) and two new options on a goal.

---

## Where things stand

`DA_MainQuest` runs six chapters:

1. Loot the Road: find a pickaxe and an axe in crates
2. Chop Trees: collect 2000 wood
3. Mine Some Rocks: collect 1000 stone and 20 raw rune
4. Craft Building Tools: building plan, hammer, ward stone
5. Build a Base: place the ward stone
6. Explore the Ruins: find a wand or fire staff, craft 20 fire runes

Running off the end brings up `WBP_GameWinScreen`, so the game is "won" by
crafting fire runes.

- The start sends players to loot tools instead of crafting them, and then makes
  them grind 2000 wood and 1000 stone.
- "Build a Base" only asks for the ward stone, so it never teaches building.
- There is no boss at the end.
- The win screen has one button, Exit, which goes back to the main menu. There
  is no way to keep playing.
- `DA_Chapter_Key`, `_Door`, `_PowerLever`, `_GatherMeat` and `_CookMeat` are
  not in the line. The meat chapters are from the rifle era.

What already supports the new line:

- The punch harvests, so wood and stone can be gathered with no tool.
- `DA_R_Axe` and `DA_R_Pickaxe` need no workbench (250 wood + 100 stone each).
- `DA_R_Wand` and `DA_R_StaffEarth` need workbench level 1.
- `BP_Corpse_RockMonster` yields an Earth Gem. `DA_R_StaffEarth` needs one.
- The dragon's corpse yields a Fire Gem and 300 raw rune. The dragon respawns,
  so it is still there for anyone who keeps playing after the win.

What is missing:

- **Nothing reports a building piece being placed.** Item goals can't see
  pieces, because a placed piece is not in anyone's inventory.
- **Nothing reports a creature dying.**
- **An event goal is always "1 of 1".** `FQuestGoal::GetRequired` returns 1 for
  `WorldEvent`, so "place 4 walls" can't be written.
- **An event goal takes one tag.** "Place a floor or a roof" needs two.

---

## The questline

| # | Chapter | Goals | Kind |
|---|---|---|---|
| 1 | First Steps | Collect 250 wood · Collect 100 stone | Item |
| 2 | Your First Axe | Craft an axe | Item |
| 3 | A Pickaxe | Craft a pickaxe | Item |
| 4 | Building Tools | Craft a building plan · a hammer · a ward stone | Item |
| 5 | Build a House | Place your ward stone · Place a foundation · Place 4 walls · Place a door · Place a floor or roof | Event |
| 6 | The Workbench | Place a workbench | Event |
| 7 | Your First Wand | Craft a wand | Item |
| 8 | The Rock Golem | Slay a rock golem · Take its earth gem | Event + Item |
| 9 | The Earth Staff | Craft an earth staff | Item |
| 10 | The Dragon | Slay the dragon | Event |

The chapter 1 counts match the axe recipe, so finishing chapter 1 means the
player can craft the axe. The axe is its own chapter ahead of the pickaxe on
purpose, so players are steered to the axe first.

Chapter 7 asks for no runes, because wands come with runes
(`SlicePolishPass1.md`). A wand looted from a crate also ticks it, which is
fine.

The key, the locked door and the lever stay in the world as an optional side
puzzle, outside the questline. Every placed lever must have `bEndsGameOnPull`
off, otherwise pulling it ends the game.

### Item goals keep their best count

An item goal's count never drops. Crafting the axe spends the wood, but
chapter 1 has already finished by then.

### Event goals only count while their chapter is current

`ReportEvent` ignores a tag that the current chapter isn't waiting for. A
foundation placed during chapter 3 does not count towards chapter 5. That's
acceptable: building the house is the point of chapter 5, and the player will
place more pieces.

The ward stone is the one piece a player might not repeat. Chapter 4 finishes
when they craft it, and chapter 5 starts 2 s later (`ChapterAdvanceDelay`).
Placing it inside that window is unlikely.

---

## Design

### Goal options

`FQuestGoal` gets two changes. Both default to today's behaviour, so the
existing chapters are untouched.

- **`RequiredCount` applies to event goals too.** `GetRequired` returns it for
  both types. `ReportEvent` adds one per report, up to the required count,
  instead of jumping straight to complete. Existing event goals have
  `RequiredCount = 1` (the default), so they still finish on the first report.
- **`AlternateEventTags`**, mirroring `AlternateItems`. A report matching
  `EventTag` or any alternate counts. "Place a floor or roof" is
  `EventTag = Build.Category.Floor`, `AlternateEventTags = { Build.Category.Roof }`.

### Building pieces report their category

`UBuildingSubsystem::CommitPiece` is the shared tail of `PlaceRooted` and
`PlaceAttached`, and nothing else calls it, so loading a base does not report.
When a placement commits, it reports the piece asset's `Category` tag
(`Build.Category.Foundation`, `.Wall`, `.Floor`, `.Roof`, `.Door`) through
`UQuestComponent::ReportQuestEvent`.

This reuses the existing category tags instead of adding a quest tag to every
piece asset. Every wall variant, triangle foundation and gable roof counts with
no asset edits. Upgrades do not report, because they do not go through
`CommitPiece`.

Any doorframe filed under `Build.Category.Wall` counts as a wall, which suits
"place 4 walls". Check which category the doorframe asset uses during the build.

### Deployables report an optional tag

`UDeployableAsset` gets an optional `PlacedEventTag`, reported by
`UBuildingSubsystem::PlaceDeployable` once the actor has spawned. Set it to
`Quest.Event.WorkbenchPlaced` on `DA_Workbench`. The ward stone keeps the tag on
its own actor (`AWardStone::PlacedEventTag`). It works, and moving it is outside
this pass.

### Creatures report their death

- `AAnimalCharacter` gets an optional `DeathEventTag`, reported in
  `HandleServerDeath` (server only). Set on `BP_RockMonster` as
  `Quest.Event.RockGolemSlain`.
- `ADragon` gets the same property, reported in `OnHealthDeath` behind an
  authority check. Set on `BP_Dragon` as `Quest.Event.DragonSlain`.

Any death counts, whoever or whatever caused it. With shared progress there is
no per-player kill credit to work out.

The dragon's tag ticks the last goal of the last chapter, which finishes the
line and brings up the win screen the normal way. The dragon does not call
`CompleteQuestLine` itself, so killing it early (before chapter 10) does not
skip the line.

### Keep playing

`APlayerCharacterController::HideWinScreen()` (BlueprintCallable) hides the
widget and gives input back to the game, the reverse of `ShowWinScreen`.
`WBP_GameWinScreen` gets a **Keep Playing** button next to Exit that calls it.

The quest panel already hides itself when the line finishes, so after this
there is nothing left on screen and play carries on.

### Editable on the asset

`UQuestChapter::Title`, `UQuestChapter::Goals` and `UQuestLine::Chapters` are
`EditAnywhere` rather than `EditDefaultsOnly`, matching the other data assets.
The editor MCP refuses to write `EditDefaultsOnly` properties on an asset
instance, so the chapters could not be authored through it otherwise.

### Scale

Each placement or death makes one `ReportEvent` call. That call walks the
current chapter's few goals and returns. Nothing ticks, and nothing loops over
players. No new replicated state: event counts go into the existing
`FQuestProgress::GoalProgress`.

---

## Build steps

1. **Goal options.** `FQuestGoal`: show `RequiredCount` for both types, add
   `AlternateEventTags`, make `GetRequired` return `RequiredCount` for both.
   `UQuestComponent::ReportEvent`: match alternates and add one per report up
   to the required count.
2. **Gameplay tags.** Add `Quest.Event.WorkbenchPlaced`,
   `Quest.Event.RockGolemSlain` and `Quest.Event.DragonSlain` to
   `DefaultGameplayTags.ini`. Remove `Quest.Event.LeverPulled`'s "Ends the
   game" comment.
3. **Piece reports.** `UBuildingSubsystem::CommitPiece` reports the asset's
   `Category`.
4. **Deployable reports.** `UDeployableAsset::PlacedEventTag`, reported from
   `PlaceDeployable`.
5. **Death reports.** `DeathEventTag` on `AAnimalCharacter` and `ADragon`.
6. **Keep playing.** `APlayerCharacterController::HideWinScreen`.
7. **Build.** These are header changes, so the editor must be closed.
8. **Assets (editor, through MCP once approved):**
   - set `PlacedEventTag` on `DA_Workbench`;
   - set `DeathEventTag` on `BP_RockMonster` and `BP_Dragon`;
   - add the Keep Playing button to `WBP_GameWinScreen`;
   - create the new chapters as `DA_Chapter_*` in `Content/GameState/Quests`
     and set `DA_MainQuest.Chapters` to the 10 above;
   - delete `DA_Chapter_LootRoad`, `_GatherWood`, `_MineRocks`,
     `_ExploreRuins`, `_GatherMeat`, `_CookMeat`, `_Key`, `_Door` and
     `_PowerLever`. `_CraftBuildTools` and `_BuildBase` are reused for
     chapters 4 and 5;
   - check every placed lever has `bEndsGameOnPull` off.
9. **Playtest** as a client and as listen host. Run the whole line with dev
   mode, check that each goal ticks, that the dragon brings up the win screen,
   and that Keep Playing returns to the game.

---

## Not in this pass

- Per-player or per-team quest progress for 64-player servers. Today one party
  covers the whole server, and item goals add up everyone's inventories.
- Quest panel UI changes (removing the icon, minimum width that grows with the
  text). These come next, as their own change.
- Moving the ward stone's placed tag onto its deployable asset.
