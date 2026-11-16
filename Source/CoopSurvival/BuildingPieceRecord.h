// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BuildingTypes.h"

class ABuildingPiece;

/**
 * One edge of the adjacency graph, with what it costs to lean on.
 *
 * The loss is resolved once, when the edge is made and the socket that formed
 * it is still in hand, so a stability walk is a flat subtraction with no asset
 * lookups in its inner loop. It is stored per direction because the two
 * directions genuinely differ: a socket-to-mount edge carries one way only,
 * while two sockets that came to rest against each other carry both.
 */
struct FBuildNeighbour
{
	uint32 PieceId = InvalidPieceId;

	// What this piece loses drawing support *from* that neighbour
	uint8 SupportLoss = BlockedSupport;

	bool operator==(const FBuildNeighbour& _Other) const { return PieceId == _Other.PieceId; }
	bool operator==(uint32 _PieceId) const { return PieceId == _PieceId; }
};

/**
 * What a placed building piece actually is.
 *
 * Deliberately not a UObject and deliberately not reflected. A populated map is
 * tens of thousands of these, and the whole point of the record tier is that
 * none of them are visible to the garbage collector, none of them are traversed
 * by a reachability pass, and a chunk's worth of them sits contiguously in
 * memory. `ABuildingPiece` is a view onto one of these, spawned only where a
 * player can see it; the record is what the piece *is*.
 *
 * A piece stores where it hangs, never where it is. A snapped piece knows its
 * parent and which of that parent's sockets it took, and the world transform is
 * solved from there. That makes saves exactly reproducible, keeps the record
 * small, and — because the placement RPC names a parent and a socket rather than
 * a transform — leaves a cheating client no field to put a number into.
 */
struct FBuildingPieceRecord
{
	// Server-allocated and never reused within a session
	uint32 PieceId = InvalidPieceId;

	// Index into the UBuildingCatalog, not a pointer
	uint16 AssetIndex = 0;

	// Which rung of the asset's upgrade chain this is built in
	uint8 Tier = 0;

	// How well held up this piece is, from GroundStability down to nothing.
	// Recomputed on place and on destroy, never ticked.
	uint8 Stability = 0;

	// Whole hitpoints. The asset clamps MaxHealth to what this holds.
	uint16 Health = 0;

	// The piece this one hangs off, which of its sockets was taken, and which of
	// this piece's own mounts took it. InvalidPieceId means free-placed, and the
	// two root fields below apply instead.
	//
	// The mount index matters because a piece with several connectors lands
	// somewhere different depending on which one was used, so the transform
	// cannot be re-derived from the parent and socket alone.
	uint32 ParentId = InvalidPieceId;
	int32 ParentSocket = INDEX_NONE;
	int32 MountIndex = INDEX_NONE;

	// Rooted pieces only — a foundation's freely chosen spot on the terrain.
	// Every other piece leaves these at their defaults.
	FVector RootLocation = FVector::ZeroVector;
	float RootYaw = 0.0f;

	// Who placed it, by APlayerState::GetPlayerId. Drives the per-player piece
	// budget, and build privilege once tool cupboards exist.
	int32 OwnerPlayerId = INDEX_NONE;

	// Pieces this one is structurally attached to. Symmetric: a piece removing
	// itself clears its id from each of these too, because a one-sided edge is
	// a stability walk into something that no longer exists.
	//
	// Inline because a piece has a handful of neighbours and a hundred thousand
	// separate heap allocations is not a thing worth doing.
	TArray<FBuildNeighbour, TInlineAllocator<6>> Neighbours;

	//
	// Runtime caches. None is saved; all are derivable from the fields above
	// and are rebuilt on load.
	//

	// Solved from the parent chain at placement, then kept, so that reading a
	// piece's position does not walk to the foundation every time.
	FTransform WorldTransform = FTransform::Identity;

	// Whether the piece shows its gable mesh, and which way round. Solved from
	// the roofs and walls around it whenever one of them is placed or removed.
	EBuildPieceShape Shape = EBuildPieceShape::Full;

	// Null whenever the piece is out of hydration range, which is an ordinary
	// state rather than an error.
	TWeakObjectPtr<ABuildingPiece> LiveActor;

	float GetHealth() const { return static_cast<float>(Health); }

	void SetHealth(float _Health)
	{
		Health = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(_Health), 0, 65535));
	}

	bool IsRooted() const { return ParentId == InvalidPieceId; }
};

/**
 * What a placed deployable actually is.
 *
 * The same idea as FBuildingPieceRecord and deliberately much smaller. A
 * deployable carries no load, offers no sockets, upgrades through no tiers and
 * has no neighbours; it stands where it was put and rides whatever it was put
 * on.
 *
 * The id is drawn from the same allocator as the pieces'. That shared numbering
 * is what lets ParentPieceId below name a floor without a discriminator on every
 * cross-reference, and the first place such a discriminator gets forgotten is
 * the one that leaves a bed hovering over a hole.
 *
 * Unlike a piece, this one always has its actor. See UDeployableComponent for
 * why deployables are not dehydrated.
 */
struct FDeployableRecord
{
	uint32 DeployableId = InvalidPieceId;

	// Index into UBuildingCatalog::Deployables, not a pointer
	uint16 CatalogIndex = 0;

	uint16 Health = 0;

	// Where it stands. Stored rather than derived: there is no parent socket to
	// re-solve it from, and a deployable put on bare ground has nothing to hang
	// off at all.
	FTransform WorldTransform = FTransform::Identity;

	// The building piece it is standing on, or InvalidPieceId on open ground.
	// Written at placement so that destroying the floor can find its riders.
	uint32 ParentPieceId = InvalidPieceId;

	int32 OwnerPlayerId = INDEX_NONE;

	TWeakObjectPtr<AActor> LiveActor;

	float GetHealth() const { return static_cast<float>(Health); }

	void SetHealth(float _Health)
	{
		Health = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(_Health), 0, 65535));
	}
};

/**
 * One end of a structural connection — a socket a piece offers, or the mount it
 * hangs by.
 *
 * The subsystem hashes these by world position. Two pieces with connection
 * points at the same spot are attached, and a socket is occupied when some
 * piece's mount is sitting on it. Both answers have to work for pieces that
 * have no actor, which is why this is a record-level index rather than a
 * physics query.
 */
struct FBuildConnection
{
	uint32 PieceId = InvalidPieceId;

	// INDEX_NONE marks the piece's own mount rather than one of its sockets
	int32 SocketIndex = INDEX_NONE;

	bool IsMount() const { return SocketIndex == INDEX_NONE; }

	bool operator==(const FBuildConnection& _Other) const
	{
		return PieceId == _Other.PieceId && SocketIndex == _Other.SocketIndex;
	}
};
