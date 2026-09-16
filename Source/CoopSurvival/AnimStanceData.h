// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "AnimStanceData.generated.h"

class UAimOffsetBlendSpace;
class UAnimSequenceBase;
class UBlendSpace;

/**
 * How the rig stands, walks and runs while carrying one kind of thing.
 *
 * A stance is a locomotion base plus an optional upper body layer. The base is
 * the whole body — stance, hips, legs and arms — and the layer restyles the
 * torso and arms over the top of it from the spine up. Those two pieces cover
 * every case the character has:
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
