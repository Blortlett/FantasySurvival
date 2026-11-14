# Dragon — combat

Written 2026-11-07. Builds on `DragonPatrolPlan.md`. Agreed with John and
built the same day.

The dragon picks a fight with armed players, holds that fight until someone
dies, and attacks with two moves: a **hover attack** that spits projectiles,
and a **strafing run** (a bombing run, flown straight over the target). Both
fire the same projectile for now. Later, the strafing run gets a held fire
breath, like a flamethrower, once there is a VFX for it.

---

## Where things stand

Taken from the code and the editor on 2026-11-07.

- **The dragon patrols.** `ADragon` flies a replicated chain of Hermite legs
  (see the patrol plan). It has no health, no collision and one animation. At
  scale 1 it is about 61 m long, which John is happy with.
- **Wands and staffs are one class.** Both are `UWandItemData`. Tools are
  `UToolItemData`. "Has a weapon in the hotbar" is "some hotbar slot holds a
  `UWandItemData`".
- **Projectiles can be reused, but only players can fire them.**
  `ASpellProjectile` already does flight, hits, splash, shields, impact
  effects and replication. Its caster is typed `APlayerCharacter`, used only
  as an actor (ignore on move, credit for damage, skip in splash).
  `UProjectileAttackData::Execute` aims along a player's view, so the dragon
  needs its own way to launch one.
- **The VFX is already on a projectile.** `NS_Free_Magic_Projectile1_Base` is
  used by `BP_ChargedProjectile`.
- **Damage goes through `UHealthComponent`.** Spells call `DamageActor(Damage,
  Caster)` on whatever they hit, and `OnDeath` / `OnHit` broadcast the
  attacker. A player's `UVitalsComponent` derives from it, and
  `APlayerCharacter::IsDead()` says whether they are down.
- **There are animations for everything in this pass.** `Flying_to_hover`,
  `Hover_Idol`, `hover_attack` and `flying_attack` all play on the dragon's
  skeleton (bound to it with Replace Skeleton). The mouth is around `AllosaurHead` /
  `AllosaurHeadBone0`. The physics asset `flying_idol_0-30_PhysicsAsset` can
  give per-bone hit boxes.

---

## Behaviour

### Who it picks

- Every half second the server looks for players within **80 m measured
  flat** of the dragon, at any height, who are alive and carry a wand or
  staff anywhere in their hotbar. The nearest one becomes the target.
- **It has to see them** (added 2026-11-15). A Visibility trace from the mouth
  must reach the player's eyes or the middle of their body, so walls, roofs
  and ruins hide players the same way they block the fire breath. The cheap
  checks run first and the traces go nearest first, stopping at the first
  player seen. Sight only matters when spotting: a target who hides afterwards
  stays the target.
- **Any player who damages the dragon** becomes a target, armed or not, at
  any distance and whether it can see them or not.

### How long it stays on them

Once the dragon has a target, it keeps it until:

| Event | Result |
| --- | --- |
| Target dies | Looks for the next armed player in range at once; patrols if there is none |
| Target disconnects | Same as above |
| Dragon dies | Fight over |
| Another player damages the dragon | Switches to them, but only once it has held the current target for at least `MinTargetTime` (10 s), so two players can't make it flip every hit |

There is no leash. It chases the target anywhere, off the map included. A
target who puts their wand away stays the target.

### What it does in a fight

It alternates between the two attacks. It picks at random, but never the same
one three times running.

**Hover attack**
1. Flies to a point `HoverDistance` (40 m, flat) from the target and
   `HoverHeight` (25 m) above them, slowing to a stop as it arrives.
2. Hovers there facing the target. Every `HoverFireInterval` (2.5 s) it plays
   `hover_attack` and spits a projectile from its mouth, aimed where the
   target will be when the projectile gets there.
3. If the target moves more than `HoverRepositionDistance` (25 m) away from
   where the dragon expected them to be, it drifts to a new hover point.
4. After `HoverDuration` (10 s) it takes off into the next attack.

**Strafing run** (projectile for now, fire breath later)
1. Swings out to a start point `RunLength` (120 m) back from the target,
   lined up with the target.
