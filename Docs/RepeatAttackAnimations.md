# Repeat attacks — the swing chain, and the staff's charge

Written 2026-09-21. Agreed with John before starting. This is the build
instruction. It picks up from `CastAnimationPhases.md`, which is built, and
changes nothing about what a cast does or who is trusted with it — only which
montage plays at a moment that already exists.

---

## The design rule everything answers to

Unchanged from Phase 1:

**The system must be simple and logical enough that a new player can work it
out, and when they die it must be obvious what killed them and what they did
wrong.**

It settles nothing new here. Everything in this document is presentation on top
of a cast path that already decides what happens.

## The problem, in two halves

**The staff fires on the press.** Not because the charge is unbuilt — all of it
is, and it is correct — but because `DA_Bolt_Charged` was created from the wrong
class. It is a `UProjectileAttackData`, so `GetMaxChargeSeconds()` returns the
base `0.0f`, `IsSustained()` returns false, and `BeginCast` takes the instant
branch. It is a rapid bolt with `bAutomatic` off and a misleading name. The fix
is an asset, not a line of code.

**A repeated attack animates from one clip.** `PlayCastFeedback` plays
`ActionMontage` on every cast, so holding left click with a wand replays one
montage from the top. What the wand wants is a chain: swipe right-to-left, then
left-to-right, then back again, for as long as the button is down — and, when
the player stops, a return to the carry pose that starts from whichever side the
hand is on.

---

## What this adds

A third animation shape beside the two that exist.

| Shape | Montages | Plays on | Used by |
|---|---|---|---|
| One-shot | `ActionMontage` | the cast moment | tools, weapons, a plain bolt |
| Sustained | `Start` → `Hold` → `End` | press to release | the shield, the charged bolt |
| **Chain** | a cycle of swing + recovery pairs | the cast moment, advancing | the wand's bolt |

All three resolve to the same two questions — which montage plays, and what
happens when it blends out — so the chain is a third set of fields on
`FCastMontageSet` rather than a second machine beside the phase one.

## Where the animations live

On the weapon, per button, exactly as `CastAnimationPhases.md` settled it. An
attack type is shared by every weapon that grants it and every element it can be
cast with; an animation is neither of those things.

```cpp
// A swing and the way out of it. The recovery starts from where the swing
// ended, so a chain of these needs one recovery per side rather than one
// between them all.
USTRUCT(BlueprintType)
struct FCastSwingStep
{
    TObjectPtr<UAnimMontage> Swing;
    TObjectPtr<UAnimMontage> Recover;   // optional
};
```

```cpp
// FCastMontageSet
TArray<FCastSwingStep> Cycle;
float CycleResetSeconds = 0.6f;
bool bScaleCycleToCooldown = true;
float MinCyclePlayRate = 0.5f;
float MaxCyclePlayRate = 2.0f;
```

An empty `Cycle` falls back to `HasHeldPhase()`, and an empty set falls back to
`ActionMontage`. Every weapon behaves exactly as it does today until the fields
are filled in.

### Why the recovery is authored rather than blended

Unreal will blend out of a swing on its own, and it will never pop — the
montage's last sampled pose interpolates back to the stance's hold pose. But a
blend-out is a straight line in rotation space: no anticipation, no overshoot,
no settle. Blending **into motion** is cheap, because the hand is accelerating
anyway; blending **into rest** is where linear interpolation looks worst, and
the recovery is the only moment in an exchange when the player is looking at a
stationary arm.

It also decides where the one un-authored seam lands. Authoring the recovery
separately puts the seam on swing → recovery, which the player sees only when
they stop attacking. Baking the recovery into each swing's tail and chaining
with a combo window would put it on swing → swing, in the middle of sustained
attacking. Same number of seams, and this way it sits where nobody is looking.

The cost is that the entry into the first swing from idle is a blend rather
than an authored transition. That is the forgiving direction.

## The chain, and when it resets

Three fields on `FCastSlotState`, which is already per-slot and already split
between the client's copy and the server's:

```cpp
int32 CycleIndex = 0;
float CycleLastSwingTime = -1000.0f;
bool bButtonDown = false;
```

All three live in the **local** copy alone. Only the caster runs the chain: it
sends each montage it plays through `ServerPlayMontage` →
`MulticastPlayMontage`, and every other machine plays the clip it is handed
without tracking phases of its own. The play rate goes with it, so a swing
stretched to the cooldown lasts as long everywhere as it does on the caster's
screen. There is no index to replicate and no chain to desync.

The rules:

- Each cast plays `Cycle[CycleIndex].Swing` and advances the index, wrapping.
- The swing blending out **uninterrupted, with the button up**, plays that
  step's `Recover`.
- The recovery blending out **uninterrupted** ends the chain.
- A cast arriving during either interrupts it, and the index is **not** reset —
  the hand is still on the side the last swing left it.
