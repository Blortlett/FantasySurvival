# Unarmed punch

2026-11-13

Replaces the gust strike in `UnarmedMagicPlan.md`. With nothing in hand, left
click throws a right jab. It harvests like a very bad tool and is the player's
way to get their first wood and stone. The hand flame half of that plan is
unchanged and comes next.

## Where things stand

Every swing needs an equipped `UToolItemData`. With empty hands,
`APlayerCharacter::UsePrimary` has no item to ask and does nothing.
`PerformToolHit`, `Server_ToolHit` and `Server_ToolHitFoliage` each read the
tool from the hotbar and return early when there isn't one.

`SwingTool` refuses a new swing while the tool's montage is still playing, so
the next swing can't put a second hit notify in front of the one still coming.

The animation is `jab_right` from the Motifect Combat Motion Pack
(`Content/Fab/Motifect_Combat_Motion_Pack`). It has its own skeleton (`Hips`,
`Spine1`, `RightArm`, no root) and has to be retargeted to `SKM_Manny_Simple`
before the character can play it. The clip ends in a held guard, which is the
look we want after a punch.

## Design

- **Unarmed means an empty hotbar slot.** `HotbarComponent->GetActiveItem()`
  is null. Holding food, a building plan or armour is not unarmed and doesn't
  punch.
- **Fists are a tool.** `APlayerCharacter::UnarmedTool` points at a
  `UToolItemData` asset, `DA_Fists`. `GetSwingTool()` returns the equipped tool,
  or `UnarmedTool` when the hands are empty. The client trace, both server hit
  RPCs and the gather math all go through it. Reach, damage, gather rates and
  sounds then come from data, and the raycast, the server's reach check and the
  harvest code are unchanged.
- **The server decides what the hands hold.** The server reads its own hotbar,
  as it already does for an axe. A client can't claim to be punching while
  holding something else, or the other way round.
- **Tuning (DA_Fists, starting values, tune in play):**
  - `Reach` 130. Close enough that it reads as a punch.
  - `Damage` 25 with `DefaultGatherRate` 0.1 and no `GatherRates` entries, so
    every material is slow.
  - `CombatDamage` 5. Technically lethal, mostly a joke.
  - `StructureDamage` 0. Fists don't hurt walls.
- **Animation.** `AM_Punch` is made from the retargeted jab. It plays in the
  upper-body slot, so the legs keep walking and the clip's hip motion doesn't
  move the body. `AnimNotify_ToolHit` sits on the frame the fist is fully out.
  The montage includes the guard at the end of the clip and blends back to
  locomotion when it finishes. The hands drop to the sides on their own.
- **Punching again during the guard.** `UToolItemData::RecoveryTime` is the
  number of seconds from the start of a swing until a new swing may restart
  the montage. Set it to the moment the jab has fully played out and only the
  guard is left. Before that, clicks are ignored as they are today. After it,
  a click restarts the montage from the top, and holding the button punches
  once every `RecoveryTime`. The previous punch's hit notify has already fired
  by then, so a restart can't cause a double hit. 0 keeps today's behaviour
  (wait for the whole montage) for the axe and pickaxe. The timer is the
  client's own clock: it is input pacing, not a security check.
- **Hit timing stays on the notify.** Moving the hit to a client timer
  wouldn't make it more secure, because a modified client can send
  `Server_ToolHit` whenever it likes either way. The real fix is a server-side
  rate check, which is the next piece of work (below).

## Build steps

1. **C++.** Add `RecoveryTime` to `UToolItemData`. Add `UnarmedTool` and
   `GetSwingTool()` to `APlayerCharacter`. Route `UsePrimary`, `HoldPrimary`,
   `PerformToolHit`, `Server_ToolHit` and `Server_ToolHitFoliage` through
   `GetSwingTool()`. In `SwingTool`, let a swing restart a playing montage once
   `RecoveryTime` has passed.
2. **Retarget (editor).** Right-click `jab_right_Anim` → Retarget Animations,
   source `jab_right`, target `SKM_Manny_Simple`, export to
   `Content/Player/Animations/Unarmed/A_Jab_Right`.
3. **Montage (editor).** `AM_Punch` from `A_Jab_Right`, in the upper-body
   slot the tool montages use, with `AnimNotify_ToolHit` at full extension.
3a. **Upper-body layer with no hold pose (found in testing).** In
   `ABP_PlayerBody` the `UpperBody` slot's source was the hold-pose Sequence
   Evaluator, and the whole layer was weighted by `HasHoldPose`. The unarmed
   stance has no hold pose, so a punch in that slot was weighted to zero.
   - C++: `UPlayerCharacterAnimInstance::UpperBodyLayerAlpha` is 1 while the
     stance has a hold pose or a montage with an `UpperBody` track is active.
   - Graph: a Blend Poses by bool (`HasHoldPose`) in front of the slot's
     source. True is the hold-pose evaluator, false is the cached
     `Locomotionpose`. The layered blend's weight comes from
     `UpperBodyLayerAlpha` instead of `HasHoldPose`. With no hold pose the slot
     then blends in from and out to the walk, so there's no pop.
4. **Data (editor).** `DA_Fists` (`UToolItemData`) with the values above,
   `ActionMontage` = `AM_Punch`, `RecoveryTime` = the end of the jab, and the
   punch sounds. Set `UnarmedTool` = `DA_Fists` on `BP_FPPlayerCharacter`.
5. **Test.** Two PIE clients, then a listen server. Punch a tree and a rock
   from empty hands. Check the first-person view (fist in frame, not through
   the camera), the guard tail, re-punching during the guard, that holding
   food doesn't punch, and that a second client sees the punch.

## Next

- **Server-side swing rate.** The server doesn't limit how often
  `Server_ToolHit` is accepted, for any tool. Add a per-player minimum interval
  on the server, taken from the tool data, so a modified client can't hit
  faster than the animation allows.
- **Hand flame** from `UnarmedMagicPlan.md`.
