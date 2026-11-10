# Dragon — fire breath

Written 2026-11-10. Builds on `DragonCombatPlan.md`, which left the strafing
run "a held fire breath, like a flamethrower, once there is a VFX for it".
There is now a VFX for it. Not agreed yet.

The dragon gets a third attack, the **breath run**. It is a strafing run flown
lower, and instead of firing three projectiles the dragon holds a stream of
fire down and ahead of itself as it passes over the target. Anyone in the
stream burns. The hover attack and the projectile strafing run stay as they
are.

---

## Where things stand

Taken from the code and the editor on 2026-11-10.

- **The fight.** `ADragon` alternates between a hover attack and a strafing
  run, picked at random but never the same one three times running
  (`Engage`). A run lines up with a Dubins turn, then flies straight over the
  target at `RunHeight` (30 m above them) at combat speed (35 m/s, up to
  60 m/s after a dive). It fires `RunShots` projectiles from the `Mouth`
  socket on a timer once it is on the straight.
- **Every machine flies the dragon itself.** Position and rotation come from
  the replicated flight plan, evaluated against the server clock. The actor's
  rotation is the same on every machine, so a direction worked out from it is
  the same everywhere. The dedicated server doesn't animate, so its mouth
  socket is in the reference (flying) pose.
- **Net update rate is 2 Hz.** `AttackCounter` already rides on that, so an
  attack animation can start up to half a second late on clients. A breath
  needs to start on time, so the change has to be pushed with `ForceNetUpdate`.
- **The effect.** `N_FlameAttack` (from `Content/Assets/VFX/RPG-FlameAttackVFX`)
  has three CPU emitters:

  | Emitter | Material | Rate | Lifetime | Sprite size |
  | --- | --- | --- | --- | --- |
  | Flame-Smoke | `MI_TrailSmoke` → `M_Smoke`, translucent, **lit** | 250/s | 1–1.5 s | 2.5–3 m |
  | Embers | `MI_Particles` → `M_MasterSpriteMat`, unlit | 125/s | 3–4 s | 3–4 cm |
  | EmbersBig | same | 5/s | 3–4 s | 6–8 cm |

  - **No glow of its own.** The main emitter is lit smoke, so its fire colour
    comes from the orange point light in the demo map (500 cd, 11 m, shadows
    on), helped by a sun of only 1.2 lux. Under a normal sun it will likely
    read as grey smoke.
  - **Expensive settings.** Flame-Smoke has CPU collision on (a ray trace per
    particle per frame). All three renderers cast shadows. There is no Effect
    Type, no distance culling and no visibility culling.
- **Niagara is already a dependency** of the module (`Campfire`,
  `PlayerCharacter` use it).

---

## Behaviour

### Choosing it

`Engage` picks from three attacks instead of two: hover, strafing run, breath
run. The rule stays the same: random, never the same one three times running.

### The breath run

1. Lines up exactly like a strafing run, but the straight and the pass over the
   target are at `BreathRunHeight` (15 m above the target) rather than 30 m.
   The exit climb is the same.
2. The dragon starts breathing `BreathLeadTime` (1 s) before it passes over
   the target and stops `BreathFollowTime` (1.5 s) after. At 35 m/s that is
   about 85 m of scorched ground along the line. Both times come from the
   flight plan (`GetWaypointTime` of the over-target point), so they are known
   when the run is planned.
3. The run commits to where the target was when it started, as strafing runs
   do. A target who sidesteps the line gets away.
4. The breath stops at once if the dragon dies or the run is replaced.

### The stream

- It leaves the `Mouth` socket and points along the dragon's forward vector
  pitched down by `BreathDownAngle` (40°). From 15 m up that reaches the
  ground about 18 m ahead.
- It reaches `BreathRange` (30 m) in a cone of half-angle `BreathHalfAngle`
  (12°).
- The visuals and the damage use the same mouth position and direction, from
  the same flight, so what a player sees hit them is what hit them, give or
  take the dedicated server's reference-pose mouth.

### Damage

- Every `BreathTickInterval` (0.2 s) while breathing, the server checks each
  living player. A player is hit if they are within `BreathRange` of the
  mouth and within the cone, and a visibility trace from the mouth reaches
  them, so walls and roofs give cover.
- A hit deals `BreathDamagePerSecond` × `BreathTickInterval` (40/s, so 8 a
  tick) through `UHealthComponent::DamageActor(_, this)`, like projectiles.
- Buildings, deployables and animals take no breath damage in this pass.
  Setting things on fire comes later.

---

## Design

### Server

- `EDragonState` is unchanged. `Run` gains a server-only `bBreathRun`, and
  `LastAttack` / `AttackStreak` track three choices (a small enum
  `EDragonAttack { Hover, Run, BreathRun }` replaces the use of
  `EDragonState` there).
- `StartRun(bool _bBreath)` uses `BreathRunHeight` instead of `RunHeight` for
  a breath run, skips the projectile timer, and sets two timers from the
  over-target waypoint time: `StartBreath` and `StopBreath`.
- `StartBreath` sets `bBreathing`, calls `ForceNetUpdate`, bumps
  `AttackCounter` (so the attack animation plays) and starts the damage
  timer. `StopBreath` undoes all of that. `ClearCombatTimers` and
  `OnHealthDeath` call `StopBreath`.