2. Flies straight over the target at `RunHeight` (30 m above them), playing
   `flying_attack`, and fires `RunShots` (3) projectiles at the target as it
   closes.
3. Carries on `RunLength` past the target, then turns for the next attack.
   The run commits to where the target was when it started.

### Health and death

- `UHealthComponent`, `MaxHealth` 1500. Player spells hit the mesh's physics
  bodies.
- On death the dragon goes limp and falls on every machine (ragdoll). After
  `CorpseTime` (30 s) it hides. After `RespawnTime` (5 min) it reappears at
  its patrol height with full health and resumes patrolling. Loot comes later.

---

## Design

### Flight

The fight keeps the patrol's model: the server sends a short flight plan, and
every machine computes the motion from it against the server clock.
`FDragonFlightPath` gains:

- **`Mode`**: `Path` (Hermite legs, as now) or `Hover`.
- **`StartVelocity`**: the velocity at the start of the first leg, given
  explicitly rather than derived from the point before it. A plan can then
  be replaced from wherever the dragon is, at whatever speed, without a kink.
  This is how chasing, lining up a run and taking off from a hover start.
- **`bArriveAtRest`**: the last leg ends at zero velocity, so the dragon slows
  into a hover instead of stopping dead.
- **`HoverLocation`** and **`FocusActor`**: in `Hover`, every machine holds
  the dragon there with a slight bob and turns it towards `FocusActor` (the
  target pawn, which every client already has). The facing is never sent.

A plan changes a few times per attack, so the cost stays a few small updates
every few seconds per dragon, whether one player is watching or 64.

### The brain

Server only, in `ADragon`, on timers rather than Tick:

- A 2 Hz target scan. It loops over the game state's player array, does a flat
  distance check, and scans the hotbar only for players in range. That's 64
  distance checks per dragon every half second.
- A state machine: `Patrol → Engage → (HoverAttack | StrafingRun) → …`, with
  `Dead` reachable from anywhere. Each state sets a new flight plan when it
  starts and schedules its own next step.
- `OnHit` from the health component handles a damaged dragon picking up a new
  target.

### Projectile

- Widen `ASpellProjectile`'s caster from `APlayerCharacter` to `APawn`.
  Nothing on it uses the player type. The players' cast path is unchanged.
- The dragon spawns `ProjectileAttack->ProjectileClass` itself, from a mouth
  socket, aimed with lead. It uses `UProjectileAttackData` only for the class
  and damage numbers.
- New assets: `BP_DragonProjectile` (an `ASpellProjectile` with
  `NS_Free_Magic_Projectile1_Base` as its trail, a bit larger and faster than
  the player version) and `DA_DragonProjectile` (25 damage, 300 cm splash).

### Animation

There is no Anim Blueprint and there are no montages. The editor MCP can't
author anim graphs, and five clips don't need a state machine.

- `UDragonAnimInstance` is a native anim instance with its own
  `FAnimInstanceProxy`. Its `Evaluate` samples the current clip and, during a
  crossfade, the previous one, and blends them over `AnimBlendTime`.
- Each machine works out the pose itself. "Hovering" means the evaluated
  flight speed is below `HoverSpeedFraction` × `FlightSpeed`, which every
  machine computes the same way from the same flight plan.
- The only animation state replicated is a `uint8 AttackCounter`. When it
  changes, the anim instance plays `HoverAttackAnim` or `FlyAttackAnim` once,
  depending on the pose. The projectile arrives as a normal replicated actor.
- Slowing from the fly loop into a hover plays `FlyToHoverAnim` first.
  Speeding up crossfades straight back to the fly loop.
- The clips are set on `BP_Dragon` (`Dragon|Animation`), and the mesh's anim
  class is `DragonAnimInstance`.
- The dedicated server still doesn't animate. It finds the mouth from the
  `Mouth` socket (on `AllosaurHead`) in the reference pose, which is the
  flying pose.

---

## Build steps

1. `ASpellProjectile`: widen the caster to `APawn`. **Done.**
2. `FDragonFlightPath`: add `StartVelocity`, `bClosed` and `bArriveAtRest`.
   A hover is a closed path that arrives at rest; no separate mode was
   needed. **Done.**
