// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AttackTypeData.h"
#include "GameplayTagContainer.h"
#include "HarvestingAttackData.generated.h"

class ASpellHarvestST;
class APlayerCharacter;

/**
 * A spell that gathers: spawns a harvesting swing in front of the caster, and
 * holds what that swing does to the nodes it lands on.
 *
 * Gathering is tuned the way a tool's is, by Harvest.* tag, and goes through
 * the same node path on APlayerCharacter. A swing that lands is a harvest hit
 * and pays the caster. Every other spell only damages nodes and pays nothing
 * (see Docs/SpellHarvestingPlan.md).
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UHarvestingAttackData : public UAttackTypeData
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvesting")
	TSubclassOf<ASpellHarvestST> HarvestingActorClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvesting")
	float SpawnDistance = 150.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvesting")
	float SpawnHeightOffset = 0.f;

	// Taken off a node's health per landed swing, before the gather rate for
	// what was struck is applied. Each node is hit at most once per swing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvesting|Gathering")
	float HarvestDamage = 25.f;

	// Damage multiplier per material struck, keyed by the node's ResourceType,
	// as on UToolItemData. A wood spell lists Harvest.Wood at 1.0.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvesting|Gathering")
	TMap<FGameplayTag, float> GatherRates;

	// Applied to any material GatherRates does not name, including a node with
	// no ResourceType (a corpse). Zero by default, so a spell gathers only
	// what it lists.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvesting|Gathering",
		meta = (ClampMin = "0.0"))
	float DefaultGatherRate = 0.f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvesting|Gathering", meta = (ClampMin = "0.0"))
	float TargetRadius = 500.f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvesting|Gathering", meta = (ClampMin = "0.0"))
	float TargetForwardDistance = 500.f;

	// How fast this spell works the named material. Exact matches only.
	UFUNCTION(BlueprintPure, Category = "Harvesting|Gathering")
	float GetGatherRate(FGameplayTag _ResourceType) const;

	virtual void Execute(APlayerCharacter* _Caster, float _ChargeSeconds) override;
};
