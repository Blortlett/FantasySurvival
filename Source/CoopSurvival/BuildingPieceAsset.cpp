// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingPieceAsset.h"

void UBuildingPieceAsset::PostLoad()
{
	Super::PostLoad();

	// Already on the plural field, so there is nothing to bring across
	if (Mounts.Num() > 0) { return; }

	// A piece that accepted nothing was the free-placing kind; a piece that
	// accepted something becomes its own first mount. A newly created asset
	// lands in the first branch, which is the right default — a piece with no
	// mounts can only ever be put down on open ground.
	if (Mount_DEPRECATED.AcceptedSockets.IsEmpty())
	{
		bCanFreePlace = true;
	}
	else
	{
		Mounts.Add(Mount_DEPRECATED);
	}
}
