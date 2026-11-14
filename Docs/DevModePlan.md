# Dev mode

2026-11-07

A console toggle, `DevMode on` / `DevMode off`. While it is on, Numpad 1
replaces the player's hotbar and backpack with the debug loadout. This is for
testing: getting a full kit in PIE or on a playtest server without editing the
pawn Blueprint or harvesting for ten minutes.

The goal is that this can never become a cheat in a real game. The rule that
makes that true: **the server decides, the client only asks.** The client's
`DevMode` flag and the numpad key only send a request. The server grants items
only if *it* allows cheats for that player. A modded client can set its own
flag or send the RPC directly and still get nothing.

---

## Where things stand

- `APlayerCharacter` already has the loadout: `bGiveDebugItems`,
  `HotbarTestItemGrants`, `InventoryTestItemGrants`, and `GiveDebugItems()`,
  which runs on the server at spawn and *adds* the lists on top of whatever is
  there. `bGiveDebugItems` is off by default.
- Nothing overrides `AllowCheats` and there is no cheat manager class.
- Engine default: `AGameModeBase::AllowCheats` is true only in standalone or in
  the editor (`GIsEditor`). So every PIE mode, including Play As Client with its
  background dedicated server, allows cheats. A packaged dedicated or listen
  server does not.
- `UCheatManager` is compiled out of Shipping builds (`UE_WITH_CHEAT_MANAGER`
  is 0), and so are its console commands.

---

## How it works

### Three layers of protection

1. **Compiled out of Shipping.** Every function body below is wrapped in
   `#if UE_WITH_CHEAT_MANAGER`. In a Shipping build, which is what goes on
   Steam, the command, the key binding and the RPC all do nothing.
2. **Server permission.** The server RPC checks
   `GameMode->AllowCheats(this)` before doing anything. This runs on the server,
   so the client can't change the answer.
3. **Opt-in on real servers.** `ASurvivalGameMode::AllowCheats` adds one case
   to the engine default: a server started with `-AllowDevMode` on its command
   line. That covers a Development build on a playtest box. Nobody hosting a
   public server passes it by accident.

The `DevMode on` flag on the client isn't a security layer. It only stops a
stray numpad press from wiping your inventory.

### The pieces

- **`APlayerCharacterController::DevMode`** (`UFUNCTION(Exec)`). It takes
  `on`/`off`/empty to toggle, sets `bDevMode` and prints the new state. It's
  client-local. It lives on the controller, not on a `UCheatManager`, because
  the engine only creates a cheat manager where the local machine has an
  authoritative game mode. A client in a networked game would never have one.
- **Numpad 1**: the first `DevMode on` builds a transient `UInputAction` and
  `UInputMappingContext` in code and binds the action. The context goes on the
  input stack at priority 100 while dev mode is on and comes off when it's
  turned off. It isn't in the authored mapping context, so it never shows in
  the rebinding menu. The press calls `Server_DevGiveLoadout()`.
- **`Server_DevGiveLoadout`** (`Server, Reliable, WithValidation`). Checks
  `AllowCheats`, then tells the pawn to `ReplaceWithDebugLoadout()`. A refusal
  gets logged with the player's Steam id.
- **`APlayerCharacter::ReplaceWithDebugLoadout()`**: empties every slot in the
  hotbar and backpack, then runs the existing `ApplyDebugGrants` over both
  lists. It ignores `bGiveDebugItems`, which still only controls the spawn
  grant. The items replicate down like any other slot change, so there's no new
  replicated state.

### Numpad 9: dragon aggro

Added 2026-11-10, for testing the dragon's attacks without waiting for it to
notice you.

- The same transient context maps Numpad 9 to a second action,
  `IA_DevDragonAggro`. The press calls `Server_DevDragonAggro()`.
