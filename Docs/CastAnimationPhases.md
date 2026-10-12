# Cast animation phases — start, hold and end

Written 2026-09-20. Agreed with John before starting. This is the build
instruction. It picks up from `MagicSystemPhase2.md`, which is built and
working, and changes nothing about what a cast does — only how long the
animation for one lasts.

---

## The problem

`UEquippableItemData::ActionMontage` is one montage played once, at the moment a
cast is paid for: on the press for an instant delivery, on the release for a
charged one. That is enough for a bolt, which is over on the frame it is thrown.

It is not enough for anything that occupies the button:

- **A charged bolt** winds up for up to `MaxChargeSeconds` and is thrown on the
  release. Today the staff stands still through the whole wind-up and animates
  only as the bolt leaves.
- **A shield** stands for up to eight seconds, or until the button comes up.
  There is no animation for standing behind it at all.

Both want the shape a jump has — a start, a loop that lasts as long as the state
does, and an end — rather than a single clip of a fixed length.

## What this adds

Three montages instead of one, for the abilities that need them, and a small
phase machine that plays them in order and loops the middle one for as long as
the cast is standing.

Nothing else changes. The cast path, the rune cost, the charge timing and who is
trusted with what are all exactly as Phase 2 left them.

---

## Where the animations live

**On the weapon, one set per button. Not on the attack type.**

```cpp
USTRUCT(BlueprintType)
struct FCastMontageSet
{
    TObjectPtr<UAnimMontage> Start;   // the wind-up, played once
    TObjectPtr<UAnimMontage> Hold;    // looped until the cast ends
    TObjectPtr<UAnimMontage> End;     // the throw, or the shield coming down
    float EndBlendOutTime = 0.15f;    // how fast Hold gives way to End
};
```

```cpp
// UWandItemData
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Animation")
FCastMontageSet PrimaryCastMontages;

UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wand|Animation")
FCastMontageSet SecondaryCastMontages;

const FCastMontageSet& GetCastMontages(ECastSlot _Slot) const;   // mirrors GetAttackType
```

`UAttackTypeData` is deliberately weapon-agnostic and element-agnostic — one
delivery asset serves every rune, and `AT_Shield_360` is meant to be shared by
every weapon that grants it. An animation is the opposite: a staff and a wand
raising the same shield are two different poses on two different props. Putting
the montages on the delivery would make that a collision the moment a second
weapon grants an ability the first one already has.

Animation is already the item's business — meshes, sockets, stance and montage
all live on `UEquippableItemData` — so this keeps the line where it already is.

The cost is that a spell granted by two weapons is authored twice. That is the
right cost: it is two animations because it looks different in two hands.

`FCastMontageSet` lives in its own header rather than inside `WandItemData.h`,
so a bow draw or a two-stage tool swing can take one later without dragging the
wand in.

### The fallback

An empty set falls back to `ActionMontage`, played once at the cast moment.
`DA_Staff` and the wand behave exactly as they do today until the new fields are
filled in, and a set with only `End` filled is today's behaviour under a better
name.

---

## Which deliveries get phases

The phase machine needs to know that a cast occupies the button. A charged
delivery already says so through `GetMaxChargeSeconds()`. A shield does not — it
happens to have an `OnRelease`, which is not the same claim. One virtual on
`UAttackTypeData` closes it:

```cpp
// Whether this delivery lasts from the press to the release, rather than
// being over on the frame it starts
virtual bool IsSustained() const { return GetMaxChargeSeconds() > 0.0f; }
```

`UShieldAttackData` overrides it to `true`. A rapid bolt leaves it alone and
keeps the one-shot path.

---

## The sustain state, and one truth about it

`bIsCharging`, `ChargingSlot` and `ChargingSinceTime` already exist and already
replicate to everyone — that is Phase 2's tell for a staff winding up. What they
describe is a cast standing on a button, which is precisely what the phase
machine needs, so it reuses them rather than adding a second flag beside them.

They are renamed to say the wider thing:

| Was | Becomes |
|---|---|
| `bIsCharging` (replicated, `OnRep_Charging`) | `bCastSustained` (replicated, `OnRep_CastSustained`) |
| `ChargingSlot` (replicated) | `SustainSlot` |
| `ChargingSinceTime` (local) | `SustainSinceTime` |
| `SetCharging(bool, ECastSlot)` | `SetCastSustained(bool, ECastSlot)` |

The Blueprint-facing API keeps its names and its meanings, so nothing bound in a
widget has to move:

