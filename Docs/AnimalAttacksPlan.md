# Animals — attack lists and ranged attacks

Written 2026-11-11. Follows on from `AnimalAwarenessPlan.md`. Ground animals get a
list of attacks instead of one hard-coded swing, and an attack in that list can
throw a projectile. The first user is the Rock Monster, throwing rocks with
`Rock_throw_Anim`.

---

## Where things stand

- **One melee attack per animal.** `AAnimalCharacter` carries a flat set of
  combat fields: `AttackRange`, `AttackReach`, `AttackLungeSpeed`,
  `AttackAngleTolerance`, `AttackWindup`, `AttackDamage` and `AttackCooldown`.
- **ATTACK runs in phases.** `AAnimalAIController` runs ATTACK as READY →
  WINDUP → COOLDOWN. Damage is settled at the strike, at the end of the windup,
  against `max(AttackReach, AttackRange)` and the angle tolerance.
- **CHASING enters ATTACK on distance alone.** That happens when the perceived
  target is within `AttackRange`. ATTACK drops back to CHASING once the target
  passes `AttackRange × AttackBreakMultiplier` or can't be perceived.
- **An unreachable target ends the chase.** After `UnreachableGiveUpTime` with
  no full path, the animal ignores that player for `GiveUpIgnoreTime` and runs
  away.
- **Clients learn about a swing from `AttackCounter`.** It is a replicated
  `uint8` that the server bumps once per swing. `OnRep` raises `OnAnimalAttack`,
  and `UAnimalAnimInstance` plays its single `AttackMontage` / `AttackAnimation`.
- **Projectiles already exist.** `ASpellProjectile` with `UProjectileAttackData`
  is what the player's spells and `ADragon::FireProjectile` use. That covers
  spawning on the server, replication, ignoring the caster, damage and splash,
  and the Dragon already aims ahead of a moving target.

---

## Attack list

`AAnimalCharacter` gets `TArray<FAnimalAttack> Attacks`, which replaces the flat
combat fields. Each entry is one attack the animal can make:

| Field | Used by | Meaning |
|---|---|---|
| `Kind` | all | `MELEE` or `RANGED` |
| `MinRange`, `MaxRange` | all | The band of distances this attack can be started from |
| `Windup` | all | Time from the start of the attack to the strike or release |
| `Recovery` | all | Time after the strike the animal stands before anything else can start |
| `Cooldown` | all | Time after the strike before *this* attack can be used again |
| `Animation` | all | Montage or sequence played on every machine when the attack starts. If empty, the anim instance's own `AttackMontage` / `AttackAnimation` plays. |
| `Damage` | melee | Taken off the target on a hit |
| `Reach` | melee | Maximum distance at the strike (0 = `MaxRange`) |
| `AngleTolerance` | melee | Degrees off dead-ahead at the strike |
| `LungeSpeed` | melee | Movement speed towards the target during the windup |
| `Projectile` | ranged | A `UProjectileAttackData`. Its projectile class, damage and splash are used. |
| `ReleaseSocket` | ranged | Mesh socket the projectile spawns from (falls back to the head) |
| `bLobbed` | ranged | Throw in an arc under gravity instead of straight |

Entries are inline structs, not data assets. Each species tunes its own, and
the projectile data asset is what gets shared.

### Choosing an attack

When a decision runs in CHASING or in ATTACK's READY phase, the animal walks the
list in order. It takes the first attack that meets all of these:

- it is off its own cooldown,
- the target's distance is inside `[MinRange, MaxRange]`,
- the target is perceived (so nothing is thrown through walls).

List order is the priority. That is how "throw first, then close in" comes out
of the data. For the Rock Monster:

1. Throw, 6–20 m, cooldown ~8 s.
2. Melee, 0–2 m.

At 15 m only the throw fits. The monster stops, throws, and goes back to
chasing. With the throw on cooldown it closes in and melees. Once the cooldown
is up, a player who backs off gets another rock. An animal with only a melee
entry behaves exactly as it does today.

### Recovery and cooldowns

*Changed during the build:* the single cooldown is split in two, because an 8 s
throw cooldown would otherwise have the monster stand still for 8 s after
every throw.

- **Recovery** is how long the animal stands after the strike, usually the
  rest of the animation. Nothing else starts until it is over, so attacks never
  overlap. The animal only picks a new attack in READY. WINDUP runs to its
  strike, then the recovery phase runs for that attack's `Recovery`.
- **Cooldown** is per attack. It is the time from the strike until that attack
  can be chosen again, kept in an array beside `Attacks` on the controller.
  There is no shared gap between different attacks.

### Leaving ATTACK

In READY, if no attack fits:
- a perceived target still within the longest melee reach × `AttackBreakMultiplier`
  keeps the animal in ATTACK, waiting for the melee cooldown, as before;
- otherwise it goes back to CHASING. CHASING then either closes in or holds
  ground to throw (see "Unreachable targets").

---

## Ranged attack

