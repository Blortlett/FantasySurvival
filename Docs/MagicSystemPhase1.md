# Magic system — Phase 1: runes and projectile spells

Written 2026-09-15. Agreed with John before starting. This is the build
instruction for Phase 1 only.

---

## The design rule everything answers to

**The system must be simple and logical enough that a new player can work it out,
and when they die it must be obvious what killed them and what they did wrong.**

That is the constraint, not a nice-to-have. It has already settled two decisions
in this document — see "wands carry no multipliers" and "no status effects" — and
it should settle any that come up during the build. If a mechanic makes a death
harder to explain, it is the wrong mechanic.

## What the system is

Casting is **rune + attack type**, chosen on the fly.

- **Runes** are stackable inventory items — Fire, Water, Earth. They are the
  ammunition, and they are spent out of the backpack on every cast. The wand is
  never "loaded" the way a gun is; the runes simply leave the inventory.
- **Attack types** are the delivery — projectile now, beam and shield later.
- A **wand or staff** decides which attack types the player can reach.

Three runes and three attack types eventually give nine behaviours out of six
data assets, and a fourth rune works with every attack type the day it is added.
That combinatorial shape is the point — do not author a data asset per pair.

Rate of fire is limited by the attack type's cooldown. Total volume of fire is
limited by how many runes the player is carrying. There is no mana.

## Phase 1 scope

Runes, wands, and **projectile spells only**, driven by a debug key rather than
a UI. When this works end to end on two clients, Phase 1 is done.

Explicitly **not** in Phase 1: the radial menus, beam, shield, status effects,
knockback.

---

## What already exists

Worth knowing before writing anything, because three of these are load-bearing.

**Items dispatch their own use.** `UEquippableItemData::UsePrimary(APlayerCharacter*)`
is virtual; `UToolItemData` and `UWeaponTypeData` override it, and
`APlayerCharacter::UsePrimary` is one line that forwards to the held item. A wand
is a new subclass with one override and no edits to existing combat code. **Use
this same pattern for attack types** — see below — so the codebase has one idiom
rather than two.

**Damage is already universal.** `UHealthComponent::DamageActor(Damage, Attacker)`
is the single entry point, and `UVitalsComponent` inherits from it, so players,
animals and trees are all valid targets with nothing added. A spell projectile
damages a player by finding a `UHealthComponent` — exactly what
`Server_ShootActor` now does.

**The inventory can nearly do runes.** `GetItemCount(ItemDef)` already aggregates
across slots, so the affordability check is one call. But `RemoveItem` is
per-slot, so spending 3 runes spread over two stacks needs a new helper. That is
the only change to the inventory system in this plan.

**There is no ammo type to reuse.** `WeaponTypeData::MagazineCapacity` exists but
nothing reads it, and there is no ammo item anywhere. Runes are the project's
first consume-on-use resource. When guns come back, bullets can use the same
path.

**`TestItemGrants` on `APlayerCharacter`** hands items to the player on spawn.
Use it to grant a wand and a pile of runes for testing.

---

## The data types

### `URuneItemData : UItemDefinition`

New files. A stackable inventory item — it inherits `DisplayName`, `Icon`,
`MaxStackSize` and `ItemType` from the base, so it drops into the existing
inventory and hotbar with no work.

Carries the payload half of a cast:

- `Damage` (float) — what a cast with this element deals.
- `ProjectileColour` (FLinearColor) — the VFX tint. This is how a player tells
  fire from water in flight, so it matters more than it looks.

That is all. **No status effects, no knockback.** Elements differ by number and
colour in Phase 1, by deliberate decision.

### `UAttackTypeData : UPrimaryDataAsset`

New files. The delivery half.

- `DisplayName`, `Icon` — unused in Phase 1, needed by the radial in Phase 2.
- `RuneCost` (int32) — runes spent per cast.
- `Cooldown` (float) — seconds between casts.
- `virtual void Execute(APlayerCharacter* _Caster, URuneItemData* _Rune)` —
  **server-side only.** Does the actual casting.

Then `UProjectileAttackData : UAttackTypeData`, which adds
`TSubclassOf<ASpellProjectile> ProjectileClass` and overrides `Execute` to spawn
one.

Subclass-and-override rather than an enum and a switch, for the same reason
`UsePrimary` works that way: beam and shield then arrive as new subclasses
without touching the casting code.

### `UWandItemData : UEquippableItemData`

New files. Inherits the meshes, sockets, stance and montage plumbing already
there, so a wand is held and animated like any other equippable.

Adds one field:

- `AllowedAttackTypes` (TArray<TObjectPtr<UAttackTypeData>>) — what this wand can
  do. In Phase 1 every wand allows projectile, and every wand accepts every rune.

Overrides `UsePrimary` to call `_User->CastSpell(this)`.

**Wands carry no damage or cooldown multipliers.** They were considered and
rejected: a hidden multiplier means two casts of the same rune do different
damage for a reason the player cannot see, which breaks the rule at the top of
this document. Wands differ by *which attack types they grant* — a categorical
difference a player can learn and explain. Multipliers can be revisited later if
wands need to differ in degree as well as in kind.

### `ASpellProjectile : AActor`

New files. A replicated actor.

- `bReplicates = true`, replicated movement.
- A `USphereComponent` for collision and a `UProjectileMovementComponent`.
- `Speed`, `LifeSeconds`, and a mesh or Niagara system for the visual.
- Configured at spawn from the rune: damage and colour.
- Ignores the caster.
- **On hit, server only:** find a `UHealthComponent` on the hit actor, call
  `DamageActor(Damage, Caster)`, spawn the impact effect, destroy itself.

