# Per-arm stance masking

Written 2026-09-19.

**Status: Phase 1 (C++) is done and compiles. Phase 2 is the editor work and is
outstanding — until it lands, the new fields exist but nothing reads them, so
the rig behaves exactly as it did before.** Phase 3 is optional and untouched.
Phase 4 is dropped by decision, for the reason given under its heading.

The problem: every stance layers its hold pose over the whole upper body, so an
animation that only poses one arm drags the other arm along with it. The axe is
the visible case — the left arm sits in an A-pose whatever the legs are doing.

---

## What the setup actually is today

Worth having straight before changing it, because most of it is already right.

**The data.** `UAnimStanceData` is a primary data asset holding a locomotion
blend space, an optional hold pose, an aim offset and a hand-IK weight.
`UEquippableItemData::Stance` points at one. Three exist:

| Stance | Locomotion | HoldPose | AimOffset | HandIK |
|---|---|---|---|---|
| `DA_Stance_Unarmed` | `BS_Unarmed` | — | — | 0 |
| `DA_Stance_Rifle` | `BS_Player` | — | `AO_Rifle` | set |
| `DA_Stance_Tool` | `BS_Unarmed` | `MannyAxeHit` | `AO_Pistol` | 0 |

**The code.** `UPlayerCharacterAnimInstance::NativeUpdateAnimation` resolves the
equipped item's stance each frame (falling back to `DefaultStance`) and copies
its fields onto `BlueprintReadOnly` variables — `LocomotionSpace`, `HoldPose`,
`HasHoldPose`, `AimOffsetSpace`, `HasAimOffset`, `WeaponIKAlpha`. Nothing is
written from the graph.

**The graph**, `ABP_PlayerBody`:

```
BlendSpacePlayer(LocomotionSpace) ───────────────────┐
                                                     ├─► UpperBodyBlend ─► AimOffset ─► TwoBoneIK(ik_hand_r) ─► Root
SequenceEvaluator(HoldPose, t=0) ─► Slot 'UpperBody' ─┘
       UpperBodyBlend: Layered blend per bone, branch filter spine_01, alpha from HasHoldPose
```

`ABP_FirstPerson` is `CopyPoseFromMesh` plus a control rig. It has no variables
of its own, so everything below reaches the first person arms for free.

**So the bug is:** the branch filter is rooted at `spine_01`. That branch
contains the spine, neck, head *and both clavicles*, so the hold pose owns both
arms. `MannyAxeHit` frame 0 only poses the right arm — the left one is wherever
the source animation left it, which is an A-pose. Layering it over locomotion
faithfully reproduces that.

Verify in 30 seconds before writing any code: open `MannyAxeHit`, scrub to frame
0, look at the left arm. If it is A-posed there, the diagnosis is confirmed and
no other cause needs ruling out.

---

## On the "freeze at frame 0" question

Holding a swing at frame 0 is not the problem here, and it is not really jank —
it is a documented property of the design and it buys something real: the action
montage starts from exactly the pose the rig is already standing in, so there is
no hitch on use and none on blend-out either. A separate idle pose would have to
be hand-matched to each montage's first frame to get the same result.

What it genuinely costs:

1. Frame 0 of a swing is a wind-up, not a carry. It reads tense, and it is
   perfectly still — no breathing, no settle, no variation.
2. Whatever the animator left unposed in that frame becomes the permanent carry
   pose. That is exactly this bug.

So: **keep the mechanism, fix what feeds it.** Masking the arms (Phases 1–2)
removes cost 2 outright, which is the one actually on screen. Cost 1 is a
content problem — it wants an authored carry idle, not an architecture change —
and Phase 3 opens the door to one for the price of a single node swap, whenever
an animation exists to put through it. That is the shape that avoids the tech
debt in question: the graph stops caring whether `HoldPose` is a frozen frame or
a looping idle, and swapping one for the other becomes a field on a data asset.

---

## The design

A stance says, per arm, where that arm's pose comes from.

```cpp
UENUM(BlueprintType)
enum class EStanceArmSource : uint8
{
    Locomotion,  // the arm swings with the walk cycle, ignoring hold pose and montage
    Item         // the arm takes the hold pose, and the action montage over it
};
```

On `UAnimStanceData`, under `Stance|Upper Body`:

```cpp
EStanceArmSource RightArm = EStanceArmSource::Item;
EStanceArmSource LeftArm  = EStanceArmSource::Locomotion;
```

