// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ResourceNode.h"

#include "TreeBase.generated.h"

class UCurveFloat;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * A tree, which is a resource node that makes a show of running out.
 *
 * Three meshes for two states. Standing, it is one static trunk. Felled, that
 * trunk is swapped for a static stump and a separate top, and the top is tipped
 * over from where it was cut.
 *
 * Six seconds later the whole actor goes. It has already paid out everything it
 * was worth by then, so what is left standing is scenery, and scenery a player
 * cannot chop is worth less than the tree that grows back in its place.
 *
 * **The fall is entirely here.** It used to be spread across this class, an
 * event in BP_Tree and a variable on BP_TreeAnim, and that split is what broke
 * it: the direction existed as both a replicated C++ property and a Blueprint
 * variable spelled differently, the trigger was an OnRep that never fires on the
 * machine that wrote it, and the mesh swap sat in a handler only the server
 * runs. Four places to look and three of them wrong.
 *
 * Now one direction replicates and every machine runs the same clock against
 * it. Nothing is sent per frame, nothing needs an anim Blueprint, and a tree
 * that is only standing there costs nothing:
 *
 *   ApplyDepletedState  -> note the time, enable tick
 *   Tick                -> angle from elapsed / FallDuration, applied to the top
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

	// Which way the top is falling, in world space
	UFUNCTION(BlueprintPure, Category = "Tree")
	FVector GetFallDirection() const { return FallDirection; }

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree")
	TObjectPtr<UStaticMeshComponent> StaticFullMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree")
	TObjectPtr<UStaticMeshComponent> StaticMeshStump;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree")
	TObjectPtr<USkeletalMeshComponent> SkeletalMeshTop;

	// Set on the server before bDepleted, so it has arrived by the time the
	// other machines are told to play the fall.
	//
	// Not ReplicatedUsing. The fall is started from ApplyDepletedState along
	// with everything else about being spent, which runs on the server too — an
	// OnRep here is how the old tree came to fall for everyone except the host.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tree")
	FVector FallDirection = FVector::ForwardVector;

	//
	// Fall
	//

	// How long the top takes to go from upright to flat
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree|Fall", meta = (ClampMin = "0.1"))
	float FallDuration = 2.5f;

	// How far over it goes. Ninety degrees puts it flat on the ground; a little
	// under leaves it resting on its own branches.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree|Fall",
		meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float FallAngle = 88.0f;

	// Shape of the fall over its duration, from 0 at upright to 1 at flat.
	//
	// Left empty, the curve below is used instead: a tree pivoting on its stump
	// is a falling weight and starts slowly, so a straight line reads as the
	// trunk being pushed over rather than giving way.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tree|Fall")
	TObjectPtr<UCurveFloat> FallCurve;

	virtual void HandleDeath(AActor* _Attacker) override;
	virtual void ApplyDepletedState() override;

	// Puts the top at the angle it should be at _Alpha of the way through
	void ApplyFallRotation(float _Alpha);

	// Still available for anything a Blueprint wants to hang on the moment —
	// snapping branches, a puff of snow. Nothing about the fall depends on it
	// being implemented.
	UFUNCTION(BlueprintImplementableEvent, Category = "Tree", meta = (DisplayName = "Tree Fall"))
	void TreeFall();

private:
	// Where the top sat before it started moving, in world space, so each
	// frame's angle is applied to the upright pose rather than to the last
	// frame's — an incremental rotation drifts and never lands on FallAngle.
	FQuat UprightTopRotation = FQuat::Identity;

	// World seconds the fall began on this machine. Each machine runs its own
	// clock from when it learned the tree was down, rather than from a
	// replicated timestamp: the fall is cosmetic, and a client that comes
	// relevant to a tree already halfway over sees the rest of it from the top
	// rather than nothing at all.
	double FallStartTime = 0.0;

	bool bIsFalling = false;
};
