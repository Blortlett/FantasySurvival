// Fill out your copyright notice in the Description page of Project Settings.


#include "HarvestingAttackData.h"
#include "SpellHarvestST.h"
#include "PlayerCharacter.h"
#include "Engine/World.h"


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

	const FVector SpawnLocation =
		_Caster->GetActorLocation() +
		(_Caster->GetActorForwardVector() * SpawnDistance) +
		FVector(0.f, 0.f, SpawnHeightOffset);

	const FRotator SpawnRotation = _Caster->GetActorRotation();

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = _Caster;
	SpawnParams.Instigator = _Caster;

	ASpellHarvestST* HarvestSpell =
		_Caster->GetWorld()->SpawnActor<ASpellHarvestST>(
			HarvestingActorClass,
			SpawnLocation,
			SpawnRotation,
			SpawnParams
		);
}