- The index resets when a cast arrives more than `CycleResetSeconds` after the
  last one, measured from `CycleLastSwingTime` rather than `LastCastTime`
  because the latter is stamped before the feedback runs.

**The button ends a chain, not the clip.** A swing starts blending out before
the cooldown has run, so a recovery played on that edge alone lands in the gap
between every pair of swings and walks the arm back to idle between them.
`bButtonDown` is raised on the press and lowered on the release, and the
recovery waits on it; the swing's own tail covers the gap until the next swing
blends in over it.

That is what the spec asks for: a held button chains without ever coming home, a
click during the return continues from where the hand is, and only a release or
a genuine pause plays the way out.

**Left open:** releasing in the window after a swing has blended out but before
the next cast fires ends the chain with no recovery, and the arm blends to idle
on its own. With the play rate scaled to the cooldown, that window is about the
swing's blend out time.

**Left open:** a click very late in a recovery still plays the next swing from
the far side, which the blend covers but may read as rubbery. If it does, the
fix is a notify partway through the recovery that resets the index early. Not
built, because it should be seen moving first.

### The first swing's wind-up, on a wrapped cycle

The first step of a cycle is authored from the carry pose, so it opens with the
arm winding back before it goes anywhere. That is correct once — the chain
genuinely starts from rest. It is wrong every time after, because the last step
of the cycle has already left the arm on that side, and replaying the wind-up
animates a motion that has already happened. The chain reads as a hitch every
time it comes around.

`FCastSwingStep::ContinuedStartSeconds` is how many seconds of the clip the
chain enters past when it reaches that step **already in motion**:

- A cast that reset the index — a gap longer than `CycleResetSeconds` — plays
  the step from zero. That is the one genuinely starting from rest.
- A cast that continued the chain enters at `ContinuedStartSeconds`, which on
  the first step is the pre-wound frame the previous step left the arm at.

It is a field per step rather than one on the set because the question is about
a clip's own first frames, not about the cycle. Every step after the first
follows a swing either way and has nothing to cut, so it stays at zero there and
the chain is unchanged on every weapon until the number is filled in.

The start time goes out with the montage — `ServerPlayMontage` and
`MulticastPlayMontage` both carry it — so a swing entered partway through is
entered at the same frame on every machine, the same way the play rate already
travels.

The play rate is measured over **what is left after the cut** rather than the
whole clip. Stretching the full length to the cooldown would have a wrapped
swing finish early by exactly the amount that was skipped, which is the dead air
the scaling exists to remove.

**Left open:** a cut past a Spell Cast notify means a wrapped swing never
reaches its notify and throws nothing, while `bAwaitingCastNotify` stays set
until the next press supersedes it. There is no guard: the notify sits at the
apex and the cut is a few frames off the front, so they are nowhere near each
other. If a clip is ever authored with the notify that early, the cut is what
has to give.

### The swing is stretched to the cooldown

`Cooldown` is a gameplay number and a clip's length is an animation one, and the
chain only reads correctly when they agree. Rather than keeping them in step by
hand — two copies of one number, which will drift — the swing is played at

```
PlayRate = SwingLength / Cooldown
```

clamped to `MinCyclePlayRate`..`MaxCyclePlayRate`. Rate of fire can then be
tuned without re-exporting anything, and the clips are authored at whatever
speed looks right rather than to a target duration.

## The spell landing on the notify

`bCastOnAnimNotify` exists and works, for sustained deliveries only. Both
`BeginCast` and `Server_BeginCast` read the flag inside `if (IsSustained())`,
and `PerformSpellCast` and `Server_SpellCast` both refuse a slot that is not
`bSustaining`. Setting it on `DA_Bolt_Rapid` today does nothing at all, silently
— the bolt leaves on the press and the notify is ignored.

A swipe wants it more than a shield does: the bolt should leave at the apex of
the swing rather than on the button.

What `bSustaining` is doing in those guards is standing in for "a cast is
pending on this button", which is a smaller idea than sustain and one a
non-sustained delivery needs too. So `bAwaitingCastNotify` stands on its own:

| Function | Change |
|---|---|
| `TryCast` | a deferred delivery sets the pending flag and sends the press, and does not cast |
| `Server_BeginCast` | the non-sustained branch marks the slot pending instead of casting |
| `PerformSpellCast` | drops the `bSustaining` requirement |
| `Server_SpellCast` | drops the `bSustaining` requirement |
| `PlayCastMontage` | sets `CastAnimSlot`, which is how the notify finds its button |

**A press supersedes a pending cast** rather than being refused by one. A notify
that never arrives — a montage interrupted before it, or one authored without it
— then costs its own cast and nothing more, and the next press clears it. The
alternative, refusing a press while one is pending, deadlocks the slot forever
on a single missed notify.

