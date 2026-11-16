// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BuildingPieceRecord.h"

#include "BuildingSubsystem.generated.h"

class ABuildingPiece;
class ABuildRestrictionVolume;
class APlayerState;
class AWardStone;
class UBuildingCatalog;
class UDeployableAsset;
class UBuildingPieceAsset;
class UPlaceableAsset;
class UWorkbenchComponent;

/**
 * The server's record of every building piece on the map.
 *
 * Authoritative, server-only and unreplicated. Clients learn about building
 * through the actors they are sent, never through this — a client that could
 * read the whole map's base layout would be a wallhack with extra steps.
 *
 * Everything is held resident. A record is around eighty bytes and a populated
 * map is a hundred thousand of them, so the server's view of the world is never
 * partial: the adjacency graph is always complete, and a piece placed at the far
 * edge of a player's hydration radius still computes its neighbours against
 * every piece that is really there. What the chunk index below decides is only
 * which records get an *actor*, which is the one genuinely bounded resource.
 *
 * Three indexes over the same records:
 *
 * - **Records** by id. The id is what everything else refers to, because an id
 *   survives a piece being dehydrated, saved, loaded, and destroyed, and a
 *   pointer survives none of those.
 * - **Connections** by quantised world position. Answers "is this socket free"
 *   and "what is this piece attached to" without a physics query, which matters
 *   because physics can only see pieces that currently have actors.
 * - **Chunks** by cell. Drives hydration and, later, which part of the save file
 *   a piece belongs in.
 */
