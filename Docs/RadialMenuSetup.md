# Radial Menu

A reusable hold-to-open selection ring: press and hold the key, push the mouse
toward an option, and left click while still holding the key to choose it.
Releasing the key without clicking cancels, and nothing is chosen.

It is wired to the building plan out of the box — holding a plan and holding the
radial key lists that plan's pieces, and left clicking over one selects it.

## Choosing and cancelling

(Changed 2026-11-16. The ring used to commit on release.)

- **Left click while the key is held** goes to
  `URadialMenuComponent::ConfirmSelection`. Over a selectable option it chooses
  it and the ring goes down. In the dead zone or over a greyed option it does
  nothing and the ring stays up, so the player can move on and click again.
- **Releasing the key** always closes the ring with `CloseMenu(false)`: a cancel.
  After a confirm the ring is already down and the release does nothing.
- While a ring is up, the left click belongs to it entirely.
  `APlayerCharacterController::Click` hands it to the ring and sets
  `bClickOwnedByRadialMenu`, which keeps that press's hold (`ClickHeld`) and
  release (`ClickReleased`) away from the equipped item too. Without it a
  confirm would also place a piece, swing the hammer or end a charge the item
  never saw start.

## The pieces

| File | What it is |
| --- | --- |
| `RadialMenuTypes.h/.cpp` | `FRadialMenuOption`, `FRadialMenuLayout`, and the `RadialMenuGeometry` hit test. No engine UI types — this is the part that can be reasoned about and unit tested on its own. |
| `RadialMenuWidget.h/.cpp` | The ring. Owns the virtual pointer, runs the hit test, lays the options out and broadcasts the choice. Knows nothing about input. |
| `RadialMenuEntryWidget.h/.cpp` | One option's widget. Told what it is showing and whether it is hovered. |
| `RadialMenuComponent.h/.cpp` | The driver on the player controller. Opens on the held key, confirms on left click, cancels on release, and feeds the pointer from the look axis. |

The split is the point: the menu decides *which* option, never *what* the
options are. Anything that wants a ring hands over an array and binds one
delegate.

## How the pointer works

The mouse cursor is never shown and the input mode is never swapped. While the
ring is up, `APlayerCharacterController::Look` hands its delta to the component
instead of the camera, and that delta pushes a virtual pointer around the ring.

- The pointer starts dead centre on every open.
- It is clamped to `Layout.Radius`, so overshooting costs nothing and coming
  back always takes the same travel.
- Inside `Layout.DeadZoneRadius` nothing is highlighted, and a click there
  chooses nothing.

Wedges are centred on their option rather than starting at it, so the first
option sits at `StartAngle` (straight up by default) with its boundaries half a
step either side.

## The cursor never unlocks

Nothing in the radial code touches `bShowMouseCursor`, `SetInputMode` or
`SetMouseLockMode`. `APlayerCharacterController::BeginPlay` sets those once —
cursor hidden, `FInputModeGameOnly`, `EMouseLockMode::LockAlways` — and the ring
leaves them exactly as it found them. There is no unlock on open and so nothing
to re-lock on close. The widget is added `HitTestInvisible` and never takes
focus or the mouse.

The one path that does change them is `SetUIInputEnabled`, which every panel,
the death screen and the win screen all go through. It cancels the ring before
showing the cursor, so a panel opened mid-hold cannot leave the ring up behind
it still eating the look axis. That cancel does not commit: the player reached
for a menu, not for a piece.

## Editor setup

Two Widget Blueprints and two class references. There is no new Input Action to
make — the building plan's ring rides on `IA_Aim`.

1. **Entry widget** — new Widget Blueprint, parent class `RadialMenuEntryWidget`.
   Name an image `IconImage` and a text block `LabelText` and they are filled in
   for you, so a working entry needs no graph at all. Handle
   `On Highlight Changed` to draw the hover state.

2. **Menu widget** — new Widget Blueprint, parent class `RadialMenuWidget`.
   Add a Canvas Panel named `EntryCanvas`, anchored centre. Optionally add a
   cursor image named `PointerWidget` inside that canvas. Set `EntryWidgetClass`
   to the Blueprint from step 1, and tune `Layout` in the defaults.

3. **Component** — on the player controller Blueprint, set `MenuWidgetClass` on
   the `RadialMenu` component to the Blueprint from step 2.

That is everything. Hold a building plan, hold right click, and the ring lists
the plan's pieces. Left click over one to pick it.

## The panels

`URadialMenuRing` (`RadialMenuRing.h/.cpp`) draws one wedge per option behind
the entries: fixed-width gaps between panels, the hovered one slid outwards, a
red tint on options that cannot be chosen, and a dark disc in the middle. The
menu builds it into `EntryCanvas` itself, so there is nothing to place in the
designer. The wedges use the hit test's bearings, so a panel is exactly the
area that picks its option.