It cannot double-spend either way: the server pays once, in `Server_SpellCast`,
and clears the flag as it pays. At a cooldown shorter than the press-to-notify
gap it drops casts rather than duplicating them, and scaling the play rate to
the cooldown is what keeps that from arising.

`CancelCasts` already clears the flag on both halves, so a weapon swap or a
death mid-swing cannot leave a bolt owed.

## Where the machine lives

On `APlayerCharacter`, beside the phase machine, and **not** extracted into a
component in this pass.

`CastAnimationPhases.md` left a note that a third thing wanting phases is when
the machine moves to a component, and the chain is that third thing. It should
move. It should not move at the same time as the chain is written: the
extraction carries the shield and charge animations, which work today, and doing
both at once means a regression could have come from either. The interface is
also easier to draw once the chain exists than guessed at before it.

So: build the chain in place, then extract as a separate pass with no behaviour
change of its own.

---

## Build order

1. **`DA_Bolt_Charged`'s class.** Editor only, no build. The staff charges at
   the end of it.
2. **The staff's charge montages** into `DA_Staff.PrimaryCastMontages`.
3. **`FCastSwingStep`, the `Cycle` fields, and `FCastSlotState`'s three.**
   Nothing reads them yet.
4. **`PlayCastMontage` and the chain**, driven from `PlayCastFeedback` and
   `OnCastMontageBlendOut`, with the play rate scaling.
5. **The notify decoupling.**
6. **The wand's four clips**, and tuning `DA_Bolt_Rapid.Cooldown` against them.
7. **The component extraction**, separately, no behaviour change.

Steps 1 and 2 need no code. Steps 3 to 5 are the work. 7 is severable.

## Testing — 2-client PIE listen server

`CastAnimationPhases.md`'s protocol still has to pass in full. On top of it:

- A staff held plays its wind-up and throws on the release, and releasing below
  `MinChargeSeconds` spends nothing.
- Holding left click with a wand alternates the swipes, at the cooldown's rate,
  and the other client sees every swipe in the same order.
- Tapping left click repeatedly chains the same way holding it does.
- Stopping mid-chain plays the recovery for the side the hand is on, and the
  other client sees it.
- Holding through a whole cycle never returns the arm to idle between swings.
- The other client sees the swipes and the recovery, at the same speed the
  caster does.
- Clicking during a recovery continues the chain rather than restarting it.
- Waiting longer than `CycleResetSeconds` restarts the chain from the first
  swipe.
- With `ContinuedStartSeconds` set on the wand's first step, the first swipe of
  a chain plays in full and every wrapped pass through it skips the wind-up,
  on the other client as well as the caster's.
- A wrapped first swipe still fills the cooldown rather than finishing early
  and leaving the arm waiting.
- With `bCastOnAnimNotify` set on the rapid bolt, the bolt leaves at the notify
  and not on the press, and one swipe throws exactly one bolt.
- Swapping to an axe mid-swipe ends the chain and throws no bolt.
- Dying mid-chain leaves the respawned body in the carry pose.
- A weapon with no cycle authored behaves exactly as it does today.
- Right click and left click together: the chain is unaffected by the secondary
  being held.

## Ground rules

Unchanged, and not negotiable:

- **Never use git worktrees.** Work directly in the main checkout.
- **Never commit.** Leave the tree dirty; John commits his own work.
- **Comments describe the algorithm, never defend the change.**
- `/Docs/` and `/.claude/` are gitignored on purpose.
- Build with:
  `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" CoopSurvivalEditor Win64 Development -Project="C:\Users\John\source\repos\WinterCoopSurvival\CoopSurvival.uproject" -WaitMutex`
  Close the editor first — Live Coding holds the module lock.

## Left open

**The wand's secondary.** Coming out entirely for now — the shield moves off the
wand and the slot is left empty, so right click on a wand is inert until a zoom
is built for it. `HasSecondaryUse()` returns `SecondaryAttackType != nullptr`,
so an empty slot falls through to `StartAiming`, which refuses anything that is
not a `UWeaponTypeData`. The zoom wants its own field on `UWandItemData` rather
than the weapon aiming path.

**Two abilities animating at once.** The chain drives `CastPhase`, and so does
the sustained shape. Nothing collides while the secondary is a zoom, because a
field of view change plays no montage. A weapon granting an animating ability on
each button would need a second phase track, and that is when `CastPhase`
becomes a pair.

## Related documents

- `CastAnimationPhases.md` — the start/hold/end machine this sits beside.
- `MagicSystemPhase2.md` — two abilities per weapon, the charge, the shield.
- `MagicSystemPhase1.md` — runes, wands and projectile spells.
- `StanceArmMasking.md` — the upper body layer these montages play into.
