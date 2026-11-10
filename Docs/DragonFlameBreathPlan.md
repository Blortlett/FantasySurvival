# Dragon — fire breath

Written 2026-11-10. Builds on `DragonCombatPlan.md`, which left the strafing
run "a held fire breath, like a flamethrower, once there is a VFX for it".
There is now a VFX for it. Agreed with John the same day; the code is in
(see build steps).

The strafing run stops firing projectiles. Instead, the dragon strafes across
the target with its mouth held open, blasting a stream of fire. Anyone in the
stream burns. The hover attack keeps its projectiles and is otherwise
unchanged. There are still two attacks, alternating as before.

---

## Where things stand

Taken from the code and the editor on 2026-11-10.

- **The fight.** `ADragon` alternates between a hover attack and a strafing
  run, picked at random but never the same one three times running
  (`Engage`). A run lines up with a Dubins turn, then flies straight over the
  target at `RunHeight` (30 m above them) at combat speed (35 m/s, up to
  60 m/s after a dive). It commits to where the target was when the run
  started. On the straight it fires `RunShots` (3) projectiles from the
  `Mouth` socket, every `RunShotInterval`, when the target is ahead within
  `RunFireMinDistance`–`RunFireMaxDistance` (`RunFire`). Each shot bumps
  `AttackCounter`, which plays `FlyAttackAnim` (`flying_attack_31-61`) once.
- **Every machine flies the dragon itself.** Position and rotation come from
  the replicated flight plan, evaluated against the server clock. The actor's
  rotation is the same on every machine, so a direction worked out from it is
  the same everywhere. The dedicated server doesn't animate, so its mouth
  socket is in the reference (flying) pose.
- **Animation is native.** `UDragonAnimInstance` picks clips from the flight
  and from `AttackCounter`, and crossfades over `AnimBlendTime`. There is no
  Anim Blueprint and no montages.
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

### The strafing run

1. Lines up exactly as now and flies the same line at the same `RunHeight`
   (30 m above the target), carrying on past and climbing out as now.
2. The dragon starts breathing `BreathLeadTime` (1 s) before it passes over
   the target and stops `BreathFollowTime` (1.5 s) after. At 35 m/s that is
   about 85 m of the map strafed. Both times come from the flight plan
   (`GetWaypointTime` of the over-target point), so they are known when the
   run is planned.
3. The run still commits to where the target was when it started. A target
   who sidesteps the line gets away.
4. The breath stops at once if the dragon dies or the run is replaced.
5. No projectiles on a run. `RunShots`, `RunShotInterval`,
   `RunFireMinDistance`, `RunFireMaxDistance` and `RunFireDelay` go, along
   with `RunFire`. The hover attack still fires projectiles.

### Mouth open, held

- The breath plays `FlyAttackAnim`, the current strafing run clip, as a held
  pose. The clip plays up to `BreathMouthOpenTime` (the point in the clip
  where the jaw is open, found by scrubbing it), holds that pose for as long
  as the dragon breathes, then plays the rest of the clip to close the mouth.
- Fire comes out only while the mouth is open. The visible stream and the
  damage both start `BreathMouthOpenTime` after the breath begins, so the
  dragon opens its mouth, then fire comes out.

### The stream

- It leaves the `Mouth` socket and points along the dragon's forward vector
  pitched down by `BreathDownAngle` (40°).
- It reaches `BreathRange` (30 m) in a cone of half-angle `BreathHalfAngle`
  (12°).
- From 30 m up, at that angle and range, the stream won't reach the ground.
  That's deliberate for now: the dragon stays at its current height so we can
  see the stream clearly and line it up. Range, angle and height are all
  tunable once it looks right.
- The visuals and the damage use the same mouth position and direction, from
  the same flight, so what a player sees hit them is what hit them, give or
  take the dedicated server's reference-pose mouth.

### Damage