Tune it under **Ring Style** in the menu Blueprint's class defaults. Keep
`Layout.Radius` (where the entries sit) between `InnerRadius` and
`OuterRadius`. Something like `DeadZoneRadius` 90 / `Radius` 215 with panels
from 120 to 310 reads well.

Current tuning (2026-11-16): `DeadZoneRadius` 35 and `Radius` 220 on
`WBP_RadialMenu`, `PointerSensitivity` 2.5 on the controller's `RadialMenu`
component. The dead zone was cut from 90 once release stopped committing: it
no longer has to make a tap a cancel, only keep a twitch from highlighting
anything. Both rings (right click and R) share this one component and widget,
so these numbers set the feel of every ring.

For Rust's centre readout, add two text blocks to the menu Blueprint named
`CentreLabelText` and `CentreDescriptionText`, both centred on the canvas. They
show the hovered option's name and cost, and go blank in the dead zone.

## Sharing right click with the sights

The ring opens on `IA_Aim`, the same right click that aims a rifle. Nothing
arbitrates between the two because nothing has to — they are mutually exclusive
by what is in the player's hands:

- `APlayerCharacter::StartAiming` already refuses anything that is not a
  `UWeaponTypeData`, so right click while holding a plan did nothing before
  this. No behaviour was taken away to make room for the ring.
- `GatherRadialMenuOptions` returns an empty array unless a plan is held, and
  `OpenMenu` refuses an empty array.

So `AimStarted` offers the press to the ring first and falls through to the
sights when it is refused. `bAimOpenedRadialMenu` remembers which of the two
took the press, because the release has to go back to the same one — a release
that reached `StopAiming` after the ring had swallowed the press would be
stopping an aim that never started.

`RadialMenuAction` (R, `IA_ChangeRuneType`) opens the wand's spell ring, and
falls back to `GatherRadialMenuOptions` for anything else. It confirms and
cancels the same way as the right-click ring.

`Invert Pointer Y` on the component defaults to **on**. Screen Y grows downward,
while this project's look Y is positive when the mouse moves forward — see the
`AddPitchInput(-AxisValue.Y)` in `APlayerCharacterController::Look` — so the two
disagree and one has to be flipped. Untick it if the pointer ever moves opposite
to the mouse, which would mean the mapping context negates the mouse Y on its
way in.

## Where the building pieces come from

`GatherRadialMenuOptions` reads the held plan off the placement component and
builds one option per entry in `UBuildingPlanItemData::Pieces`. Label and icon
come from `UPlaceableAsset::DisplayName` and `::Icon`, which every piece asset
already has — a piece with no display name authored falls back to the asset's
own name, so an unfinished data asset still reads as something. Fill those two
fields in on `DA_Foundation`, `DA_Wall` and friends to make the ring look right.

A player holding anything other than a plan gathers no options, and
`OpenMenu` refuses an empty array, so the ring simply never appears.

The choice is applied through `UPlacementComponent::SelectPiece`, which finds
the piece in the held plan by identity and moves `SelectedPieceIndex` with it.
That keeps the existing cycle key in step: cycling after a pick carries on from
what was picked rather than from wherever the key had got to.

## The hammer's upgrade ring

With the hammer out, right click traces for the piece under the crosshair (out
to `UHammerItemData::Reach`) and lists every tier above the one it is at. Label
comes from `FBuildingTier::DisplayName`, falling back to "Tier N". A tier the
player cannot pay for is greyed. A piece at the top of its chain, or no piece
under the crosshair, gathers nothing and the ring stays down.

Choosing a tier goes through `UPlacementComponent::UpgradeTargetTo`. The server
only accepts a tier above the one its record holds, and a jump of several rungs
charges the target tier's cost alone. Left click still does one rung at a time.

## Listing something else

Override `Gather Radial Menu Options` on the controller Blueprint to fill the
array yourself, and handle `On Radial Option Chosen` for the answer. It only
fires on a confirm click over a selectable option, never on release.

```cpp
FRadialMenuOption& Option = _OutOptions.AddDefaulted_GetRef();
Option.Id      = TEXT("Wave");
Option.Label   = NSLOCTEXT("Emotes", "Wave", "Wave");
Option.Payload = SomeAsset;
```

`Id` and `Payload` come back untouched with the choice, so the handler casts the
payload and acts on it — the menu never looks inside either. The built-in
building-plan handling only acts on payloads that are a `UBuildingPieceAsset`,
so anything else in the ring is left entirely to the Blueprint event.

Set `bSelectable = false` for an option the player cannot afford: it still
highlights under the pointer, and clicking it chooses nothing.

## Gamepad

`ConsumeAnalogInput` places the pointer from a stick instead of accumulating a
delta — a centred stick leaves it in the dead zone. Nothing is bound to it yet,
and a gamepad confirm button would need routing to `ConfirmSelection` the same
way left click is.