```cpp
// True only while a wind-up with a charge value is running — a shield standing
// is sustained without charging, and there is no bar to fill for it
bool IsCharging() const;      // bCastSustained && the sustaining delivery winds up

float GetChargeAlpha() const; // unchanged
FOnChargingChanged OnChargingChanged;  // unchanged; now fires on any sustain edge
```

`IsCharging()` becomes derived rather than a raw read. That is what keeps a
shield from putting an empty charge bar on screen.

**To check in the editor:** `bIsCharging` and `ChargingSlot` are
`BlueprintReadOnly`, so any widget graph that read the property rather than
calling `IsCharging()` will report a missing property on load. Re-point those at
`IsCharging()`.

Sustained deliveries now set this state on the press where only charged ones did
before, which is what makes the animation start on every machine without a new
RPC of its own.

---

## The phase machine

Two members and three functions on `APlayerCharacter`, all of which run on every
machine rather than only on the caster:

```cpp
enum class ECastPhase : uint8 { None, Start, Hold, End };

ECastPhase CastPhase = ECastPhase::None;
ECastSlot CastAnimSlot = ECastSlot::Primary;

void BeginCastAnim(ECastSlot _Slot);   // plays Start, or Hold when there is no Start
void EndCastAnim();                    // stops Hold, plays End
void OnCastMontageBlendOut(UAnimMontage* _Montage, bool _bInterrupted);
```

`BeginCastAnim` plays `Start` and registers `OnCastMontageBlendOut` as its
blending-out delegate. That delegate plays `Hold` and loops it with
`Montage_SetNextSection(First, First, Hold)`, so the loop needs no authoring
discipline in the asset — a plain one-section montage loops because the code
asks it to.

`EndCastAnim` stops whatever is playing over `EndBlendOutTime` and plays `End`.
The rig returns to idle after it the way it already does: `End` blends out, the
upper body slot passes its source through again, and the stance's `HoldPose` is
what is behind it.

### Where it is driven from

| Point | What is added |
|---|---|
| `SetCastSustained` | rising edge calls `BeginCastAnim`, falling edge calls `EndCastAnim` |
| `OnRep_CastSustained` | the same, which is how every other machine gets it |
| `BeginCast` | sustained deliveries take the branch that sets the state, not just charged ones |
| `EndCast` | `PlayCastFeedback` no longer plays the montage for a slot with a set — `End` is the cast animation |
| `CancelCasts` | falls out for free: it already drops the sustain, and the falling edge plays `End` |

Driving the phases off a property that already replicates means remote machines
chain `Start` into `Hold` themselves. `MulticastPlayMontage` is untouched and
sustained casts cost no extra RPC at all; the one-shot deliveries keep using it
exactly as they do now.

The first person arms need nothing. They carry no montage of their own and show
this one by copying the body's pose, which is how `ActionMontage` already
reaches them.

### A fizzled release

`End` plays whenever the phase machine is running, whether or not the cast went
out. A release below `MinChargeSeconds` spends nothing and throws nothing, and
still lowers the staff — skipping it would strand the arms in the hold pose.

This is deliberately the simplest rule that works. A fizzle is getting its own
treatment later.

---

## A delivery that ends itself

A shield comes down on its own at `MaxDurationSeconds`, or when
`AShieldBarrier::IsStillGranted` stops being true. The caster is not told, so
the hold loop would keep playing over a shield that is gone.

Rather than give the animation a duration of its own to keep in step — two
copies of one number, which will drift — the delivery says when it is finished:

```cpp
// APlayerCharacter
// A delivery that ended without the button coming up: a shield hitting its
// duration cap, a beam running out. Ends the sustain for whichever slot grants
// _Delivery, and does nothing if that slot has already let go.
void NotifyDeliveryFinished(UAttackTypeData* _Delivery);
```

`AShieldBarrier::Lower` calls it with its `SourceAttackType`. The character
matches that against `Wand->GetAttackType(Slot)` for each slot — the same lookup
`IsStillGranted` already does from the other end — and drops the sustain if that
slot is holding one.

It is idempotent by construction. `Lower` is also what the ordinary release
calls through `OnRelease`, and by then `Server_EndCast` has already cleared the
sustain, so the notification finds nothing to end.

Named for deliveries rather than for shields, because a beam that runs out of
runes wants the same call.

---

## The spell landing on a notify

A shield currently goes up on the press, before the wind-up has played. With a
`Start` montage in front of it that reads as the barrier arriving before the
gesture that raises it.

Opt in per delivery:

```cpp
// UAttackTypeData
// Whether the cast waits for the Spell Cast notify in the weapon's Start
// montage instead of going off on the press. A delivery with this set and no
// notify authored never casts.
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Attack Type")
bool bCastOnAnimNotify = false;
```