- Players only. Buildings, deployables and animals take no breath damage.
- Every `BreathTickInterval` (0.2 s) while fire is coming out, the server
  checks each living player. A player is hit if they are within
  `BreathRange` of the mouth and within the cone, and a visibility trace from
  the mouth reaches them, so walls and roofs give cover.
- A hit deals `BreathDamagePerSecond` × `BreathTickInterval` (40/s, so 8 a
  tick) through `UHealthComponent::DamageActor(_, this)`, as projectiles do.

---

## Design

### Server

- `EDragonState`, `Engage` and the attack alternation are unchanged.
- `StartRun` no longer starts the projectile timer. It sets two timers from
  the over-target waypoint time: `StartBreath` and `StopBreath`.
- `StartBreath` sets `BreathStartTime` to the server time, calls
  `ForceNetUpdate`, and starts the damage timer after `BreathMouthOpenTime`.
  `StopBreath` clears the timer, sets `BreathStartTime` back to -1 and calls
  `ForceNetUpdate`. `ClearCombatTimers` calls `StopBreath`, so any new plan
  and death stop it.
- The damage tick loops over the game state's player array, the same way
  `FindArmedPlayerInRange` does. That's 64 distance checks five times a
  second, only while a dragon is breathing, plus one trace per player inside
  the cone.

### Replication

- One new replicated property: `double BreathStartTime`, the server time the
  breath began, negative when not breathing. A start time rather than a bool,
  so every machine can work out from the server clock whether the mouth is
  open yet (`IsBreathingFire`), and a late update or a late joiner lands at
  the right point instead of starting over. No RepNotify: the visuals poll it
  in Tick. Nothing per tick on the wire, no multicasts. Health changes
  replicate as they already do.
- A late joiner, or a player whose client only now finds the dragon relevant,
  gets `BreathStartTime` with the rest of the dragon. The mouth is already
  open and the stream already on.
- On a listen server the host runs the same Tick code, so it sees the breath
  too.

### Animation

- `UDragonAnimInstance` reads `IsBreathing()` from the dragon. When it turns
  on, the anim instance crossfades into `FlyAttackAnim`, starting at however
  far the breath has got (so a late joiner sees the mouth already open), and
  advances it only up to `BreathMouthOpenTime`, then holds there. When it
  turns off, it plays the clip on from that point and crossfades back to the
  fly loop as usual.
- Strafing runs no longer bump `AttackCounter`. Hover attacks still do.
- `BreathMouthOpenTime` lives on `ADragon` with the other animation settings,
  since both the anim instance and the server's timing read it.

### Visuals, clients and listen-server host only

- `ADragon` gains two components, both off by default:
  - `BreathEffect`, a `UNiagaraComponent` (`bAutoActivate` false) using a
    `BreathSystem` set on `BP_Dragon`. BeginPlay moves it onto the mouth
    socket, so it follows the head.
  - `BreathLight`, a `UPointLightComponent`, orange, 500 cd, 20 m radius,
    **shadows off**, *Affect Translucent Lighting* on. It sits
    `BreathLightPosition` (0.4) of the way down the stream rather than at the
    mouth, so it lights the smoke and what's under it. Its intensity on the
    Blueprint is the full brightness it fades up to.
- `UpdateBreathVisuals`, from Tick, turns the effect on while
  `IsBreathingFire` and lets its particles finish when it stops. The light
  fades in and out over `BreathLightFadeTime` (0.2 s). On a dedicated server
  (`NM_DedicatedServer`) none of this runs, so the server never simulates the
  effect or keeps a light on. When nothing is breathing or fading it returns
  straight away.
- While fire is coming out, the effect's world rotation is set every frame
  from the same pitched-down direction the damage uses, plus
  `BreathEffectRotation`, an offset for a system that doesn't emit along its
  own X axis. That's what lines the stream up.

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

