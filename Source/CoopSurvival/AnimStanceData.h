// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "AnimStanceData.generated.h"

class UAimOffsetBlendSpace;
class UAnimSequenceBase;
class UBlendSpace;

/**
 * Where one arm's pose comes from while a stance's upper body layer is active.
 *
 * The layer is filtered at the spine, so it reaches both arms by default. An arm
 * set to Locomotion is pulled back off it and onto the base — it keeps swinging
 * with the walk cycle while the other one holds the item.
 */
UENUM(BlueprintType)
enum class EStanceArmSource : uint8
{
	// The arm stays on the locomotion base. It ignores the hold pose and the
	// action montage alike — the mask sits above the montage slot, so an arm
	// held back from the carry pose is held back from the swing as well.
	Locomotion,

	// The arm takes the hold pose, and whatever montage plays over it.
	Item
};

/**
 * How the rig stands, walks and runs while carrying one kind of thing.
 *
 * A stance is a locomotion base plus an optional upper body layer. The base is
 * the whole body — stance, hips, legs and arms — and the layer restyles the
 * torso from the spine up, taking as many of the arms with it as RightArm and
 * LeftArm allow. Those two pieces cover every case the character has:
 *
 *   Unarmed   unarmed locomotion,  no layer
 *   Rifle     rifle locomotion,    no layer — the base is already holding one
 *   Axe       unarmed locomotion,  the axe's carry pose on the upper body
 *
 * Items point at one of these rather than owning the animations themselves, so
 * a second axe or a different hatchet is a data asset pointing at the same
 * stance and costs nothing. A pistol is a new asset, not a new code path.
 *
 * Empty hands have no item to ask, so each anim instance names its own fallback
 * as DefaultStance — see UPlayerCharacterAnimInstance.
 *
 * One constraint comes with Locomotion being swappable: the anim graph wires
 * the blend space's X and Y pins once, so every stance's blend space has to use
 * the same axes over the same ranges. BS_Player is HSpeed/VSpeed; the stock
 * BS_Idle_Walk_Run is Speed/Direction and feeding it those pins produces
 * nonsense. New stances get their blend space by duplicating an existing one
 * and replacing the samples.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UAnimStanceData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	//
	// Locomotion
	//

	// Idle, walk and run for the whole body. Driven by the same pins for every
	// stance, so see the note above about matching axes before authoring one.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Locomotion")
	TObjectPtr<UBlendSpace> Locomotion;

	// The same for a crouched capsule, on the same axes as Locomotion. Left
	// empty, the anim instance's DefaultStance supplies it, so only a stance
	// whose base differs from unarmed needs its own.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Locomotion")
	TObjectPtr<UBlendSpace> CrouchLocomotion;

	//
	// Upper body
	//

	// How the rig holds the item while doing nothing else, layered over
	// Locomotion from the spine up. The anim graph evaluates this at time zero,
	// so a swing animation can serve as its own hold pose — its first frame is
	// the pose the item is carried in.
	//
	// The action montage plays over the top of this and blends back down to it
	// on completion, which is what returns the rig to idle without any state
	// being tracked. Left empty, the upper body layer is blended out entirely
	// and Locomotion carries the arms on its own — which is what a rifle wants,
	// since its base is already posed around the weapon.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Upper Body")
	TObjectPtr<UAnimSequenceBase> HoldPose;

	// Which arms the hold pose is allowed to keep. The layer is filtered at the
	// spine and so arrives holding both; an arm named Locomotion here is blended
	// back onto the base afterwards, at the clavicle.
	//
	// The default is one hand on the item and one hand free, which is what an
	// animation posing a single arm wants — the arm it never posed stays out of
	// the way instead of carrying whatever the source file left there. A pose
	// authored for both hands sets LeftArm to Item; an item carried in the left
	// hand swaps the pair over, and moves TPAttachSocket to match.
	//
	// Both arms on Locomotion leaves the layer dressing the torso alone. Neither
	// field does anything without a HoldPose, since there is no layer to be held
	// back from.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Upper Body")
	EStanceArmSource RightArm = EStanceArmSource::Item;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Upper Body")
	EStanceArmSource LeftArm = EStanceArmSource::Locomotion;

	// Weight for the Two Bone IK that drags the hands onto the rifle's grips.
	// Those solvers aim at a weapon that isn't in the hands once anything else
	// is equipped, so every stance but the rifle's leaves this at zero rather
	// than fighting the hold pose.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Upper Body",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HandIKAlpha = 0.0f;

	//
	// Aim
	//

	// How the rig leans to follow the view up and down, applied over the pose
	// Locomotion produced. AO_Rifle and AO_Pistol ship with the mannequin set.
	//
	// The anim graph wires the yaw and pitch pins once, so every stance's aim
	// offset has to use the same axes over the same ranges — the same
	// constraint Locomotion carries, for the same reason.
	//
	// Left empty, the rig does not lean at all: the body stays upright however
	// far the view pitches, and so do the first person arms that copy it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Aim")
	TObjectPtr<UAimOffsetBlendSpace> AimOffset;

	//
	// Not yet read by either anim graph
	//

	// The jump states are still hardcoded in both graphs. These are here so the
	// stance owns them when those states are built out, rather than the item
	// growing another pair of fields for it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Unwired")
	TObjectPtr<UAnimSequenceBase> JumpStart;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Unwired")
	TObjectPtr<UAnimSequenceBase> FallLoop;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stance|Unwired")
	TObjectPtr<UAnimSequenceBase> Land;
};
