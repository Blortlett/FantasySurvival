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
 * mounts are authored once here and the tiers underneath only carry the mesh,
 * the material, the health and the price.
 *
 * Free placement and snapping are separate permissions rather than opposites. A
 * foundation is both: the first one goes down on open terrain and starts the
 * base's lattice, and every one after snaps to a neighbour's join socket. A wall
 * is only ever the second kind.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UBuildingPieceAsset : public UPlaceableAsset
{
	GENERATED_BODY()

public:
	// How the building plan groups this piece into a menu ring. A
	// Build.Category.* tag.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece", meta = (Categories = "Build.Category"))
	FGameplayTag Category;

	// Whether this piece may be put down on open terrain with no parent. True
	// for foundations and nothing else — it is what starts a base, and what
	// makes the piece count as standing on the ground for stability.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	bool bCanFreePlace = false;

	// Every connector this piece can attach by.
	//
	// Plural because which one is used depends on the direction of approach. A
	// wall has one, at its bottom edge. A square foundation has four, one per
	// edge, and the solve picks whichever puts the piece nearest where the
	// player is pointing.
	//
	// **A join mount carries the yaw of the socket it will mate with**, which
	// for an edge-to-edge join is the yaw of the *opposite* edge: the mount on
	// the west edge carries the east socket's yaw. Get that backwards and the
	// piece lands on top of the one it attached to.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	TArray<FBuildMount> Mounts;

	// What this piece offers the next one. Positions are local, so a wall
	// authored once works at any base orientation.
	//
	// Several sockets may share a position when they differ in type — a
	// foundation edge offers one socket for the wall that stands on it and
	// another for the foundation that joins to it, and the two are claimed
	// independently.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	TArray<FBuildSocket> Sockets;

	// Index 0 is what the building plan places; the hammer walks up from there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	TArray<FBuildingTier> Tiers;

	// Steepest ground a free-placed piece will sit on. Ignored by a piece that
	// snapped, which takes its height from the socket — that is why a base steps
	// up a slope in flat jumps rather than following it.
	//
	// Measured as the steepest rise between any pair of footprint samples, so it
	// is the steepness of the ground the piece actually stands on rather than of
	// the one triangle under the crosshair. It is a game-feel cap on where bases
	// belong and not a geometric one: whether the piece is tall enough to bridge
	// the ground is already answered by the support window.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece|Free Placement", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxGroundSlopeDegrees = 30.0f;

	// Half-extent of the piece's bottom face in XY, in the piece's own frame.
	//
	// True geometry, unlike ClearanceExtent, which is deliberately undersized.
	// The ground under this rectangle is what the piece has to cover, so a value
	// smaller than the mesh samples ground the corners are not really standing
	// on and lets them float.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece|Free Placement")
	FVector2D FootprintExtent = FVector2D(200.0, 200.0);

	// Origin to top face. The whole depth a free-placed piece has to give: it may
	// sink until the ground is MinExposedHeight from its top, and no further.
	//
	// Assumes the origin is the bottom face, which is the same assumption the
	// clearance box already makes by sitting at origin + ClearanceExtent.Z.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece|Free Placement", meta = (ClampMin = "1.0"))
	float PieceHeight = 400.0f;

	// Half-extent of the box used to test whether a free-placed piece would sit
	// inside world geometry. Deliberately a little smaller than the mesh, so
	// pieces that legitimately touch terrain are not rejected for it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	FVector ClearanceExtent = FVector(140.0f, 140.0f, 20.0f);

	virtual void PostLoad() override;

	bool CanFreePlace() const { return bCanFreePlace; }

	bool CanSnap() const { return Mounts.Num() > 0; }

	int32 GetNumMounts() const { return Mounts.Num(); }

	const FBuildMount* GetMount(int32 _MountIndex) const
	{
		return Mounts.IsValidIndex(_MountIndex) ? &Mounts[_MountIndex] : nullptr;
	}

	// Whether one named mount will attach to a socket of the given type
	bool MountAcceptsSocket(int32 _MountIndex, const FGameplayTag& _SocketType) const
	{
		const FBuildMount* Mount = GetMount(_MountIndex);
		return Mount != nullptr && Mount->AcceptedSockets.HasTag(_SocketType);
	}

	// Null for a tier index this piece does not have
	const FBuildingTier* GetTier(int32 _TierIndex) const
	{
		return Tiers.IsValidIndex(_TierIndex) ? &Tiers[_TierIndex] : nullptr;
	}

	int32 GetNumTiers() const { return Tiers.Num(); }

private:
	// The single-mount era, when a piece had one connector and an empty
	// AcceptedSockets was what marked a foundation. The _DEPRECATED suffix makes
	// the serializer load the old tag into this without ever writing it back
	// out; PostLoad turns it into the pair of fields above.
	UPROPERTY()
	FBuildMount Mount_DEPRECATED;
};
