# First Person Pawn Migration Plan

> **Superseded for day-to-day work — see `FirstPersonRigCompletion.md`.**
>
> Phases 0 to 3 are done and committed. Phases 4 and 5 are done in C++ and
> waiting on editor work. This document is still the reference for *why* the
> migration is shaped the way it is, and the "Not doing" and "Testing protocol"
> sections still hold. Treat its phase list as history rather than a plan.

Goal: one player pawn class, one game mode, and the five things the UE 5.8 first
person template does better than what we have — without rewriting the survival
gameplay.

Written 2026-09-13. Start date: 2026-09-14.

---

## What is actually in the repo

Worth reading before touching anything, because the setup is not what it looks
like from the Content Browser.

**The Blueprints are near-empty.** `BP_PlayerCharacter` and
`BP_FPPlayerCharacter` are both data-only — they hold default values and have no
graph logic. All the behaviour is C++.

**They are siblings, not parent and child.**

```
ACharacter
  |-- APlayerCharacter      (1055 lines)  <- BP_PlayerCharacter    <- BP_SurvivalGameMode
        |-- AFPPlayerCharacter (522 lines) <- BP_FPPlayerCharacter <- BP_FPSurvival
```

**There is no player controller hierarchy.** One class,
`APlayerCharacterController : APlayerController`, one
`BP_PlayerCharacterController`, and both game modes already point at it.
`AAnimalAIController : AAIController` is the NPC path and shares nothing with
it. Nothing to untangle here.

**The subclass carries almost nothing:**

| Class | References outside its own files |
| --- | --- |
| `APlayerCharacter` | 97, across 26 files |
| `AFPPlayerCharacter` | 1 (`FPArmsAnimInstance`) — every other hit is a comment |

The `virtual`/`override` pairs in the base — `StartAiming`, `StopAiming`,
`GetIsAiming`, `GetAimAlpha`, `GetLocalActionAnimInstance`,
`GetLocalActionMontage` — exist only so the base can defer to a child that is
always present. That is the indirection Phase 1 removes.

**The two game modes differ only in `DefaultPawnClass`.** Both are parented to
`ASurvivalGameMode`, which sets no class defaults in C++.

---

## Live bug to fix on the way through

`GlobalDefaultGameMode` in `DefaultEngine.ini` is `BP_SurvivalGameMode` — the
**old third person pawn**.

Levels overriding to `BP_FPSurvival`: `L_MainLevel`, `L_TestLevel`,
`L_BartLevel`, `L_BartLevel2`.

Levels **not** overriding, and therefore spawning the legacy pawn:
`L_AllansLevel`, `L_CallanLevel`, `L_OliversLevel`.

Allan, Callan and Oliver have been testing against the wrong pawn. Phase 1 fixes
this by construction — there stops being a wrong pawn to spawn. Tell them when
it lands.

---

## Why we are not reparenting onto the template

`ATP_FirstPersonCharacter` in UE 5.8 is about 100 lines: a camera, an arms mesh,
and four input bindings. It has no inventory, hotbar, equipment, building,
vitals, proximity voice, footsteps, tree chopping, corpse harvesting, respawn or
replication. It is also single player throughout — nothing in it replicates.

Our `APlayerCharacter` has all of that and it works. Reparenting onto the
template means re-homing roughly 1500 lines of working co-op gameplay onto a
base that provides strictly less, to gain five rig-level features.

So we go the other way: keep our class as the parent and port the five features
into it.

---

## What we take from the template

| Template does | We currently do |
| --- | --- |
| Camera on head socket, `bUsePawnControlRotation = true` | Camera on capsule; pitch hand-written into the camera's *relative* rotation, then mirrored back into control rotation |
| `APlayerCameraManager` subclass clamps pitch | `MinPitch`/`MaxPitch` clamped by hand inside `Look()` |
| `FirstPersonPrimitiveType::FirstPerson`, `FirstPersonFieldOfView`, `FirstPersonScale` | Nothing. Arms clip into geometry; ADS lerps the whole world FOV |
| Arms attached to the body mesh, `ABP_FP_Copy` copies the body pose, `CtrlRig_FPWarp` warps the framing | Separate arms rig on the camera, separate `UFPArmsAnimInstance`, FP/TP stance pairs per item |
| — | `ArmsHiddenBones` hiding `thigh_l` / `thigh_r` / `head` by hand |

Useful detail: the template's first person mesh is **`SKM_Manny_Simple`** — the
same mesh as the body, which we already have in
`Content/Characters/Mannequins/Meshes/`. First Person Rendering does the visual
separation that our hidden-bones hack is currently faking.

---

## Phase 0 — setup (~30 min)

- Branch off `main`. (`origin/fps-arms` is fully merged, 0 commits ahead —
  nothing to salvage there.)
- Commit or stash the working change to `L_BartLevel2.umap` first so the
  migration diff is clean.
