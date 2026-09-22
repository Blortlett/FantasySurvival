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

	//
	// Ground. Both kinds sample the terrain under their own footprint and both
	// refuse to be put inside something that is already there, so the fields
	// that describe a placeable's shape live here rather than being authored
	// twice in two vocabularies.
	//

	// Half-extent of the footprint in XY, in the placeable's own frame.
	//
	// True geometry, unlike ClearanceExtent below, which is deliberately
	// undersized. The ground under this rectangle is what the thing has to stand
	// on, so a value smaller than the mesh samples ground the corners are not
	// really on.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable|Ground")
	FVector2D FootprintExtent = FVector2D(200.0, 200.0);

	// Steepest ground this will sit on, measured as the steepest rise between
	// any pair of footprint samples — the ground the thing actually stands on
	// rather than the one triangle under the crosshair.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable|Ground", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxGroundSlopeDegrees = 30.0f;

	// Half-extent of the box used to test whether this would land inside world
	// geometry or inside something already placed. Deliberately a little smaller
	// than the mesh, so things that legitimately touch are not rejected for it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable|Ground")
	FVector ClearanceExtent = FVector(140.0f, 140.0f, 20.0f);
};
