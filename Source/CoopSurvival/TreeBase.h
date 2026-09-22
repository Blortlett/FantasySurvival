// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ResourceNode.h"

#include "TreeBase.generated.h"

class UCurveFloat;
class UStaticMeshComponent;

/**
 * A tree, which is a resource node that makes a show of running out.
 *
 * One static mesh for both states. The mesh pivot sits at the base, where a
 * painted instance is planted from, so the whole of the fall is tipping that
 * component over about its own origin: the trunk stays rooted where it stood
 * and lies down in the direction it was pushed. Nothing is hidden, swapped or
 * shown, so there is no frame on which the tree changes into something else.
 *
 * Six seconds later the whole actor goes. It has already paid out everything it
 * was worth by then, so what is left lying there is scenery, and scenery a
 * player cannot chop is worth less than the tree that grows back in its place.
 *
 * **The fall is entirely here.** One direction replicates and every machine
 * runs the same clock against it. Nothing is sent per frame, no skeleton or
 * anim Blueprint is involved, and a tree that is only standing there costs
 * nothing:
 *
 *   ApplyDepletedState  -> note the time, enable tick
 *   Tick                -> angle from elapsed / FallDuration, applied to the trunk
 *   angle reaches full  -> disable tick
 *
 * Tick is off in the class defaults and turned on for the few seconds a tree is
 * actually moving, so a forest of standing trees has no tick functions running
 * between them. A dedicated server never turns it on at all — collision is gone
 * by then and the fall is only ever looked at.
 */
UCLASS()
class COOPSURVIVAL_API ATreeBase : public AResourceNode
{
	GENERATED_BODY()

public:
	ATreeBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void Tick(float _DeltaSeconds) override;

	// Which way the trunk is falling, in world space
	UFUNCTION(BlueprintPure, Category = "Tree")
	FVector GetFallDirection() const { return FallDirection; }

protected:
	// The trunk, standing and felled alike. Rotated in place rather than
	// swapped, so the mesh assigned here is the only one a tree needs.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree")
	TObjectPtr<UStaticMeshComponent> StaticFullMesh;

	// Set on the server before bDepleted, so it has arrived by the time the
	// other machines are told to play the fall.
	//
	// Not ReplicatedUsing. The fall is started from ApplyDepletedState along
	// with everything else about being spent, which runs on the server too — an
	// OnRep here would fall for every machine except the one that wrote it.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tree")
	FVector FallDirection = FVector::ForwardVector;

	//
	// Fall
	//

	// How long the trunk takes to go from upright to flat
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree|Fall", meta = (ClampMin = "0.1"))
	float FallDuration = 2.5f;

	// How far over it goes. Ninety degrees puts it flat on the ground; a little
	// under leaves it resting on its own branches.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree|Fall",
		meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float FallAngle = 88.0f;

	// Shape of the fall over its duration, from 0 at upright to 1 at flat.
	//
	// Left empty, the curve below is used instead: a tree pivoting on its base
	// is a falling weight and starts slowly, so a straight line reads as the
	// trunk being pushed over rather than giving way.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree|Fall")
	TObjectPtr<UCurveFloat> FallCurve;

	virtual void HandleDeath(AActor* _Attacker) override;
	virtual void ApplyDepletedState() override;

	// Puts the trunk at the angle it should be at _Alpha of the way through
	void ApplyFallRotation(float _Alpha);

	// Still available for anything a Blueprint wants to hang on the moment —
	// snapping branches, a puff of snow. Nothing about the fall depends on it
	// being implemented.
	UFUNCTION(BlueprintImplementableEvent, Category = "Tree", meta = (DisplayName = "Tree Fall"))
	void TreeFall();

private:
	// Where the trunk sat before it started moving, in world space, so each
	// frame's angle is applied to the upright pose rather than to the last
	// frame's — an incremental rotation drifts and never lands on FallAngle.
	FQuat UprightRotation = FQuat::Identity;

	// World seconds the fall began on this machine. Each machine runs its own
	// clock from when it learned the tree was down, rather than from a
	// replicated timestamp: the fall is cosmetic, and a client that comes
	// relevant to a tree already halfway over sees the rest of it from the top
	// rather than nothing at all.
	double FallStartTime = 0.0;

	bool bIsFalling = false;
};
