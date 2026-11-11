// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"

#include "AnimNotify_AnimalFootstep.generated.h"

class USoundBase;

/**
 * One paw hitting the ground.
 *
 * Place one on an animal's walk or run animation at the frame each paw lands,
 * naming that paw's bone, so a four-legged gait plays four footfalls per stride
 * in the animation's own rhythm and at whatever rate it is playing.
 *
 * The sound comes from the animal (AAnimalCharacter::FootstepSound), so
 * animations shared between species don't carry a species' sound. Sound on the
 * notify overrides it, and is also what plays while scrubbing in the animation
 * editor, where there is no animal.
 *
 * Fire-and-forget at the paw's location: no component, nothing replicated. Each
 * machine's animation fires its own notifies, and the dedicated server, with no
 * one to hear, skips them.
 */
UCLASS(meta = (DisplayName = "Animal Footstep"))
class COOPSURVIVAL_API UAnimNotify_AnimalFootstep : public UAnimNotify
{
	GENERATED_BODY()

public:
	UAnimNotify_AnimalFootstep();

	// The bone of the paw that lands on this frame. The sound plays from there,
	// or from the mesh's origin if the bone isn't found.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	FName FootBone;

	// Plays instead of the animal's FootstepSound when set
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	TObjectPtr<USoundBase> Sound;

	// Scales this footfall alone, for a paw that should land lighter or harder
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0"))
	float VolumeMultiplier = 1.0f;

	virtual void Notify(USkeletalMeshComponent* _MeshComponent, UAnimSequenceBase* _Animation,
		const FAnimNotifyEventReference& _EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