Those defaults are the behaviour asked for, and because the existing `.uasset`
stances have no such property saved, they pick the defaults up on load with no
asset edits at all. `DA_Stance_Tool` gets the fix for free. `DA_Stance_Rifle`
and `DA_Stance_Unarmed` have no hold pose, so no layer exists to mask and the
fields are inert for them.

**Why the stance and not the item.** Items already delegate every pose question
to a stance, and the arm rule is a pose question — it belongs with the animation
it masks, not with the object. An item still controls it, by naming a different
stance, which is the codebase's existing answer to "a pistol is a new asset, not
a new code path". A left-handed staff is `DA_Stance_Staff_Left` with the two
fields swapped, and it costs nothing to make.

**Left-handed items also need `TPAttachSocket`** pointed at the left hand
socket. That field already exists per item; the stance only handles the pose.

The torso deliberately gets no field. Every case so far wants the torso on the
item layer whenever a hold pose exists at all, and a third field with one
sensible value is a field nobody sets.

---

## Phase 1 — C++ (done)

Written as described below and built clean against UE 5.8 — `CoopSurvival
Win64 Development` links, with no warnings from any of the three files. The
editor target could not be built at the time because Live Coding held it; press
Ctrl+Alt+F11 in the open editor, or restart it, to pick the change up there.

**`AnimStanceData.h`** — `EStanceArmSource` above the class, and the two fields
under `Stance|Upper Body` next to `HoldPose`.

**`PlayerCharacterAnimInstance.h`** — two new `BlueprintReadOnly` floats:

```cpp
// 1 pulls this arm back onto the locomotion base, 0 leaves it on the item
// layer. Floats rather than bools so a stance swap settles instead of popping.
float LeftArmLocomotionAlpha  = 0.0f;
float RightArmLocomotionAlpha = 0.0f;

// Matches WeaponIKInterpSpeed, so an equip swap settles across one blend
float ArmLayerInterpSpeed = 12.0f;   // EditDefaultsOnly
```

**`PlayerCharacterAnimInstance.cpp`** — after `HasHoldPose` is computed, drive
each target from the stance and interp, the same shape `WeaponIKAlpha` already
uses two lines below:

```cpp
// No layer means no arm to pull off it, and a zero weight lets the blend
// node skip the branch entirely
const bool HasLayer = HasHoldPose && IsValid(Stance);

const float LeftTarget  = (HasLayer && Stance->LeftArm  == EStanceArmSource::Locomotion) ? 1.0f : 0.0f;
const float RightTarget = (HasLayer && Stance->RightArm == EStanceArmSource::Locomotion) ? 1.0f : 0.0f;

LeftArmLocomotionAlpha  = FMath::FInterpTo(LeftArmLocomotionAlpha,  LeftTarget,  _DeltaSeconds, ArmLayerInterpSpeed);
RightArmLocomotionAlpha = FMath::FInterpTo(RightArmLocomotionAlpha, RightTarget, _DeltaSeconds, ArmLayerInterpSpeed);
```

`HasHoldPose` stays exactly as it is and keeps driving the torso layer. Leaving
it alone keeps the change additive: `ABP_PlayerArms_Retired` still references it
and would go red if it were removed, and no existing pin has to be rewired.

Nothing here replicates. The anim instance reads an already-replicated equipped
item, on every machine, and produces a cosmetic result — no RPC, no new state.

## Phase 2 — `ABP_PlayerBody` (editor, not mine to do)

Two new layered blends that put an arm back on locomotion after the upper body
layer has taken it. The locomotion pose has to be reachable three times, and
anim graph pose links are single-use, so it gets cached first.

1. **Cache the base.** Drop a *Save Cached Pose*, name it `LocomotionPose`, and
   plug `BlendSpacePlayer(LocomotionSpace)` into it. Replace the direct wire
   into `UpperBodyBlend`'s Base pin with a *Use Cached Pose → LocomotionPose*.
   Compile and PIE here — the rig should look exactly as it does now. That is
   the checkpoint that separates "the cache broke it" from "the mask broke it".

2. **Left arm override.** After `UpperBodyBlend`, before the aim offset, add a
   *Layered blend per bone* named `LeftArmBlend`:
   - Base ← `UpperBodyBlend` output
   - Blend Pose 0 ← *Use Cached Pose → LocomotionPose*
   - Branch filter: bone `clavicle_l`, Blend Depth `0`
   - Blend Weight 0 ← `LeftArmLocomotionAlpha`

