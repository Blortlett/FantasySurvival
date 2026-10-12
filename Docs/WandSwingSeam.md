# The wand swing seam — closing the hole between chained swings

Written 2026-09-22. Diagnosed and agreed with John before starting. Picks up
from `RepeatAttackAnimations.md`, which built the chain. Nothing here changes
what a cast does or who is trusted with it — only how long a swing occupies the
`UpperBody` slot.

---

## The symptom

Holding left click with the wand, the arm returns to the carry stance for a
split second between every swing. The clips themselves are good and the hand
already ends each swing where the next one needs it, so nothing is wrong with
the animation — the rig is being handed back to the locomotion graph between
them.

Setting the montages' Blend In and Blend Out to zero did not close it.

## The diagnosis

Three separate things, all verified against the assets and against the 5.8
engine source rather than inferred.

### 1. Each swing was stretched to end exactly when the next one started

| Source | Value |
|---|---|
| `DA_Bolt_Rapid.Cooldown` | `0.6` |
| `DA_Bolt_Rapid.bAutomatic` | `true` |
| `DA_Bolt_Rapid.bCastOnAnimNotify` | `true` |
| `MM_MannyWandSwing` play length | `0.466667` |
| `MM_MannyWandSwingLeft` play length | `0.4` |
| `Cycle[0].ContinuedStartSeconds` | `0.16` |
| `Cycle[1].ContinuedStartSeconds` | `0.0` |
| `PrimaryCastMontages.bScaleCycleToCooldown` | unserialized → default `true` |

`TryCast` stamps `LastCastTime` at montage start, so the cadence is a clean
0.6s. With scaling on, `GetCyclePlayRate` returned
`(PlayLength − StartTime) / 0.6`, which makes every swing last *precisely* 0.6s
and end on the same frame the next cast becomes legal — the cooldown test is
`>= Cooldown`, so the next swing arrives nought to one frames after the last one
has already gone.

Meanwhile `bEnableAutoBlendOut` defaults to true, so a montage calls `Stop()` on
itself as it reaches its end (`AnimMontage.cpp:2619`). Once that blend finishes
the instance is removed from the anim instance, and the single `UpperBody` Slot
node in `ABP_PlayerBody` falls through to its source pose — the carry stance.
There is no Inertialization node anywhere in `ABP_PlayerBody` to soften it.

With Blend Out at `0` the collapse is one hard frame. With the earlier `0.05` it
began 0.05s *before* the clip finished. Either way the slot is empty for at
least a frame before the next swing claims it.

**A montage-to-montage cross-fade needs the outgoing montage to still have
weight when the incoming one starts. Scaling to exactly the cooldown guaranteed
it had none.**

### 2. Blend Out on the swings was the wrong knob

`UAnimInstance::Montage_Play` copies the **incoming** montage's `BlendIn` into
`FMontageBlendSettings` and hands it to
`StopAllMontagesByGroupName` (`AnimInstance.cpp:2770`). So when the left swing
interrupts the right, the right blends out over the *left's* Blend In. A swing's
own Blend Out only applies when it ends by itself.

Between swings, **Blend In is the knob**. Blend Out governs only the last swing
of a chain.

### 3. Both recovery montages are empty and have never played

`MM_MannyWandSwingRecovery` and `MM_MannyWandSwingLeftRecovery` carry
`SequenceLength = 0.000000`, a single `AnimSegment` with `SegmentLength 0.0`, and
no anim sequence in the slot track at all. The `MannyWandSwingRecovery` and
`MannyWandSwingLeftRecovery` sequences exist beside them but were never dropped
in.

`Montage_PlayInternal` early-outs on `GetPlayLength() > 0.f`, so
`Montage_Play(Recover)` was a silent no-op and
`Montage_SetBlendingOutDelegate` bound to nothing. Two consequences: releasing
the button snapped to the carry stance with no settle, and `CastPhase` was left
stranded on `Recover` with `ActiveCycleStep` never cleared, because
`OnCastMontageBlendOut` never fired for it.

`PrimaryCastMontages.EndBlendOutTime` is also `0.0`, making `EndCastAnim`'s
`Montage_Stop` an instant cut on release.

---

## What changed in code

### `GetCyclePlayRate` stretches past the cooldown by the blend length

`PlayerCharacter.cpp`. The swing is now scaled to fill `Cooldown + Overlap`,
where `Overlap` is the longest Blend In among the cycle's swings:

```cpp
float Overlap = 0.0f;

for (const FCastSwingStep& Step : Montages.Cycle)
{
    if (Step.Swing)
    {
        Overlap = FMath::Max(Overlap, Step.Swing->BlendIn.GetBlendTime());
    }
}

Overlap = FMath::Min(Overlap, AttackType->Cooldown);

return FMath::Clamp(SwingLength / (AttackType->Cooldown + Overlap),
                    Montages.MinCyclePlayRate, Montages.MaxCyclePlayRate);
```

