# Magic system — Phase 3: spells are attacks, weapons choose from a list

Written 2026-10-10. Agreed in discussion before starting. Phases 1 and 2
(`MagicSystemPhase1.md`, `MagicSystemPhase2.md`) are built and working; this
replaces part of their foundation rather than adding on top of it.

---

## The design rule everything answers to

Unchanged:

**The system must be simple and logical enough that a new player can work it
out, and when they die it must be obvious what killed them and what they did
wrong.**

Phase 3 serves it better than the old model did: a spell is now one asset, so
"what killed me" has one answer — *Fire Bolt* — rather than "the fire rune's
damage, times the staff's charge, delivered by the charged-bolt attack type".

## What changes, in one paragraph

Until now a cast was **rune × attack type**: the player picked an element (the
rune), the weapon and button fixed the delivery (the attack type), and the two
multiplied. Every wand accepted every rune, and an element was nothing but a
damage number and a colour.

From Phase 3 the **attack type is the whole spell** — damage, splash, the
Blueprint it spawns, its animations, its sounds and its cost. A **rune is ammo**
and nothing else. Each wand or staff lists the spells it can cast, and holding
**R** brings up a radial of that list to choose the primary spell.

## Why

Phase 1's two-axis model only worked while elements differed by number and
colour. The first element that needs to *behave* differently — fire splashes,
earth does not — needs a bridge between the axes (a projectile map keyed by
rune, splash fields on the rune). One asset per spell removes the bridge.

What it costs, accepted on purpose:

- Authoring is now elements × deliveries rather than elements + deliveries.
  *Fire Bolt*, *Earth Bolt*, *Charged Fire Bolt* and *Charged Earth Bolt* are
  four assets. A new element does not work with every delivery for free.
- Two weapons listing the same spell asset cast exactly the same spell,
  animation included. A variant is a second asset.

---

## Decisions

### 1. Runes are per-element ammo, and every altar makes every rune

- A spell names the rune it spends (`CostRune`) and how many (`RuneCost`).
  *Fire Bolt* spends fire runes, *Earth Bolt* spends earth runes.
- **Any altar can infuse raw rune into any element.** All altars are the same;
  the player picks the element at the altar. This is what keeps a weapon from
  being dead weight: no earth runes is one altar trip away from fixed.
- **There is no raw-rune fallback spell.** A spell with no runes to pay for it
  fizzles, as now. The radial shows each spell's carried rune count and greys out
  any the player cannot afford, so the problem is visible before the click.
- The rune keeps its colour, renamed `ElementColour` (a CoreRedirect carries old
  values across). A spell's colour is its `CostRune`'s colour
  (`UAttackTypeData::GetSpellColour`), which tints the cast burst, the barrier
  and the altar glow. **Projectiles are not tinted at all** — the replicated
  `ProjectileColour` is gone, because every spell names its own projectile
  Blueprint with its own Niagara system.

### 2. Damage and splash live on the projectile attack type

On `UProjectileAttackData`, not the base `UAttackTypeData` — a shield has no
damage.

- `Damage` — impact damage. A charged attack still multiplies it by the charge
  multiplier at spawn, exactly as it multiplied the rune's damage before.
- `bSplash`, with `SplashRadius`, `SplashDamageFraction` and
  `SelfSplashFraction` shown only while it is ticked (`EditCondition`).

The base `UAttackTypeData` carries what every spell has: `DisplayName`, `Icon`,
`CostRune`, `RuneCost`, `Cooldown`, feedback and animations.

### 3. The radial chooses the primary spell only

- The weapon's primary becomes a list: `CastableAttacks`.
- The secondary stays one fixed `SecondaryAttackType` per weapon, and pays its
  own `CostRune` rather than spending whatever element the primary is on.

### 4. The choice is remembered per hotbar slot, and forgotten on any change

- Stored on the pawn as `HotbarSpellChoices`, a list of `{SlotIndex, Attack}` —
  a `TMap` cannot replicate. Replicated to everyone (it is a handful of
  entries), so every machine resolves the same spell through
  `APlayerCharacter::GetCastAttack` and animates the cast correctly. No separate
  derived pointer is needed.
- **Any change to a slot drops its entry.** Moving the wand from slot 2 to slot
  4 forgets the choice, as does dropping it, moving it to the backpack, dying, or
  anything else that changes the slot. Kept deliberately simple while the core
  features are built; following an item between slots can come later.