On `ADragon`, under `Dragon|Fire Breath`, as the rest of the dragon's numbers
are: `BreathLeadTime`, `BreathFollowTime`, `BreathDownAngle`, `BreathRange`,
`BreathHalfAngle`, `BreathTickInterval`, `BreathDamagePerSecond`,
`BreathSystem`, `BreathEffectRotation`, `BreathLightPosition`,
`BreathLightFadeTime`. `BreathMouthOpenTime` (0.4 s until set from the clip)
is under `Dragon|Animation`, beside the clips.

### Cost at 64 players

- Server: nothing while not breathing. While breathing, five cheap passes a
  second over the player list per dragon, and a handful of traces.
- Network: one bool change at the start and end of each breath, per dragon.
  Fewer replicated projectiles than before, since runs no longer fire them.
- Clients: one Niagara system and one shadowless light per breathing dragon
  in view. That's a few hundred CPU particles after the collision and shadow
  fixes, plus the overdraw of the smoke sprites close up. The Effect Type
  culls it at range.

### Risks

- **Mouth position on a dedicated server** is the reference pose, not the
  held mouth-open pose. If the head moves a lot in that pose, the server's
  cone starts a little off from what clients see. The cone is wide enough
  that this shouldn't matter; if it does, add a fixed offset for the open
  pose.
- **The clip may not hold well.** If `flying_attack` has no clean open-jaw
  frame, or the body is mid-flap there, the held pose will look frozen. Then
  the fix is a short looping breath clip, which is art work.

---

## Build steps

1. Editor: duplicate `N_FlameAttack` to `NS_DragonBreath`, do the daylight
   check in L_Island, and settle the look (core emitter if needed, collision
   and shadows off, Effect Type, range, simulation space). Scrub
   `flying_attack_31-61` for the mouth-open time. **Partly done:**
   - `NS_DragonBreath` made. Flame-Smoke's Collision module is disabled,
     all three renderers have shadows off, and Flame-Smoke's Add Velocity
     X range went from 500–1250 to 1200–3000 cm/s so the visible stream
     reaches about the 30 m damage range. That stretched the same
     particles over 2.4× the distance and left the stream thin, so
     Flame-Smoke then went to 500/s (from 250), ±250 cm/s sideways spread
     (from 0–1) and 350–450 cm sprites (from 250–300): about 625 live
     smoke sprites while breathing. All three emitters emit along
     +X in local space, so `BreathEffectRotation` stays zero and the
     stream is a tight cone that follows the head.
   - Not done: the daylight check, an Effect Type (the editor MCP can't
     create one; Content Browser → FX → Niagara Effect Type), and the
     mouth-open time. `flying_attack_31-61_Anim` is 1.0 s long;
     `BreathMouthOpenTime` stays at 0.4 s until it's been seen in PIE.
2. `ADragon`: remove the run's projectile firing; start/stop breath timers
   from the over-target waypoint time. **Written.**
3. `ADragon`: `BreathStartTime` replication, `ForceNetUpdate`, the damage tick
   with cone and line-of-sight checks after the mouth opens, and stopping the
   breath on death and re-plan. **Written.**
4. `UDragonAnimInstance`: the held `FlyAttackAnim` while breathing.
   **Written.**
5. `ADragon`: `BreathEffect` and `BreathLight` components,
   `UpdateBreathVisuals`, the light fade, and nothing on a dedicated server.
   **Written.** Builds clean.
6. Editor: set `BreathSystem`, `BreathMouthOpenTime` and the light's defaults
   on `BP_Dragon`. **`BreathSystem` set to `NS_DragonBreath`.** The light
   keeps its C++ defaults.
7. Test with two PIE clients (dedicated server) and as listen server: runs
   breathe instead of shooting, the mouth opens before the fire and holds
   open, the stream lines up with the mouth, damage lands only inside the
   stream and not through a roof, host and client see the stream in the same
   place, a client joining mid-breath sees it, and the dragon dying
   mid-breath stops it.
