// Fill out your copyright notice in the Description page of Project Settings.

#include "CoopCharacterMovementComponent.h"

#include "EngineLogs.h"
#include "GameFramework/Character.h"

UCoopCharacterMovementComponent::UCoopCharacterMovementComponent()
{
	// Spelled out rather than left implicit. These are the engine's own numbers,
	// and they are stated here so a value that differs at runtime can only have
	// come from a Blueprint override, which ReportNetworkSettingOverrides names.
	//
	// The first four decide how a machine draws the other players. A client holds
	// every simulated proxy back by a smoothing window and interpolates it across
	// that window, so the window is also how far behind the server other players
	// are drawn — quarter-second windows read as other players skating and
	// arriving late. The two distances bound the same interpolation: past the
	// first the offset stops growing, past the second the proxy is snapped rather
	// than dragged.
	NetworkSimulatedSmoothLocationTime = 0.100f;
	NetworkSimulatedSmoothRotationTime = 0.050f;
	NetworkMaxSmoothUpdateDistance = 256.0f;
	NetworkNoSmoothUpdateDistance = 384.0f;

	// The same pair of windows on a listen server, which sees other players over
	// no network at all and so can afford much shorter ones.
	ListenServerNetworkSimulatedSmoothLocationTime = 0.040f;
	ListenServerNetworkSimulatedSmoothRotationTime = 0.033f;

	// These three decide what the server does to the owning client when the two
	// disagree. The server rejects a position that is out by more than
	// GameNetworkManager's MAXPOSITIONERRORSQUARED — about 1.7uu — and then
	// throttles how often it actually sends the correction: every
	// NetworkMinTimeBetweenClientAdjustments for an ordinary error, and every
	// NetworkMinTimeBetweenClientAdjustmentsLargeCorrection once the error passes
	// NetworkLargeClientCorrectionDistance.
	//
	// The throttle is therefore what sets the size of a visible snap: an error
	// growing at a steady rate is allowed to grow for one throttle interval
	// before being taken away in one step. Widening either the interval or the
	// large-correction distance makes each snap bigger.
	NetworkMinTimeBetweenClientAdjustments = 0.10f;
	NetworkMinTimeBetweenClientAdjustmentsLargeCorrection = 0.05f;
	NetworkLargeClientCorrectionDistance = 15.0f;

	// How often the server confirms a move it was happy with. The client holds
	// every unacknowledged move in its replay buffer, so a longer gap means a
	// longer buffer and more moves to re-simulate when a correction does land.
	NetworkMinTimeBetweenClientAckGoodMoves = 0.10f;
}

void UCoopCharacterMovementComponent::BeginPlay()
{
	Super::BeginPlay();

	ReportNetworkSettingOverrides();
}

void UCoopCharacterMovementComponent::SetWantsToSprint(bool _bWantsToSprint)
{
	bWantsToSprint = _bWantsToSprint;
}

void UCoopCharacterMovementComponent::SetWantsToCharge(bool _bWantsToCharge)
{
	bWantsToCharge = _bWantsToCharge;
}

float UCoopCharacterMovementComponent::GetMaxSpeed() const
{
	// A wind-up scales whatever the ground cap would otherwise be, walking or
	// crouched, and takes precedence over sprint. Falling keeps its own air
	// speed.
	if (bWantsToCharge && IsMovingOnGround())
	{
		return Super::GetMaxSpeed() * ChargingSpeedMultiplier;
	}

	// Sprint raises the walking cap alone. Falling keeps its own air speed, and a
	// crouch keeps MaxWalkSpeedCrouched, both of which the base class handles.
	if (IsSprinting())
	{
		return MaxSprintSpeed;
	}

	return Super::GetMaxSpeed();
}

bool UCoopCharacterMovementComponent::IsSprinting() const
{
	if (!bWantsToSprint || bWantsToCharge || !IsMovingOnGround() || IsCrouching() || UpdatedComponent == nullptr)
	{
		return false;
	}

	// Input acceleration is part of every saved move and the capsule's facing is
	// set from the move's control rotation, so the server and a replay reach the
	// same answer the owning client did.
	const FVector InputDirection = FVector(Acceleration.X, Acceleration.Y, 0.0f).GetSafeNormal();
	const FVector Facing = FVector(UpdatedComponent->GetForwardVector().X, UpdatedComponent->GetForwardVector().Y, 0.0f).GetSafeNormal();
	if (InputDirection.IsZero() || Facing.IsZero())
	{
		return false;
	}

	return FVector::DotProduct(InputDirection, Facing) >= FMath::Cos(FMath::DegreesToRadians(MaxSprintInputAngle));
}

void UCoopCharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);

	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToCharge = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
}

FNetworkPredictionData_Client* UCoopCharacterMovementComponent::GetPredictionData_Client() const
{
	if (ClientPredictionData == nullptr)
	{
		UCoopCharacterMovementComponent* MutableThis = const_cast<UCoopCharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FNetworkPredictionData_Client_Coop(*this);
	}

	return ClientPredictionData;
}