- With no entry for the active slot, the weapon casts the first entry in
  `CastableAttacks`.
- The choice is refused while a cast is standing (wind-up or shield), and the
  radial will not open then either.
- The server validates every choice: the attack must be in the equipped
  weapon's `CastableAttacks`. The old `Server_SetSelectedRune_Validate` accepted
  anything.
- The selection RPC and the cast RPCs are both reliable on the pawn, so they
  arrive in order — choosing and immediately casting cannot cast the old spell
  on the server.

### 5. Animations move from the weapon to the attack type

- `FCastMontageSet` moves onto `UAttackTypeData`. The three lookups in
  `APlayerCharacter` that read `Wand->GetCastMontages(Slot)` read the resolved
  attack instead.
- This also fixes a weapon whose list mixes an instant and a charged spell —
  the montages follow the spell, not the button.

### 6. Cast feedback moves to the attack type

`CastSound`, `FizzleSound`, `CastEffect`, camera shake, FOV kick and every
charge-feedback field move from `UWandItemData` to `UAttackTypeData`. Today they
are all fire sounds sitting on the weapon, so an earth cast would sound like
fire.

---

## What was built (C++, 2026-10-10)

All of the C++ for 3a–3d is in and builds. Nothing is committed.

| Area | Change |
|---|---|
| `URuneItemData` | `Damage` removed. `ProjectileColour` → `ElementColour` (CoreRedirect in `DefaultEngine.ini`). Plain ammo plus a colour. |
| `UAttackTypeData` | `CostRune`, `RuneCost`, `Cooldown`, `CastMontages`, `Feedback` (`FCastFeedback`: cast/fizzle sounds, cast effect, shakes, FOV kick, all charge feedback), `GetSpellColour()`. `Execute(Caster, ChargeSeconds)` — no rune. |
| `UProjectileAttackData` | `Damage` (default 20, which is what every rune had), `bSplash`, `SplashRadius`, `SplashDamageFraction`, `SelfSplashFraction`. |
| `UShieldAttackData` / `AShieldBarrier` | No rune parameter. Barrier colour from the spell. "Still granted" asks `GetCastAttack(Secondary)`. |
| `ASpellProjectile` | Takes damage and splash from the spell. Replicated colour and all tinting removed. Server-only splash (below). |
| `UWandItemData` | `CastableAttacks` (array) + `SecondaryAttackType`. `GetDefaultPrimaryAttack`, `CanCastPrimary`. Old fields kept hidden for migration (below). |
| `APlayerCharacter` | `SelectedRune`, `ResolveCastRune`, `Server_SetSelectedRune`, `GetCarriedRunes` deleted. `HotbarSpellChoices` (replicated to all), `GetCastAttack(Slot)`, `SelectPrimaryAttack`, `Server_SelectPrimaryAttack`, prune on hotbar `OnSlotChanged` (server). Every cast path reads the spell for cost, montages and feedback. |
| `APlayerCharacterController` | `RadialMenuAction` opens the spell ring when a wand/staff is held (`OpenSpellMenu`), the building rings otherwise. Spell options show cost and carried count, greyed when unaffordable. Choosing calls `SelectPrimaryAttack`. `Server_SetRuneAltarRecipe`. |
| `URuneAltarInventoryComponent` / `ARuneAltar` / `URuneAltarWidget` | `Recipes` array; input slot accepts any recipe's raw material. Replicated `SelectedRecipeIndex` on the altar; changing it stops infusion. Widget has optional `PreviousRecipeButton`, `NextRecipeButton`, `RecipeLabel`. |

### Splash, server only — decided

On a hit: an overlap sphere of `SplashRadius` (pawns only — players and
animals, not trees or rock) at the impact point. The actor hit directly takes
`Damage` and no splash. Everyone else takes `Damage × SplashDamageFraction`
falling off linearly to zero at the edge, if a visibility trace from the impact
reaches them.

- **The caster takes their own splash**, scaled by `SelfSplashFraction`
  (default 0.5).
- **A bolt stopped by a shield still splashes, on the attacker's side only**:
  anything nearer the barrier's centre than the impact point is behind the
  shield and skipped, which includes the shield's owner.

### Structure splash (2026-11-14)

