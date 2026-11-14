# Main menu scene

2026-11-15

The main menu is drawn over a small live scene in `L_MainMenu`: the dragon
sleeping in the foreground, the world behind it. The scene is dressed by hand
in the editor and is not covered here. This doc covers the code and wiring
that put the menu over it.

The menu has two pages. The title page shows "WardStone" with Play, Options
and Quit down the left side, so the scene stays in view. Play opens the server
page (Host Game, Find Games, the server list, Back) on a dark, blurred panel
over the left part of the screen. The options menu is the existing
`WBP_OptionsMenu`.

---

## Where things stand

Working in PIE as of 2026-11-15. The title page shows over the scene.

### Flow

1. `L_MainMenu`'s world settings use `BP_ServerBrowserGameMode`.
2. `AServerBrowserGameMode` spawns no pawn (`DefaultPawnClass = nullptr`)
   and uses `AMainMenuPlayerController`. The Blueprint sets this to
   `BP_MainMenuPlayerController`.
3. On `BeginPlay`, for the local controller only,
   `AMainMenuPlayerController`:
   - finds the first actor tagged `MenuCamera` and makes it the view target;
   - creates `MainMenuWidgetClass` (`WBP_MainMenu`), adds it to the viewport
     and calls `Open()`;
   - switches to UI-only input with the mouse cursor shown.
4. The level Blueprint does nothing. It used to create `WBP_ServerBrowser`.

The menu level only ever runs standalone on a player's machine. A dedicated
server never loads it, so nothing here replicates. Playing it in PIE as a
client runs it over a dedicated server and is not a case the game meets.

### `UMainMenuWidget`

This is the C++ base of `WBP_MainMenu`, built the same way as
`UPauseMenuWidget`.

- **Bound widgets.** The Blueprint must have these names:
  - required: `PageSwitcher` (widget switcher), `TitlePage`, `ServerPage`,
    `PlayButton`, `OptionsButton`, `QuitButton`, `HostButton`, `FindButton`,
    `BackButton`, `ServerList` (any panel) and `OptionsMenu`
    (`WBP_OptionsMenu`);
  - optional: `StatusText`.

  Everything else in the tree is free to restyle or rearrange.
- **Buttons.**
  - Play shows the server page.
  - Options hides the switcher and opens the options menu. Closing options
    returns to the title page.
  - Quit calls `UNetworkedGameInstance::QuitGame`.
  - Host calls `StartGame`.
  - Find clears the list, sets "Searching..." and calls `FindGames`.
  - Back returns to the title page.
- **Escape** calls `HandleBack`. That closes options if they are open, else
  steps from the server page back to the title page, else does nothing. The
  options menu handles its own Escape while it has focus.
- **Server list.** The widget listens to
  `UNetworkedGameInstance::OnSessionResultsChanged`. When a search finishes
  it:
  - sets `StatusText` to "No servers found" or clears it;
  - clears `ServerList`;
  - calls the `RefreshServerList(Results)` Blueprint event.

  `WBP_MainMenu` implements that event by creating a `WBP_ServerResult` row
  for each result and setting its host name, index and player count. The rows
  stay in Blueprint because `WBP_ServerResult` is a Blueprint widget.
- **Page fade.** Switching pages fades the new page in over `PageFadeTime`
  (0.25 s, set on the Blueprint's class defaults).

  `UUserWidget` carries `DisableNativeTick` metadata, which subclasses
  inherit, so `NativeTick` never runs on this widget. The fade therefore runs
  on a world timer at 60 Hz that only exists while a page is fading in. It
  uses real time, so pause and time dilation do not affect it. This was the
  first bug: the pages started at opacity 0 and waited for a tick that never
  came.

### `UNetworkedGameInstance` changes

- `StartGame`, `FindGames` and `JoinGame` are now public, so the widget can
  call them.
- `GetSessionResults()` returns the last search's results.
- `OnSessionResultsChanged` is a native multicast delegate. It fires after
  every finished search, including:
  - a failed search;
  - a search that never started because there was no session interface or
    user id. `FindGames` now always goes through `FindSessions`, which
    reports a missing id as a failed search.

  This means "Searching..." always clears.
- `OnFindSessionsComplete` no longer reads `SessionSearch` when it is null.

The Blueprint event `OnSessionSearchResultsUpdated` still fires as before.
`BP_NetworkedGameInstance` uses it to refresh `WBP_ServerBrowser`, which is
no longer created, so that graph does nothing now.

### Assets

- `/Game/UI/MainMenu/WBP_MainMenu`: the menu.
- `/Game/GameModes/BP_MainMenuPlayerController`: sets
  `MainMenuWidgetClass`. `MenuCameraTag` defaults to `MenuCamera`.
- `/Game/GameModes/BP_ServerBrowserGameMode`: uses the controller above.
- `/Game/UI/MainMenu/WBP_ServerBrowser`: the old menu, now unused.
- `/Game/Georgias_Work/Animals/dragon/Dragon_sleeping_animation-245-273`: the
  dragon's sleeping loop. On a `SkeletalMeshActor` it plays with Animation
  Mode set to Use Animation Asset. The editor viewport does not play it; it
  only shows in PIE.

### Scene requirements

The code needs only two things from the level:
- one camera actor tagged `MenuCamera`;
- `BP_ServerBrowserGameMode` as the game mode.

With no tagged camera the view stays at the controller's spawn point.
Anything else in the scene is free to change.

## Open

- **Remove `WBP_ServerBrowser`** and the `OnSessionSearchResultsUpdated`
  graph in `BP_NetworkedGameInstance` once nothing else needs them.
- **Camera drift.** The camera is static. A looping Level Sequence on the
  `MenuCamera` actor would add drift, and it needs no code.
- **Test the rest:** Play → Host, Play → Find → Join, Options, and Back and
  Escape from each page. Also check that Exit to Menu from a game lands on the
  title page, and check 21:9 and low resolutions.
- **Editor restart after MCP widget edits.** Widget edits made over the MCP
  connection leave preview worlds in the undo buffer. PIE then raises "world
  not cleaned up" ensures and takes minutes to start until the editor is
  restarted.
