// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "PlayerCharacterAnimInstance.h"
#include "FPArmsAnimInstance.generated.h"

/**
 * Anim instance for the first person arms mesh.
 *
 * The locomotion and aim state the arms state machine reads lives on
 * UPlayerCharacterAnimInstance, shared with the third person body. What this
 * adds is the stance: the arms carry the item the owner can see, so they pose
 * from the first person half of the item's stance pair.
 *
 * AimPitch is deliberately unused here: the arms hang off the camera and so
 * carry the look pitch already. Applying it a second time would double it.
 */
UCLASS()
class COOPSURVIVAL_API UFPArmsAnimInstance : public UPlayerCharacterAnimInstance
{
	GENERATED_BODY()

protected:
	// The arms carry the item the owner can see, so the stance comes from the
	// first person half of the pair
	virtual UAnimStanceData* ResolveStance(const UEquippableItemData* _Item) const override;
};
