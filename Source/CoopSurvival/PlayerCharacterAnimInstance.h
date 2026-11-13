// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "PlayerCharacterAnimInstance.generated.h"

class APlayerCharacter;
class UAimOffsetBlendSpace;
class UAnimMontage;
class UAnimSequenceBase;
class UAnimStanceData;
class UBlendSpace;
class UEquippableItemData;

/**
 * What the player is holding, as far as the pose is concerned. The rig only
 * needs to know which grip to use, so every tool collapses to Tool and every
 * gun to Weapon.
 */
UENUM(BlueprintType)
enum class EEquippedCategory : uint8
{
	None,
	Tool,
	Weapon,
	Wand
};

/**
 * Which part of a jump the rig is in. Grounded is the locomotion blend spaces;
 * the other three each play one clip from the start as they're entered.
 */
UENUM(BlueprintType)
enum class EAirPhase : uint8
{
	Grounded,
	Jump,
	Fall,
	Land
};

/**
 * Anim data for the character's body, which is the only rig that animates.
 *
 * Everything here is computed natively and read as a variable in the AnimBP —
 * none of it is written from the graph. The first person arms have no instance
 * of their own: they copy this rig's pose and warp it for first person framing,
 * so every value here reaches both perspectives by being applied once.
 */
UCLASS()
class COOPSURVIVAL_API UPlayerCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

	// Must be public