- Generate a throwaway 5.8 **First Person (C++)** project and migrate exactly
  three assets into ours: `ABP_FP_Copy`, `CtrlRig_FPWarp`, `IA_MouseLook`.
- Add `"ControlRig"` to `PublicDependencyModuleNames` in `CoopSurvival.Build.cs`
  (needed from Phase 4 on; adding it now avoids a rebuild mid-phase).
- Record baseline behaviour in a **2-client PIE listen-server** session. Over
  half of this touches replicated view state, and single player testing will lie
  to you.

## Phase 1 — flatten to one pawn, one game mode

Mostly deletion. Do this first: every later phase then edits exactly one class
instead of making you decide which of two it belongs in.

1. Merge `AFPPlayerCharacter`'s members and implementations down into
   `APlayerCharacter`, deleting the virtual indirection as you go.
2. Delete `FPPlayerCharacter.h` and `FPPlayerCharacter.cpp`.
3. **Keep the surviving class named `APlayerCharacter`** — all 97 call sites stay
   untouched.
4. Add to `DefaultEngine.ini`:

   ```ini
   [CoreRedirects]
   +ClassRedirects=(OldName="/Script/CoopSurvival.FPPlayerCharacter",NewName="/Script/CoopSurvival.PlayerCharacter")
   ```

   This makes `BP_FPPlayerCharacter` resolve its new parent on load. Do **not**
   reparent it by hand in the editor — that can silently drop default values, and
   this BP holds the arms mesh, sounds, Niagara systems, foliage type and
   `TestItemGrants`.
5. Open the editor, confirm `BP_FPPlayerCharacter` loads with its defaults intact,
   and play it. **Stop and verify here before renaming anything.**
6. Only then: delete `BP_PlayerCharacter` and `BP_SurvivalGameMode`, rename
   `BP_FPPlayerCharacter` to `BP_PlayerCharacter` and `BP_FPSurvival` to
   `BP_SurvivalGameMode`, and fix up redirectors.
7. Point `GlobalDefaultGameMode` at the survivor and clear the now-redundant
   per-level game mode overrides on all four levels.

Leave `UFPArmsAnimInstance` / `UPlayerCharacterAnimInstance` alone — that pair is
entangled with the rig collapse and dies naturally in Phase 4.

## Phase 2 — camera onto control rotation

The root wart. Everything after this depends on it.

- Camera gets `bUsePawnControlRotation = true`.
- `Look()` becomes plain `AddYawInput` / `AddPitchInput`. Delete the
  camera-relative pitch write and the control-rotation mirror.
- Add `ACoopPlayerCameraManager : APlayerCameraManager` with the existing
  `MinPitch` / `MaxPitch` as `ViewPitchMin` / `ViewPitchMax`; set
  `PlayerCameraManagerClass` in the controller's constructor.
- **Deletes** the proxy camera-mirroring block and the camera round-trip in
  `Look()`.

**Correction to the original plan:** `UpdateViewPitch()`, `ViewPitch` and
`ViewPitchInterpSpeed` survive, slimmed. `bUsePawnControlRotation` resolves the
view for any machine that has a controller, but a simulated proxy has none —
`APawn::GetViewRotation()` falls back to the actor rotation there, which carries
no pitch. The body's aim offset still needs a correct pitch on every machine, so
the `RemoteViewPitch` branch stays, and so does the interpolation: that value
arrives at the net update rate, and without easing the remote player's aim steps
once per update instead of gliding.

Also worth knowing: UE 5.8 defaults `InputYawScale` / `InputPitchScale` to `1.0`
(not the old `2.5` / `-2.5`) and this project doesn't override them, so moving
pitch onto `AddPitchInput` is a 1:1 swap — same direction, same speed.

Only three things outside the pawn read the camera, so the blast radius is small:
`BuildingComponent.cpp:45`, `PlayerCharacterAnimInstance.cpp:52`,
`PlayerCharacterController.cpp:273`.

**Verify:** pitch clamps at the same angles; weapon and interaction traces still
land where the crosshair points; a remote player's aim tracks correctly on the
other client.

## Phase 3 — First Person Rendering

Nearly free once Phase 2 lands, and the biggest visual win.

- `FirstPersonPrimitiveType = FirstPerson` on the arms, FP weapon and FP tool
  meshes.
- `FirstPersonPrimitiveType = WorldSpaceRepresentation` on the body mesh.
- On the camera: `bEnableFirstPersonFieldOfView = true` and
  `FirstPersonFieldOfView = 70`.
- Add `HipFirstPersonFOV` / `AimFirstPersonFOV` and lerp them in `UpdateAim`
  alongside the world FOV.

**Two corrections to the original plan:**

`ArmsHiddenBones`, `ApplyArmsHiddenBones()` and `AppliedHiddenBones` do **not**
die here — they move to Phase 4. First Person Rendering changes how the arms are
depth-tested; it does nothing about the fact that the rig is a whole body with a
head where the camera is. The template suppresses the head and legs inside
`CtrlRig_FPWarp`, which scales `head`, `neck_01/02`, `thigh_l/r` and
`spine_01`–`05` to nothing. So the bone hiding is superseded by the warp rig in
Phase 4, not by the render path here.