At the end of the windup, the server spawns `Projectile->ProjectileClass` at
`ReleaseSocket`, deferred, and calls `InitialiseFromCast` with the animal as the
caster. This is the same path as `ADragon::FireProjectile`. The aim leads a
moving target using the same two-pass flight-time estimate.

- **Straight throws** aim at the predicted point.
- **Lobbed throws** use `UGameplayStatics::SuggestProjectileVelocity` with the
  projectile's speed and gravity to find an arc to the predicted point. If no
  arc reaches it, the throw falls back to a straight one. The projectile
  Blueprint needs a gravity scale above 0 for this.
- A thrown projectile can't be dodged by turning, so ranged attacks skip the
  angle check. The animal faces its target through the windup, as it does now.
- A miss costs the full cooldown, like melee.

The rock itself is a Blueprint subclass of `ASpellProjectile` with a rock mesh,
plus a `UProjectileAttackData` asset for its damage. Both are made in the
editor.

`InitialiseFromCast` takes an `APawn*`, and the Dragon already calls it, so an
animal caster should work unchanged. Step 4 confirms that damage is credited to
the animal and that the projectile ignores the animal's own capsule.

---

## Unreachable targets

When the target is unreachable but the animal has a ranged attack that fits, it
attacks instead of giving up:

- In CHASING, if a ranged attack has the perceived target inside its
  `[MinRange, MaxRange]` band (cooldown or not) and the target is unreachable,
  the animal **holds its ground**. It stops, faces the target, and throws each
  time the cooldown comes up, instead of walking to the end of a partial path
  and inside the throw's minimum range. An animal with no melee attack holds
  the same way against a reachable target.
- While holding, the give-up timer is restarted every decision, so it only
  counts time with nothing to throw at the player.
- While holding, reachability is re-checked every decision with a synchronous
  path query that doesn't move the animal. A player who comes down within reach
  is chased and meleed straight away. The cost is the same as the repath
  CHASING already ran every decision against an unreachable target.
- If the player moves out of throwing range, or out of sight, the unreachable
  timer starts again and the existing give-up path applies.

Rocks and bases are no longer safe from an animal that can throw. A player has
to break line of sight or get out of range.

---

## Clients and replication

- `AttackCounter` stays as the "an attack started" signal. A replicated
  `uint8 AttackIndex` sits beside it, and both are set together before the
  counter is bumped. `OnAnimalAttack` gains the index as a parameter.
- `UAnimalAnimInstance::HandleAnimalAttack` plays `Attacks[Index].Animation`.
  If that is empty, it falls back to the anim instance's `AttackMontage` /
  `AttackAnimation`, so existing animals keep their swing with no editor
  work.
- The projectile is an ordinary replicated `ASpellProjectile`: one short-lived
  actor per throw. No per-tick work is added, and nothing loops over players,
  so the cost at 64 players is the same as a player casting a bolt.

---

## Existing animals

*Added during the build.* The old flat fields are still on `AAnimalCharacter`
as hidden `UPROPERTY()`s, so their saved values still load.
`AAnimalCharacter::PostLoad` copies them into `Attacks[0]` once, and sets
`bLegacyAttackMigrated`. The constructor seeds `Attacks` with one default melee
entry for this. The old `AttackCooldown` becomes both `Recovery` and
`Cooldown`, which is how it behaved before. Saving a Blueprint stores the
migrated list. After that, the old fields can be deleted in a later change.

`ASpellProjectile` drops its `MaxSpeed` cap when its gravity scale is above 0,
so a lobbed throw isn't slowed on the way down. Spells all have gravity 0 and
are unchanged.

---

## Build steps

1. **Data.** Add `EAnimalAttackKind` and `FAnimalAttack`, and add `Attacks` on
   `AAnimalCharacter`. Remove the flat combat fields. Add a helper for the
   widest `MaxRange`.
2. **Controller.** Add per-attack ready times and a chosen attack index. Change
   CHASING to enter ATTACK when an attack fits. The READY phase chooses an
   attack, waits or leaves as above. Windup, strike and lunge read the chosen
   entry. `RequestChasePath`'s partial-path check uses the melee reach.
3. **Ranged strike.** Spawn the projectile, with lead aim and an optional
   lobbed arc.
4. **Unreachable targets.** Hold the unreachable timer while a ranged attack
   fits. Check that damage credit and ignore-caster work with an animal caster.
5. **Replication and animation.** Add `AttackIndex`, pass it through
   `OnAnimalAttack`, and have the anim instance play from the attack entry.
   Remove the old anim instance attack properties.
6. **Build.**
7. **Editor (user, or the editor MCP).** Check that existing animals show their
   migrated melee entry, and re-save them. Make the rock projectile Blueprint and its
   `UProjectileAttackData`, and add a release socket on the Rock Monster's
   hand. Add the throw entry ahead of its melee entry, using `Rock_throw_Anim`.
8. **Playtest.** Use two PIE clients, then a listen server. Check: throws at
   range, then melee up close; no overlapping attacks; throws at a player on an
   unreachable rock; gives up once out of range or sight; other animals
   unchanged.
