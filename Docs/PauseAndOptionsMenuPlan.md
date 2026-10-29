# Pause and options menus

2026-10-29

A pause menu with four buttons (Resume, Options, Exit to Menu, Exit Game) and
a full options menu with five tabs: Display, Sound, Gameplay, Input and
Accessibility. The options menu is one widget, opened from both the main menu
and the pause menu.

Mouse and keyboard only. There is no gamepad support, so this is plain UMG
like every other widget in the project, not CommonUI.

Everything here is local to one machine. Nothing replicates, nothing runs on a
dedicated server, and no setting changes what the server sees.

---

## Where things stand

- `APlayerCharacterController` already has `EUIPanel::PauseMenu`. It creates
  `WBP_PauseMenu` (a plain `UUserWidget` with no C++ base) on the local
  controller, shows it on Escape, and has `ClosePauseMenu()` and
  `ReturnToMainMenu()`. `ReturnToMainMenu()` already tears the session down
  before travelling.
- Escape already backs out of the inventory and crafting panels before it
  reaches the pause menu.
- `L_MainMenu` has `WBP_ServerBrowser` and `WBP_ServerResult`. It has no
  options or quit entry yet.
- Audio has no sound classes and no sound mix. Every cue plays on the engine
  default, so there is nothing for a volume slider to control yet.
- Voice is the engine VOIP through Steam (`UCoopVOIPTalker` on the player
  state), open mic, with `MicInputGain=2.0` in `DefaultEngine.ini`.
- FOV is fixed on the character (`HipFOV`, `AimFOV`, `HipFirstPersonFOV`,
  `AimFirstPersonFOV`). Mouse sensitivity and invert Y do not exist.
- No `UGameUserSettings` subclass, and Enhanced Input user settings are not
  turned on.

### Progress (2026-10-29)

Steps 1–7 are done. The C++ builds and the assets are made and saved.
- **Sound:** the classes are in `/Game/Audio/SoundClasses`: Master, with
  Music, Effects, Ambience, Interface and Voice under it. The mix is
  `/Game/Audio/SM_Options`.
  - Effects is the project's `DefaultSoundClassName`, so every sound with no
    class of its own plays through it. That was all 87 of them.
  - `SC_WindyAmbience` and `SC_Fire` are set to Ambience.
  - Voice is the engine's `VoiPSoundClass`.
- **Widgets:** the row, tab and dialog widgets and `WBP_OptionsMenu` are in
  `/Game/UI/Options`.
  - `WBP_PauseMenu` is rebuilt on `UPauseMenuWidget`, and its old Blueprint
    logic is removed.
  - `WBP_ServerBrowser` has an Options button and a hidden `WBP_OptionsMenu`,
    wired through its `OpenOptions` and `CloseOptions` functions.

What is left is testing (step 8).

Changed from the first draft while building:
- **Microphone volume is gone.** Voice goes through Steam, which captures the
  mic itself, so `voice.MicInputGain` does nothing.
- **HUD scale is gone.** Each HUD widget is its own full-screen layer with
  anchored contents, so scaling them moves things off their corners.
  Interface scale (Accessibility) scales everything properly through DPI.
- **Chat text size is gone.** Chat lines are rich text styled by
  `DT_ChatTextStyles`, so there is no single font size to change. Interface
  scale covers it.
- **Reduce flashing is gone.** Nothing in the game flashes the screen.
- **Sliders show a value but have no box to type into.**
- **Key bindings do not use Enhanced Input's user settings.** See "Key
  bindings" below.

---

## The game does not pause

The server keeps running, so "pause" is only an overlay. The player's
character stays in the world and can be hurt while the menu is up. That is
normal for this kind of game, and the menu does not try to hide it.

What the menu does do:
- Movement, look, attacks and interaction stop taking input while it is up,
  the same as with any other panel (`SetUIInputEnabled`).
- **Exit to Menu** and **Exit Game** ask for confirmation.
- On a listen server the host gets a stronger warning, because leaving ends
  the session for everyone: "You are hosting. Leaving will disconnect all
  players." The check is `GetNetMode() == NM_ListenServer`.

---

## Back order

Escape always goes back one step, and never more than one:

```
key rebind waiting for a key   → cancel the rebind
confirm dialog                 → cancel the dialog
display "keep these settings?" → revert now
options with unapplied changes → "Apply changes?" Apply / Discard / Cancel
options                        → pause menu (or main menu)
pause menu                     → game
```

The controller keeps `EUIPanel::PauseMenu` as the one panel state. The
options menu lives inside the pause menu widget, not as a new `EUIPanel`
value. On Escape the controller asks the pause widget `HandleBack()`, and
closes the pause menu only when the widget answers that it had nothing left to
back out of. The main menu asks the same question of its own options widget.

---

## Saving settings

### `UCoopGameUserSettings`

A subclass of `UGameUserSettings`, set as `GameUserSettingsClassName` in
`DefaultEngine.ini`. The engine already saves resolution, window mode, VSync,
frame rate cap and scalability to `GameUserSettings.ini` on each machine.
The subclass adds our own values to the same file: volumes, FOV,
sensitivity, accessibility and so on.

A setting is only one place: on this object. Game code reads it from
`UCoopGameUserSettings::Get()`, never from a copy on the character.

### `UOptionsSettings`

A `UDeveloperSettings` (Project Settings → Game → Options) for the
designer-facing parts: the sound mix and sound class references, the FOV
and sensitivity ranges, the default values, and how long the display revert
countdown runs.

### Key bindings

`FKeyBindings` (`KeyBindings.h`). Enhanced Input's own user settings would
need player-mappable key settings on every mapping of `IMC_PlayerMappingContext`,
and per-mapping overrides for the four `IA_Move` keys. That is a lot of
fiddly asset editing.

Instead, the rebindable list is config: `UOptionsSettings::RebindableActions`
in `DefaultGame.ini`. Each entry is an id, a display name, a category, an
action, and a default key when the action has more than one mapping (W, A, S,
D on `IA_Move`). The player's changes are saved in
`UCoopGameUserSettings::Input.KeyBinds`, and only for bindings that differ
from the default.

The controller never adds the context asset itself. It adds a transient
duplicate built by `FKeyBindings::BuildRuntimeContext`, with the player's keys
swapped in, and builds a new one each time settings are applied. A secondary
key is a second copy of the mapping, so it keeps the Negate and Swizzle
modifiers.

The rules:
- Bindings whose default key is an axis (the mouse wheel, the mouse) are not
  listed.
- A key used by any mapping outside the list, or in `ReservedKeys` (Escape),
  can't be taken.
- A key already used by another binding asks to swap the two.
- Right-clicking a key clears it.

### Apply model

- **Display** values are pending until **Apply**. Resolution and window mode
  then show "Keep these settings? Reverting in 15 s." Anything other than
  **Keep** goes back to the old mode.
- **Sound** sliders take effect while you drag, so you can hear them. They
  are still only saved on Apply.
- **Gameplay**, **Input** and **Accessibility** take effect on Apply.
- Leaving with unapplied changes asks Apply / Discard / Cancel.
- Each tab has **Reset to defaults**, which only resets that tab and still
  needs Apply.

### Startup

Display settings are applied by the engine. The rest are applied once a local
world exists: the sound mix is pushed and the class volumes set, the UI scale
and colour-blind filter are set, and the character reads FOV and sensitivity
when it is possessed. All of this is skipped on a dedicated server.

---

## Layout

Full screen, with a darkened, blurred view of the game behind it (a plain
dark background on the main menu). It uses the existing UI theme: the same
fonts, colours and panel brushes as the current widgets. Step 7 begins by
reading those from the existing WBPs.

```
┌──────────────────────────────────────────────────────────────────────────┐
│  OPTIONS                                                                 │
│  Display   Sound   Gameplay   Input   Accessibility                      │
│ ──────────                                                               │
│                                                                          │
│  WINDOW                                       │  Render scale            │
│  Window mode            ◀  Fullscreen  ▶      │                          │
│  Resolution             ◀  2560 × 1440 ▶      │  Renders the 3D view at  │
│  VSync                       [ on ]           │  a lower resolution and  │
│                                               │  scales it up. Lower     │
│  QUALITY                                      │  values run faster but   │
│  Preset                 ◀  High ▶  [Auto]     │  look softer.            │
│  Render scale           ━━━━━━━●━━  85%       │                          │
│  Shadows                ◀  High ▶             │                          │
│  ...                                          │                          │
│                                                                          │
│  [Reset to defaults]                               [Back]    [Apply]     │
└──────────────────────────────────────────────────────────────────────────┘
```

