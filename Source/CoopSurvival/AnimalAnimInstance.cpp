// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimalAnimInstance.h"
#include "AnimalCharacter.h"
#include "Animation/AnimMontage.h"

void UAnimalAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	ResolveOwner();
}

void UAnimalAnimInstance::NativeUpdateAnimation(float _DeltaSeconds)
{
	Super::NativeUpdateAnimation(_DeltaSeconds);

	if (!IsValid(OwningAnimal))
	{
		ResolveOwner();
		if (!IsValid(OwningAnimal)) { return; }
	}

	const FVector Velocity = OwningAnimal->GetVelocity();

	// Flatten before measuring, so a body dropping off a ledge doesn't register
	// as a charge
	GroundSpeed = FVector(Velocity.X, Velocity.Y, 0.0f).Size();
	IsMoving = GroundSpeed > MovingSpeedThreshold;

	CurrentState = OwningAnimal->GetCurrentState();
}

void UAnimalAnimInstance::NativeUninitializeAnimation()
{
	if (IsValid(OwningAnimal))
	{
		OwningAnimal->OnAnimalAttack.RemoveDynamic(this, &UAnimalAnimInstance::HandleAnimalAttack);
	}

	OwningAnimal = nullptr;

	Super::NativeUninitializeAnimation();
}

void UAnimalAnimInstance::ResolveOwner()
{
	AAnimalCharacter* Animal = Cast<AAnimalCharacter>(TryGetPawnOwner());
	if (Animal == OwningAnimal) { return; }

	// A destroyed pawn has already dropped its bindings, and reaching into one
	// to unbind is what would actually crash here
	if (IsValid(OwningAnimal))
	{
		OwningAnimal->OnAnimalAttack.RemoveDynamic(this, &UAnimalAnimInstance::HandleAnimalAttack);
	}

	OwningAnimal = Animal;

	if (IsValid(OwningAnimal))
	{
		OwningAnimal->OnAnimalAttack.AddUniqueDynamic(this, &UAnimalAnimInstance::HandleAnimalAttack);
	}
}

void UAnimalAnimInstance::HandleAnimalAttack()
{
	if (!IsValid(AttackMontage)) { return; }

	// Whether the swing lands was settled on the server, on its own windup
	// timer — this is only the picture of it, so restarting the montage on a
	// second swing costs nothing and never drops a hit.
	Montage_Play(AttackMontage);
}
