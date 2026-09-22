// Fill out your copyright notice in the Description page of Project Settings.


#include "PlaceableItemData.h"

#include "PlacementComponent.h"
#include "PlayerCharacter.h"

void UPlaceableItemData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	if (UPlacementComponent* Placement = _User->GetPlacementComponent())
	{
		Placement->CommitPlacement();
	}
}