- Tabs across the top. Settings are grouped under small headings in a list
  that scrolls.
- Hovering a row shows its name and a description in the panel on the right.
  On Display this also says what the setting costs in performance.
- The rows are **choice** (◀ value ▶, clicking either side or scrolling
  over it), **slider** (with its value beside it), **toggle**, **key bind**,
  and **button** (only Auto-detect uses it), plus a **header** over each
  group. Each tab is a list of `FOptionEntry` built in `OptionsCatalog.cpp`,
  and the rows only draw them.

The pause menu is the same full-screen backdrop with the game title and the
four buttons stacked on the left.

---

## Tab contents

### Display

| Setting | Values | Backed by |
| --- | --- | --- |
| Window mode | Fullscreen, Borderless, Windowed | `SetFullscreenMode` |
| Resolution | The monitor's supported list | `SetScreenResolution` |
| VSync | On / off | `SetVSyncEnabled` |
| Frame rate cap | 30, 60, 90, 120, 144, 165, 240, Unlimited | `SetFrameRateLimit` |
| Render scale | 50–100 % | `SetResolutionScaleNormalized` (TSR upscales) |
| Brightness | Slider | Gamma on the engine |
| Quality preset | Low, Medium, High, Epic, Custom | `SetOverallScalabilityLevel` |
| Auto-detect | Button | `RunHardwareBenchmark` then apply the result |
| View distance, Shadows, Textures, Effects, Foliage, Post-process, Global illumination, Reflections, Anti-aliasing, Shading | Low → Epic each | The scalability groups. Changing one sets the preset to Custom. |
| Motion blur | On / off | `r.MotionBlurQuality` |

### Sound

| Setting | Backed by |
| --- | --- |
| Master, Music, Effects, Ambience, Interface, Voice chat volume | Sound class volumes through one sound mix |
| Voice chat mode | Open mic / Push to talk (adds a Push to talk bind on the Input tab) |
| Mute voice chat | Stops incoming voice |
| Output device | Audio mixer device swap |

### Gameplay

| Setting | Notes |
| --- | --- |
| Field of view | 70–110. Replaces `HipFOV`. The aim and first-person FOVs keep their current ratio to it. |
| Camera shake | 0–100 %. Scales every camera shake and the charge FOV kick. |
| Show crosshair | On / off |
| Show chat | Always / only while typing / off |

### Input

| Setting | Notes |
| --- | --- |
| Mouse sensitivity | Slider |
| Aim sensitivity | Multiplier while aiming |
| Invert Y | On / off |
| Key bindings | Every action in `RebindableActions`, grouped (Movement, Combat, Building, Interface, Hotbar). Primary and secondary key. Clicking waits for a key or mouse button, and Escape cancels. A key already in use asks to swap. Right-click clears. Reset to defaults restores them all. Escape itself cannot be rebound. |

### Accessibility

| Setting | Notes |
| --- | --- |
| Colour-blind mode | Off, Protanopia, Deuteranopia, Tritanopia, plus strength. The engine's built-in colour vision filter. |
| Interface scale | 75–150 %. Scales all UI, menus included. |
| Crosshair colour and size | For visibility against snow and bright sky |
| Aim | Hold / Toggle |
| Sprint | Hold / Toggle |

There are no subtitles. The game has no spoken dialogue to caption yet.

---

## Multiplayer at scale

There is nothing to scale. These are local widgets and a local ini file. The
points that matter:
- No widget, sound mix push or user setting is touched on a dedicated server.
  Every apply path checks for a local player first.
- Settings are per machine. Key binds are per local player.
- Exit Game on a listen server ends the session cleanly through the existing
  `ReturnToMainMenu` teardown path before quitting, not by killing the
  process under connected clients.

---

## Widget names for the WBPs

Each class binds its children by name, so the WBP must use these names. Names
in *italics* are optional.

