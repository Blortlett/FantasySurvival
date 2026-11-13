// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerCharacterAnimInstance.h"
#include "AnimStanceData.h"
#include "EquippableItemData.h"
#include "PlayerCharacter.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

void UPlayerCharacterAnimInstance::PlayMontage(UAnimMontage* _Montage, float _PlayRate, float _StartTime)
{
	Montage_Play(_Montage, _PlayRate, EMontagePlayReturnType::MontageLength, _StartTime);
}

void UPlayerCharacterAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	OwningCharacter = Cast<APlayerCharacter>(TryGetPawnOwner());
}

void UPlayerCharacterAnimInstance::NativeUpdateAnimation(float _DeltaSeconds)
{
	Super::NativeUpdateAnimation(_DeltaSeconds);

	// The pawn isn't always there on the first update, and on a respawn this
	// instance can outlive the pawn it was built against
	if (!IsValid(OwningCharacter))
	{
		OwningCharacter = Cast<APlayerCharacter>(TryGetPawnOwner());
		if (!IsValid(OwningCharacter)) { return; }
	}

	const FVector Velocity = OwningCharacter->GetVelocity();

	// Flatten before measuring, so falling doesn't register as running
	const FVector GroundVelocity = FVector(Velocity.X, Velocity.Y, 0.0f);
	GroundSpeed = GroundVelocity.Size();
	IsMoving = GroundSpeed > MovingSpeedThreshold;

	// Unrotate into the pawn's frame: X comes out forward, Y right, both signed.
	// Yaw is the only part of the rotation that matters here — the capsule never
	// pitches or rolls — and the flattened velocity keeps it that way.
	const FVector LocalVelocity = OwningCharacter->GetActorRotation().UnrotateVector(GroundVelocity);
	ForwardSpeed = LocalVelocity.X;
	RightSpeed = LocalVelocity.Y;

	IsSprinting = OwningCharacter->GetIsSprinting() && IsMoving;
	IsCrouching = OwningCharacter->bIsCrouched;

	if (const UCharacterMovementComponent* Movement = OwningCharacter->GetCharacterMovement())
	{
		IsFalling = Movement->IsFalling();
	}

	UpdateAirPhase(_DeltaSeconds, Velocity.Z);

	IsAiming = OwningCharacter->GetIsAiming();
	AimAlpha = OwningCharacter->GetAimAlpha();

	AimPitch = OwningCharacter->GetViewPitch();

	const FRotator AimDelta =
		(OwningCharacter->GetBaseAimRotation() - OwningCharacter->GetActorRotation()).GetNormalized();
	AimYaw = AimDelta.Yaw;

	// A zero range would divide the look angles by nothing, so the floor keeps
	// the result finite and simply pins the offset at full deflection
	const float AxisRange = FMath::Max(AimOffsetAxisRange, KINDA_SMALL_NUMBER);

	AimPitchNormalised = FMath::Clamp(AimPitch / AxisRange, -1.0f, 1.0f);
	AimYawNormalised = FMath::Clamp(AimYaw / AxisRange, -1.0f, 1.0f);

	EquippedCategory = OwningCharacter->GetEquippedCategory();

	const UAnimStanceData* Stance = ResolveStance(OwningCharacter->GetEquippedItem());

	// Nothing to pose from at all. The blend space pin goes null and the rig
	// drops to its reference pose, which is unmissable on screen — but the
	// cause isn't, so name the anim Blueprint that's missing its fallback.
	if (!IsValid(Stance) && !HasWarnedMissingStance)
	{
		HasWarnedMissingStance = true;

		UE_LOG(LogTemp, Warning,
			TEXT("%s: no stance for the equipped item and no DefaultStance set on this anim ")
			TEXT("Blueprint, so there is no locomotion to play. Set DefaultStance to the unarmed ")
			TEXT("stance asset."),
			*GetClass()->GetName());
	}

	LocomotionSpace = IsValid(Stance) ? Stance->Locomotion : nullptr;

	CrouchLocomotionSpace = IsValid(Stance) ? Stance->CrouchLocomotion : nullptr;
	if (CrouchLocomotionSpace == nullptr && IsValid(DefaultStance))
	{
		CrouchLocomotionSpace = DefaultStance->CrouchLocomotion;
	}
	HoldPose = IsValid(Stance) ? Stance->HoldPose : nullptr;
	AimOffsetSpace = IsValid(Stance) ? Stance->AimOffset : nullptr;

	HasAimOffset = AimOffsetSpace != nullptr;

	// UAnimMontage derives from UAnimSequenceBase, so the stance's pose field
	// accepts one in the editor. The Sequence Evaluator this feeds calls
	// GetAnimationPose on whatever it is given, and UAnimMontage's override is
	// check(false) — so a montage here takes the whole process down rather than
	// posing anything. Drop it and carry on without a hold pose.
	if (UAnimMontage* MontageInPoseSlot = Cast<UAnimMontage>(HoldPose))
	{
		if (RejectedHoldPose != MontageInPoseSlot)
		{
			RejectedHoldPose = MontageInPoseSlot;

			UE_LOG(LogTemp, Warning,
				TEXT("%s: the current stance's hold pose is '%s', which is a montage. The hold pose ")
				TEXT("has to be the anim sequence itself — pick the sequence the montage was built ")
				TEXT("from. Ignoring it."),
				*GetClass()->GetName(), *MontageInPoseSlot->GetName());
		}

		HoldPose = nullptr;
	}

	HasHoldPose = HoldPose != nullptr;

	UpperBodyLayerAlpha = (HasHoldPose || IsUpperBodyMontageActive()) ? 1.0f : 0.0f;

	// An arm can only be pulled back off a layer that exists. Without one the
	// targets are zero, which leaves the two blends weightless and lets the
	// graph skip the branch rather than blending locomotion over itself.
	const bool HasUpperBodyLayer = HasHoldPose && IsValid(Stance);

	const float LeftArmTarget =
		(HasUpperBodyLayer && Stance->LeftArm == EStanceArmSource::Locomotion) ? 1.0f : 0.0f;

	const float RightArmTarget =
		(HasUpperBodyLayer && Stance->RightArm == EStanceArmSource::Locomotion) ? 1.0f : 0.0f;

	LeftArmLocomotionAlpha =
		FMath::FInterpTo(LeftArmLocomotionAlpha, LeftArmTarget, _DeltaSeconds, ArmLayerInterpSpeed);

	RightArmLocomotionAlpha =
		FMath::FInterpTo(RightArmLocomotionAlpha, RightArmTarget, _DeltaSeconds, ArmLayerInterpSpeed);

	const float WeaponIKTarget = IsValid(Stance) ? Stance->HandIKAlpha : 0.0f;
	WeaponIKAlpha = FMath::FInterpTo(WeaponIKAlpha, WeaponIKTarget, _DeltaSeconds, WeaponIKInterpSpeed);
}

