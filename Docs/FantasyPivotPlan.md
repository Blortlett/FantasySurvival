# Fantasy pivot — plan

Written 2026-09-15.

The theme moves from modern-day hunting and survival to fantasy. Magic becomes
the primary combat method — wands and staffs. Tools stay (axe, probably a
pickaxe) and gain a small amount of player damage, but are deliberately poor
weapons. Guns go on the back burner for a few months rather than being deleted.

Everything already built — inventory, hotbar, equipment, vitals, building,
quests, proximity voice, the animal AI — is preserved. Nothing in this plan
touches those systems.

## The one-paragraph version

The code currently decides what a click does by asking *what type* the held item
is, in a chain of `if (Cast<...>)` checks. Adding wands to that means adding
another link to the chain in several places at once. So before any magic gets
written, we flip it round: the item says what it does, and the character just
asks it to. After that a wand is a new data asset and a new class, not an edit
to existing combat code. Then we open the damage path so tools can hurt players,
move range onto items where it belongs, and only then build the magic itself.

## Why this order

Steps 1 to 3 are refactors with **no visible change in game**. That is the point
— they can be verified against the existing 2-client test protocol, and if
anything breaks it is obvious immediately. Step 4 is the first step that adds
behaviour, and it lands on foundations that are already the right shape.

---

## Step 0 — three fixes in the player controller

Unrelated to the pivot, but cheap and in the same files.

**Mouse look is framerate-dependent.** `PlayerCharacterController.cpp` scales
look input by `GetWorld()->GetDeltaSeconds()`. Mouse input is already a delta —
how far the mouse moved — not a rate, so multiplying by frame time makes
sensitivity change with framerate (roughly 2.4x between 60fps and 144fps, and it
drifts whenever the scene gets heavy). Delta time is correct for a gamepad
stick, which *is* a rate; it is wrong for a mouse.

Fix: drop the delta-time multiply, and change `MouseSensitivity`'s default from
`20.0` to `0.33`, which is what `20.0 × (1/60)` works out to — so the feel at
60fps is unchanged and it now stays put at every other framerate.

**`Move()` can dereference a null pawn.** It casts `GetPawn()` and immediately
uses the result, unlike every other handler. There is a window on possession and
respawn where the pawn is null and a held movement key crashes. One `IsValid`
guard.

**UI panel state is three loose bools.** `IsPauseMenuOpen`, `IsInventoryOpen`
and `IsContainerOpen`, with the precedence between them written out by hand in
four separate handlers. They are genuinely mutually exclusive — opening a chest
shows the inventory widget but never sets `IsInventoryOpen` — so they collapse
to one enum. Each new panel then costs one enum value instead of a bool plus
four guards to remember.

The death screen stays as it is. It is raised by the pawn dying rather than by a
key, and it can legitimately appear on top of anything, so it is not one of
these states.

## Step 1 — the held item decides what using it does

The core change. Today:

```cpp
// APlayerCharacter::UsePrimary
if (UToolItemData* Tool = Cast<UToolItemData>(Equipped))        { SwingAxe(Tool); }
else if (UWeaponTypeData* Weapon = Cast<UWeaponTypeData>(Equipped)) { Shoot(Weapon); }
```

After: `UEquippableItemData` gets a virtual `UsePrimary(APlayerCharacter*)`.
Each item subclass overrides it and calls the routine it wants. `UsePrimary` on
the character becomes "ask the held item to do its thing."

The implementations stay on the character for now — a tool still calls
`SwingTool`, a weapon still calls `FireWeapon`. That keeps this step a pure
dispatch change with nothing else moving, which is what makes it safe. Adding a
wand later is then a new class with one override and no edits anywhere else.

**Not in scope:** `PerformToolHit` also has a cast chain, but that one is over
*targets* (tree, corpse, foliage) rather than items. Different problem, and
restructuring it properly wants an interface on the targets. Left alone. Step 2
fixes the equivalent problem on the shooting side, which is the one that
actually blocks magic.

## Step 2 — anything with health can be damaged

`Server_ShootActor` casts its target to `AAnimalCharacter` and does nothing
otherwise, so shots pass through players harmlessly.

The good news is that the damage model is already unified:
`UVitalsComponent` inherits from `UHealthComponent`, and `DamageActor()` is the
single entry point for players, animals and trees alike. So this is not a new
system — it is replacing one cast with "find a health component."

After this, the "a couple of whacks to the head" rule is data on the tool rather
than code. Note that the head part is aspirational: there is no hit-location or
damage-multiplier system today, and adding one is not in this plan.

Self-damage is blocked explicitly. Friendly fire between players is allowed,
since that is what the design asks for.

## Step 3 — range moves onto the item, and some careful renaming

`WeaponTraceRange` is `50000` and lives on the *character*, so every weapon has
rifle range. It moves to `UWeaponTypeData` as `Range`, where a wand can have its
own.