UCLASS()
class COOPSURVIVAL_API UBuildingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& _Collection) override;
	virtual void OnWorldBeginPlay(UWorld& _World) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type _WorldType) const override;

	// Null until the catalog named in UBuildingSettings has loaded
	UBuildingCatalog* GetCatalog() const { return Catalog; }

	UBuildingPieceAsset* GetAsset(int32 _AssetIndex) const;

	UDeployableAsset* GetDeployableAsset(int32 _CatalogIndex) const;

	//
	// Queries. Safe to call anywhere; on a client they simply find nothing.
	//

	const FBuildingPieceRecord* FindRecord(uint32 _PieceId) const { return Records.Find(_PieceId); }

	// Where one of a placed piece's sockets sits in the world
	bool GetSocketWorldTransform(uint32 _PieceId, int32 _SocketIndex, FTransform& _OutTransform) const;

	// The transform a piece of the given asset would take if it attached to
	// that socket by that mount. This is the only place a snapped transform is
	// ever produced, on the server and on the client's ghost alike, so the two
	// cannot disagree.
	bool SolveAttachedTransform(const UBuildingPieceAsset* _Asset, int32 _MountIndex, uint32 _ParentId,
	                            int32 _SocketIndex, FTransform& _OutTransform) const;

	// Whether a piece of this asset, put down at this transform, would land
	// inside a piece that is already standing.
	//
	// The socket lattice decides where a piece *may* go and knows nothing about
	// what is already there, so a socket whose piece would come to rest in an
	// occupied cell is refused here instead. Asked on the server before a piece
	// is committed and on the client while the ghost is drawn, for the same
	// reason SolveAttachedTransform is: the two must not be able to disagree
	// about what is buildable.
	//
	// The piece being attached to is excluded, since attaching to something is
	// deliberately touching it.
	bool WouldOverlapPlacedPiece(const UBuildingPieceAsset* _Asset, const FTransform& _Transform,
	                             const ABuildingPiece* _IgnorePiece) const;

	// The ground under a free-placed piece's footprint, and the range of heights
	// it may sit at.
	//
	// _Centre is the point the footprint is laid out around; only its XY is
	// binding, the Z being a reference the downward probes start above. That
	// matters on the server, where the Z arrives already buried by however far
	// the player sank the piece.
	//
	// Here beside WouldOverlapPlacedPiece, and for the reason given there: the
	// ghost asks it every frame and the commit asks it again, and the two must
	// not be able to disagree about what is buildable.
	//
	// _Probe decides what a column may accept above that reference Z. A
	// placement the player aims at a surface passes AimedSurface, so the floor
	// over their head is not mistaken for the foundation under their crosshair;
	// a placement dialled to a depth keeps the full span, which is the only way
	// a sunk origin finds the terrain it is buried in.
	FFootprintSupport SampleFootprintSupport(const UPlaceableAsset* _Asset, const FVector& _Centre, float _Yaw,
	                                         EPlaceableSurface _Surfaces, const AActor* _IgnoreActor,
	                                         EFootprintProbe _Probe = EFootprintProbe::FullSpan) const;

	// Fills the depth window on a support the sampler has already produced.
	//
	// Separate because only a free-placing building piece has a window: it is the
	// range of heights at which a tall block both covers its own bottom face and
	// keeps its top face clear. A deployable rests on GroundMaxZ and has no
	// vertical freedom for a window to describe.
	void FillDepthWindow(FFootprintSupport& _Support, const UBuildingPieceAsset* _Piece) const;

	// Whether a named socket already has a piece hanging off it.
	//
	// Asked of the socket rather than of the point it sits at. Several sockets
	// share a position where a foundation edge offers one connector for the wall
	// that stands on it and another for the foundation that joins to it, and
	// those have to be claimable independently.
	bool IsSocketClaimed(uint32 _ParentId, int32 _SocketIndex) const;

	// Which piece is hanging off that socket, or InvalidPieceId if it is free.
	//
	// The same table IsSocketClaimed reads, answering the other question about
	// it. A door finds the lock bolted to it this way: the lock is simply the
	// piece occupying the door's lock socket, and who placed it is already on
	// that piece's record.
	uint32 GetSocketOccupant(uint32 _ParentId, int32 _SocketIndex) const;

	// How many pieces a player currently has standing, for the budget check
	int32 CountPiecesOwnedBy(int32 _PlayerId) const;

	//
	// Ward stones. Kept on every machine: a client answers privilege for its own
	// ghost and HUD from the same registry, against the stones it has been told
	// it is on.
	//

	void RegisterWardStone(AWardStone* _Stone);
	void UnregisterWardStone(AWardStone* _Stone);

	// Every live stone
	TArray<AWardStone*> GetWardStones() const;

	// Restriction volumes, kept on every machine for the same reason
	void RegisterRestrictionVolume(ABuildRestrictionVolume* _Volume);
	void UnregisterRestrictionVolume(ABuildRestrictionVolume* _Volume);

	// Blocked inside any restriction volume, or if any stone covering the point
	// does not list the player
	EBuildPrivilege GetBuildPrivilege(const APlayerState* _Player, const FVector& _Location) const;

	// Whether a ward stone put down here would claim ground overlapping a stone
	// the player is not on
	bool IsWardPlacementBlocked(const APlayerState* _Player, const FVector& _Location) const;

	//
	// Workbenches. Kept on every machine: the server refuses crafts from the
	// registry, and the owning client dims its crafting menu from the same one.
	//

	void RegisterWorkbench(UWorkbenchComponent* _Workbench);
	void UnregisterWorkbench(UWorkbenchComponent* _Workbench);

	// The highest level among the workbenches whose range covers the point, or 0
	// when none does
	int32 GetWorkbenchLevelAt(const FVector& _Location) const;

	//
	// Mutations. Server only — each early-outs without authority.
	//

	// InvalidPieceId if the placement was refused
	uint32 PlaceRooted(int32 _AssetIndex, const FVector& _Location, float _Yaw, int32 _OwnerPlayerId);

	// Spawns a deployable and records it. InvalidPieceId if the catalog entry is
	// missing or its actor class will not load.
	uint32 PlaceDeployable(int32 _CatalogIndex, const FTransform& _Transform, uint32 _ParentPieceId,
	                       int32 _OwnerPlayerId);

	void RemoveDeployable(uint32 _DeployableId);

	// Write-through from a deployable actor's health component. A deployable is
	// never dehydrated, so unlike SetRecordHealth below this keeps the record
	// honest for the save path rather than for the actor coming back.
	void SetDeployableRecordHealth(uint32 _DeployableId, float _Health);

	const FDeployableRecord* FindDeployable(uint32 _DeployableId) const { return Deployables.Find(_DeployableId); }
	uint32 PlaceAttached(int32 _AssetIndex, uint32 _ParentId, int32 _SocketIndex, int32 _MountIndex,
	                     int32 _OwnerPlayerId);

	bool UpgradePiece(uint32 _PieceId, int32 _NewTier);

	// Takes damage off the record, and destroys the piece when it runs out.
	// Routed through here rather than the actor's health component so that a
	// piece's health survives being dehydrated.
	void DamagePiece(uint32 _PieceId, float _Damage);

	void RemovePiece(uint32 _PieceId);

	// Write-through from a hydrated actor's health component, so a piece
	// damaged and then dehydrated does not come back repaired
	void SetRecordHealth(uint32 _PieceId, float _Health);

	// A piece's actor is going away — through dehydration, destruction, level
	// unload or travel. Clears the record's cache without touching the record.
	void NotifyPieceActorEnded(uint32 _PieceId, const ABuildingPiece* _Actor);

	//
	// Hydration
	//

	// Spawns and despawns actors so that exactly the pieces near a player have
	// one. Driven on a timer rather than per frame.
	void UpdateHydration();

	FIntPoint ChunkCoordFor(const FVector& _WorldLocation) const;