bool UPlayerCharacterAnimInstance::IsUpperBodyMontageActive() const
{
	for (const FAnimMontageInstance* Instance : MontageInstances)
	{
		if (Instance && Instance->IsActive() && IsValid(Instance->Montage)
			&& Instance->Montage->IsValidSlot(UpperBodySlotName))
		{
			return true;
		}
	}

	return false;
}

UAnimStanceData* UPlayerCharacterAnimInstance::ResolveStance(const UEquippableItemData* _Item) const
{
	if (IsValid(_Item) && IsValid(_Item->Stance)) { return _Item->Stance; }

	return DefaultStance;
}

void UPlayerCharacterAnimInstance::UpdateAirPhase(float _DeltaSeconds, float _VerticalSpeed)
{
	AirPhaseTime += _DeltaSeconds;

	if (IsFalling)
	{
		// Leaving the ground going up is a jump; going down is walking off an edge
		if (!WasFalling)
		{
			AirTime = 0.0f;
			SetAirPhase((_VerticalSpeed > 0.0f && IsValid(JumpAnim)) ? EAirPhase::Jump : EAirPhase::Fall);
		}

		AirTime += _DeltaSeconds;

		// The jump clip holds its last frame while the blend crossfades into the loop
		if (AirPhase == EAirPhase::Jump && AirPhaseTime >= JumpAnim->GetPlayLength())
		{
			SetAirPhase(EAirPhase::Fall);
		}
	}
	else
	{
		if (WasFalling)
		{
			const bool PlaysLand = AirTime >= MinAirTimeForLand && IsValid(LandAnim) && !IsMoving;
			SetAirPhase(PlaysLand ? EAirPhase::Land : EAirPhase::Grounded);
		}

		// Moving off a landing cuts it short, so the legs pick the stride straight
		// back up rather than standing through the recovery
		if (AirPhase == EAirPhase::Land && (IsMoving || AirPhaseTime >= LandAnim->GetPlayLength()))
		{
			SetAirPhase(EAirPhase::Grounded);
		}
	}

	WasFalling = IsFalling;
}

void UPlayerCharacterAnimInstance::SetAirPhase(EAirPhase _Phase)
{
	AirPhase = _Phase;
	AirPhaseTime = 0.0f;
}
