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
