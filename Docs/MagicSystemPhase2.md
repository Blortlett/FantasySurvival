# Magic system — Phase 2: two abilities per weapon

Written 2026-09-19. Agreed with John before starting. This is the build
instruction for Phase 2 only. Phase 1 (`MagicSystemPhase1.md`) is built and
working; this picks up from it.

---

## The design rule everything answers to

Unchanged from Phase 1:

**The system must be simple and logical enough that a new player can work it
out, and when they die it must be obvious what killed them and what they did
wrong.**

It settles one thing in this document up front — see "what a charge is allowed
to change" — and it should settle anything else that comes up.

## What Phase 2 is

Every casting weapon has **two abilities**, one per mouse button:

- **Left click — offensive.** Bolt.
- **Right click — utility.** Shield.

Two weapons, differing only in how those two abilities behave:

| | Bolt (left) | Shield (right) |
|---|---|---|
| **Wand** | Hold to rapid fire | 90° front-facing |
| **Staff** | Hold to charge | 360° |

## The staff is not a class

A staff is a `UWandItemData` asset. It is not a new C++ class and it does not
subclass one.

`UWandItemData` is already written as "a wand or staff" and already holds
nothing but data — meshes, sockets, stance, feedback, and which deliveries it
grants. Everything that makes a staff a staff is in the deliveries, not in the
weapon: hold-to-charge is a property of the bolt, 360° is a property of the
shield. A `UStaffItemData` would therefore be a subclass that adds no fields and
overrides no functions, which is a class that exists to be typed rather than to
do anything.

Where the difference actually lives is `UAttackTypeData` subclasses:

| Ability | Class | Assets |
|---|---|---|
| Bolt, rapid | `UProjectileAttackData` — exists, gains auto-repeat | `AT_Bolt_Rapid` |
| Bolt, charged | `UChargedProjectileAttackData` — new | `AT_Bolt_Charged` |
| Shield | `UShieldAttackData` — new, carries an arc in degrees | `AT_Shield_360`, `AT_Shield_90` |

360° and 90° are one class and two assets. The arc is a float, not a type.

That keeps Phase 1's combinatorial shape: a fourth rune works with all four of
these the day it is added, and a fifth delivery works with every rune.

---

## What is in the way

Three things, and they are the actual work. Steps 4 and 5 below are small once
these are done.

**There is no hold.** `ClickAction` is bound on `ETriggerEvent::Started` alone
(`PlayerCharacterController.cpp:228`). One press is one cast. `CastSpell` is a
single atomic transaction — check, feedback, RPC — with no notion of a cast that
is still happening.

**There is no secondary use.** `UEquippableItemData` has `UsePrimary` and
nothing else. Right click is `AimAction`, currently the building ring or the
sights.

**A wand has a list of deliveries, not two slots.** `AllowedAttackTypes` is a
`TArray` the player cycles through with a debug key. Two fixed abilities is a
different shape.

---

## Step 1 — The use API and the input

No behaviour changes here. This is the plumbing the rest sits on.

`UEquippableItemData` gains three siblings to `UsePrimary`, all empty in the
base:

```cpp
virtual void UsePrimary(APlayerCharacter* _User) {}      // exists
virtual void ReleasePrimary(APlayerCharacter* _User) {}
virtual void UseSecondary(APlayerCharacter* _User) {}
virtual void ReleaseSecondary(APlayerCharacter* _User) {}
```

Empty base implementations are the whole of the compatibility story: tools,
weapons, the hammer and building plans override none of them and are untouched.

`APlayerCharacter` gains three forwarders matching `UsePrimary`
(`PlayerCharacter.cpp:666`) — each one asks the equipped item and lets it
answer.

`APlayerCharacterController`:

- `ClickAction` binds `Triggered` and `Completed` as well as the existing
  `Started`. `Triggered` fires every frame the button is down.
- `AimStarted` gains a wand branch ahead of `StartAiming`, with a
  `bAimUsedSecondary` flag so the release reaches `ReleaseSecondary` rather
  than `StopAiming` — exactly the shape `bAimOpenedRadialMenu` already uses for
  the building ring.

Right click is reused rather than given a new Input Action. `StartAiming`
already refuses anything that is not a weapon (`PlayerCharacter.cpp:1524`), so
the two can never both want the press, which is the same argument the building
ring already won on.

**Risk, resolved at first test:** if `IA_Click` has a Hold or Pressed trigger
configured on the asset, `Triggered` will not repeat per frame and rapid fire
will not work. The fix is clearing the trigger on the asset, not in code.

## Step 2 — Two slots on the wand

`AllowedAttackTypes` is replaced by:

```cpp
TObjectPtr<UAttackTypeData> PrimaryAttackType;
TObjectPtr<UAttackTypeData> SecondaryAttackType;
```

This deletes more than it adds. The delivery is now decided by which button was
pressed, so the whole notion of a *selected* attack type goes:
`SelectedAttackType`, `ResolveCastAttackType`, `GetAllowedAttackTypes`,
`AllowsAttackType` and the attack-type half of `Server_SetSpellSelection` all
come out. The rune stays selectable and keeps its debug cycle key.

**Consequence for the radial menus:** Phase 1 planned two radials, one for runes
and one for attack types. With abilities fixed per weapon there is no attack
type to choose, so only the rune radial survives. That is a simplification, and
it is deliberate — what a weapon does is now something a player learns once per
weapon rather than something they configure.

## Step 3 — The cast becomes press, hold, release

