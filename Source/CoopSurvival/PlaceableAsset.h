// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "PlaceableAsset.generated.h"

class UTexture2D;

/**
 * Anything the player puts into the world through the placement component.
 *
 * Two kinds descend from this and they differ only in data: a building piece
 * snaps to sockets and upgrades through tiers, a deployable free-places on a
 * surface and rides on whatever it was put on. Sharing a base is what lets one
 * ghost, one set of placement RPCs and one validation path serve both, rather
 * than the campfire growing a parallel copy of the building code.
 */
UCLASS(Abstract, BlueprintType)
class COOPSURVIVAL_API UPlaceableAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable")
	TSoftObjectPtr<UTexture2D> Icon;
};
