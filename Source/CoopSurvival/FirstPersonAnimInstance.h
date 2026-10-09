// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "FirstPersonAnimInstance.generated.h"

class APlayerCharacter;

/**
 * Anim data for the first person arms rig.
 *
 * The arms copy the body's pose and CtrlRig_FPWarp then pins the head to a
 * fixed lock point, which is what keeps the walk cycle's bob out of the view.
 * That pin also holds the head at standing height through a crouch, so the
 * drop is fed back in here as one smoothed value rather than taken from the
 * body's head, which would bring the bob back with it.
 */
UCLASS()
class COOPSURVIVAL_API UFirstPersonAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float _DeltaSeconds) override;

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Owner")
	TObjectPtr<APlayerCharacter> OwningCharacter;

	// How far below the lock point the head sits, cm. Wire to the warp rig's
	// HeadHeightOffset pin, which subtracts it from the lock target's Z.
	UPROPERTY(BlueprintReadOnly, Category = "Crouch")
	float HeadHeightOffset = 0.0f;

	// The offset at full crouch. Tuned by eye against the crouch idle, since
	// the lock point doesn't sit where the body's own head does.
	UPROPERTY(EditDefaultsOnly, Category = "Crouch")
	float CrouchHeadDrop = 45.0f;

	// Matches the 0.2s Blend Poses by bool in ABP_PlayerBody closely enough
	// that the view and the arms settle with the body
	UPROPERTY(EditDefaultsOnly, Category = "Crouch")
	float CrouchInterpSpeed = 12.0f;
};