`bEnableFirstPersonScale` is **required**, not optional. `FirstPersonScale` is
the anti-clipping mechanism — the engine documents it as scaling primitives
"towards the camera such that they are small enough not to intersect with the
scene", and `CameraComponent.cpp:476` forces the scale to `1.0` when the flag is
off, so the arms keep occupying the room and keep poking through walls. It is a
different job from `ArmsRestLocation`, which positions the rig rather than
shrinking it.

The two camera properties only work as a pair: a scaled rig at the world field
of view reads as doll's hands, and an unscaled rig at any field of view still
intersects the scene. Both are `EditAnywhere` on `UCameraComponent`, so
`FirstPersonScale` can be tuned live on the Blueprint's camera component rather
than by recompiling.

Expect to nudge `ArmsRestLocation` after turning scale on, since the rendered
position of the rig moves.

The FP FOV pair is a down payment on Phase 5: once the world-FOV lerp goes away,
this is the whole of the ADS zoom. Without it, `bEnableFirstPersonFieldOfView`
would leave the gun sitting wide while the world narrows around it.

**Gotcha for later:** first person geometry is morphed on the GPU, so its
on-screen position no longer matches its world transform. Anything spawned in
world space to line up with the first person weapon — a muzzle flash, a tracer,
ejected casings — has to go through
`FMinimalViewInfo::TransformWorldToFirstPerson()` or it will appear offset from
the gun the player can see. Not a problem today: `MuzzleFlash` hangs off
`WeaponStaticMeshComponent`, the third person weapon, which is world space. It
becomes one the moment anything attaches to `FPWeaponMesh` and spawns from it.

**Verify:** arms no longer clip through walls; no shadow artefacts; the body is
still visible to other players; ADS narrows the gun and the world together (the
`FOV` and `FPFOV` debug lines should move in step).

## Phase 4 — collapse the two rigs (the "IK and stuff")

Highest risk, highest payoff, and the one phase that is genuinely deferrable.

- Attach the arms to `GetMesh()` instead of the camera.
- Drive them with a copy-pose graph (the `ABP_FP_Copy` pattern) plus
  `CtrlRig_FPWarp`.
- One skeleton, one animation set, one stance per item.
- **Collapses** `UFPArmsAnimInstance`, the first person half of all three
  `DA_Stance_*` assets, and both `GetLocalAction*` overrides.
- **Deletes** `ArmsHiddenBones`, `ApplyArmsHiddenBones()` and
  `AppliedHiddenBones`, once `CtrlRig_FPWarp` is doing the head and leg
  suppression by scaling those bones instead.

## Phase 5 — ADS rebuild

- **Deletes** `ArmsRestLocation`, `ArmsRestRotation`, `SolveADSAlignment()`,
  `UseAnimationDrivenADS`, and the transform lerp inside `UpdateAim()`.
- ADS becomes an authored pose plus a `FirstPersonFieldOfView` lerp, instead of
  lerping the whole world camera FOV.
- **Keep** `IsAiming`, `AimAlpha`, `ServerSetAiming`, `OnRep_IsAiming` exactly as
  they are. That replication is correct and the template has no equivalent.

Budget a full session for feel. This undoes commit `0e24b59 fixed the ADS :)`, so
expect to re-tune rather than to land it first try.

---

## Not doing

- **Rebuilding the player controller.** It is already a single flat class. Phase 2
  touches `Look()` and nothing else. Rewriting it would be the most expensive and
  riskiest item available and would buy nothing — it owns all input plus
  inventory, container and pause menu state.
- **Moving input onto the pawn** (the template's `SetupPlayerInputComponent`
  approach). Our controller owns menu state; moving input to the pawn is pure
  churn.
- **The template's GameMode, PlayerController, or any Variant folder** (Horror,
  Shooter).
- **The `DoMove` / `DoAim` indirection.** That exists for touch UI we do not ship.
- **Keeping a base pawn class "for NPCs."** NPCs go through `AAnimalAIController`
  on a different engine branch. A shared base would have zero second user.

---

## Testing protocol

Every phase ends with a **2-client PIE listen-server** run, not single player.
Check each time:

- Movement, look, pitch clamp
- Weapon fire and the interaction trace landing on the crosshair
- ADS in and out
- Hotbar slots 1-6, equip and unequip
- Build mode place and rotate
- Tree chop and corpse harvest
- The *other* client's view of your pawn: held item, aim direction, montages
- Death and respawn

---

## Order and fallback

Each phase leaves the game playable and is independently revertible.

If the deadline bites, **stopping after Phase 3 is a clean stopping point** — one
pawn class, one game mode, a correct camera and proper first person rendering,
with no half-finished rig. Phases 4 and 5 are the ones to drop.
