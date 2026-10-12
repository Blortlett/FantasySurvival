# First Person Rig — completing Phases 4 and 5

Written 2026-09-14. This is the current, accurate handover. It supersedes the
phase list in `FirstPersonMigrationPlan.md`, which is still worth reading for
*why* the migration is shaped this way but describes the project as it was
before any of it landed.

**All the remaining work is in the Unreal editor.** The C++ is finished.

---

## Ground rules for whoever picks this up

- **Never use git worktrees.** Work directly in the main checkout at
  `C:\Users\John\source\repos\WinterCoopSurvival`. A worktree gets its own copy
  of `Content/`, which splits source changes and asset changes across two trees
  that never see each other. This already cost a session's work.
  `.claude/settings.json` sets `worktree.bgIsolation: none` so the harness stops
  asking; leave it there.
- **Never commit.** Leave the tree dirty. John commits his own work.
- **Comments describe the algorithm, never defend the change.** No "changed
  this because…" — write what the code does and why it has to be that way.
- `/Docs/` and `/.claude/` are gitignored on purpose. Nothing Claude-related
  gets pushed.

---

## Where the project actually is

**Committed and working** (HEAD is `5b9fdf6 swap to first person render space`):

- Phase 1 — one pawn, one game mode. `AFPPlayerCharacter` is gone, merged into
  `APlayerCharacter`. `GlobalDefaultGameMode` is `BP_FPSurvival`, so the wrong
  pawn can no longer spawn.
- Phase 2 — camera on control rotation. `bUsePawnControlRotation = true`,
  `ACoopPlayerCameraManager` clamps pitch.
- Phase 3 — first person rendering. `FirstPersonPrimitiveType`,
  `bEnableFirstPersonFieldOfView`, `bEnableFirstPersonScale` (0.6), and the
  `HipFirstPersonFOV` / `AimFirstPersonFOV` pair.

**Uncommitted in the working tree** — Phases 4 and 5, C++ only. Ten files,
roughly 185 lines added and 420 removed. Compiles clean against UE 5.8.

**Not started** — every editor-side step below.

Two Phase 1 tidy-ups were never finished and are still outstanding, though
neither blocks anything: `BP_FPPlayerCharacter` and `BP_FPSurvival` still carry
the `FP` names, and `L_MainLevel`, `L_TestLevel`, `L_BartLevel` and
`L_BartLevel2` still carry per-level game mode overrides that now just point at
the global default.

---

## What the C++ now does

Worth reading before touching the editor, because several of the steps below
only make sense against it.

**One rig animates.** `GetMesh()` — the body — is the only mesh with an anim
instance. `ArmsMesh` is attached to it, copies its pose, and warps that copy for
first person framing. The two stay separate components because they are
*rendered* differently, not animated differently: the arms are scaled toward the
camera and depth-tested on their own range, the body stays in world space.

**Three things in the pawn make that work,** all easy to break by accident:

1. `ArmsMesh->SetupAttachment(GetMesh())` in the constructor, and then an
   explicit `AttachToComponent(GetMesh(), SnapToTargetIncludingScale)` in
   `BeginPlay`. The second one is not redundant — `SetupAttachment` only writes
   the C++ default, and `BP_FPPlayerCharacter` was saved while the arms hung off
   the camera. That serialized parent wins on load. The snap also forces the
   relative transform to identity, which it must be.
2. `BodyMesh->VisibilityBasedAnimTickOption = AlwaysTickPoseAndRefreshBones`.
   The owner never renders the body, and the owner is the one machine whose arms
   copy from it. Without this the first person rig freezes for the local player
   only, while every other machine sees the body animate normally.
3. `ArmsMesh->AddTickPrerequisiteComponent(GetMesh())`, so the copy reads this
   frame's pose rather than last frame's.

**One montage, one stance per item.** `UEquippableItemData` now has a single
`ActionMontage` and `Stance` where it had FP/TP pairs. `PostLoad` migrates old
assets, keeping the third person half and logging what it dropped.
`UFPArmsAnimInstance` is deleted; `ResolveStance` is no longer virtual.

