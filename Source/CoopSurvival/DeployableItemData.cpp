// Fill out your copyright notice in the Description page of Project Settings.


#include "DeployableItemData.h"

#include "PlacementComponent.h"
#include "PlayerCharacter.h"

void UDeployableItemData::UsePrimary(APlayerCharacter* _User)
{
	if (!IsValid(_User)) { return; }

	if (UPlacementComponent* Placement = _User->GetPlacementComponent())
	{
		Placement->CommitPlacement();
	}
}
