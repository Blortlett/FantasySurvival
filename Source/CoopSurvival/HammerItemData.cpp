// Fill out your copyright notice in the Description page of Project Settings.


#include "HammerItemData.h"

#include "PlacementComponent.h"
#include "PlayerCharacter.h"

void UHammerItemData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	if (UPlacementComponent* Placement = _User->GetPlacementComponent())
	{
		Placement->UpgradeTarget(Reach);
	}
}