**ADS is a pose plus a field of view lerp.** `ArmsRestLocation`,
`ArmsRestRotation`, `SolveADSAlignment()`, `UseAnimationDrivenADS` and the
transform lerp in `UpdateAim` are all gone, along with the arm-offset fields on
`UWeaponTypeData`. `IsAiming`, `AimAlpha`, `ServerSetAiming` and `OnRep_IsAiming`
are untouched — that replication was already correct.

`ArmsHiddenBones` and `ApplyArmsHiddenBones()` are gone too. `CtrlRig_FPWarp`
does that job now by scaling the bones to nothing.

---

## Step 1 — build and confirm the baseline

Close the editor first if it is open; Live Coding holds the module lock and the
build will refuse.

    "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" CoopSurvivalEditor Win64 Development -Project="C:\Users\John\source\repos\WinterCoopSurvival\CoopSurvival.uproject" -WaitMutex

This has already been run and succeeded. If it fails, something has changed
since — fix that before going near the editor.

Open the project. Expect the arms to look wrong at this point: they are still
driven by `ABP_PlayerArms` and still carry the old camera-relative transform in
the Blueprint. That is what the next two steps fix.

## Step 2 — build the arms anim Blueprint

`Content/FirstPerson/Anims/ABP_FP_Copy` was migrated from the 5.8 template in
Phase 0 and is already in the project. It is a two-node graph:
`CopyPoseFromMesh` → `ControlRig (CtrlRig_FPWarp)` → output.

- Duplicate it into `Content/Player/` as `ABP_PlayerArmsCopy`.
- Set the **Copy Pose From Mesh** source. Try ticking **Use Attached Parent**
  first — `ArmsMesh` is a child of the body now, so it should resolve by itself.
  If that pin isn't available, add a `USkeletalMeshComponent` variable, set it
  from `TryGetPawnOwner` → `GetMesh`, and wire it to the Source Mesh pin.
- Leave the Control Rig node pointing at `CtrlRig_FPWarp`.

Don't delete `ABP_PlayerArms` until step 6 has been through a playtest.

Both anim Blueprints and `ABP_FP_Copy` are all on the `SK_Mannequin` skeleton,
and `CtrlRig_FPWarp` is authored against `SKM_Manny_Simple` — which is the mesh
both `ArmsMesh` and the body already use. No retargeting is needed anywhere.

## Step 3 — point the pawn at it

In `BP_FPPlayerCharacter`:

- `ArmsMesh` → Anim Class = `ABP_PlayerArmsCopy`.
- `ArmsMesh` → Skeletal Mesh stays `SKM_Manny_Simple`.
- `ArmsMesh` → zero the relative location and rotation.

**A note on that last one, because it has already caused confusion.** Zeroing it
under the *old* code put the rig's feet at eye height and turned it ninety
degrees off, which looks exactly like a bug. It wasn't: the camera carries none
of the body mesh's -88 Z drop and none of its -90 yaw, so a rig parented to the
camera at identity lands exactly there. Under the new code the arms parent to
the body, and identity is correct — they should sit precisely on top of it.

The Blueprint viewport may still draw the arms on the camera even after this,
because the native parent is baked into what the Blueprint saved. That is
cosmetic. The `BeginPlay` re-attach is authoritative at runtime.

## Step 4 — tune CtrlRig_FPWarp

This is the step with the most judgement in it and no way to shortcut it.

The rig's own internal comment reads *"Pull back the spine and align the head.
Avoids clipping through the…"*. It touches `head`, `neck_01/02`, `spine_01`–`05`,
`thigh_l/r`, `calf_l/r`, `foot_l/r`, `ball_l/r`, `pelvis`, `clavicle_l/r` and
`upperarm_l/r`, and has a control named `Ctrl_Head`, a `ScaleDownWeaponR`, and
FABRIK nodes.

Four things to look at:

1. **The bone scale-downs** on head, neck, thighs and spine. This is what
   replaces `ArmsHiddenBones`. Confirm they reach ~0; you probably won't need to
   change them.