The maximum across the cycle rather than this swing's own Blend In, because the
swing that follows is the one doing the cross-fading and it may not be this one.
Overrunning is harmless — the tail is interrupted, which is the point. Falling
short reopens the hole.

Clamped to the cooldown so a mis-authored blend time cannot stretch a swing
arbitrarily.

This is inside the `bScaleCycleToCooldown` branch. With scaling off the clip
keeps its authored speed and the seam is the author's business, unchanged.

### `MinCyclePlayRate` default lowered to `0.4`

`CastMontageSet.h`, was `0.5`. The wrapped right swing needs rate
`0.306667 / 0.68 = 0.451`; the old floor clamped it to `0.5`, which finished the
montage 0.067s early and reopened the hole on every other swing.

`DA_Wand` does not serialize `MinCyclePlayRate`, so the header default reaches
it with no editor work. `DA_Staff` has no `Cycle`, so nothing else is affected.

**If this is ever overridden per-weapon, it must stay at or below `0.45` for the
wand, or the clamp silently undoes the overlap.**

### `PlayCastRecover` guards against a montage that never starts

`PlayerCharacter.cpp`. `Montage_Play` returns `0.0f` when it refuses, so a
zero-length recovery is now taken as the chain simply being over, matching the
documented "no recovery authored" path instead of stranding the phase:

```cpp
if (AnimInstance->Montage_Play(Recover) <= 0.0f)
{
    CastPhase = ECastPhase::None;
    ActiveCycleStep = INDEX_NONE;
    return;
}
```

## The arithmetic

Cooldown `0.6`, Blend In `0.08`, so the stretch target is `0.68`.

| Swing | Clip left to play | Old rate → duration | New rate → duration |
|---|---|---|---|
| Right, from rest | `0.466667` | `0.778` → `0.60` | `0.686` → `0.68` |
| Left, continued | `0.400000` | `0.667` → `0.60` | `0.588` → `0.68` |
| Right, after wrap | `0.306667` | `0.511` → `0.60` | `0.451` → `0.68` |

Every swing now outlasts the 0.6s cadence by 0.08s, so the next one always has a
live montage to cross-fade over. The last swing of a chain is unaffected — it
ends on its own and blends out normally.

Cost: the swings play at 69% / 59% / 45% of authored speed, down from
78% / 67% / 51%. If that reads as slow motion, the lever is
`DA_Bolt_Rapid.Cooldown` — dropping it to ~0.45–0.5 brings the clips nearer
their authored speed and still leaves room for the overlap.

---

## Still to do in the editor

Binary assets, so none of this is in the code change.

| Asset | Field | From | To |
|---|---|---|---|
| `MM_MannyWandSwing` | Blend In | `0.0` | `0.08` |
| `MM_MannyWandSwing` | Blend Out | `0.0` | `0.12` |
| `MM_MannyWandSwingLeft` | Blend In | `0.0` | `0.08` |
| `MM_MannyWandSwingLeft` | Blend Out | `0.0` | `0.12` |
| `DA_Wand` → `PrimaryCastMontages` | `EndBlendOutTime` | `0.0` | `0.15` |

The code reads Blend In to size the overlap, so **`0.08` on the swings is load
bearing** — leaving them at zero leaves the overlap at zero and the hole open.

Then either drop `MannyWandSwingRecovery` / `MannyWandSwingLeftRecovery` into
their montages, or clear the two `Recover` fields on `DA_Wand`. Both are correct;
the first gives the settle, the second takes the swing's own blend out. What is
wrong is an empty montage in the field, which is what is there now.

### Optional safety net

Add an Inertialization node after the `UpperBody` LayeredBoneBlend in
`ABP_PlayerBody` and set the swings' blend mode to Inertialization. That smooths
any residual pose discontinuity regardless of slot weight, and covers the tool
and staff montages too.

## Verifying

- Hold primary and watch the seam. Both directions, and through several wraps —
  the wrapped right swing is the step that was worst.
- Confirm the `SpellCast` notify still fires on a wrapped pass. It sits at
  `0.362` against `ContinuedStartSeconds` `0.16`, so it survives; it would not if
  `ContinuedStartSeconds` were ever raised past it.
- Release mid-chain and confirm the arm settles rather than cutting.
- Check a second client. `ServerPlayMontage` already replicates play rate and
  start time, so remote swings should last exactly as long as local ones.

## Deferred

The structurally seamless version is one montage with a section per swing and
`Montage_SetNextSection` queuing the next. Section-to-section transitions never
touch slot weight, so there is physically no hole to close and no overlap to
tune. It means re-authoring the four montages into one or two and reworking the
`Cycle` data model — the magic system refactor, after the vertical slice.
