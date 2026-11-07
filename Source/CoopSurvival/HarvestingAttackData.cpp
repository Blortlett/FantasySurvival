// Fill out your copyright notice in the Description page of Project Settings.


#include "HarvestingAttackData.h"
#include "SpellHarvestST.h"
#include "PlayerCharacter.h"
#include "Engine/World.h"


float UHarvestingAttackData::GetGatherRate(FGameplayTag _ResourceType) const
{
	if (_ResourceType.IsValid())
	{
		if (const float* Rate = GatherRates.Find(_ResourceType))
		{
			return FMath::Max(0.0f, *Rate);
		}
	}

	return DefaultGatherRate;
}

void UHarvestingAttackData::Execute(APlayerCharacter* _Caster, float _ChargeSeconds)
{
	if (!IsValid(_Caster))
	{
		return;
	}

	if (!HarvestingActorClass)
	{
		return;
	}

	if (!_Caster->HasAuthority())
	{
		return;
	}

	UWorld* World = _Caster->GetWorld();
	if (!IsValid(World)) { return; }

	const FVector SpawnLocation =
		_Caster->GetActorLocation() +
		(_Caster->GetActorForwardVector() * SpawnDistance) +
		FVector(0.f, 0.f, SpawnHeightOffset);

	const FTransform SpawnTransform(_Caster->GetActorRotation(), SpawnLocation);

	// Deferred so the swing has its tuning before BeginPlay and its first tick
	ASpellHarvestST* HarvestSpell = World->SpawnActorDeferred<ASpellHarvestST>(
		HarvestingActorClass,
		SpawnTransform,
		/*Owner=*/ _Caster,
		/*Instigator=*/ _Caster,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

	if (!IsValid(HarvestSpell)) { return; }

	HarvestSpell->InitialiseHarvest(this);
	HarvestSpell->FinishSpawning(SpawnTransform);
}
