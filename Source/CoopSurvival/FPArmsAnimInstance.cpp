// Fill out your copyright notice in the Description page of Project Settings.


#include "FPArmsAnimInstance.h"
#include "AnimStanceData.h"
#include "EquippableItemData.h"
#include "FPPlayerCharacter.h"

void UFPArmsAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	OwningFPCharacter = Cast<AFPPlayerCharacter>(TryGetPawnOwner());
}

void UFPArmsAnimInstance::NativeUpdateAnimation(float _DeltaSeconds)
{
	Super::NativeUpdateAnimation(_DeltaSeconds);

	// The pawn isn't always there on the first update, and on a respawn this
	// instance can outlive the pawn it was built against
	if (!IsValid(OwningFPCharacter))
	{
		OwningFPCharacter = Cast<AFPPlayerCharacter>(TryGetPawnOwner());
	}
}

UAnimStanceData* UFPArmsAnimInstance::ResolveStance(const UEquippableItemData* _Item) const
{
	if (IsValid(_Item) && IsValid(_Item->FPStance)) { return _Item->FPStance; }

	return DefaultStance;
}
