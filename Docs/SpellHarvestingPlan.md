# Spell harvesting — which hits pay out

Written 2026-11-07. Agreed with John the same day.

---

## Where things stand

`UHarvestableComponent` listens to its sibling health component's `OnHit` and
`OnDeath` and pays whoever caused the damage, as long as they are an
`APlayerCharacter`. It never asks *what* did the damage. So:

- A wand or staff bolt that hits a tree, rock or corpse pays the caster, and so
  does its splash. So does a gun shot through `Server_ShootActor`.
- Allan's Spectral Swing (`ASpellHarvestST`, spawned by `UHarvestingAttackData`)
  harvests through the same gap. It calls `DamageActor` with the caster exactly
  as a fireball does. Nothing marks its hits as harvest hits.
- Damage from anything that does not pay out is not counted against the node's
  yield. A fireball that takes a tree to half health leaves that half for the
  next axe swing to collect, because payout is measured by how far the pool has
  fallen.

Spectral Swing also had its own copy of the tool's harvest code. That copy
hardcoded `Harvest.Wood`, had no impact effects, logged on every tick and
replicated movement for an actor whose root never moves.

## The rule

**Only an explicit harvest hit pays.** Ordinary damage still wears a node down
and still depletes it (a tree hit by fireballs falls), but what it wore off is
used up and paid to nobody.

- `UHarvestableComponent::ApplyHarvestHit(Damage, Harvester)` is the one way to
  harvest. It damages the sibling health pool and pays the harvester for what
  came off.
- `UHealthComponent::DamageActor` called directly is destruction. The share of
  the yield it removes is drawn out of the bag and thrown away, so the totals
  stay exact and the next harvester gets only what is still there.

The delegate signatures on `UHealthComponent` do not change. Nine classes bind
`OnHit`/`OnDeath`, and only the harvestable component cares about the
difference. `ApplyHarvestHit` raises a flag around its own `DamageActor` call,
and the component's handler reads it.

## Harvest spells

A spell harvests the same way a tool does: through the shared node path on
`APlayerCharacter` (sweet spot, gather rate, impact chips). The difference is
only where the gather rates come from.

- `UHarvestingAttackData` holds the spell's tuning: `HarvestDamage`,
  `GatherRates` and `DefaultGatherRate`, keyed by `Harvest.*` tag like
  `UToolItemData`. A spell good at wood lists `Harvest.Wood`, and a stone spell
  later is just another asset.
- `ASpellHarvestST` is the swing you can see plus the hit check on the server.
  It reads its tuning from the attack data that spawned it.

## Build steps

1. `UHarvestableComponent`: add `ApplyHarvestHit`. Split the draw from the
   grant, so a non-harvest hit can draw its share and throw it away.
2. `APlayerCharacter`: pull the node half of `ApplyToolHitToActor` into
   `HarvestNode(Target, Harvestable, Damage, ImpactPoint, ...)`, and the foliage
   stand-up in `Server_ToolHitFoliage` into `StandUpFoliageNode`. The tool path
   and the spell path both call them. Delete `ApplySpellHitToFoliage`.
3. `UHarvestingAttackData`: add the gathering fields and hand itself to the
   spawned swing with a deferred spawn.
4. `ASpellHarvestST`: use the shared path, drop the hardcoded tag and the
   per-tick logs, stop replicating movement, play the swing on every machine
   (the pivot is a child component and never replicated anyway) and run the
   hit check on the server only.
5. Editor: on `DA_SpellHarvestingSmall`, set `GatherRates` to
   `Harvest.Wood → 1.0`. Until that is set the spell gathers at
   `DefaultGatherRate`, which is 0, meaning nothing.

## Things to check in play

- A fireball on a tree: no wood, and the tree falls after enough hits.
- Fireball a tree to half health, then axe it: about half the usual wood.
- Spectral Swing on a painted tree and on a standing node: wood, chips, and
  the sweet spot appears.
- A fireball on an animal corpse: no meat.