protected:
	// A flat list rather than an index, since a map holds a few hundred stones at
	// most
	TArray<TWeakObjectPtr<AWardStone>> WardStones;

	// One per monument, so a handful per map
	TArray<TWeakObjectPtr<ABuildRestrictionVolume>> RestrictionVolumes;

	// A flat list for the same reason as WardStones: a few hundred at most, and
	// only read when a craft is requested or while a crafting menu is open
	TArray<TWeakObjectPtr<UWorkbenchComponent>> Workbenches;

	// Records by id. Not a UPROPERTY: the whole point is that these are not
	// UObjects and the collector never walks them.
	TMap<uint32, FBuildingPieceRecord> Records;

	// Connection points by quantised world position. Cell size is deliberately
	// larger than the merge tolerance, so a three-cell scan around a query
	// covers every point that could match.
	TMultiMap<FIntVector, FBuildConnection> ConnectionGrid;

	// Which pieces sit in which chunk
	TMap<FIntPoint, TSet<uint32>> ChunkPieces;

	// Deployables by id, on the same numbering as the pieces. Always hydrated,
	// so unlike ChunkPieces the index below exists for the save path rather than
	// for spawning.
	TMap<uint32, FDeployableRecord> Deployables;

	TMap<FIntPoint, TSet<uint32>> ChunkDeployables;

	// Chunks that currently have their actors spawned
	TSet<FIntPoint> HydratedChunks;

	// Running tally behind CountPiecesOwnedBy, maintained on place and remove
	TMap<int32, int32> PieceCountByOwner;

	// Which piece is hanging off which socket, keyed on the owning piece and
	// the socket index packed together. Exact rather than positional: occupancy
	// is a fact about a named socket, and answering it by distance would make
	// correctness depend on a tolerance.
	TMap<uint64, uint32> SocketClaims;

	static uint64 MakeSocketKey(uint32 _PieceId, int32 _SocketIndex)
	{
		return (static_cast<uint64>(_PieceId) << 32) | static_cast<uint32>(_SocketIndex);
	}

	UPROPERTY()
	TObjectPtr<UBuildingCatalog> Catalog;

	UPROPERTY()
	TSubclassOf<ABuildingPiece> PieceActorClass;

	uint32 NextPieceId = 1;

	FTimerHandle HydrationTimer;

	// Pieces found to be unsupported, waiting their turn to come down. Paced so
	// that a large collapse costs a little each step rather than a frame, and so
	// that it reads as falling rather than vanishing.
	TArray<uint32> CollapseQueue;
	TSet<uint32> CollapseQueued;
	FTimerHandle CollapseTimer;

	//
	// Internals
	//

	// Shared tail of both placement paths: writes the record, indexes it, links
	// its neighbours and hydrates it if it landed somewhere visible.
	uint32 CommitPiece(FBuildingPieceRecord&& _Record);

	FIntVector QuantisePoint(const FVector& _WorldLocation) const;

	bool HasAuthority() const;

	// Where one end of a connection sits in the world, whether it is a socket
	// or the piece's own mount
	bool GetConnectionWorldLocation(const FBuildConnection& _Connection, FVector& _OutLocation) const;

	// Ground support is a property of the *asset*, not of whether the record
	// currently has a parent. A wall orphaned by its foundation being blown out
	// is not thereby standing on the ground.
	bool IsGroundSupported(const FBuildingPieceRecord& _Record) const;

	// Every connection point a piece offers or consumes, in world space.
	// SocketIndex of INDEX_NONE is the mount.
	void GatherConnectionPoints(const FBuildingPieceRecord& _Record,
	                            TArray<TPair<FBuildConnection, FVector>>& _OutPoints) const;

	void IndexConnections(const FBuildingPieceRecord& _Record);
	void UnindexConnections(const FBuildingPieceRecord& _Record);

	// Finds every piece with a connection point coincident with one of this
	// piece's, and links both directions
	void LinkNeighbours(FBuildingPieceRecord& _Record);
	void UnlinkNeighbours(FBuildingPieceRecord& _Record);

	// What a piece loses drawing support through one connection point. A mount
	// carries nothing, being the hanging end of the joint.
	uint8 GetConnectionSupportLoss(const FBuildConnection& _Connection) const;

	// Whether two coincident connection points form a joint at all. A wall top
	// offers a socket for a floor, another for a roof and another for the next
	// wall, all at one point, and a roof standing there is joined only by the
	// one it could have mounted to. Without this the cheapest socket at a point
	// would carry every piece that touches it.
	bool CanConnectionsJoin(const FBuildConnection& _A, const FBuildConnection& _B) const;

	// Every indexed connection within the merge tolerance of a world point,
	// stale entries skipped
	void FindConnectionsAt(const FVector& _WorldLocation, TArray<FBuildConnection>& _OutConnections) const;

	// Which mesh a piece with a gable form should show, from what is standing
	// around it now. Full when a cancelling socket on its top is occupied, or
	// when no roof's gable socket sits at its base, or when two roofs there
	// rise opposite ways.
	EBuildPieceShape SolveShape(const FBuildingPieceRecord& _Record) const;

	// Solves one piece's shape and, if it changed, writes it to the record and
	// the live actor
	void RefreshShape(uint32 _PieceId);

	// The pieces with a gable form that share a connection point with this
	// one: the walls a roof's gable sockets sit on, the wall a new wall is
	// stacked on. Asked before the piece is unindexed on the remove path.
	void GatherShapeNeighbours(const FBuildingPieceRecord& _Record, TArray<uint32>& _OutPieceIds) const;

	// What _To loses drawing support from _From, read off the edge _To keeps
	uint8 GetEdgeLoss(uint32 _From, uint32 _To) const;

	// Records the edge on one side, keeping the cheapest joint where two pieces
	// meet at more than one point
	static void LinkOneWay(FBuildingPieceRecord& _Record, uint32 _NeighbourId, uint8 _Loss);

	// Place path. A new piece can only ever raise what is around it, so the walk
	// is monotone and dies out in a hop or two.
	void PropagateStabilityGain(const TArray<uint32>& _Seeds);

	// Destroy path. Stability falls, and a neighbour's cached value may have been
	// derived through the piece that just went, so it cannot be relaxed in place
	// without counting itself back down one step at a time. Instead: invalidate
	// everything that could have leaned on the removed piece, re-seed from the
	// boundary that did not, and relax inward through a bucket queue.
	//
	// _FormerNeighbours carries the loss in the direction the removed piece held
	// each of them up, which is what decides whether they depended on it.
	void RebuildStabilityAfterRemoval(const TArray<FBuildNeighbour>& _FormerNeighbours,
	                                  uint8 _RemovedStability);

	// Anything below MinStability is not standing. Queued rather than destroyed
	// on the spot, because the walk that found it is still reading the graph.
	void QueueCollapse(uint32 _PieceId);

	void DrainCollapseQueue();

	void HydratePiece(FBuildingPieceRecord& _Record);
	void DehydratePiece(FBuildingPieceRecord& _Record);

	void HydrateChunk(const FIntPoint& _Chunk);
	void DehydrateChunk(const FIntPoint& _Chunk);
};
