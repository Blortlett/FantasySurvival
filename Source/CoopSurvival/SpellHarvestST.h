// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpellHarvestST.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class USceneComponent;
class UHarvestingAttackData;

/**
 * The swing a harvesting spell puts in front of its caster: a mesh that sweeps
 * across SwingAngle over SwingDuration and then goes.
 *
 * Every machine plays the sweep itself from the moment the actor arrives. The
 * pivot is a child component, so movement replication would never have carried
 * it. Only the server traces for hits, and each node it lands on is harvested
 * once per swing through APlayerCharacter::HarvestNode, the same path a tool
 * takes. What the swing gathers and how hard it hits come from the
 * UHarvestingAttackData that spawned it.
 */
UCLASS()
class COOPSURVIVAL_API ASpellHarvestST : public AActor
{
	GENERATED_BODY()

public:
	ASpellHarvestST();

	// Hands the swing its tuning. Called by UHarvestingAttackData between the
	// deferred spawn and FinishSpawning, on the server.
	void InitialiseHarvest(const UHarvestingAttackData* _HarvestData);

	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SpellMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> SpellHitbox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SwingPivot;

	UPROPERTY(EditDefaultsOnly, Category = "Harvesting")
	float SwingDuration = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Harvesting")
	float SwingAngle = 90.f;

	//Yaw the sweep is centred on, relative to the pivot's starting rotation
	UPROPERTY(EditDefaultsOnly, Category = "Harvesting")
	float SwingCentreYaw = 115.f;

	// How far the hit trace runs forward from the hitbox, in centimetres
	// UPROPERTY(EditDefaultsOnly, Category = "Harvesting")
	// float TraceLength = 150.f;
	
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	
	void InitTreeSwing(const UHarvestingAttackData* _HarvestData, AActor* _Target);

private:
	// void PerformHitDetection();

	// Server only, and not replicated: clients only play the sweep
	UPROPERTY()
	TObjectPtr<const UHarvestingAttackData> HarvestData;

	float ElapsedTime = 0.f;

	FRotator StartingRotation;

	// What this swing has already harvested, so a node it passes through
	// several frames running is worked once
	TSet<TWeakObjectPtr<AActor>> HitActors;
	
	void FindTreesSpawnAxes();
	void PerformHarvestHit();
	bool IsTargetDepleted() const;
	
	UFUNCTION()
	void OnRep_AreaCheck();
	
	UPROPERTY(ReplicatedUsing = OnRep_AreaCheck)
	bool bAreaCheck = true;
	
	UPROPERTY()
	TObjectPtr<AActor> HarvestTarget;
	
	float TimeUntilNextHit = 0.f;
	float AxeHeight = 120.f;
};