- The damage tick loops over the game state's player array, the same way
  `FindArmedPlayerInRange` does. That's 64 distance checks five times a
  second, only while a dragon is breathing, plus one trace per player inside
  the cone.

### Replication

- One new replicated property: `bool bBreathing`, with `OnRep_Breathing`.
  Nothing per tick, no multicasts. Health changes replicate as they already
  do.
- A late joiner, or a player whose client only now finds the dragon relevant,
  gets `bBreathing` with the rest of the dragon and the effect starts.
- On a listen server the host sees it too: `StartBreath` / `StopBreath` call
  the same `OnBreathingChanged` that `OnRep_Breathing` does.

### Visuals, clients and listen-server host only

- `ADragon` gains two components created in the constructor and attached to
  the mesh at `MouthSocketName`, both off by default:
  - `BreathEffect`, a `UNiagaraComponent` (`bAutoActivate` false) using a
    `BreathSystem` set on `BP_Dragon`.
  - `BreathLight`, a `UPointLightComponent`, orange, **shadows off**,
    *Affect Translucent Lighting* on, radius about 20 m, placed partway down
    the stream rather than at the mouth so it lights the smoke and the ground
    it hits.
- `OnBreathingChanged` activates or deactivates the effect and fades the light
  in and out over `BreathLightFadeTime` (0.2 s) in Tick. Tick already runs
  every frame on clients. On a dedicated server (`NM_DedicatedServer`) it
  does nothing, so the server never simulates the effect or keeps a light.
- The effect's direction is set from the same pitched-down forward vector the
  damage uses, as a relative rotation on the component, so it matches on
  every machine.
- Animation: `AttackCounter` plays `FlyAttackAnim` once at the start of the
  breath. There is no held mouth-open clip, so the jaw closes before the
  breath ends. Fine for now; a looping breath pose is an art follow-up.

### The effect asset

A copy, `NS_DragonBreath`, next to the dragon's assets in
`Content/Georgias_Work/Animals/dragon`. The pack's original is left alone.
Changes, made through the editor MCP:

- Flame-Smoke: CPU collision off.
- All renderers: cast shadows off.
- An Effect Type, `FXT_DragonBreath`, with a cull distance of about 250 m and
  a cap of a few instances. It's set on the system.
- Stream length and speed tuned to reach `BreathRange`.
- Simulation space decided by testing. World space leaves a burning trail
  behind a dragon at 35 m/s, which may be the look we want but spreads the
  particles thin. Local space gives a tight cone that moves with the dragon.
  Try world space with partial inherited velocity first.
- **Daylight check before anything else:** place it with a light in L_Island
  at midday. If the flame reads grey, add a small unlit, glowing flame core
  (a flipbook emitter, for example `MI_FireMid_Loop_01_Flame` from the
  `Fire_EXP_Vol01_Free` pack) and cut Flame-Smoke's rate and size back, so
  the smoke is a lit fringe around a core that glows on its own.

### Tunables

On `ADragon`, under `Dragon|Breath Run`, as the rest of the dragon's numbers
are: `BreathRunHeight`, `BreathLeadTime`, `BreathFollowTime`,
`BreathDownAngle`, `BreathRange`, `BreathHalfAngle`, `BreathTickInterval`,
`BreathDamagePerSecond`, `BreathLightFadeTime`, `BreathSystem`.

### Cost at 64 players

- Server: nothing while not breathing. While breathing, five cheap passes a
  second over the player list per dragon, and a handful of traces.
- Network: one bool change at the start and end of each breath, per dragon.
- Clients: one Niagara system and one shadowless light per breathing dragon
  in view. That's a few hundred CPU particles after the collision and shadow
  fixes, plus the overdraw of the smoke sprites close up. The Effect Type
  culls it at range.

### Risks

- **Flying lower.** At 15 m the dragon is closer to trees and base roofs, and
  it has no obstacle avoidance. If it clips through things, raise
  `BreathRunHeight` and lengthen `BreathRange` instead.
- **Mouth position on a dedicated server** is the reference pose. If the
  attack animation moves the head a lot, the server's cone starts a little
  off from what clients see. Damage favours the server; the cone is wide
  enough that this shouldn't matter.

---

## Build steps

1. Editor: duplicate `N_FlameAttack` to `NS_DragonBreath`, do the daylight
   check in L_Island, and settle the look (core emitter if needed, collision
   and shadows off, Effect Type, range, simulation space).
2. `ADragon`: the three-way attack choice, `StartRun` for breath runs at
   `BreathRunHeight`, start/stop timers from the over-target waypoint time.
3. `ADragon`: `bBreathing` replication, `ForceNetUpdate`, the damage tick with
   cone and line-of-sight checks, and stopping the breath on death and
   re-plan.
4. `ADragon`: `BreathEffect` and `BreathLight` components, `OnBreathingChanged`,
   the light fade, and nothing on a dedicated server. Build and fix every
   error.
5. Editor: set `BreathSystem` and the light's defaults on `BP_Dragon`.
6. Test with two PIE clients (dedicated server) and as listen server: breath
   runs happen and alternate with the other two attacks, damage lands only
   inside the stream and not through a roof, host and client see the stream
   in the same place, a client joining mid-breath sees it, and the dragon
   dying mid-breath stops it.