**Renames that are safe** (C++-internal, no Blueprint references): `SwingAxe` →
`SwingTool`, `Shoot` → `FireWeapon`.

**Renames that are NOT safe, and are deliberately deferred:**
`WeaponStaticMeshComponent` (which is misleadingly a `USkeletalMeshComponent`),
`MuzzleFlash`, `BulletSpawnLocation`, `FPWeaponMesh`.

These are component subobjects with values assigned in `BP_FPPlayerCharacter` —
the Niagara system, the meshes. Renaming a component subobject can silently drop
those Blueprint values, which is exactly the class of failure that is painful to
notice and painful to undo. They need `CoreRedirects` entries and a deliberate
open-the-Blueprint-and-check pass afterwards. Worth doing, but as its own
opt-in job with nothing else in flight, not folded into a refactor.

Moving `WeaponTraceRange` off the character does mean any Blueprint override of
it is lost. The default is the same either way, so the stakes are nil.

## Step 4 — the first wand

Where behaviour actually gets added. The minimal version:

- `UWandItemData : UEquippableItemData`, carrying damage, range, cooldown and
  which projectile to spawn.
- `ASpellProjectile`, a replicated actor with a speed, a lifetime, and damage
  applied on hit through the same `DamageActor` path as everything else.
- `UWandItemData::UsePrimary` spawns one. That is the whole integration, because
  step 1 already made the dispatch polymorphic.

**Design questions deliberately left open**, because they are yours to answer
and the answers change the shape:

- Is there a mana or resource cost, or is cooldown the only limiter?
- Cast time and a channel/charge animation, or instant on click?
- Do spells vary per wand, or is a wand a "gun" and spells are separate items?
- Should magic damage trees and corpses, or only creatures and players?

The scaffolding above assumes: no mana, cooldown only, instant cast, one spell
per wand, creatures and players only. All of those are easy to change *after*
step 1, which is the point of doing step 1 first.

## Step 5 — extract a combat component (explained, not scheduled)

This is the one to be talked through before it happens.

`PlayerCharacter.cpp` is about 1400 lines and owns movement, footstep sounds,
combat, tree chopping, foliage replacement, interaction, aiming, death, respawn
and debug drawing. The project already solves this elsewhere by splitting jobs
into components — `InventoryComponent`, `HotbarComponent`, `EquipmentComponent`,
`BuildingComponent`, `VitalsComponent` are all separate pieces the character
merely owns. Combat is the one job that never got extracted.

"Extract a combat component" means making a `UCombatComponent` and moving the
combat functions into it — `UsePrimary`, `SwingTool`, `FireWeapon`,
`PerformToolHit`, the aiming state, and the server damage RPCs. The character
keeps a pointer to it and forwards, the way it already does for building.

**The benefit:** combat changes stop touching a file that also owns footsteps and
respawn, so magic work is contained. The file gets meaningfully shorter.

**The cost, and why it is last:** the server RPCs are the fiddly part. RPCs do
work on components, but the component has to be set to replicate and the
ownership chain has to be right, and getting that subtly wrong produces bugs
that only appear on a real client and not on the listen-server host. It is a
large mechanical move across a file that currently works, in exchange for
tidiness rather than capability.

**My honest read:** worth doing eventually, not worth doing now. It buys nothing
that steps 1 to 4 need, and it is the single most likely thing in this document
to break multiplayer in a way that is annoying to diagnose. Better once the
magic system has settled and you know what combat actually contains.

---

## Deliberately not doing

- Deleting guns. `UWeaponTypeData` and the firing path stay working. Guns come
  back later.
- The ADS aim pose (step 6 of `FirstPersonRigCompletion.md`). Gun-specific, and
  the guns are shelved.
- Hit locations and damage multipliers. "A couple of whacks to the head" needs
  these; neither exists and neither is in this plan.
- Touching inventory, hotbar, equipment, vitals, quests or the animal AI.

Also outstanding, unchanged from `FirstPersonRigCompletion.md`: tuning
`CtrlRig_FPWarp` (its step 4). Deferred on purpose — the rig's position relative
to the camera is good enough to work with, and the fine tuning is best done
once, with the first wand in hand, rather than twice.

## Testing

Steps 0 to 3 change no behaviour, so the bar is "everything still works":
the standard 2-client PIE listen-server protocol from
`FirstPersonMigrationPlan.md` — movement, look, pitch clamp, weapon fire, the
interaction trace landing on the crosshair, ADS in and out, hotbar 1-6, build
mode, tree chop, corpse harvest, the other client's view of your pawn, death and
respawn.

Plus these, which are specific to this work:

- Look sensitivity feels the same as before at 60fps, and now feels *the same*
  with the framerate uncapped.
- Holding a movement key through a death and respawn does not crash.
- Escape and the inventory key back out of panels in the same order as before.
- A tool swing damages another player; a shot at another player lands.
- Neither damages the player swinging it.
