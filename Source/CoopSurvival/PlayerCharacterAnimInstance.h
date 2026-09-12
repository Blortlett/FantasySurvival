// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "PlayerCharacterAnimInstance.generated.h"

class APlayerCharacter;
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
	Weapon
};

/**
 * Shared anim data for both of the character's rigs.
 *
 * Everything here is computed natively and read as a variable in the AnimBP —
 * none of it is written from the graph. The third person body and the first
 * person arms both need the same locomotion and aim state, so it lives on the
 * base rather than in either rig's own instance.
 */
UCLASS()
class COOPSURVIVAL_API UPlayerCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

	// Must be public
public:
	void PlayMontage(UAnimMontage* _Montage);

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

	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool IsMoving = false;

	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool IsFalling = false;

	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	bool IsSprinting = false;

	// Below this the rig plays idle. Guards against the character controller's
	// residual velocity keeping a walk cycle alive after the key is released.
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion")
	float MovingSpeedThreshold = 10.0f;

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

	// Look direction relative to the pawn, degrees. Feeds the body's aim offset.
	// The arms ignore both: they hang off the camera and are already pitched.
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float AimPitch = 0.0f;

	// Near zero while the capsule yaws with the view, which it does today.
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float AimYaw = 0.0f;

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
	// no item to read a stance from, and each rig names its own because the
	// arms and the body are separate skeletons — so this is set per anim
	// Blueprint rather than paired up on the character.
	UPROPERTY(EditDefaultsOnly, Category = "Equipment")
	TObjectPtr<UAnimStanceData> DefaultStance;

	// Which half of the item's stance pair this rig wants. The base is the
	// third person body; UFPArmsAnimInstance answers with the first person one.
	virtual UAnimStanceData* ResolveStance(const UEquippableItemData* _Item) const;

private:
	// The last montage found in a stance's hold pose field, so the warning
	// about it fires on the equip rather than once per frame while it's held
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> RejectedHoldPose;

	// A stance resolving to nothing poses the rig from the reference pose, so
	// it needs saying — but once, not every frame
	bool HasWarnedMissingStance = false;
};