A spell can opt in to splashing building pieces for raiding:
`bSplashDamagesStructures` and `StructureSplashFraction` on
`UProjectileAttackData`, shown only while `bSplash` is ticked. Off by
default, so only spells authored to raid (the staff's `DA_Bolt_Charged`)
hurt bases with their splash; wand bolts do not.

- When on, the splash overlap also queries `ECC_Building`. Anything on that
  channel with a `UHealthComponent` takes
  `Damage × StructureSplashFraction × falloff`, kept separate from
  `SplashDamageFraction` so raid tuning does not change player combat.
- Pieces are measured to the nearest point on their collision rather than
  their pivot, since a 3 m wall's pivot can be far from the impact. Falloff and
  the line of sight trace both use that point, so a wall still shelters the
  pieces behind it.
- The line of sight trace ignores the actor hit directly. A piece meeting it
  at a corner has its nearest point tucked against the hit piece's thickness,
  and without this the hit piece hid its own neighbours from the blast.
- The piece hit directly takes `Damage` and no splash, same as a player.
- Cost: one sphere overlap per impact as before, with one more object type in
  it. No tick, nothing replicated.

### Migrating existing data

Nothing has to be re-entered by hand for the move:

- `UWandItemData` keeps its old `PrimaryAttackType`, montage and feedback fields
  as hidden, editor-only properties. On load, `PostLoad` lists the old primary
  as the only `CastableAttacks` entry and copies the montages and feedback onto
  the wand's two spells wherever a spell has none of its own. Both spells get
  the feedback, because the wand's one set used to play for both buttons.
- `URuneAltarInventoryComponent` keeps its old single `Infusion` hidden and
  copies it into `Recipes` on load if `Recipes` is empty.
- The copy repeats on every load until the spell assets are saved, so nothing is
  lost if they aren't — but save them. Once they are, the hidden legacy fields
  can be deleted from the C++.

---

## Editor checklist

### 1. Open and save (the migration)

1. Open the editor, then open `DA_Wand` and `DA_Staff`.
2. Check `DA_Bolt_Rapid`, `DA_Shield90`, `DA_Bolt_Charged`, `DA_Shield360` now
   show the montages and sounds under **Animation** / **Feedback**.
3. Check `DA_Wand` and `DA_Staff` show their bolt under **Wand | Spells →
   Castable Attacks**.
4. Check `BP_RuneAltar`'s inventory component has the fire recipe under
   **Recipes**.
5. **Save All.**

### 2. Values the migration can't know

- `CostRune` on all four spells → `DA_RuneFire` (shields included — they now
  pay their own cost). **Without it no spell can be cast.**
- `DA_Bolt_Rapid` and `DA_Bolt_Charged`: tick `bSplash`, tune radius/fractions.
- `DisplayName` and `Icon` on each spell for the radial.
- Set `ElementColour` on the runes (all white today) — it now colours the cast
  burst, barrier and altar glow.

At this point the game should play as before, plus fire splash.

### 3. R radial

- New `IA_SpellSelect` (digital, hold) mapped to **R** in
  `IMC_PlayerMappingContext`; assign it to **Radial Menu Action** on
  `BP_PlayerCharacterController`. Check R is not already bound.
- Remove the old debug keys `IA_ChangeRuneType` / `IA_ChangeAttackType` and
  any Blueprint nodes still using them.

### 4. Altar recipes

- On `BP_RuneAltar`'s inventory component, add a recipe per element (raw rune
  → fire, water, earth).
- In `WBP_RuneAltar`, add two buttons named `PreviousRecipeButton` and
  `NextRecipeButton` and a text block named `RecipeLabel`.

### 5. Earth content

- `DA_RuneEarth`, plus its altar recipe.
- `BP_RockProjectile` and `BP_RockChargedProjectile`, subclassing
  `BP_SpellProjectile`: rock mesh, dust trail, rock impact effect and sound.
- Duplicate `DA_Bolt_Rapid` → `DA_EarthBolt` and `DA_Bolt_Charged` →
  `DA_EarthBolt_Charged` (montages come with them). Set: higher `Damage`,
  `bSplash` off, rock projectile, earth sounds, `CostRune` earth.
- Add them to `CastableAttacks` on `DA_Wand` and `DA_Staff`.

## Later clean-up (C++)

- Delete the hidden legacy fields on `UWandItemData` and the legacy `Infusion`
  on the altar component, once the assets above are saved.

## Not in this phase

- Remembering a spell choice when a weapon moves between hotbar slots.
- Choosing the secondary from a list.
- `Content/Assets/VFX/MixedVFX/Blueprints/BP_Projectile` is a marketplace demo
  actor, not an `ASpellProjectile`. Use it as a VFX source only.