3. **Right arm override.** The same again as `RightArmBlend`, taking
   `LeftArmBlend`'s output, filtering `clavicle_r`, weighted by
   `RightArmLocomotionAlpha`. Its output goes to the aim offset's input.

Confirm `clavicle_l` / `clavicle_r` against the skeleton tree before typing them
— a branch filter naming a bone that does not exist fails quietly and the node
becomes a no-op.

**If the left arm hangs at a strange angle**, tick *Mesh Space Rotation Blend*
on the arm nodes. Local space blending inherits the torso's rotation, so an arm
on locomotion still gets swung around by a torso on the item layer. Mesh space
keeps the arm's component space orientation instead, which is usually what reads
correctly. It costs a little more, so only turn it on if it is needed.

**Compaction, optional and later.** All three blends collapse into one node with
three poses — torso filtered `spine_01` with `clavicle_l` and `clavicle_r` at
Blend Depth `-1` to carve the arms out, then one pose per arm — fed by a cache
of the slot output. Fewer nodes, but it leans on negative Blend Depth meaning
"exclude", and the weights invert. Not worth the risk on the first pass.

## Phase 3 — a real carry idle (optional, whenever the animation exists)

One node swap that makes `HoldPose` able to be either kind of asset:

- `UAnimStanceData`: `bool bHoldPoseLoops = false;`
- Anim instance: mirror it to `HoldPoseLoops`, plus
  `HoldPosePlayRate = bHoldPoseLoops ? 1.0f : 0.0f`.
- Graph: replace the *Sequence Evaluator* with a *Sequence Player*, Sequence ←
  `HoldPose`, Loop ← `HoldPoseLoops`, Play Rate ← `HoldPosePlayRate`.

A play rate of zero parks a Sequence Player on frame 0, so every stance behaves
exactly as it does today until somebody ticks the bool. The existing montage
blend-out time already covers blending back into a moving idle.

The guard the `.cpp` already has — rejecting a `UAnimMontage` in the pose slot
before it reaches `GetAnimationPose` and trips a `check(false)` — has to move
across to whatever feeds the Sequence Player. Do not drop it in the swap.

## Phase 4 — action-time masks (dropped)

The obvious next want is "the left arm rejoins the swing while the montage
plays, then goes back to locomotion when it ends" — a carry mask and an action
mask, interpolated on `Montage_IsPlaying`. About ten lines.

Dropped, because it would be actively harmful right now: the only thing it
could pull the left arm onto during a swing is `MannyAxeHit`'s left arm, which
is the A-pose this whole plan exists to get rid of. It becomes worth building
the day a two-handed swing animation exists that poses both arms.

---

## Verification

1. **Axe equipped, standing still** — left arm hangs at the unarmed idle, right
   arm holds the axe. The A-pose is gone.
2. **Axe equipped, walking and running** — the left arm swings with the walk
   cycle while the right stays on the axe.
3. **Swing** — the montage plays on the right arm and torso; the left arm keeps
   walking. Blend-out returns to the carry pose with no pop.
4. **Rifle** — unchanged. No hold pose means no layer and both alphas sit at 0;
   hand IK still pulls both hands to the grips.
5. **Unarmed** — unchanged.
6. **First person** — every one of the above looks the same down the camera,
   since the arms copy this pose. No `ABP_FirstPerson` edits.
7. **Swap axe → rifle → axe repeatedly** — the arms settle rather than snap.
8. **A second client** — the remote view of a player swinging matches their own.
9. **Set `DA_Stance_Tool`'s `LeftArm` to `Item`** — the A-pose comes back. That
   is the proof the field is driving the graph and not just sitting in the asset.

---

## Files

| File | Change | State |
|---|---|---|
| `Source/CoopSurvival/AnimStanceData.h` | `EStanceArmSource`, `RightArm`, `LeftArm` | done |
| `Source/CoopSurvival/PlayerCharacterAnimInstance.h` | two arm alphas, `ArmLayerInterpSpeed` | done |
| `Source/CoopSurvival/PlayerCharacterAnimInstance.cpp` | drive and interp them | done |
| `Content/Player/ABP_PlayerBody.uasset` | cache pose, two layered blends | outstanding, editor |
| `Content/Player/Stances/DA_Stance_*.uasset` | none; defaults are correct | — |