2. **`Ctrl_Head` / the head alignment.** The one that matters here. It places
   the rig so its head lands where the camera is. The template assumes a camera
   on the head socket; ours is on the capsule at a fixed eye height — a
   deliberate choice, since a head-socket camera imports animation head-bob into
   the view and shifts every interaction and weapon trace. So read the camera's
   relative Z off `BP_FPPlayerCharacter` first; that is the number the rig has to
   agree with.
3. **The spine pull-back distance**, which sets how far the hands read from the
   eye.
4. **`ScaleDownWeaponR`** — keep it consistent with the camera's
   `FirstPersonScale`, currently 0.6.

Don't tune this blind in the rig editor. Turn on `ShowADSDebug` on the pawn, get
into PIE, and work off the `ARMS hand … from camera` line — that is the actual
number you are trying to move.

## Step 5 — migrate the item assets

`UEquippableItemData` now has one `ActionMontage` and one `Stance`. Existing
assets migrate on load, keeping the third person half.

- Open each equippable item asset once so `PostLoad` runs.
- Check the Output Log — it names every asset it migrated and what it dropped.
- **Re-save each one**, or the migration is lost when the editor closes.

**These resaves have not happened yet.** They were attempted last session, but
against a build that still had the old FP/TP fields, so nothing migrated. Verify
rather than assume: after reopening an asset you should see single `Action
Montage` and `Stance` fields, populated. An empty one means the old TP half was
empty too.

The three `DA_Stance_*` assets need no structural change — the pairing was on
the item, not the stance.

## Step 6 — author the ADS pose

ADS is now the stance's aim pose, blended on `AimAlpha` in the anim graph, plus
the `FirstPersonFieldOfView` lerp that already works. There is no transform lerp
and no solver; where the gun ends up is authored in the animation.

With `ShowADSDebug` on, the overlay gives you:

- `SIGHT off-axis right/up` — scrub the aim pose until both read ~0, green means
  on the crosshair. This is what replaces `SolveADSAlignment`.
- `ARMS hand … from camera` — moves when the aim pose moves. Holding still
  through an aim means the stance has no aim pose authored, which on screen is
  indistinguishable from ADS being broken.
- `FOV` and `FPFOV` — should move in step.

`SightSocketName` on the weapon asset still drives the SIGHT readout, so leave
it set.

Budget a full session for feel. This undoes `0e24b59 fixed the ADS :)`, so
expect to re-tune rather than land it first try.

---

## Verify — 2-client PIE listen-server

Single player testing will lie to you; most of this touches replicated view
state. Run the standard protocol — movement, look, pitch clamp, weapon fire,
interaction trace on the crosshair, ADS in and out, hotbar 1–6, build mode place
and rotate, tree chop, corpse harvest, the other client's view of your pawn,
death and respawn — plus these four, which are specific to the rig collapse and
fail quietly:

- **Arms track view pitch.** The pose copy should bring the body's aim offset
  across for free. Most likely thing to be doubled or missing.
- **Head and legs suppressed** with no bone hiding applied anywhere.
- **Tree chop damage still lands.** `PerformToolHit` fires from an
  `AnimNotify_ToolHit` on the montage, and the montage is now the body's — the
  notify has to survive the collapse.
- **The other client sees the body animate on a swing,** now that the owner's
  montage plays on the body rather than the arms.

---

## If something looks wrong

Check these before going deeper — both have bitten already:

- **Are you running the code you think you are?** Confirm
  `Source/CoopSurvival/PlayerCharacter.cpp` contains
  `ArmsMesh->SetupAttachment(GetMesh())` and that `FPArmsAnimInstance.h` does
  not exist. Then confirm `Binaries/Win64/UnrealEditor-CoopSurvival.dll` is
  newer than your last source edit.
- **Arms at eye height, facing ninety degrees off** means `ArmsMesh` is parented
  to the camera rather than the body — either stale code, or the `BeginPlay`
  re-attach isn't running.
