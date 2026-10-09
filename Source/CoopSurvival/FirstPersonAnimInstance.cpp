// Fill out your copyright notice in the Description page of Project Settings.


#include "FirstPersonAnimInstance.h"
#include "PlayerCharacter.h"

void UFirstPersonAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	OwningCharacter = Cast<APlayerCharacter>(TryGetPawnOwner());
}

void UFirstPersonAnimInstance::NativeUpdateAnimation(float _DeltaSeconds)
{
	Super::NativeUpdateAnimation(_DeltaSeconds);

	// The pawn isn't always there on the first update, and on a respawn this
	// instance can outlive the pawn it was built against
	if (!IsValid(OwningCharacter))
	{
		OwningCharacter = Cast<APlayerCharacter>(TryGetPawnOwner());
		if (!IsValid(OwningCharacter)) { return; }
	}

	const float Target = OwningCharacter->bIsCrouched ? CrouchHeadDrop : 0.0f;
	HeadHeightOffset = FMath::FInterpTo(HeadHeightOffset, Target, _DeltaSeconds, CrouchInterpSpeed);
}
