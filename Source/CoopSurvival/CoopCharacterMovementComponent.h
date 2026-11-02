// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "CoopCharacterMovementComponent.generated.h"

/**
 * Sprint expressed as an input the move carries rather than as a speed written
 * into MaxWalkSpeed, so the owning client and the server cap the same move at
 * the same number.
 *
 * The flag rides in the compressed flags byte of every ServerMove, the same
 * channel jump and crouch already use. The client stamps its intent onto each
 * saved move, the server unpacks it before simulating that move, and a replay
 * after a correction re-applies whatever each replayed move was stamped with.
 * Speed is then derived from the flag by GetMaxSpeed on every machine instead of
 * being stored anywhere, so neither side can be holding a speed the other isn't.
 */
UCLASS()
class COOPSURVIVAL_API UCoopCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UCoopCharacterMovementComponent();

	// Set from input on the owning client. The server reaches the same value by
	// unpacking the move rather than by being told, and a simulated proxy never
	// has one — it receives positions, not moves.
	void SetWantsToSprint(bool _bWantsToSprint);

	bool GetWantsToSprint() const { return bWantsToSprint; }

	// Whether this move runs at sprint speed: the flag is set, the character is
	// on the ground, upright, not winding up, and its input points straight ahead.
	bool IsSprinting() const;

	// Ground speed the sprint flag selects. Walking keeps MaxWalkSpeed.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Character Movement: Walking")
	float MaxSprintSpeed = 600.0f;

	// How far, in degrees, the input direction may turn from the character's
	// facing and still sprint. Keyboard forward-plus-strafe is 45 degrees, so
	// anything below that limits sprint to forward alone; the slack is for an
	// analogue stick that is never pushed perfectly straight.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Character Movement: Walking", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxSprintInputAngle = 10.0f;

	// A wind-up in progress, carried in the move on FLAG_Custom_1 the same way
	// sprint rides FLAG_Custom_0. Set on the owning client from its own cast
	// state; the server unpacks it from the move and checks it against its own
	// record of the wind-up — see APlayerCharacter::UpdateChargeMovement.
	void SetWantsToCharge(bool _bWantsToCharge);

	bool GetWantsToCharge() const { return bWantsToCharge; }

	// Fraction of the ground speed kept while winding up. Overrides sprint.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Character Movement: Walking")
	float ChargingSpeedMultiplier = 0.5f;

	virtual void BeginPlay() override;

	virtual float GetMaxSpeed() const override;

	// Reads the sprint bit back out of the byte the client packed
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;

	// Hands the replay buffer moves wide enough to hold the sprint bit
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

private:
	// Compares the live network settings against this class's own defaults and
	// names any that differ. A value overridden in a Blueprint's Character
	// Movement (Networking) category is serialized into the asset and wins over
	// the constructor, so the only way it announces itself is by being read back.
	void ReportNetworkSettingOverrides() const;

	bool bWantsToSprint = false;
	bool bWantsToCharge = false;

	friend class FSavedMove_Coop;
};

/** One move in the client's replay buffer, widened by the sprint and charge bits. */
class FSavedMove_Coop : public FSavedMove_Character
{
public:
	typedef FSavedMove_Character Super;

	FSavedMove_Coop();

	virtual void Clear() override;

	// Packs the bit outbound, on the client
	virtual uint8 GetCompressedFlags() const override;

	// Whether this move and the next can be sent as one. Two moves may only be
	// merged when nothing that changes the simulation differs between them, so a
	// sprint that starts or stops part way through a merge window keeps its own
	// move and its own flags byte.
	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override;

	// Records the component's intent at the moment the move is made
	virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override;

	// Puts that intent back on the component before the move is simulated again,
	// which is what makes a correction replay at the speed it originally ran at
	virtual void PrepMoveFor(ACharacter* C) override;

private:
	uint8 bSavedWantsToSprint : 1;
	uint8 bSavedWantsToCharge : 1;
};

/** Allocates FSavedMove_Coop in place of the base move. */
class FNetworkPredictionData_Client_Coop : public FNetworkPredictionData_Client_Character
{
public:
	typedef FNetworkPredictionData_Client_Character Super;

	FNetworkPredictionData_Client_Coop(const UCharacterMovementComponent& ClientMovement);

	virtual FSavedMovePtr AllocateNewMove() override;
};