---

## The cast, and who is trusted

This is the part to get right. **The server must never be told what spell was
cast.**

The client's request carries no spell identity. The server reads the rune and
attack type from its own replicated copy of the player's selection, and the wand
from its own equipment component — exactly the way `Server_ChopTree` reads the
tool from the server's hotbar rather than from the message, and for the same
reason: a client that names its own spell is naming its own damage.

**Selection state**, on `APlayerCharacter` alongside `IsAiming`:

```cpp
UPROPERTY(ReplicatedUsing = OnRep_SpellSelection)
TObjectPtr<URuneItemData> SelectedRune;

UPROPERTY(ReplicatedUsing = OnRep_SpellSelection)
TObjectPtr<UAttackTypeData> SelectedAttackType;

UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable)
void Server_SetSpellSelection(URuneItemData* _Rune, UAttackTypeData* _AttackType);
```

On the pawn rather than the player state because `Respawn()` moves the pawn
rather than replacing it, so the selection survives death either way, and this
keeps it next to the combat state already there. Replicated to everyone, not just
the owner — Phase 2 will want other players to see which element you are holding.

`Server_SetSpellSelection` validates that the attack type is in the equipped
wand's `AllowedAttackTypes` before accepting it.

**The cast sequence:**

1. Click → `UWandItemData::UsePrimary` → `APlayerCharacter::CastSpell(wand)`.
2. **On the client:** check the cooldown has elapsed, and that
   `InventoryComponent->GetItemCount(SelectedRune) >= AttackType->RuneCost`. If
   either fails, play a fizzle sound and stop — no RPC.
3. **On the client:** play the cast montage, sound and muzzle effect immediately.
   This mirrors `FireWeapon`, which already plays all its feedback locally and
   sends only damage to the server, so a cast feels instant.
4. `Server_CastSpell()` — **no parameters.**
5. **On the server:** re-read selection and wand from its own state, re-check the
   cooldown and the rune count, `ConsumeItem`, then `AttackType->Execute(...)`.

The cooldown is tracked on both sides — the client's copy is for feedback, the
server's is authoritative.

A client that lies gets nothing: it can fake the local effects on its own screen,
but the server spawns nothing and spends nothing.

## The one inventory change

```cpp
// UInventoryComponent
bool ConsumeItem(UItemDefinition* _ItemDef, int32 _Quantity);
```

Server only. Walks slots taking from each until the quantity is met; returns
false and takes nothing if the player does not have enough. Existing
`GetItemCount` does the counting, existing `RemoveItem` does the per-slot
removal, so this is a loop over the two rather than new inventory logic.

Nothing else in the inventory, hotbar or equipment systems changes.

## Selecting a rune in Phase 1

No UI. `Server_SetSpellSelection` is `BlueprintCallable`, so wire two temporary
keys in `BP_PlayerCharacterController` to cycle the rune and the attack type.

Deliberately not built in C++: the radial menus replace this in Phase 2, and
input plumbing written now is input plumbing deleted in a fortnight.

**Note for Phase 2:** the radials must **not** go through the controller's
`EUIPanel` state. That enum means "a panel has taken the mouse" — it frees the
cursor and switches to `GameAndUI`, which would break looking while a radial is
open. A radial keeps the cursor locked and reads mouse delta to pick a direction.
Different category of UI. Enhanced Input's Hold trigger gives you "hold R"
as configuration rather than custom timing code.

---

## Testing — 2-client PIE listen server

Single player will not catch the things that matter here.

- A cast spends runes, and the count drops on **both** machines' view of the
  inventory.
- The projectile is visible to the other client, travels, and damages on hit.
- Switching rune changes the projectile colour and the damage, and the other
  client sees the new colour.
- Casting with zero runes does nothing — no projectile, no rune spent, and the
  fizzle plays.
- Casting faster than the cooldown does nothing.
- A projectile damages another player, and does **not** damage its caster.
- The standard protocol still passes: movement, look, hotbar, build mode, tree
  chop, corpse harvest, death and respawn.

## Deferred, with reasons

- **Beam** — wants hold-to-channel, drain over time, and a replicated channelling
  state. Its own job.
- **Shield** — needs damage *mitigation*, and `UHealthComponent::DamageActor`
  currently applies damage with nothing in between. That is a change to the one
  function every damage path in the game flows through, so it gets its own pass.
- **Status effects and knockback** — cut on purpose. The one idea worth
  revisiting later is water leaving a target wet so cold or lightning does more,
  because it is a rule a player can state out loud. Everything else fails the
  legibility rule.
- **Wand multipliers** — see above.

---

## Ground rules

- **Never use git worktrees.** Work directly in the main checkout. This has
  already cost a session's work. `.claude/settings.json` sets
  `worktree.bgIsolation: none`; leave it.
- **Never commit.** Leave the tree dirty; John commits his own work.
- **Comments describe the algorithm, never defend the change.**
- `/Docs/` and `/.claude/` are gitignored on purpose.
- Build with:
  `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" CoopSurvivalEditor Win64 Development -Project="C:\Users\John\source\repos\WinterCoopSurvival\CoopSurvival.uproject" -WaitMutex`
  Close the editor first — Live Coding holds the module lock.

## Related documents

- `FantasyPivotPlan.md` — steps 0 to 3 are done and building; this document is
  its step 4.
- `FirstPersonRigCompletion.md` — its step 4 (tuning `CtrlRig_FPWarp`) is still
  outstanding, deferred until the first wand exists so the rig is tuned once with
  a wand in hand rather than twice.