| WBP | Parent class | Children |
| --- | --- | --- |
| `WBP_OptionHeader` | `UOptionHeaderWidget` | *LabelText* |
| `WBP_OptionChoiceRow` | `UOptionChoiceRowWidget` | *LabelText*, PrevButton, ValueText, NextButton |
| `WBP_OptionSliderRow` | `UOptionSliderRowWidget` | *LabelText*, Slider, ValueText |
| `WBP_OptionToggleRow` | `UOptionToggleRowWidget` | *LabelText*, CheckBox, *StateText* |
| `WBP_OptionButtonRow` | `UOptionButtonRowWidget` | *LabelText*, ActionButton, *ButtonText* |
| `WBP_OptionKeyBindRow` | `UOptionKeyBindRowWidget` | *LabelText*, PrimaryButton, PrimaryText, SecondaryButton, SecondaryText |
| `WBP_OptionsTabButton` | `UOptionsTabButtonWidget` | TabButton, LabelText, *SelectedIndicator* |
| `WBP_ConfirmDialog` | `UConfirmDialogWidget` | TitleText, BodyText, ConfirmButton, ConfirmText, *AlternateButton*, *AlternateText*, CancelButton, CancelText |
| `WBP_OptionsMenu` | `UOptionsMenuWidget` | TabBar (horizontal box), RowList (scroll box), DescriptionTitle, DescriptionText, ApplyButton, BackButton, ResetButton, ConfirmDialog. Class defaults: every row class and TabButtonClass. |
| `WBP_PauseMenu` | `UPauseMenuWidget` | MainPanel, ResumeButton, OptionsButton, ExitToMenuButton, ExitGameButton, OptionsMenu, ConfirmDialog |

The main menu creates `WBP_OptionsMenu` (or holds one), calls `Open`, and
hides it on `OnClosed`. Exit Game there calls `UNetworkedGameInstance::QuitGame`.

## Build steps

1. **Settings backbone.** `UCoopGameUserSettings` with every new value,
   defaults and `Get()`. `UOptionsSettings` with ranges, defaults and asset
   references. Hook up `GameUserSettingsClassName`. Build.
2. **Audio classes.** Through the editor MCP, with approval for each change:
   create sound classes (Master with Music, Effects, Ambience, Interface and
   Voice under it), one sound mix, and assign every existing cue and the
   voice talker to its class. Add the apply code for the sound settings,
   including the output device and the voice settings.
3. **Gameplay settings in the game.** Find the look handler and apply
   sensitivity, aim multiplier and invert. Apply FOV, camera shake scale,
   crosshair, HUD scale, chat mode, toggle aim and sprint, and the
   accessibility values. Build.
4. **Key rebinding.** `FKeyBindings` and the rebindable list in
   `DefaultGame.ini` (see "Key bindings"). `IA_PushToTalk` is assigned as
   the player controller's `PushToTalkAction`. It is not in
   `IMC_PlayerMappingContext`. `FKeyBindings` gives any listed action the
   context has no mapping for a mapping on its `DefaultKey` (V). That avoids
   rewriting the context's mapping list through the editor tools, which holds
   the instanced WASD modifiers. Config keys are written `DefaultKey=W`, not
   `DefaultKey=(KeyName="W")`, which the engine reads as no key.
5. **C++ widget bases.** The four row types, the confirm dialog, the
   description panel, `UOptionsTabWidget`, `UOptionsMenuWidget` (pending
   changes, Apply, revert countdown, `HandleBack()`) and `UPauseMenuWidget`.
   Build.
6. **Pause menu flow.** Reparent `WBP_PauseMenu` to `UPauseMenuWidget`, route
   Escape through `HandleBack()`, add the exit confirmations and the host
   warning, and add Exit Game. Build.
7. **Widget layouts.** Through the editor MCP: read the existing WBPs for the
   theme, then build the rows, the five tabs, the options menu and the pause
   menu, and add Options and Exit to the main menu. Show the layout to the
   user before wiring every row. The interact prompt in
   `WBP_InteractableUI` has "'E' To Interact" as fixed text, so it will be
   wrong once Interact is rebound. It should show the bound key.
8. **Test.** Check that every row in `RebindableActions` shows up. A row only
   appears when its action and default key match a mapping in the context.
   Two PIE clients (Play As Client), then Play As Listen Server for
   the host warning and exit flow. Test display modes in a standalone build,
   since PIE can't change real window modes. Confirm that settings survive a
   restart and that a dedicated server log shows no widget or audio work.