void UCoopCharacterMovementComponent::ReportNetworkSettingOverrides() const
{
	const UCoopCharacterMovementComponent* Defaults = GetDefault<UCoopCharacterMovementComponent>();
	if (Defaults == nullptr || Defaults == this)
	{
		return;
	}

	struct FSetting
	{
		const TCHAR* Name;
		float Live;
		float Default;
	};

	const FSetting Settings[] =
	{
		{ TEXT("NetworkSimulatedSmoothLocationTime"), NetworkSimulatedSmoothLocationTime, Defaults->NetworkSimulatedSmoothLocationTime },
		{ TEXT("NetworkSimulatedSmoothRotationTime"), NetworkSimulatedSmoothRotationTime, Defaults->NetworkSimulatedSmoothRotationTime },
		{ TEXT("ListenServerNetworkSimulatedSmoothLocationTime"), ListenServerNetworkSimulatedSmoothLocationTime, Defaults->ListenServerNetworkSimulatedSmoothLocationTime },
		{ TEXT("ListenServerNetworkSimulatedSmoothRotationTime"), ListenServerNetworkSimulatedSmoothRotationTime, Defaults->ListenServerNetworkSimulatedSmoothRotationTime },
		{ TEXT("NetworkMaxSmoothUpdateDistance"), NetworkMaxSmoothUpdateDistance, Defaults->NetworkMaxSmoothUpdateDistance },
		{ TEXT("NetworkNoSmoothUpdateDistance"), NetworkNoSmoothUpdateDistance, Defaults->NetworkNoSmoothUpdateDistance },
		{ TEXT("NetworkMinTimeBetweenClientAdjustments"), NetworkMinTimeBetweenClientAdjustments, Defaults->NetworkMinTimeBetweenClientAdjustments },
		{ TEXT("NetworkMinTimeBetweenClientAdjustmentsLargeCorrection"), NetworkMinTimeBetweenClientAdjustmentsLargeCorrection, Defaults->NetworkMinTimeBetweenClientAdjustmentsLargeCorrection },
		{ TEXT("NetworkLargeClientCorrectionDistance"), NetworkLargeClientCorrectionDistance, Defaults->NetworkLargeClientCorrectionDistance },
		{ TEXT("NetworkMinTimeBetweenClientAckGoodMoves"), NetworkMinTimeBetweenClientAckGoodMoves, Defaults->NetworkMinTimeBetweenClientAckGoodMoves },
	};

	for (const FSetting& Setting : Settings)
	{
		if (!FMath::IsNearlyEqual(Setting.Live, Setting.Default))
		{
			UE_LOG(LogNetPlayerMovement, Warning,
				TEXT("%s is %g, not the %g this class sets. The value is serialized into a Blueprint's ")
				TEXT("Character Movement (Networking) category and overrides C++. Reset it there to take the C++ value."),
				Setting.Name, Setting.Live, Setting.Default);
		}
	}
}

//
// FSavedMove_Coop
//

FSavedMove_Coop::FSavedMove_Coop()
	: bSavedWantsToSprint(0)
	, bSavedWantsToCharge(0)
{
}

void FSavedMove_Coop::Clear()
{
	Super::Clear();

	bSavedWantsToSprint = 0;
	bSavedWantsToCharge = 0;
}

uint8 FSavedMove_Coop::GetCompressedFlags() const
{
	uint8 Result = Super::GetCompressedFlags();

	if (bSavedWantsToSprint)
	{
		Result |= FLAG_Custom_0;
	}

	if (bSavedWantsToCharge)
	{
		Result |= FLAG_Custom_1;
	}

	return Result;
}

bool FSavedMove_Coop::CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const
{
	const FSavedMove_Coop* Next = static_cast<const FSavedMove_Coop*>(NewMove.Get());

	if (Next != nullptr
		&& (bSavedWantsToSprint != Next->bSavedWantsToSprint || bSavedWantsToCharge != Next->bSavedWantsToCharge))
	{
		return false;
	}

	return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
}

void FSavedMove_Coop::SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData)
{
	Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);

	if (C != nullptr)
	{
		if (const UCoopCharacterMovementComponent* Movement = Cast<UCoopCharacterMovementComponent>(C->GetCharacterMovement()))
		{
			bSavedWantsToSprint = Movement->bWantsToSprint ? 1 : 0;
			bSavedWantsToCharge = Movement->bWantsToCharge ? 1 : 0;
		}
	}
}

void FSavedMove_Coop::PrepMoveFor(ACharacter* C)
{
	Super::PrepMoveFor(C);

	if (C != nullptr)
	{
		if (UCoopCharacterMovementComponent* Movement = Cast<UCoopCharacterMovementComponent>(C->GetCharacterMovement()))
		{
			Movement->bWantsToSprint = bSavedWantsToSprint != 0;
			Movement->bWantsToCharge = bSavedWantsToCharge != 0;
		}
	}
}

//
// FNetworkPredictionData_Client_Coop
//

FNetworkPredictionData_Client_Coop::FNetworkPredictionData_Client_Coop(const UCharacterMovementComponent& ClientMovement)
	: Super(ClientMovement)
{
}

FSavedMovePtr FNetworkPredictionData_Client_Coop::AllocateNewMove()
{
	return FSavedMovePtr(new FSavedMove_Coop());
}