- **`Server_DevDragonAggro`** (`Server, Reliable, WithValidation`) makes the
  same `AllowCheats` check, then walks the world's `ADragon`s for the nearest
  living one and calls `ADragon::DevForceTarget` with the player's pawn. The
  player gets a console message naming the dragon and its distance, or saying
  there is none.
- **`ADragon::DevForceTarget`** (server only) takes the player as its target
  at once, armed or not, at any distance, and ignoring `MinTargetTime`, then
  calls `Engage` to start a fresh attack on them. After that it is an ordinary
  target: kept until they die or leave.
- The dragon walk is a full actor iteration, which is fine for a key pressed
  by hand and never runs otherwise.

### Numpad 0: invincibility

Added 2026-11-11, for testing fights and cold without dying.

- The same transient context maps Numpad 0 to `IA_DevInvincible`. The press
  calls `Server_DevToggleInvincible()`.
- **`Server_DevToggleInvincible`** (`Server, Reliable, WithValidation`) makes
  the same `AllowCheats` check, then flips `bInvincible` on the pawn's
  `UVitalsComponent` and tells the player the new state.
- **`UHealthComponent::bInvincible`** is checked in `DamageActor`, which every
  source of damage goes through (spells, animals, the dragon, starvation). It
  is a separate flag from `IsDamageEnabled`, which death and respawn switch,
  so a respawn does not clear it. It is not replicated: only the server reads
  it.

### Numpad 8: kill dragon

Added 2026-11-15, for testing the dragon's death and corpse without a fight.

- The same transient context maps Numpad 8 to `IA_DevKillDragon`. The press
  calls `Server_DevKillDragon()`.
- **`Server_DevKillDragon`** (`Server, Reliable, WithValidation`) makes the
  same `AllowCheats` check, then walks the world's `ADragon`s for the nearest
  living one, the same walk as Numpad 9, and calls `ADragon::DevKill` with the
  player's pawn. The player gets a console message naming the dragon and its
  distance, or saying there is none.
- **`ADragon::DevKill`** (server only) deals the dragon its remaining health
  through its `UHealthComponent`, credited to the player. The death is then an
  ordinary one: `OnHealthDeath` runs, the corpse spawns and the respawn timer
  starts.

### On by default in PIE

Added 2026-11-10. In Play In Editor every local controller turns dev mode on
by itself, one tick after `BeginPlay` (so the input component the dev binding
goes on exists). The code is inside `#if WITH_EDITOR && UE_WITH_CHEAT_MANAGER`
and also checks `IsPlayInEditor()`, so packaged builds don't contain it and
there dev mode stays off until `DevMode on`.

This loosens nothing. The client flag was never the permission; the server's
`AllowCheats` check is, and that is unchanged. `DevMode off` still works in
PIE for testing without the keys.

### Scale

There's nothing per tick and no new replication. It's one reliable RPC per
key press, handled for that player only. That's fine at 64 players.

### Later, not in this pass

Live-server admin tools (kick, teleport, spawn) are a separate system. The
usual design is an admin list of Steam ids in the server's own config, checked
in the same `AllowCheats` override. This plan leaves room for that but doesn't
build it.

---

## Build steps

1. Add the `DevMode` exec to `APlayerCharacterController`.
2. Add `bDevMode`, the Numpad 1 context and `Server_DevGiveLoadout` to the
   controller. UHT won't accept `#if UE_WITH_CHEAT_MANAGER` around
   declarations, so the declarations always exist and the function bodies are
   empty in Shipping.
3. Add `ReplaceWithDebugLoadout()` to `APlayerCharacter`. It clears both
   containers and reuses `ApplyDebugGrants`. Check that the held item updates
   when its hotbar slot empties.
4. Override `AllowCheats` in `ASurvivalGameMode`: Super, or `-AllowDevMode`
   on the server's command line.
5. Build. Test in PIE as Listen Server (host and client) and as Client
   (dedicated). Check that Numpad 1 does nothing until `DevMode on`, and that
   the client gets the loadout.
