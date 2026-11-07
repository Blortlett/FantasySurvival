// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"

#include "Dragon.generated.h"

class USkeletalMeshComponent;
class USphereComponent;

// The stretch of patrol a client needs to fly on its own. Points[1] to Points[2]
// is the current leg; Points[0] and Points[3] give its end velocities, and the
// points past that let a client run on into the next legs before the server's
// next update lands.
USTRUCT()
struct FDragonFlightPath
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector_NetQuantize10> Points;

	// Server world time at which the leg from Points[1] to Points[2] began
	UPROPERTY()
	double LegStartTime = 0.0;
};

/**
 * A dragon that patrols the sky.
 *
 * It flies a smooth chain of random waypoints around a centre point, inside a
 * flat radius and between two heights. The path between waypoints is a cubic
 * Hermite curve whose velocity at each waypoint points from the one before it
 * to the one after, so heading and speed carry straight through.
 *
 * Only the server picks waypoints. It replicates a short window of them and the
 * time the current leg began, once per leg. Every machine evaluates the same
 * curve against the server clock each frame, so movement itself is never
 * replicated and clients fly it smoothly at any frame rate.
 *
 * No controller possesses it.
 */
UCLASS()
class COOPSURVIVAL_API ADragon : public APawn
{
	GENERATED_BODY()

public:
	ADragon();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;
	virtual void Tick(float _DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "Dragon")
	float GetBankAngle() const { return CurrentBankAngle; }

	UFUNCTION(BlueprintPure, Category = "Dragon")
	FVector GetFlightVelocity() const { return CurrentVelocity; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<USphereComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dragon")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	//
	// Patrol
	//

	// Circled instead of the spawn point when set
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol")
	TObjectPtr<AActor> PatrolCentre;

	// How far from the centre waypoints may be placed, measured flat
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (ClampMin = "0.0", Units = "cm"))
	float PatrolRadius = 40000.0f;

	// Waypoint heights, above the centre
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (Units = "cm"))
	float MinAltitude = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (Units = "cm"))
	float MaxAltitude = 12000.0f;

	// Straight-line distance between consecutive waypoints, rolled evenly
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (ClampMin = "100.0", Units = "cm"))
	float MinLegLength = 8000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (ClampMin = "100.0", Units = "cm"))
	float MaxLegLength = 20000.0f;

	// Largest change of heading from one leg to the next, either side
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Patrol", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float MaxTurnAngle = 70.0f;

	//
	// Flight
	//

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "1.0", Units = "cm/s"))
	float FlightSpeed = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0", ClampMax = "80.0", Units = "deg"))
	float MaxBankAngle = 35.0f;

	// How quickly the roll follows the turn
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0"))
	float BankInterpSpeed = 2.0f;

	// Steepest climb or dive the body pitches to
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dragon|Flight", meta = (ClampMin = "0.0", ClampMax = "89.0", Units = "deg"))
	float MaxPitchAngle = 20.0f;

private:
	// How many waypoints the replicated window holds. Four cover the current
	// leg; each one past that is a further leg a client can fly unaided.
	static constexpr int32 PathWindowSize = 6;

	UPROPERTY(Replicated)
	FDragonFlightPath FlightPath;

	FVector PatrolOrigin = FVector::ZeroVector;
	FTimerHandle LegTimerHandle;

	float CurrentBankAngle = 0.0f;
	FVector CurrentVelocity = FVector::ZeroVector;

	// Server: fills the window from the current location and starts the first leg
	void StartPatrol();

	// Server: drops the oldest waypoint, appends a new one, and starts the next leg
	void AdvanceLeg();

	// Server: picks the waypoint to follow the last one in the window
	FVector PickNextWaypoint() const;

	void ScheduleLegEnd();

	double GetServerTime() const;

	float GetLegDuration(int32 _StartIndex) const;

	// Velocity the curve passes through the given waypoint with. Needs a
	// neighbour on both sides.
	FVector GetWaypointVelocity(int32 _Index) const;

	// Position and velocity on the path at the given server time. False when the
	// window is too short to evaluate.
	bool EvaluatePath(double _Time, FVector& _OutPosition, FVector& _OutVelocity, FVector& _OutAcceleration) const;

	void ApplyFlight(float _DeltaSeconds);
};
