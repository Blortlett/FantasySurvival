// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ResourceNode.h"

#include "RockNode.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * A rock, which is a resource node that visibly wears down as it is mined.
 *
 * Carries an ordered list of meshes, largest first, and shows whichever one
 * matches how far through the health pool is. Four of them divide it into
 * quarters: the rock swaps down a size as it passes three quarters health, then
 * a half, then a quarter, and the fourth mesh is what is left when the last of
 * it goes.
 *
 *   Stage = Floor(NumStages * DepletionFraction), clamped to the last stage
 *
 * **Read off the health pool, never counted in hits.** A hit counter would be
 * wrong the moment two tools disagree about how hard they hit, and gather rates
 * guarantee they do: a pickaxe at rate 1.0 and an axe at 0.15 land wildly
 * different numbers of blows on the same rock, so a counter would show it
 * half-eaten while it was still nearly full. The health fraction cannot drift,
 * and it is the same fraction UHarvestableComponent pays out against, so what
 * the rock looks like and what it has handed over always agree.
 *
 * The number of bands comes from the length of the array. Four meshes give
 * quarters, six give sixths, and neither needs code.
 *
 * One mesh component with its asset swapped, rather than one component per
 * stage kept hidden — collision follows the mesh for free, and a rock is one
 * of tens of thousands of actors that should carry as little as possible.
 */
UCLASS()
class COOPSURVIVAL_API ARockNode : public AResourceNode
{
	GENERATED_BODY()

public:
	ARockNode();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rock")
	TObjectPtr<UStaticMeshComponent> RockMesh;

	// Largest first. Each one is a separately authored, smaller rock rather than
	// the same mesh scaled down, so the shape changes as it is worked rather
	// than the whole thing shrinking uniformly.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rock")
	TArray<TObjectPtr<UStaticMesh>> StageMeshes;

	// Which mesh is showing. Replicated rather than recomputed on each machine,
	// because the health pool a client holds can be an update behind and a rock
	// that flicked back up a size would be worse than one that changes late.
	UPROPERTY(ReplicatedUsing = OnRep_StageIndex)
	uint8 StageIndex = 0;

	UFUNCTION()
	void OnRep_StageIndex();

	// Bound to the health component's OnHit. Server side.
	UFUNCTION()
	void HandleHit(AActor* _Attacker);

	// Works out which band the pool is in now and, if it has moved, publishes
	// it. Server side.
	void UpdateStage();

	// Puts the mesh for the current stage on the component. Runs on every
	// machine — from the OnRep on clients, called directly on the server.
	void ApplyStageMesh();

	virtual void ApplyDepletedState() override;
};
