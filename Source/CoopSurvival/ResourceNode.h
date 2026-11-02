// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ResourceNode.generated.h"

class APlayerCharacter;
class UHarvestableComponent;
class UHealthComponent;
class UInstancedStaticMeshComponent;
class UDecalComponent;

/**
 * Something in the world that is worked down with a tool for what it is made
 * of. A tree for wood, a rock for stone.
 *
 * Carries the pair that does all the work: a UHealthComponent for how much is
 * left, and a UHarvestableComponent that pays a share of a fixed yield out
 * against how far down the pool has gone. Both are made here rather than added
 * per Blueprint, which is how a tree used to be able to ship with no harvest
 * item on it and fail silently.
 *
 * What this adds on top is the ending. A node depletes once, visibly, on every
 * machine, stands there long enough to be seen doing it, and then leaves and
 * books itself a return:
 *
 *   health reaches zero
 *     -> bDepleted, replicated
 *     -> ApplyDepletedState() on the server and, through OnRep, everywhere else
 *     -> collision off, subclass changes what is drawn
 *     -> DespawnDelay seconds
 *     -> the respawn subsystem is told, and the actor is destroyed
 *
 * The depleted state is a replicated flag applied through one function rather
 * than work done in the death handler, because a death handler only ever runs
 * on the server. The tree it replaces swapped its meshes there and so only ever
 * swapped them for the host, and triggered its fall from an OnRep alone and so
 * never fell for the host at all.
 *
 * Collision goes off with it. A depleted node still blocks the visibility
 * channel the axe traces on, so a felled trunk left collidable spends its last
 * seconds eating swings aimed at the live tree behind it.
 */
UCLASS(Abstract)
class COOPSURVIVAL_API AResourceNode : public AActor
{
	GENERATED_BODY()

public:
	AResourceNode();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Resource Node")
	bool IsDepleted() const { return bDepleted; }

	UHealthComponent* GetHealthComponent() const { return HealthComponent; }
	UHarvestableComponent* GetHarvestableComponent() const { return HarvestableComponent; }

	// Tells the node it is standing in for a painted foliage instance, so that
	// when it goes it can hand that instance back rather than leaving a gap.
	// Called by whoever ran the swap, on the server.
	void SetFoliageOrigin(UInstancedStaticMeshComponent* _Component, int32 _InstanceIndex);
	
	//Sweet spot system
	float ProcessSweetSpot(APlayerCharacter* _Player, const FVector& _HitLoc);
	

protected:
	virtual void BeginPlay() override;

	UPROPERTY()
	TObjectPtr<USceneComponent> DefaultRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Resource Node")
	TObjectPtr<UHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Resource Node")
	TObjectPtr<UHarvestableComponent> HarvestableComponent;

	//
	// Depletion
	//

	UPROPERTY(ReplicatedUsing = OnRep_Depleted, BlueprintReadOnly, Category = "Resource Node")
	bool bDepleted = false;

	// How long the spent node stays before it is destroyed. Long enough for a
	// tree to finish falling; a rock that just breaks apart wants far less.
	// Zero destroys it on the frame it empties.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Resource Node", meta = (ClampMin = "0.0"))
	float DespawnDelay = 6.0f;

	// How long after that before it comes back. Zero never returns.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Resource Node", meta = (ClampMin = "0.0"))
	float RespawnDelay = 300.0f;

	// Bound to the health component's OnDeath. Server side.
	//
	// Virtual so a subclass can work out what it needs from the attacker before
	// the flag that tells the other machines goes out — a tree needs the fall
	// direction in the same update as the depletion, or the clients are told to
	// play a fall they have no bearing for.
	UFUNCTION()
	virtual void HandleDeath(AActor* _Attacker);

	UFUNCTION()
	void OnRep_Depleted();

	// Everything a spent node does to itself, run on every machine. Subclasses
	// add what they show for it — a stump and a falling top, a smaller rock —
	// and should call Super.
	virtual void ApplyDepletedState();

	// For the Blueprint half of the same moment. Fires on every machine, after
	// ApplyDepletedState has run.
	UFUNCTION(BlueprintImplementableEvent, Category = "Resource Node", meta = (DisplayName = "On Depleted"))
	void BP_OnDepleted();

	// Books the return and destroys the actor. Server side, on the despawn
	// timer.
	void FinishDespawn();

	// Which painted instance this node stands in for, if any. Server side —
	// clients learn that an instance is suppressed from
	// AFoliageSuppressionState, never from here.
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> FoliageComponent;

	int32 FoliageInstanceIndex = INDEX_NONE;

	FTimerHandle DespawnTimer;
	
	//Sweet spot stuff
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sweet Spot")
	float StartingSweetSpotMultiplier = 1.5f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sweet Spot")
	float SweetSpotIncrement = 0.5f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sweet Spot")
	float MaxSweetSpotMulti = 0.f; //0 is no maximum
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sweet Spot")
	float SweetSpotRadius = 25.f;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sweet Spot")
	TObjectPtr<UDecalComponent> SweetSpotMarker;
	
	void RefreshSweetSpotForLastHit();
	
private:
	//Sweet spot stuff
	UPROPERTY(ReplicatedUsing = OnRep_SweetSpotChanged)
	bool hasSweetSpot = false;
	
	UPROPERTY(ReplicatedUsing = OnRep_SweetSpotChanged)
	//NetQuantize rounds components to nearest whole number
	//Saves bandwidth compared to regular FVector
	FVector_NetQuantize SweetSpotLoc; 
	
	UPROPERTY(ReplicatedUsing = OnRep_SweetSpotChanged)
	FVector_NetQuantizeNormal SweetSpotNorm;
	
	UPROPERTY(Replicated)
	int32 SweetSpotStreak = 0;
	
	UFUNCTION()
	void OnRep_SweetSpotChanged();
	
	bool TryChooseSweetSpot(APlayerCharacter* _Player, const FVector& _InitHitLoc, FVector& _SweetSpotLoc, FVector& _SweetSpotNorm);
	
	TWeakObjectPtr<APlayerCharacter> LastSweetSpotPlayer;
	FVector LastSweetSpotHitLoc = FVector::ZeroVector;
};
