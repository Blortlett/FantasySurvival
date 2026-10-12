# Staff charge feel — wind-up, ready, release

Written 2026-10-10. Agreed with John before starting. Builds on
`MagicSystemPhase2.md` (the charge) and `CastAnimationPhases.md` (the held
animation). Neither of those changes what they do; this adds feedback on top.

---

## The problem

The wand feels good and the staff does not. Mechanically the staff is complete:
hold for 0.25–1.5s, release, up to 3x the rune's damage. What it lacks is any
account of that charge other than the animation:

- **The wind-up builds nothing.** No sound, no camera change. Holding for 1.4s
  and holding for 0.4s feel the same until the bolt lands.
- **Full charge is not a moment.** There is no way to know it is ready except
  counting.
- **The release has no weight.** A full charge leaves the staff exactly like a
  wand tap does.
- **The bolt looks the same at every charge.** 3x damage is a number, and
  players don't feel numbers.

## The rule this answers to

Phase 2's rule decides everything here: **a charge is allowed to change damage
only because it is visible.** So every piece of feedback below is something the
charge already is, said louder, rather than anything new. Nothing here adds
damage, knockback or a status effect.

That rule also decides who gets what:

| Feedback | Who gets it | Why |
|---|---|---|
| Charge loop sound | Everyone in earshot | It is the 64-player tell for a staff about to fire |
| Charge-ready sound | Everyone in earshot | A loaded staff is something the target should know about |
| Camera squeeze, shake, kick | The caster only | Nobody else's camera is involved |
| Bolt size and brightness by charge | Everyone | The target needs to see how hard it is about to hit |

Nothing new replicates for the sounds. `bCastSustained` and `SustainSlot`
already reach every machine, and `GetChargeAlpha()` already works on every
machine, so each machine works the sound out for itself — the same way
`ProjectileFlybyAudio.md` does the flyby.

---

## Step 1 — the wind-up and the ready moment

On `UWandItemData`, a new `Wand|Charge Feedback` category, next to `CastSound`
and `FizzleSound`. It is the weapon's own noise, so it lives where they do:

```cpp
TObjectPtr<USoundBase> ChargeLoopSound;           // looped for the whole wind-up
FName ChargeAlphaParameterName = "ChargeAlpha";   // 0..1 written into the loop
TObjectPtr<USoundBase> ChargeReadySound;          // once, when the charge is full
TObjectPtr<USoundBase> ChargeReadyLoopSound;      // layered over the loop once full, until release
float ChargeReadyLoopFadeInSeconds = 0.15f;
TSubclassOf<UCameraShakeBase> ChargeCameraShake;  // looping, scaled by the charge
TSubclassOf<UCameraShakeBase> ChargeReadyCameraShake; // one-shot on full charge
float ChargeFOVZoom = 6.0f;                       // degrees the view closes in at full charge
```

On `APlayerCharacter`:

- A `ChargeAudio` audio component, not auto-activated, at `SoundPlayLocation`.
- `UpdateChargeFeedback(DeltaTime)` in `Tick`, beside `UpdateAim`. It reads
  `IsCharging()` and `GetChargeAlpha()` every frame and:
  - starts the loop on the rising edge, stops it on the falling one;
  - writes the alpha into the loop's `ChargeAlpha` parameter;
  - plays the ready sound once when the alpha reaches 1;
  - on the caster only, starts the looping shake, scales it by alpha², fires
    the ready shake, and moves the FOV offset towards `-ChargeFOVZoom × alpha`.
- A dedicated server does none of it.

Driving it from the tick off `IsCharging()` rather than from the edges means a
death, a weapon swap or a cancel all stop it with no extra wiring — they already
end the sustain, and the tick sees it go.

`UpdateAim` adds the FOV offset to the world field of view. The first person
field of view is left alone, so the world closes in and the staff does not.

## Step 2 — the release

On `UWandItemData`, `Wand|Feedback`:

```cpp
TSubclassOf<UCameraShakeBase> CastCameraShake;    // every cast, wand included
float FullChargeCastShakeScale = 2.5f;            // CastCameraShake's scale at full charge
float FullChargeFOVKick = 8.0f;                   // degrees the view snaps wide on a full release
float FOVRecoverSpeed = 10.0f;                    // how fast the FOV settles back
```

`PlayCastFeedback` and `PlayCastEffects` take the charge alpha the cast was
released at — zero for anything that did not charge. On the caster:

- `CastCameraShake` at `Lerp(1, FullChargeCastShakeScale, alpha)`. A wand
  cast gets the shake at scale 1, which is a recoil it has never had.
- The FOV offset jumps from its squeezed value to `+FullChargeFOVKick × alpha`,
  then settles back to zero at `FOVRecoverSpeed`. Squeeze then snap wide is
  what makes the release read as a release.

Steps 1 and 2 are the first slice, and a clean place to stop and play.

## Step 3 — the bolt shows its charge

`ASpellProjectile` gains a replicated `ChargeAlpha` (0..1), set in
`InitialiseFromCast` alongside the damage multiplier and applied in `BeginPlay`
and its OnRep:

- the mesh and the trail scale by `Lerp(1, FullChargeVisualScale, alpha)`;
- the trail gets a `ChargeAlpha` Niagara parameter, for brightness or density;
- speed scales by `Lerp(1, FullChargeSpeedMultiplier, alpha)`.

The collision sphere does **not** scale. A bigger hitbox at full charge would
be a hidden rule; a bigger glow around the same hitbox is not.

`UProjectileAttackData` gains `GetChargeProgress(float _ChargeSeconds)` — 0 in
the base, the min-to-max progress on the charged subclass — and
`GetDamageMultiplier` is rewritten on top of it, so the damage and the visuals
read the same number.

The deferred spawn already exists so the colour arrives before the first
replication. The charge rides in the same bunch, so no machine sees a small bolt
grow.

## Step 4 — committing to the charge

Movement slows while charging, to `ChargingSpeedMultiplier` of walk speed.

This has to go in the saved move the way sprint does
(`CoopCharacterMovementComponent.h`), on `FLAG_Custom_1`, or the server corrects
the client every time a charge starts. The client sets the flag from its own
cast state in `APlayerCharacter::UpdateChargeMovement`.

A client that leaves the flag off would charge at full speed. So the server
holds it to the flag: if the server is timing a wind-up and the moves arriving
do not carry the flag for longer than `ChargeMovementGraceSeconds` (0.3s), the
wind-up is cancelled. The grace covers the press reaching the server just ahead
of the first flagged move.

The slow multiplies whatever the ground speed would be, walking or crouched,
and overrides sprint: holding sprint while charging moves at the charging
speed. `ChargingSpeedMultiplier` (0.5) is on `BP_PlayerCharacter` under
Charging. *Built 2026-10-10.*

## Step 5 — open design questions

These are game design rather than feel, and they are John's call:

- **Damage per second.** If the wand's bolt cooldown is under ~0.5s, the wand
  matches or beats a full staff charge on damage per second, and the staff is
  weaker rather than just weaker-feeling. Check `AT_Bolt_Rapid`'s cooldown
  against `AT_Bolt_Charged`'s 1.5s × 3.
- **What the staff does that a wand can't.** Candidates, checked against the
  rule: *pierce at full charge* (visible — the bolt keeps going); *a small
  splash at full charge* (visible if the impact effect scales with it); a
  *perfect-release window* just after full charge, for a bonus (visible if the
  ready sound and flash mark the window). Knockback is out — `RuneItemData.h`
  rules it out by name.
- **Hit-stop.** A few frames of freeze on a full-charge hit. It cannot really
  be done in multiplayer without lying about time, so it would be a hit
  confirm for the caster alone: a sound plus a small hitmarker or shake. That
  needs the server to tell the caster it hit, which is one client RPC on the
  projectile.

