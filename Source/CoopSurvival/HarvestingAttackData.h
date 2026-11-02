// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AttackTypeData.h"
#include "HarvestingAttackData.generated.h"

/**
 * Responsible for harvesting settings and spawning the harvesting actor
 */

class ASpellHarvestST;
class APlayerCharacter;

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
	
	virtual void Execute(APlayerCharacter* _Caster, float _ChargeSeconds) override;
};
