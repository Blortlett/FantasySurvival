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

	const EAnimalState PreviousState = CurrentState;
	CurrentState = OwningAnimal->GetCurrentState();

	UpdateWakeAnimation();

	// A late joiner whose animal is already roaring plays it from the start
	if (CurrentState == EAnimalState::ROAR && PreviousState != EAnimalState::ROAR && IsValid(RoarAnimation))
	{
		PlaySlotAnimationAsDynamicMontage(RoarAnimation, MontageSlot, RoarBlendInTime, RoarBlendOutTime);
	}
}

void UAnimalAnimInstance::UpdateWakeAnimation()
{
	if (!IsValid(WakeAnimation)) { return; }

	FAnimMontageInstance* WakeInstance = IsValid(WakeMontage) ? GetActiveInstanceForMontage(WakeMontage) : nullptr;

	// A wake that is stopping is as good as gone
	if (WakeInstance != nullptr && !WakeInstance->IsActive())
	{
		WakeInstance = nullptr;
	}

	switch (CurrentState)
	{
		case EAnimalState::DORMANT:
		{
			if (WakeInstance != nullptr) { return; }

			// No blend in, so the graph's own pose is never drawn for a frame
			WakeMontage = PlaySlotAnimationAsDynamicMontage(WakeAnimation, MontageSlot, 0.0f, WakeBlendOutTime);

			if (IsValid(WakeMontage))
			{
				Montage_Pause(WakeMontage);
			}
			return;
		}

		case EAnimalState::WAKING:
		{
			if (WakeInstance == nullptr)
			{
				// Joined mid-wake, never having held the disguise: plays the
				// whole wake from the start. A copy that did hold it has already
				// played it out — the clip and the server's wake timer end
				// together, so WAKING can still be current here while the wake
				// blends out.
				if (!IsValid(WakeMontage))
				{
					WakeMontage = PlaySlotAnimationAsDynamicMontage(WakeAnimation, MontageSlot, 0.0f, WakeBlendOutTime);
				}
			}
			else if (!WakeInstance->IsPlaying())
			{
				Montage_Resume(WakeMontage);
			}
			return;
		}

		default:
		{
			// A wake still held on its first frame means this copy never saw
			// WAKING: a late joiner whose animal was already awake
			if (WakeInstance != nullptr && !WakeInstance->IsPlaying())
			{
				Montage_Stop(WakeBlendOutTime, WakeMontage);
			}
			return;
		}
	}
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

void UAnimalAnimInstance::HandleAnimalAttack(int32 _AttackIndex)
{
	// Whether the attack lands was settled on the server, on its own windup
	// timer — this is only the picture of it, so restarting the montage on a
	// second attack costs nothing and never drops a hit.
	if (IsValid(OwningAnimal) && OwningAnimal->Attacks.IsValidIndex(_AttackIndex))
	{
		UAnimSequenceBase* Animation = OwningAnimal->Attacks[_AttackIndex].Animation;

		if (IsValid(Animation))
		{
			PlayAttackAnimation(Animation);
			return;
		}
	}

	if (IsValid(AttackMontage))
	{
		PlayAttackAnimation(AttackMontage);
	}
	else if (IsValid(AttackAnimation))
	{
		PlayAttackAnimation(AttackAnimation);
	}
}

void UAnimalAnimInstance::PlayAttackAnimation(UAnimSequenceBase* _Animation)
{
	if (UAnimMontage* Montage = Cast<UAnimMontage>(_Animation))
	{
		Montage_Play(Montage);
		return;
	}

	PlaySlotAnimationAsDynamicMontage(_Animation, MontageSlot, 0.15f, 0.25f);
}
