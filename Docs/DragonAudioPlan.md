# Dragon — audio

Written 2026-11-10. Builds on `DragonPatrolPlan.md`, `DragonCombatPlan.md`
and `DragonFlameBreathPlan.md`. The wing-flap part was agreed the same day.
Roar, breath and fireball sounds were added afterwards at John's request.

The dragon gets four sounds:

- **Wing flaps** on each downstroke, picked at random from a set. Patrol
  flight uses a slow, heavy set. When the dragon has a target it uses a
  faster, sharper set.
- **A roar** when it takes a target.
- **A fire-breath roar** for as long as fire comes out on a strafing run.
- **A fireball cast** each time a hover attack fires a projectile.

All four share one attenuation. You hear them by how far the dragon is
across the ground, not by its height, so a dragon high overhead is still
heard by players within about 100 m of the point below it.

---

## Where things stand

Taken from the code and the editor on 2026-11-10.

- **The audio assets are done.**
  - `Content/Audio/Dragon/WingFlap`:
    - `SW_DragonFlapSlow_01..08`: eight flaps cut from
      `dragon-studio-dragon-wings-flapping-478385` (48 kHz mono, 0.5–0.9 s
      each). They differ noticeably from each other.
    - `SW_DragonFlapFast_01..08`: eight flaps cut from
      `dragon-studio-dragon-flapping-wings-364476` (44.1 kHz mono, about
      0.85 s each). They are about 97% the same recording, so the variety
      comes from the cue's modulator.
    - `SC_DragonFlapSlow` and `SC_DragonFlapFast`: Random (no repeats) →
      Modulator (pitch 0.9–1.1, volume 0.85–1.0) → Output.
  - `Content/Audio/Dragon`:
    - `SC_DragonRoar`: Random over the two roar recordings → Modulator →
      Output. Its modulator volume was 0.9–**0.1**, a typo that would have
      played roars at a random 10–90% volume. It's now 0.9–1.0.
    - `dragon-studio-dragon-breathing-fire-epic-sound-364482`: 8.1 s, stereo.
      Sustained fire for about 5 s, then a tail.
    - `yodguard-fire-magic-4-378637`: 8.0 s, stereo.
    - These two have no cue. Attenuation and sound class can go on the
      Sound Wave itself. A cue only earns its place when it adds something,
      such as random picks or pitch variation.
  - Everything above is in sound class `Effects`, so the options volume
    slider covers it.
  - Two short-range attenuations, both a **capsule**: half height 900 m,
    radius 15 m, Natural Sound falloff over 105 m, then silent. Full volume
    within 15 m of the vertical line through the dragon, fading out by 120 m,
    at any height up to 900 m. A sphere can't do this: with the dragon high
    up, the straight-line distance barely changes as you walk around under
    it.
    - `A_DragonAttenuation` (breath, fireball): -30 dB at the edge.
    - `A_DragonFlapAttenuation` (flaps only): -18 dB at the edge, so the
      flaps carry further than the breath and fireball.
  - `A_DragonRoarAttenuation` (roar only) is meant to be heard across the
    map. It's a **sphere**: full volume within 50 m, then Natural Sound
    falloff to -30 dB at 2 km, then silent. At that range the dragon's height
    makes little difference, so a capsule isn't needed. Air absorption is on:
    the low-pass filter closes from 20 kHz at 100 m to 1.5 kHz at 2 km, so a
    distant roar sounds distant and muffled rather than just quieter. The
    2 km edge matches the dragon's net cull distance (`SetNetCullDistanceSquared`,
    2000 m). A client further away than that doesn't have the dragon actor,
    so it can't hear the roar. If the 2 km production map needs the roar
    everywhere, that becomes a separate replication question.
  - The flap cues have `VolumeMultiplier` 4, the most a sound can be boosted
    (a source's volume is capped at 4×). Play-testing found the flaps barely
    audible next to the roar and breath: they're short, low whooshes, which
    sound quieter than their level suggests (-11 to -14 dB RMS, against
    -8 dB for the roar).
- **The capsule turns with whatever plays it.** `ApplyFlight` sets the actor's
  pitch (up to ±35° in combat) and roll (up to ±60°) every frame. A 900 m
  capsule tilted 60° has its axis hundreds of metres off to the side at
  altitude, so every dragon sound has to be played with world rotation, not
  the dragon's.
- **Altitude is lower than assumed.** `BP_Dragon` patrols at
  `MinAltitude`–`MaxAltitude` = 60–120 m above its spawn point. It hovers
  25 m and strafes 18 m above its target. The 900 m capsule covers all of
  that with plenty to spare and costs nothing extra, so it stays.
- **Animation is native and samples clips directly.** `UDragonAnimInstance`
  calls `GetAnimationPose` on the current and previous clip itself. There's
  no asset player, so **Anim Notifies placed on the clips never fire**. Flap
  timing has to be read from the clips by our own code.
- **Off-screen dragons don't animate.** `Mesh` uses
  `OnlyTickPoseWhenRendered`, so `NativeUpdateAnimation` stops when the
  dragon isn't on screen. A dragon flying behind or above a player is exactly
  the one they should hear, so flap timing can't depend on that update as
  things are.
- **The dedicated server doesn't animate** (see `DragonFlameBreathPlan.md`)
  and must not play audio.
- **What clients already know:**
  - `FlightPath.bCombat` is replicated. It's true on hover and strafing legs
    planned against a target, and false on patrol.
  - `BreathStartTime` is replicated and pushed with `ForceNetUpdate`, and
    `IsBreathingFire` says when fire is coming out.
  - `AttackCounter` is replicated and goes up once per hover attack, which
    fires its projectile `HoverFireDelay` (0.8 s) later. It is **not**
    pushed, so at the dragon's 2 Hz net rate a client can see an attack up
    to half a second late.
- Clips on `BP_Dragon`: `flying_idol_0-30` (fly loop), `Hover_Idol_92-123`
  (hover loop), `Flying_to_hover_62-92`, `flying_attack_31-61`,
  `hover_attack_123-183`.

---

## Behaviour

Sounds only play on machines with a player: clients and the listen-server
host.

### Wing flaps

- One flap each time the wings come down in the animation. Gliding in a pose
  where the wings don't move makes no sound. That includes the held
  mouth-open pose during a fire breath.
- Patrol plays `SC_DragonFlapSlow`. Any leg with `bCombat` set plays
  `SC_DragonFlapFast`. It switches at the next flap after the flight plan
  changes.
- Flaps keep playing while the dragon is off screen, and stop when it dies.
- The cadence is whatever the clips do. The fly loop is 30 frames, so about
  one flap a second, in combat or not.

### Roar

- `SC_DragonRoar` plays from the mouth when the dragon goes from patrol to
  combat, which is when it first takes a target. Switching targets mid-fight
  doesn't roar again. Dropping back to patrol and picking up a new target
  does.
- A player who joins, or comes into relevancy range, while the dragon is
  already fighting doesn't hear a roar for a fight that started before they
  arrived.

### Fire breath

- The breath sound plays from the mouth when fire starts coming out
  (`IsBreathingFire`, after the mouth opens). It fades out over
  `BreathSoundFadeOutTime` (0.4 s) when the fire stops, or when the dragon
  dies mid-breath.
- A breath sends out fire for about 2.5 s (`BreathLeadTime` +
  `BreathFollowTime`), well inside the recording's 5 s of sustained fire, so
  the fade always comes before the recording runs out.
- Joining mid-breath starts the sound from the beginning, the same way the
  stream does.

### Fireball

- The cast sound plays from the mouth `HoverFireDelay` after each hover
  attack begins, the moment the projectile leaves.
- `Attack` gains a `ForceNetUpdate`, as `StartBreath` already has. Without
  it, a client hears the cast up to half a second after the projectile
  appears, because the projectile replicates on its own and the dragon's
  counter doesn't. One forced update per shot, every 2.5 s while hovering,
  per dragon.
- If the server's `FireProjectile` finds no valid target and fires nothing,
  clients still hear the cast. Rare, and not worth replicating anything to
  avoid.

---

## Design

### Marking the downstrokes

- In the animation editor, a skeleton notify named `Flap` goes on the
  downstroke frame of each clip, once per wingbeat. It's the plain kind
  (right-click the Notifies track → Add Notify → New Notify), with no notify
  class. The clips are art, so this stays the artist's call and can be
  re-timed without code.
- The notify does nothing by itself. It's a marker that our code reads, which
  keeps the timing in the clip where it can be seen and dragged.

### Reading them, `UDragonAnimInstance`

- Each update, after `Advance`, the anim instance checks whether the
  **current** layer's time passed any notify named `Flap`
  (`FlapNotifyName` on the dragon) since the last update. It reads the
  clip's `Notifies` array and compares each one's trigger time against the
  time range covered this frame:
  - Same clip, no wrap: (previous time, new time].
  - Same looping clip, wrapped: (previous time, end] and [0, new time].
  - New clip started this frame: [0, new time].
- At most one flap per update, even if a long hitch skipped past several.
- Only the current layer counts. During a crossfade the outgoing clip is
  ignored, so you never get a double flap.
- A held breath pose clamps the time, so no notify is crossed and no flap
  plays, which matches the frozen wings.
- On a crossing it calls `ADragon::PlayWingFlap()`.

### Ticking off screen

- In `BeginPlay`, on everything except a dedicated server, `Mesh` switches to
  `AlwaysTickPose`. The anim update (`NativeUpdateAnimation`, which only
  moves the clip time on) runs every frame. The expensive part, evaluating
  and skinning the bones, still only happens when the dragon is rendered.
  That's one cheap update per relevant dragon per frame.
- The dedicated server keeps `OnlyTickPoseWhenRendered`, so nothing changes
  there and the breath plan's reference-pose mouth still holds.
- As a side effect, the clip keeps its place while off screen, so when you
  turn back to the dragon its wings are where the sound says they are.

### Audio components, `ADragon`

All `UAudioComponent`s, `bAutoActivate` off, with
`SetUsingAbsoluteRotation(true)`. They follow the dragon's position, so the
sound stays with a dragon diving at 60 m/s, but never its pitch or roll, so
the capsule always points straight up. Set once, with no per-frame work.

| Component | Attached to | Plays |
| --- | --- | --- |
| `FlapAudioA`, `FlapAudioB` | `Body` | `FlapSound` / `CombatFlapSound`, alternating |
| `RoarAudio` | mouth socket | `RoarSound` |
| `BreathAudio` | mouth socket | `BreathSound` |
| `FireballAudio` | mouth socket | `FireballSound` |

- The mouth ones move onto the `MouthSocketName` socket in `BeginPlay`, as
  `BreathEffect` does, and fall back to `FallbackMuzzleDistance` ahead of the
  body when there's no socket. A socket that turns with the head doesn't turn
  them, because their rotation is absolute.
- Flaps use two components because `Play()` on a component stops its
  previous sound. Flaps are up to 0.9 s long and about 1 s apart, and a clip
  could have two downstrokes close together. `PlayWingFlap` alternates
  between the two, so a flap never cuts off the tail of the one before.
- Roar, breath and fireball each get their own component so they can overlap.
  The roar is 9 s long and will often still be going when the first fireball
  or breath comes.

### Triggers, `ADragon`, every machine except a dedicated server

- **Flap:** `PlayWingFlap()`, called by the anim instance. It returns at once
  on a dedicated server or if the dragon is dead. Otherwise it picks
  `CombatFlapSound` if `FlightPath.bCombat`, else `FlapSound`, and plays it
  on the next flap component.
- **Roar, breath and fireball** are checked in a new `UpdateAudio` called
  from `Tick`, next to `UpdateBreathVisuals`:
  - Roar: `bWasInCombat` holds last frame's `FlightPath.bCombat`. When it
    goes false → true, play the roar. `BeginPlay` sets `bWasInCombat` from
    the replicated value, which is already there for an actor that arrives by
    replication. That's what keeps late joiners from roaring.
  - Breath: when `IsBreathingFire` turns on, play. When it turns off,
    `FadeOut(BreathSoundFadeOutTime, 0)`.
  - Fireball: `LastHeardAttackCounter` holds the last `AttackCounter` seen,
    set in `BeginPlay` as above. When it changes, a timer plays the cast
    after `HoverFireDelay`. Death clears the timer.
- `OnDeathStateChanged` clears the fireball timer and lets the roar finish.
  The breath fades on its own through `IsBreathingFire`.

### Replication

- No new replicated state, RPCs or multicasts. Everything comes from what
  clients already have: the flight plan, `BreathStartTime`, `AttackCounter`
  and the clips.
- One addition: `ForceNetUpdate` in `Attack`, so the counter arrives on
  time.
- A late joiner, or a player the dragon only now becomes relevant to, hears
  flaps from the next downstroke, an ongoing breath from its start, and no
  roar for a fight already under way.
- The listen-server host runs the same code as a client.

### Tunables

On `ADragon`, under `Dragon|Audio`:

- `FlapSound`, `SC_DragonFlapSlow` on `BP_Dragon`
- `CombatFlapSound`, `SC_DragonFlapFast` on `BP_Dragon`
- `FlapNotifyName`, default `Flap`
- `RoarSound`, `SC_DragonRoar` on `BP_Dragon`
- `BreathSound`, the breathing-fire wave on `BP_Dragon`
- `BreathSoundFadeOutTime`, default 0.4 s
- `FireballSound`, the fire-magic wave on `BP_Dragon`

Range and loudness live on `A_DragonFlapAttenuation`: Falloff Distance for
range, dB Attenuation At Max for how quiet it gets near the edge.

### Cost at 64 players

- Server: nothing, apart from one forced net update per fireball.
- Network: that one update per fireball, which carries a byte that was
  already going to be sent.
- Each client: one anim update per relevant dragon per frame (moving a clip
  time on and scanning a few notifies), a few comparisons in `Tick`, and
  about one short sound a second per dragon within 120 m. The dragon is
  relevant out to 2 km, so a client may tick a dragon it can't hear. With a
  handful of dragons on a map that doesn't matter. If there are ever many,
  the anim update can skip itself when the local player is outside the
  attenuation range.

### Risks

- **No clean downstroke frame.** If a clip's flap is smeared over many
  frames, the notify goes on the frame where the wings are fastest. Moving it
  later is an editor change only.
- **Fast flaps sound samey.** The fast source is one flap repeated. If the
  modulator isn't enough, a few more fast flaps can be pitched or EQ'd in
  Blender and added to the cue's Random node, with no code change.
- **The roar's range is capped by relevancy.** It carries to 2 km, the
  dragon's net cull distance. Past that, a client doesn't have the dragon to
  play it from.
- **The fireball recording is 8 s long.** If most of that is tail, it will
  pile up at one shot every 2.5 s. Trimming it, or a cue with a shorter
  fade, is an editor change.

---

## Open questions

1. **Should combat flight flap faster on screen too?** Right now the fast set
   is a different *sound* at the same cadence as patrol. A
   `CombatFlyPlayRate` (say 1.3) on the fly loop in combat would make the
   wings beat faster and the flaps come faster with them, because the timing
   follows the clip.
2. **Which clips flap?** Probably all five, but `Flying_to_hover` and the
   attack clips may have wingbeats that look wrong with a sound on them.
   Decide while placing the notifies.

---

## Build steps

1. Editor: attenuation and sound class on every dragon sound, and the roar
   modulator fix. **Done.**
2. Editor: add `Flap` notifies on the downstroke frames of the five clips.
   The editor MCP can't add notifies, so this is done by hand in the
   animation editor.
3. `ADragon`: the `Dragon|Audio` tunables; the five audio components with
   absolute rotation, the mouth ones moved onto the socket; `PlayWingFlap`;
   `UpdateAudio` for roar, breath and fireball; `AlwaysTickPose` on
   non-dedicated machines; `ForceNetUpdate` in `Attack`. **Written.**
4. `UDragonAnimInstance`: detect `Flap` notify crossings on the current layer
   and call `PlayWingFlap`. **Written.**
5. Build. The editor has to be closed, since this adds new `UPROPERTY`s and
   components. **Builds clean.**
6. Editor: set the five sounds on `BP_Dragon`. **Done.**
7. Test with two PIE clients (dedicated server) and as listen server:
   - Flaps land on the downstrokes: slow on patrol, fast once the dragon
     targets you (numpad 9).
   - Flaps keep going with the dragon off screen.
   - Overhead, the sounds are audible about 100 m out to the side and silent
     past 120 m. A banking dragon doesn't cut them in and out.
   - The dragon roars once on taking a target, and a client joining
     mid-fight doesn't hear a roar.
   - Breath sound plays with the fire stream and fades with it. The cast
     sound plays with each fireball.
   - The host hears the same as a client, and everything stops or fades on
     death.