---

## Assets — what John authors

### Sounds

| Asset | Type | Notes |
|---|---|---|
| `MSS_StaffChargeLoop` | MetaSound Source, looping | Float input `ChargeAlpha` 0..1. Map it to pitch (+5–7 semitones), volume and a filter opening. Attenuation so others hear it at ~20–30m. Start it quiet — it is a build, not an alarm. |
| `SFX_StaffChargeReady` | One-shot | Short, bright "ding" or crystalline chime, ~0.3s. It has to cut through the loop. |
| `SFX_StaffCastHeavy` | One-shot, set as the staff's `CastSound` | Deep whoosh or boom with a low-end thump. Can be the same family as the wand's cast, pitched down and layered. |
| `SFX_StaffFizzle` | One-shot, set as `FizzleSound` | A sputter or puff. Releasing too early has to sound like a failure, not like nothing. |
| `SFX_StaffImpactHeavy` | One-shot (optional) | A heavier impact for a charged bolt. Waits on Step 3 or a charge-scaled impact. |

Sourcing: layer 2–3 library sounds rather than hunting for one perfect one —
a whoosh, a low sub thump and a magic shimmer on top. Sonniss GDC bundles
(free), Freesound and the free Unreal Marketplace monthly packs all have usable
magic and whoosh layers.

### Camera shakes

| Asset | Base class | Notes |
|---|---|---|
| `CS_StaffCharge` | Camera Shake Base, Perlin Noise pattern | **Duration 0** (infinite) so it lasts until stopped. Very low amplitude: code scales it by alpha², so author what full charge should feel like. Rotation only, no location. |
| `CS_StaffChargeReady` | Camera Shake Base, Wave Oscillator | One short pulse, ~0.15s. |
| `CS_CastKick` | Camera Shake Base, Wave Oscillator | ~0.2s, mostly pitch up. Set on the wand too — it scales to 1 there. |

### VFX (later)

- A charge effect at the staff tip, growing with `ChargeAlpha`. Phase 2 called
  this part of the mechanic. Not in Step 1 because it needs a socket and a
  spawn rule for the first person and third person meshes, which is its own
  piece.
- Charged bolt: give the existing trail a `ChargeAlpha` user parameter for
  Step 3.

---

## Build order

1. Step 1 — wind-up loop, ready moment, charge camera. *First slice.*
2. Step 2 — release kick and FOV snap. *First slice; playtest here.*
3. Step 3 — the bolt scales with the charge.
4. Step 4 — movement slow, through the saved move.
5. Step 5 — decisions, then whatever they turn into.

## Testing — 2-client PIE listen server

- Charging plays the loop on both clients, rising as it fills, and stops on
  release, on death and on a weapon swap mid-charge.
- The ready sound plays once per charge on both clients, and not at all on a
  release before full charge.
- The caster's view squeezes in while charging, snaps wide on release, and
  settles. The other client's view never moves.
- A fizzled release (under `MinChargeSeconds`) gets no kick and no FOV snap.
- A wand cast gets a small kick and nothing else changes about it.
- A shield raised on right click plays no charge feedback at all.
- A staff with none of the new fields filled behaves exactly as it does today.

## Ground rules

- **Never use git worktrees.** Work directly in the main checkout.
- **Never commit.** Leave the tree dirty; John commits his own work.
- **Comments describe the algorithm, never defend the change.**
- `/Docs/` and `/.claude/` are gitignored on purpose.
- Build with:
  `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" CoopSurvivalEditor Win64 Development -Project="C:\Users\John\source\repos\WinterCoopSurvival\CoopSurvival.uproject" -WaitMutex`
  Close the editor first — Live Coding holds the module lock.

## Related documents

- `MagicSystemPhase2.md` — the charge, and the rule about what a charge may change.
- `CastAnimationPhases.md` — the held animation this sits alongside.
- `ProjectileFlybyAudio.md` — the same per-machine, no-RPC audio pattern.