3. `ADragon`: health, collision on the mesh, death, ragdoll, respawn. **Done.**
4. `ADragon`: target scan, aggro rules, and the state machine with hover and
   strafing-run flight plans. **Done.** State changes log to `LogDragon`.
5. `ADragon`: firing projectiles with lead from a mouth socket, and the attack
   counter. **Done.**
6. `UDragonAnimInstance`. Build and fix every error. **Done.**
7. Editor: `Mouth` socket, `BP_DragonProjectile` (child of
   `BP_ChargedProjectile`, 6000 cm/s, 6 s, trail at 3×, 40 cm sphere),
   `DA_DragonProjectile`, and the clips, anim class and projectile on
   `BP_Dragon`. **Done.**
8. Test as listen server with two players. **Partly done.**
   - Tested and working:
     - Unarmed players are ignored, even with the aggro radius raised to 1 km.
     - An armed player is picked up, and the dragon hovers about 33 m from
       them and 22 m up.
     - Projectiles hit for 25 damage plus splash.
     - Hover and strafing runs both happen and alternate.
     - When the target dies the dragon switches at once to the other armed
       player.
     - Host and client agree on the dragon's position.
   - Not tested yet:
     - Damage pulling the dragon onto another player after 10 s.
     - The dragon dying, ragdolling and respawning.
     - A late joiner mid-fight.
     - How the animations look.
     - Dedicated server.

   Watch out when testing: a player's hotbar may come from their save rather
   than from the debug grants, so which test player counts as armed can vary
   between runs.

---

## Combat flight: diving and banked line-ups

Added 2026-11-07, after the first playtest of the fight. Two problems:
the dragon flew a fight at the same lazy speed it patrols at, and a strafing
run could swing it round on the spot, worst when one run followed another
(the next run started right where the last one ended, facing the other way).

### Speed

- `FDragonFlightPath` gains **`bCombat`**. Every plan made while the dragon
  has a target sets it; patrol plans clear it. It is the only new replicated
  state.
- A combat plan cruises at `CombatFlightSpeed` (35 m/s against the patrol's
  25 m/s).
- Speed through each waypoint follows from the one before, like a glider:
  height lost turns into speed (`DiveSpeedGain` × g) and height gained takes
  it back, never below cruise and never above `MaxDiveSpeed` (60 m/s). Level
  flight eases any excess back to cruise over `DiveSpeedFalloff`. Diving from
  a patrol at 150 m onto a run at 30 m reaches about the top speed.
- Every machine works the speeds out itself from the waypoints, once per plan
  change (`RebuildFlightCache`, called on the server after each plan and in
  `OnRep_FlightPath` on clients), along with each leg's duration.
- A hover from far off gets an extra waypoint `HoverBrakeDistance` short of the
  hover point, so the dragon dives in at speed and only slows over the last
  stretch.
- In a fight the bank and pitch limits rise to `CombatMaxBankAngle` (60°) and
  `CombatMaxPitchAngle` (35°), so the turns and dives show.

### Lining up a run

- The run still comes in from the dragon's side of the target, but its
  straight line-up shrinks from `RunLength` towards `MinRunLeadIn` when the
  dragon starts close, so it doesn't fly away just to make room.
- Getting onto the line is a Dubins path: an arc tangent to the current
  heading, a straight, and an arc onto the line, the shortest of the four
  ways of turning. The end arc has radius `RunTurnRadius` (60 m). The start
  arc scales with the square of the current speed, so a dragon leaving a
  hover wheels round tightly and a fast one swings wide. Arcs are laid as
  waypoints at most 45° apart, and height changes evenly along the whole
  path, so a dragon above the run height dives through the turn.
- The banking needs no new code: the existing physical bank,
  `atan(speed × yawRate / g)`, comes out near the limit on these turns.
- The run ends `RunExitClimb` above the run height, so the next line-up dives
  back down and gains speed.
- Shots only start once the dragon reaches the start of the straight.

### Build steps

1. `bCombat`, the speed cache, combat cruise and dive speeds, combat bank and
   pitch limits. **Done.**
2. Dubins line-up for strafing runs, brake point for hovers. **Done.**
3. Build. **Done.**
4. Test as listen server: run after run, hover after run, first aggro from a
   high patrol, and that host and client still agree on the dragon's
   position. **Not done.**