`UAnimNotify_SpellCast` follows `UAnimNotify_ToolHit` exactly: the notify fires
on every machine, keeps only the locally controlled pawn's copy, and sends a
server RPC. A dedicated server cannot be relied on to tick its skeletal meshes,
which is why the existing tool hit is built this way and why this one is too.

The press still sends `Server_BeginCast` on the frame it happens — that is what
raises the sustain state and starts the animation everywhere. What the flag
changes is that the server marks the slot as waiting instead of executing, and
`Server_SpellCast(Slot)` is what spends the runes and runs `Execute`.

Every check runs where it already runs. A client that never sends the notify RPC
gets no shield, which costs it its own spell and nothing else.

The cast sound and the burst move to the same moment as `Execute` for these
deliveries, so the noise and the barrier arrive together.

---

## Cancelling on a weapon swap

`CancelCasts` is called on death and nowhere else, so swapping weapons mid-cast
leaves the local cast state set. A hold loop makes that visible.

`UHotbarComponent::OnActiveSlotChanged` broadcasts on every machine — the server
and the listen server host from `SetActiveSlotIndex`, everyone else from
`OnRep_ActiveSlotIndex`. `APlayerCharacter` binds to it alongside the death
binding it already has, and calls `CancelCasts`.

`CancelCasts` stops being server-only to make that work, and splits by what each
half is for:

- **Everywhere:** clear `LocalCastState`, end the cast animation.
- **Authority only:** clear `ServerCastState`, call `OnRelease` on both slots,
  drop the sustain.

Death is unaffected — it calls the same function on the server, and the sustain
dropping is what ends the animation on the other machines.

A shield already survives this partly on its own: `IsStillGranted` lowers a
barrier whose weapon has been swapped away. That keeps working, and now ends the
animation with it through `NotifyDeliveryFinished`.

---

## Build order

1. **`FCastMontageSet` and the weapon fields.** New header, two properties and a
   getter on `UWandItemData`. Nothing reads them yet.
2. **`IsSustained`,** and the rename of the sustain state with `IsCharging()`
   derived. Behaviour identical, `bCastSustained` now raised by shields too.
3. **The phase machine,** driven from `SetCastSustained` and
   `OnRep_CastSustained`, with the `ActionMontage` fallback. This is the step
   that does the work; the staff animates through its charge at the end of it.
4. **`NotifyDeliveryFinished`,** and `AShieldBarrier::Lower` calling it.
5. **`CancelCasts` on the swap,** and the split by authority.
6. **`bCastOnAnimNotify` and `UAnimNotify_SpellCast`.** Last, and off by default,
   so everything above is playable before the shield's timing changes.

Steps 1 to 3 are a clean seam to stop and playtest at. 4 and 5 are small. 6 is
separable and can be dropped without touching any of it.

---

## Testing — 2-client PIE listen server

Phase 2's protocol still has to pass in full. On top of it:

- A staff's charge plays a wind-up and holds it, and the other client sees the
  hold rather than a frozen pose.
- The hold loops cleanly for longer than the loop's own length.
- Releasing at full charge plays the end and throws the bolt.
- Releasing below `MinChargeSeconds` plays the end, spends nothing and throws
  nothing.
- A shield raised holds its loop for as long as the button is down, on both
  machines.
- A shield hitting `MaxDurationSeconds` with the button still down ends the
  animation at the same moment the barrier disappears.
- Dying mid-charge and mid-shield ends the animation on every machine, and the
  respawned body is not still holding it.
- Swapping to an axe mid-charge and mid-shield ends both, and the axe swings
  normally afterwards.
- A weapon with no montage set authored behaves exactly as it does today.
- The charge bar fills for a staff and does not appear for a shield.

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

**Three montages or one with three sections.** This builds three, because that
is how the animations are authored and because one hold loop can then be shared
between several abilities. If the seam between `Start` and `Hold` visibly pops,
the fix is one montage with `Start`, `Hold` and `End` sections and a
`Montage_JumpToSection` on the release — the data shape becomes one montage and
three `FName`s, and the phase machine keeps its shape.

**Where the machine lives.** On `APlayerCharacter`, which is already long. If a
third thing wants phases — a bow draw, a two-stage swing — it moves to a
component alongside the equipment and sound ones.

## Related documents

- `MagicSystemPhase2.md` — two abilities per weapon, the charge, the shield.
- `MagicSystemPhase1.md` — runes, wands and projectile spells.
- `StanceArmMasking.md` — the upper body layer these montages play into.
