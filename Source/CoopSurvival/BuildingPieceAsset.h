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

	// The actor hydration spawns for this piece, or null for the one named in
	// project settings.
	//
	// Almost every piece is a mesh with health and wants the default. A door is
	// not: it has to answer an interact, replicate whether it is open, and swing.
	// Soft for the same reason the deployable's is — the catalog names every
	// piece in the game and resolving it must not pull a Blueprint for each.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	TSoftClassPtr<class ABuildingPiece> ActorClassOverride;

	// Takes no part in the clearance test, in either direction: it is not
	// refused for landing inside another piece's box, and it never refuses a
	// piece that lands inside its own. For pieces whose position is fixed
	// entirely by a socket that takes one occupant, such as a lock passing
	// through a door, where the socket claim already rules out a second one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	bool bIgnoresClearance = false;

	// The outline this piece is tested by against other slabs, sized from
	// FootprintExtent. Set on floors and foundations. When both pieces in a
	// clearance test have one, the outlines are compared; when either does not,
	// the origin-in-box test against ClearanceExtent runs instead.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	EBuildFootprintShape FootprintShape = EBuildFootprintShape::None;

	// Origin to top face. The whole depth a free-placed piece has to give: it may
	// sink until the ground is MinExposedHeight from its top, and no further.
	//
	// Assumes the origin is the bottom face, which is the same assumption the
	// clearance box already makes by sitting at origin + ClearanceExtent.Z.
	//
	// On a piece with a Slope footprint this is also the rise, from the low edge
	// to the high one.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece|Free Placement", meta = (ClampMin = "1.0"))
	float PieceHeight = 400.0f;

	virtual void PostLoad() override;

	bool CanFreePlace() const { return bCanFreePlace; }

	bool CanSnap() const { return Mounts.Num() > 0; }

	bool HasFootprintShape() const { return FootprintShape != EBuildFootprintShape::None; }

	// The footprint's corners in world XY, pulled in toward the centre by
	// _Inset, under a piece placed at _Transform. Returns how many were
	// written, which is zero for a piece with no footprint shape.
	int32 GetFootprintPolygon(const FTransform& _Transform, float _Inset,
	                          FVector2D (&_OutPoints)[MaxFootprintPoints]) const;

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

	// Whether any tier has a gable mesh. Pieces without one are never asked
	// what shape they are.
	bool HasGableForm() const
	{
		for (const FBuildingTier& Tier : Tiers)
		{
			if (Tier.GableMesh != nullptr) { return true; }
		}
		return false;
	}

private:
	// The single-mount era, when a piece had one connector and an empty
	// AcceptedSockets was what marked a foundation. The _DEPRECATED suffix makes
	// the serializer load the old tag into this without ever writing it back
	// out; PostLoad turns it into the pair of fields above.
	UPROPERTY()
	FBuildMount Mount_DEPRECATED;
};
