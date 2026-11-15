# Building health HUD

*2026-11-15*

A small panel at the top middle of the screen that shows the name and health of
the building piece the player is looking at, such as "Stone Wall" with a bar
and "450 / 500".

---

## Where things stand

- `ABuildingPiece` carries a `UHealthComponent`. `Health` and `MaxHealth` both
  replicate, and the piece calls `FlushNetDormancy()` on every hit and every tier
  change. Any client that can see a piece already has its current health, so the
  panel needs no new replication and no RPCs.
- The piece's name comes from its asset (`UPlaceableAsset::DisplayName`, such as
  "Wall"), and the tier's name from `FBuildingTier::DisplayName`, such as
  "Stone". The panel joins them: "Stone Wall". If the tier has no name, it shows
  the piece name alone.
- `UBuildPrivilegeWidget` is the model to follow: a C++ widget the player
  controller creates for the whole session, refreshed on a timer and collapsed
  while it has nothing to say.

## Behaviour

| Situation | Result |
| --- | --- |
| Hammer in hand, looking at a building piece within range | Panel shows name, bar and numbers |
| Anything other than a hammer in hand (building plan included) | Panel collapsed |
| Looking at anything else, or nothing | Panel collapsed |
| A menu panel is open, or the player is dead | Panel collapsed |

- It shows for anyone's pieces.
- Range is `UBuildingSettings::HealthReadoutRange`, default **600 uu (6 m)**.
- The panel is placed at anchor **(0.5, 0.25)** with alignment **(0.5, 0.5)**:
  centred horizontally, three quarters of the way up the screen. The widget
  Blueprint's own layout does not need to place it.
- The panel has a **fixed size** (`PanelSize`, default 300 × 50), set with
  `SetDesiredSizeInViewport`, so the name and the health value never resize it.
  The controller calls `ApplyViewportLayout()` right after `AddToViewport`,
  since the viewport slot exists only from then.
- `PieceNameText` stays on one line and cuts long names off with an ellipsis
  (`ETextOverflowPolicy::Ellipsis`). For the cut to happen at the panel's edge,
  the text block must fill the panel's width in the WBP layout rather than size
  to its own content.

## Cost at scale

Everything runs on the owning client: one line trace per refresh
(`RefreshInterval`, default 0.1 s), from the local view point. The server does no
work for it, and it does not grow with player count.

## Build steps

1. `UBuildingSettings::HealthReadoutRange`.
2. `ABuildingPiece::GetHealthComponent()`, so the widget can read the pool
   without a component search.
3. `UBuildingHealthWidget`: binds `PieceNameText` and `HealthBar` (required)
   and `HealthText` (optional). It runs the trace on a timer, fills the panel,
   and sets its own viewport anchors and alignment.
4. `APlayerCharacterController::BuildingHealthWidgetClass`, created in BeginPlay
   next to the build privilege widget.
5. Editor (user): `WBP_BuildingHealth` with parent class `BuildingHealthWidget`,
   a `ProgressBar` named `HealthBar`, a `TextBlock` named `PieceNameText` and,
   optionally, a `TextBlock` named `HealthText`. Assign it to **Building Health
   Widget Class** on the player controller Blueprint.