`UAttackTypeData` gains three virtuals. Subclasses override the ones they care
about; there is no enum and no switch, for the same reason `UsePrimary` has
none.

```cpp
// True for deliveries that keep going while the button is down. The existing
// Cooldown then sets the rate, so rapid fire needs no timing code of its own.
virtual bool RepeatsWhileHeld() const { return false; }

// Zero means the delivery fires on the press. Above zero means it winds up and
// fires on the release, with the charge clamped to this.
virtual float GetMaxChargeSeconds() const { return 0.0f; }

// Execute gains how long it was charged for — zero for everything that fires
// on the press.
virtual void Execute(APlayerCharacter* _Caster, URuneItemData* _Rune, float _ChargeSeconds) {}

// The other end of a delivery that persists. The shield comes down here;
// everything instant ignores it.
virtual void OnRelease(APlayerCharacter* _Caster) {}
```

`CastSpell` splits into begin / held / release on `APlayerCharacter`, each
taking which button it was. `Server_CastSpell()` becomes a parameterless
`Server_BeginCast` / `Server_EndCast` pair.

**The charge is timed by the server, not reported by the client.** This is the
same rule Phase 1 settled — the client's message names no spell, because a
client that can name its own spell can name its own damage. A client that could
report its own charge duration could report a full charge instantly. So the
server stamps the start in `Server_BeginCast`, and computes and clamps the held
time itself in `Server_EndCast`. The client keeps its own copy for the wind-up
effect and for nothing else.

**Cooldowns become per button.** `LastLocalCastTime` and `LastServerCastTime`
each become a pair. Phase 1's single timer covered one ability; with two, a
shared timer would mean raising a shield eats the next bolt, which is a rule
nobody would guess. One timer per button is still one rule per button.

## Step 4 — The charged bolt

`UChargedProjectileAttackData : UProjectileAttackData`. Adds a maximum charge, a
minimum charge below which the cast fizzles rather than firing weakly, and a
damage multiplier at full charge. Overrides `GetMaxChargeSeconds`.

`ASpellProjectile::InitialiseFromCast` takes the multiplier, so the bolt's
damage is still the rune's number, scaled once at spawn and never replicated.

**What a charge is allowed to change.** Phase 1's rule is that a cast's damage
is the rune's number and nothing else, and it rejected wand multipliers on those
grounds. A charge multiplier survives the same test where a wand multiplier did
not: a wand's multiplier is a hidden property of equipment, where a charge is
something the player did, on purpose, watching it happen. It stays legible only
while it stays visible, so the wind-up effect growing with the charge is part of
the mechanic rather than decoration on it.

The charging state replicates, so other players can see a staff winding up. At
64 players a charged bolt with no tell is a death nobody can explain, which is
the rule at the top of this document.

## Step 5 — The shield

`AShieldBarrier` — a replicated actor attached to the caster, tinted by the
rune. `UShieldAttackData` carries the arc in degrees, a duration cap, and the
rune cost taken when it goes up.

**It stops bolts with collision, not with mitigation.** Phase 1 deferred the
shield because mitigation meant editing `UHealthComponent::DamageActor`, the one
function every damage path in the game flows through. A barrier with collision
does not need that edit at all: a bolt hits it, finds no `UHealthComponent`,
plays its impact and dies, through the path `OnProjectileHit` already takes for
a wall. Nothing in the damage system changes.

The trade is that it stops projectiles and not melee. That is the right trade
here — "your bolt hit his shield" is visible, and a shield that also silently
ate axe swings would be a rule the player has to be told rather than shown.

It blocks the caster's own bolts too. You cannot shoot out of your own shield,
which is what stops the 360° from being free, and is the first thing that makes
the wand's 90° worth holding.

It comes down on release, on the duration cap, on death, and on unequip.

**Tuning left open:** as written the 360° is strictly better than the 90°. The
wand's shield needs something back — cheaper, longer, or it reflects — and that
is a data decision for John rather than a number to guess at here.

---

## Testing — 2-client PIE listen server

Phase 1's protocol still has to pass in full. On top of it:

- Holding left click with a wand fires at the cooldown rate and no faster, and
  the other client sees every bolt.
- Runes leave the backpack once per bolt, and the count drops on both machines.
- Holding left click with a staff fires nothing until the release.
- A charge released early lands for less than a full one; a charge released
  below the minimum fizzles and spends nothing.
- The other client can see a staff charging before the bolt exists.
- A raised shield stops another player's bolt, and stops the holder's own.
- The shield falls on release, on its duration cap, on death and on unequip.
- Charging and shielding both survive death and respawn without sticking on.
- Right click still opens the building ring with a plan in hand, and still aims
  a weapon.

## Ground rules

Unchanged from Phase 1, and they are not negotiable:

- **Never use git worktrees.** Work directly in the main checkout.
- **Never commit.** Leave the tree dirty; John commits his own work.
- **Comments describe the algorithm, never defend the change.**
- `/Docs/` and `/.claude/` are gitignored on purpose.
- Build with:
  `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" CoopSurvivalEditor Win64 Development -Project="C:\Users\John\source\repos\WinterCoopSurvival\CoopSurvival.uproject" -WaitMutex`
  Close the editor first — Live Coding holds the module lock.

## Build order

Steps 1 to 3 are the machine; 4 and 5 are small once it exists. Step 3 is a
clean seam to stop and playtest at, with rapid fire working and nothing else.

## Related documents

- `MagicSystemPhase1.md` — runes, wands and projectile spells. Built.
- `FantasyPivotPlan.md` — names wands and staffs as the primary combat method.
