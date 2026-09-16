// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "PlaceableAsset.h"
#include "BuildingTypes.h"

#include "BuildingPieceAsset.generated.h"

/**
 * One shape of building piece — a square foundation, a wall, a floor — across
 * every tier it can be built in.
 *
 * One asset per shape rather than per shape-and-tier. The geometry does not
 * change when a wall is upgraded from twig to stone, so the sockets and the
 * mount are authored once here and the tiers underneath only carry the mesh,
 * the material, the health and the price.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UBuildingPieceAsset : public UPlaceableAsset
{
	GENERATED_BODY()

public:
	// How the building plan groups this piece for cycling. A Build.Category.*
	// tag.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece", meta = (Categories = "Build.Category"))
	FGameplayTag Category;

	// Where this piece attaches, and to what. An empty AcceptedSockets makes it
	// rooted — see IsRooted.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	FBuildMount Mount;

	// What this piece offers the next one. Positions are local, so a wall
	// authored once works at any base orientation.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	TArray<FBuildSocket> Sockets;

	// Index 0 is what the building plan places; the hammer walks up from there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	TArray<FBuildingTier> Tiers;

	// Steepest ground a rooted piece will sit on. Ignored by pieces that snap,
	// since their transform comes from a socket rather than the terrain.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxGroundSlopeDegrees = 30.0f;

	// Half-extent of the box used to test whether the piece would be placed
	// inside world geometry. Deliberately a little smaller than the mesh, so
	// pieces that legitimately touch terrain are not rejected for it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	FVector ClearanceExtent = FVector(140.0f, 140.0f, 20.0f);

	// A rooted piece free-places on terrain at any position and any yaw and is
	// where a base's lattice comes from. Everything else derives its transform
	// from the socket it lands on, so a base can face any direction without a
	// world grid existing anywhere.
	bool IsRooted() const { return Mount.AcceptedSockets.IsEmpty(); }

	// Null for a tier index this piece does not have
	const FBuildingTier* GetTier(int32 _TierIndex) const
	{
		return Tiers.IsValidIndex(_TierIndex) ? &Tiers[_TierIndex] : nullptr;
	}

	int32 GetNumTiers() const { return Tiers.Num(); }

	// Whether this piece's mount will attach to a socket of the given type
	bool AcceptsSocket(const FGameplayTag& _SocketType) const
	{
		return Mount.AcceptedSockets.HasTag(_SocketType);
	}
};
