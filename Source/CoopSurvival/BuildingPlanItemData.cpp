// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingPlanItemData.h"

#include "PlacementComponent.h"
#include "PlayerCharacter.h"

void UBuildingPlanItemData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	if (UPlacementComponent* Placement = _User->GetPlacementComponent())
	{
		Placement->CommitPlacement();
	}
}
