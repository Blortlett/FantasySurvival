# First person camera — adopting Epic's attachment

Written 2026-09-18. Agreed with John before starting.

## The problem in one paragraph

The camera is attached to the capsule. Epic's first person template attaches it
to the **first person mesh's `head` socket**. That single difference is why
`CtrlRig_FPWarp` has never aligned: the rig's whole job is "pull back the spine
and align the head", and in Epic's arrangement that closes a loop — the camera
rides the head, so positioning the head positions the view and the arms are
framed correctly by construction. With the camera bolted to the capsule the loop
is cut, the rig aligns the head to something the camera knows nothing about, and
**no value of `Ctrl_Head` fixes it at every pitch angle**. That is the drift we
have been chasing.

The divergence was a deliberate recommendation (avoid animation head-bob in the
view), and it was wrong here: `CtrlRig_FPWarp` exists precisely to stabilise the
head, so the bob being avoided was already handled by the thing being avoided.

## What is already correct

Worth stating, because most of the camera system is not changing. Phase 2 of the
first person migration already moved it onto the engine's standard mechanisms,
and these match the template exactly:

| | Template | Ours |
| --- | --- | --- |
| Camera rotation | `bUsePawnControlRotation = true` | same |
| Pitch clamp | `APlayerCameraManager` subclass | same |
| Look input | `AddYawInput` / `AddPitchInput` | same |
| FP rendering | `FirstPersonPrimitiveType` + FOV/scale flags | same |
| `FirstPersonFieldOfView` | 70 | 70 |
| `FirstPersonScale` | 0.6 | 0.6 |
| Arms attachment | `FirstPersonMesh->SetupAttachment(GetMesh())` | same |
| Body | `SetOwnerNoSee`, `WorldSpaceRepresentation` | same |

`UpdateViewPitch`, `ACoopPlayerCameraManager`, the aim offset wiring and all the
replication work are untouched by this job.

## The change

### 1. Camera onto the head socket

From `ATP_FirstPersonCharacter`:

```cpp
FirstPersonCameraComponent->SetupAttachment(FirstPersonMesh, FName("head"));
FirstPersonCameraComponent->SetRelativeLocationAndRotation(
    FVector(-2.8f, 5.89f, 0.0f), FRotator(0.0f, 90.0f, -90.0f));
```

Taken verbatim. The rotation orients the component against the head bone's axes;
`bUsePawnControlRotation` overwrites the world rotation each frame regardless, so
what matters at runtime is the location.

`ArmsMesh` has to be constructed **before** the camera, since the camera now
attaches to it.

### 2. Re-attach in BeginPlay as well

`SetupAttachment` in a constructor only writes the C++ default.
`BP_FPPlayerCharacter` was saved with the camera on the capsule, and that
serialized parent wins on load — the same trap that put the arms' feet at eye
height when they moved onto the body. So the attach is repeated explicitly in
`BeginPlay`, next to the arms re-attach that is already there for this reason.

### 3. Epic's pitch clamp

`ACoopPlayerCameraManager` goes from `±89` to Epic's `-70` / `+80`. Theirs is
tighter because the warp rig cannot stretch further than that.

`AimOffsetAxisRange` on `UPlayerCharacterAnimInstance` follows it, from `89` to
`80` — the larger of the two limits, so nothing saturates before the clamp does.
The clamp is asymmetric and that property is a single number, so looking fully
down reaches about `-0.875` rather than `-1.0`. That is a feel knob; split it
into separate up and down ranges only if it reads wrong.

### 4. Deletions

Three things existed only to work around the divergence and become actively
harmful once it is gone:

- **`ArmsViewOffset` / `ArmsViewRotation`** on `APlayerCharacter`, and the Tick
  block that applies them. With the camera riding the arms, offsetting the arms
  drags the view with them — the knob moves the thing it is measured against.
- **The `WARP` line** in the ADS debug overlay. It printed the camera's position
  in mesh space on the premise that it was constant. Once the camera hangs off
  an animated bone it is not.

### 5. Validation

`ValidateFPRig` gains a check that the arms skeleton actually has the `head`
socket. This is a new failure mode: previously an unset or wrong arms mesh still
left a working camera on the capsule, and now it drops the view to the rig's
origin, down at its feet.

## Decided, so it is not relitigated

- **Trace origins stay on the camera.** `FireWeapon`, `PerformToolHit`,
  `TryInteract`, `FindInteractableInView` and `BuildingComponent` all keep
  tracing from `CameraComponent`. They now originate from an animated bone
  rather than a fixed capsule offset; aim *direction* is unaffected because
  rotation still comes from the control rotation. John's call, and it matches
  the template.
- **Head bone scaled to nothing** by the warp rig, with the camera parented to
  it. Scale does not move a bone, so the socket transform should stay valid —
  to be confirmed by eye rather than assumed.
- **Epic's clamp**, as above.

## Editor work this needs

C++ alone will not finish it:

1. **Clear the camera's relative location on `BP_FPPlayerCharacter`.** It
   currently holds an eye-height offset from the capsule. Left in, it stacks on
   top of the head socket and throws the view somewhere silly. The `BeginPlay`
   re-attach snaps and then applies Epic's offset, so the Blueprint value should
   be zero to avoid confusion in the viewport.
2. **Check `AimOffsetAxisRange`** if it was overridden on the Blueprint — the
   C++ default changes to 80 but a Blueprint override wins.
3. **Tune `CtrlRig_FPWarp`** — this is the point of the whole job. With the loop
   closed, `Ctrl_Head` should now do something coherent. Before spending time in
   it, move the control and re-run the Forwards Solve: if it snaps back, the
   graph computes it and it must be changed in the graph rather than authored.

## Verification — 2-client PIE listen server

- View sits at eye height and does not bob unpleasantly while walking or
  sprinting. Some settle is expected and is what the warp rig is tuned against.
- Look up and down: the arms track the view without drifting. This is the
  symptom the whole job exists to fix.
- Pitch clamps at the new limits and does not roll over.
- Weapon fire and the interaction trace still land on the crosshair.
- ADS in and out; `FOV` and `FPFOV` still move together.
- The other client's view of your pawn: the body still leans correctly with the
  aim offset, held item and montages unchanged.
- Death and respawn — the camera survives the pawn being moved.
- With the arms mesh deliberately unset, the log warns about the missing socket
  rather than silently dropping the view to the floor.

## Ground rules

- **Never use git worktrees.** Work in the main checkout.
- **Never commit.** Leave the tree dirty.
- **Comments describe the algorithm, never defend the change.**
- `/Docs/` and `/.claude/` are gitignored.
- Build: close the editor first, then
  `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" CoopSurvivalEditor Win64 Development -Project="C:\Users\John\source\repos\WinterCoopSurvival\CoopSurvival.uproject" -WaitMutex`