public:
	void PlayMontage(UAnimMontage* _Montage, float _PlayRate = 1.0f, float _StartTime = 0.0f);

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float _DeltaSeconds) override;

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Owner")
	TObjectPtr<APlayerCharacter> OwningCharacter;

	//
	// Locomotion
	//

	// Horizontal speed only. Falling shouldn't read as running.
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float GroundSpeed = 0.0f;

	// The same velocity in the pawn's own frame, cm/s and signed. Unrotating by
	// the actor is what makes a straight run sample the same point at every
	// facing — world velocity points somewhere different for each one.
	//
	// These are BS_Player's two axes: ForwardSpeed goes to the Blend Space
	// Player's Y pin, RightSpeed to its X pin. Note the asset labels X "VSpeed"
	// and Y "HSpeed", which reads backwards — the samples are what settle it,
	// with Fwd at (0, +400) and Right at (+400, 0).
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float ForwardSpeed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float RightSpeed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool IsMoving = false;

	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool IsFalling = false;

	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool IsSprinting = false;

	// Drives a Blend Poses by bool between the standing and crouched Blend Space
	// Players, upstream of the cached locomotion pose so the arm masks pick it up
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool IsCrouching = false;

	// Below this the rig plays idle. Guards against the character controller's
	// residual velocity keeping a walk cycle alive after the key is released.
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion")
	float MovingSpeedThreshold = 10.0f;

	//
	// Air
	//

	// Drives a Blend Poses by int, through To Integer, between the crouch/stand
	// blend and the jump, fall and land Sequence Players. The pose pins follow
	// the enum's order. It sits upstream of the cached locomotion pose so the
	// arm masks and hold pose layer over it like any other stride, and its
	// Child Update Mode is Reset Child On Activate so each clip starts from its
	// first frame every time its phase is entered.
	UPROPERTY(BlueprintReadOnly, Category = "Air")
	EAirPhase AirPhase = EAirPhase::Grounded;

	// Bind the three Sequence Players' Sequence pins to these. Jump and Land
	// also set how long those phases last, so the clip and its timing can't
	// drift apart.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Air")
	TObjectPtr<UAnimSequenceBase> JumpAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Air")
	TObjectPtr<UAnimSequenceBase> FallAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Air")
	TObjectPtr<UAnimSequenceBase> LandAnim;

	// Time off the ground below which touching down goes straight back to
	// locomotion. Stepping off a kerb shouldn't buckle the knees.
	UPROPERTY(EditDefaultsOnly, Category = "Air")
	float MinAirTimeForLand = 0.3f;

	//
	// Aim
	//

	// The input state — snaps the moment the button goes down
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	bool IsAiming = false;

	// The smoothed version, 0 hip to 1 ADS. Use this one to drive blends so the
	// pose transition matches the camera and arm movement instead of popping.
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float AimAlpha = 0.0f;

	// Look direction relative to the pawn, degrees. Feeds the body's aim offset,
	// and reaches the arms through the pose copy — so the rig is pitched once
	// here rather than a second time on the arms.
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float AimPitch = 0.0f;

	// Near zero while the capsule yaws with the view, which it does today.
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float AimYaw = 0.0f;

	// The look angle that reaches the end of the aim offset's axis, in degrees.
	// AO_Rifle and AO_Pistol are authored over -1 to 1 rather than in degrees,
	// so the look angles are divided by this to land on that range.
	//
	// The default is the wider half of ACoopPlayerCameraManager's pitch clamp,
	// which is asymmetric — so looking fully up reaches the offset's last pose
	// and looking fully down stops a little short of it. Split this into a pair
	// if that reads wrong.
	UPROPERTY(EditDefaultsOnly, Category = "Aim")
	float AimOffsetAxisRange = 80.0f;

	// AimPitch and AimYaw mapped onto -1 to 1 by AimOffsetAxisRange, and clamped
	// there. Wire the aim offset's pitch and yaw pins to these rather than to
	// the raw degrees, which saturate a normalised axis within a degree of
	// centre and pin the rig at full deflection.
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float AimPitchNormalised = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float AimYawNormalised = 0.0f;

	// The aim offset the current stance leans through, from UAnimStanceData.
	// Bind the Aim Offset node's exposed Blend Space pin to this — the yaw and
	// pitch pins stay wired to AimYawNormalised and AimPitchNormalised, which is
	// why every stance's aim offset has to share one pair of axes.
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	TObjectPtr<UAimOffsetBlendSpace> AimOffsetSpace;

	// Blend weight for that offset. A stance naming none leaves this false and
	// the rig holds whatever pose locomotion and the hold pose produced.
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	bool HasAimOffset = false;

	//
	// Equipment
	//

	// Which grip the rig should be holding. Gameplay-level only now that the
	// stance decides the pose — kept for graphs and code that want to ask what
	// kind of thing is in the player's hands.
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	EEquippedCategory EquippedCategory = EEquippedCategory::None;

	// Idle, walk and run for the whole body, from the current stance. Bind the
	// Blend Space Player's exposed Blend Space pin to this — the X and Y pins
	// stay wired to the same values, which is why every stance's blend space
	// has to share BS_Player's axes.
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UBlendSpace> LocomotionSpace;

	// The stance's crouched blend space, or DefaultStance's when it names none.
	// Bound to the second Blend Space Player the same way LocomotionSpace is.
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UBlendSpace> CrouchLocomotionSpace;

	// The current stance's resting pose, for a sequence evaluator held at time
	// zero. Feed it into the upper body slot's source pin: the slot passes its
	// source through whenever no montage is playing, so this is what the rig
	// falls back to as an action montage blends out.
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UAnimSequenceBase> HoldPose;

	// Blend weight for the upper body layer, rooted at spine_01 so the torso
	// and both arms take the hold pose while the legs stay on locomotion. A
	// stance with no pose authored — the rifle, whose base is already posed
	// around the weapon — leaves locomotion to carry the arms on its own.
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	bool HasHoldPose = false;

	// Weight for the upper body layer: 1 while the stance has a hold pose or a
	// montage is playing in UpperBodySlotName, 0 otherwise. The second case is
	// empty hands punching: there is no hold pose, but the montage still has to
	// reach the arms. For that to blend in and out cleanly, the slot's source
	// must fall back to the locomotion pose when HasHoldPose is false (a Blend
	// Poses by bool in front of the slot). Otherwise the slot blends from an
	// empty evaluator, which is the reference pose.
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	float UpperBodyLayerAlpha = 0.0f;

	// The montage slot on the upper body layer
	UPROPERTY(EditDefaultsOnly, Category = "Equipment")
	FName UpperBodySlotName = TEXT("UpperBody");

	// Whether any active montage has a track in UpperBodySlotName. Read from the
	// montage instances rather than the slot's weight tracker, so it is already
	// true on the frame the montage starts.
	bool IsUpperBodyMontageActive() const;

	// Weights for the pair of layered blends that sit above the upper body one
	// and put an arm back where it started: 1 is the arm on locomotion, 0 is the
	// arm on the hold pose. Wire each to a Layered blend per bone whose base is
	// the pose so far, whose blend pose is the cached locomotion output, and
	// whose branch filter is that side's clavicle.
	//
	// Rooting them at the clavicle and running them after the montage slot is
	// what makes an arm ignore the swing as well as the carry pose — there is
	// one mask, not one per state, so nothing has to be tracked as a montage
	// starts and stops.
	//
	// Floats rather than the stance's enum so a swap between two items that
	// disagree about an arm settles over a few frames instead of snapping.
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	float LeftArmLocomotionAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	float RightArmLocomotionAlpha = 0.0f;

	// Matches WeaponIKInterpSpeed, so every part of an equip swap lands over the
	// same handful of frames rather than the arms arriving after the hands
	UPROPERTY(EditDefaultsOnly, Category = "Equipment")
	float ArmLayerInterpSpeed = 12.0f;

	// Alpha for the two bone IK that pulls the hands onto the rifle's grips.
	// Those solvers aim at a weapon that isn't in the hands once anything else
	// is equipped, so they fade out with it rather than fighting the hold pose.
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	float WeaponIKAlpha = 0.0f;

	// Matches the ADS blend's feel, so swapping between a rifle and an axe
	// settles over the same handful of frames the aim transition takes.
	UPROPERTY(EditDefaultsOnly, Category = "Equipment")
	float WeaponIKInterpSpeed = 12.0f;

	// How the rig stands with nothing in its hands. Empty hands mean there is
	// no item to read a stance from, so this is the pose the body falls back to.
	UPROPERTY(EditDefaultsOnly, Category = "Equipment")
	TObjectPtr<UAnimStanceData> DefaultStance;

	// The equipped item's stance, or DefaultStance when the hands are empty or
	// the item names none.
	UAnimStanceData* ResolveStance(const UEquippableItemData* _Item) const;

	// Steps AirPhase from the movement mode and vertical speed. Reads only what
	// replicates to simulated proxies, so other players' jumps play the same.
	void UpdateAirPhase(float _DeltaSeconds, float _VerticalSpeed);

	void SetAirPhase(EAirPhase _Phase);

private:
	bool WasFalling = false;

	// Since the last change of AirPhase, and since leaving the ground
	float AirPhaseTime = 0.0f;
	float AirTime = 0.0f;

	// The last montage found in a stance's hold pose field, so the warning
	// about it fires on the equip rather than once per frame while it's held
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> RejectedHoldPose;

	// A stance resolving to nothing poses the rig from the reference pose, so
	// it needs saying — but once, not every frame
	bool HasWarnedMissingStance = false;
};
