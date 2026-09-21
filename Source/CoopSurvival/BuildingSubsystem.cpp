// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingSubsystem.h"

#include "BuildingCatalog.h"
#include "BuildingPiece.h"
#include "BuildingPieceAsset.h"
#include "BuildingSettings.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

namespace
{
	// Connection points are bucketed at this size. Larger than the merge
	// tolerance on purpose: a three-cell scan around a query then covers every
	// point that could possibly match, so no pair is missed by falling either
	// side of a cell boundary.
	constexpr float ConnectionCellSize = 25.0f;

	// A support level this high means nothing reaches the ground from here
	constexpr uint8 UnsupportedLevel = 255;

	// Ceiling on relaxation steps. Raising a support level can chase itself
	// around a cycle, so the walk is bounded rather than trusted to settle.
	constexpr int32 MaxSupportRelaxations = 20000;

	// Whether a point lies within a box centred on a transform's origin and
	// turned with it
	bool IsPointInBox(const FVector& _Point, const FTransform& _BoxTransform, const FVector& _HalfExtent)
	{
		const FVector Local = _BoxTransform.InverseTransformPosition(_Point);

		return FMath::Abs(Local.X) <= _HalfExtent.X
			&& FMath::Abs(Local.Y) <= _HalfExtent.Y
			&& FMath::Abs(Local.Z) <= _HalfExtent.Z;
	}
}

void UBuildingSubsystem::Initialize(FSubsystemCollectionBase& _Collection)
{
	Super::Initialize(_Collection);

	const UBuildingSettings& Settings = UBuildingSettings::Get();

	Catalog = Cast<UBuildingCatalog>(Settings.Catalog.TryLoad());
	if (Catalog == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UBuildingSubsystem: no building catalog set in Project Settings > Game > Building. ")
			TEXT("Nothing can be placed until one is assigned."));
	}

	PieceActorClass = Settings.PieceActorClass.LoadSynchronous();
	if (PieceActorClass == nullptr)
	{
		PieceActorClass = ABuildingPiece::StaticClass();
	}
}

void UBuildingSubsystem::OnWorldBeginPlay(UWorld& _World)
{
	Super::OnWorldBeginPlay(_World);

	if (!HasAuthority()) { return; }

	const UBuildingSettings& Settings = UBuildingSettings::Get();

	_World.GetTimerManager().SetTimer(
		HydrationTimer, this, &UBuildingSubsystem::UpdateHydration,
		Settings.HydrationInterval, true);
}

void UBuildingSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HydrationTimer);
	}

	Records.Empty();
	ConnectionGrid.Empty();
	ChunkPieces.Empty();
	HydratedChunks.Empty();
	PieceCountByOwner.Empty();
	SocketClaims.Empty();

	Super::Deinitialize();
}

bool UBuildingSubsystem::DoesSupportWorldType(const EWorldType::Type _WorldType) const
{
	return _WorldType == EWorldType::Game || _WorldType == EWorldType::PIE;
}

bool UBuildingSubsystem::HasAuthority() const
{
	const UWorld* World = GetWorld();
	return World != nullptr && World->GetNetMode() != NM_Client;
}

UBuildingPieceAsset* UBuildingSubsystem::GetAsset(int32 _AssetIndex) const
{
	return Catalog != nullptr ? Catalog->Get(_AssetIndex) : nullptr;
}

//
// Geometry
//

bool UBuildingSubsystem::GetSocketWorldTransform(uint32 _PieceId, int32 _SocketIndex, FTransform& _OutTransform) const
{
	const FBuildingPieceRecord* Record = Records.Find(_PieceId);
	if (Record == nullptr) { return false; }

	const UBuildingPieceAsset* Asset = GetAsset(Record->AssetIndex);
	if (Asset == nullptr || !Asset->Sockets.IsValidIndex(_SocketIndex)) { return false; }

	_OutTransform = Asset->Sockets[_SocketIndex].LocalTransform * Record->WorldTransform;
	return true;
}

bool UBuildingSubsystem::SolveAttachedTransform(const UBuildingPieceAsset* _Asset, int32 _MountIndex,
                                                uint32 _ParentId, int32 _SocketIndex,
                                                FTransform& _OutTransform) const
{
	if (_Asset == nullptr) { return false; }

	const FBuildMount* Mount = _Asset->GetMount(_MountIndex);
	if (Mount == nullptr) { return false; }

	const FBuildingPieceRecord* Parent = Records.Find(_ParentId);
	if (Parent == nullptr) { return false; }

	const UBuildingPieceAsset* ParentAsset = GetAsset(Parent->AssetIndex);
	if (ParentAsset == nullptr || !ParentAsset->Sockets.IsValidIndex(_SocketIndex)) { return false; }

	// The mount has to be willing to attach to what this socket offers. Checked
	// here rather than at the call site because every path that produces a
	// snapped transform — the ghost, the placement RPC — comes through this one
	// function, and a check in here cannot be forgotten by one of them.
	if (!_Asset->MountAcceptsSocket(_MountIndex, ParentAsset->Sockets[_SocketIndex].SocketType)) { return false; }

	FTransform SocketWorld;
	if (!GetSocketWorldTransform(_ParentId, _SocketIndex, SocketWorld)) { return false; }

	// Solve for the transform that puts this mount exactly on the socket
	_OutTransform = Mount->LocalTransform.Inverse() * SocketWorld;
	return true;
}

bool UBuildingSubsystem::WouldOverlapPlacedPiece(const UBuildingPieceAsset* _Asset, const FTransform& _Transform,
                                                 const ABuildingPiece* _IgnorePiece) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || _Asset == nullptr) { return false; }

	const FVector Origin = _Transform.GetLocation();

	// Answered from actors rather than records, which everything else here
	// avoids. It is sound on this one path: hydration is a square of chunks two
	// cells deep around every player and a chunk is over a hundred metres, while
	// a piece can only be placed a few metres from the player asking for it.
	// Everything inside a candidate's box therefore has an actor.
	const float SearchRadius = _Asset->ClearanceExtent.Size() + UBuildingSettings::Get().SocketSearchRadius;

	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Building);

	World->OverlapMultiByObjectType(
		Overlaps, Origin, FQuat::Identity, ObjectParams, FCollisionShape::MakeSphere(SearchRadius));

	for (const FOverlapResult& Overlap : Overlaps)
	{
		const ABuildingPiece* Other = Cast<ABuildingPiece>(Overlap.GetActor());
		if (Other == nullptr || Other == _IgnorePiece) { continue; }

		const UBuildingPieceAsset* OtherAsset = Other->GetAsset();
		if (OtherAsset == nullptr) { continue; }

		const FTransform OtherTransform = Other->GetActorTransform();

		// Both directions, because the two pieces need not be the same size. A
		// small piece dropped inside a large one is caught by the first test and
		// a large one laid over a small one by the second.
		if (IsPointInBox(Origin, OtherTransform, OtherAsset->ClearanceExtent)) { return true; }
		if (IsPointInBox(OtherTransform.GetLocation(), _Transform, _Asset->ClearanceExtent)) { return true; }
	}

	return false;
}

FIntVector UBuildingSubsystem::QuantisePoint(const FVector& _WorldLocation) const
{
	return FIntVector(
		FMath::FloorToInt(_WorldLocation.X / ConnectionCellSize),
		FMath::FloorToInt(_WorldLocation.Y / ConnectionCellSize),
		FMath::FloorToInt(_WorldLocation.Z / ConnectionCellSize));
}

FIntPoint UBuildingSubsystem::ChunkCoordFor(const FVector& _WorldLocation) const
{
	const float ChunkSize = UBuildingSettings::Get().ChunkSize;
	return FIntPoint(
		FMath::FloorToInt(_WorldLocation.X / ChunkSize),
		FMath::FloorToInt(_WorldLocation.Y / ChunkSize));
}

bool UBuildingSubsystem::GetConnectionWorldLocation(const FBuildConnection& _Connection, FVector& _OutLocation) const
{
	const FBuildingPieceRecord* Record = Records.Find(_Connection.PieceId);
	if (Record == nullptr) { return false; }

	const UBuildingPieceAsset* Asset = GetAsset(Record->AssetIndex);
	if (Asset == nullptr) { return false; }

	if (_Connection.IsMount())
	{
		const FBuildMount* Mount = Asset->GetMount(Record->MountIndex);
		if (Mount == nullptr) { return false; }

		_OutLocation = (Mount->LocalTransform * Record->WorldTransform).GetLocation();
		return true;
	}

	if (!Asset->Sockets.IsValidIndex(_Connection.SocketIndex)) { return false; }

	_OutLocation = (Asset->Sockets[_Connection.SocketIndex].LocalTransform * Record->WorldTransform).GetLocation();
	return true;
}

void UBuildingSubsystem::GatherConnectionPoints(const FBuildingPieceRecord& _Record,
                                                TArray<TPair<FBuildConnection, FVector>>& _OutPoints) const
{
	const UBuildingPieceAsset* Asset = GetAsset(_Record.AssetIndex);
	if (Asset == nullptr) { return; }

	for (int32 SocketIndex = 0; SocketIndex < Asset->Sockets.Num(); ++SocketIndex)
	{
		const FVector Location = (Asset->Sockets[SocketIndex].LocalTransform * _Record.WorldTransform).GetLocation();
		_OutPoints.Emplace(FBuildConnection{ _Record.PieceId, SocketIndex }, Location);
	}

	// Only the mount actually used, not every mount the piece offers. The
	// unused ones are places something could have attached, not places anything
	// is attached, and indexing them would invent adjacency that is not there.
	if (const FBuildMount* Mount = Asset->GetMount(_Record.MountIndex))
	{
		const FVector Location = (Mount->LocalTransform * _Record.WorldTransform).GetLocation();
		_OutPoints.Emplace(FBuildConnection{ _Record.PieceId, INDEX_NONE }, Location);
	}
}

void UBuildingSubsystem::IndexConnections(const FBuildingPieceRecord& _Record)
{
	TArray<TPair<FBuildConnection, FVector>> Points;
	GatherConnectionPoints(_Record, Points);

	for (const TPair<FBuildConnection, FVector>& Point : Points)
	{
		ConnectionGrid.Add(QuantisePoint(Point.Value), Point.Key);
	}
}

void UBuildingSubsystem::UnindexConnections(const FBuildingPieceRecord& _Record)
{
	TArray<TPair<FBuildConnection, FVector>> Points;
	GatherConnectionPoints(_Record, Points);

	for (const TPair<FBuildConnection, FVector>& Point : Points)
	{
		ConnectionGrid.RemoveSingle(QuantisePoint(Point.Value), Point.Key);
	}
}

bool UBuildingSubsystem::IsSocketClaimed(uint32 _ParentId, int32 _SocketIndex) const
{
	return SocketClaims.Contains(MakeSocketKey(_ParentId, _SocketIndex));
}

void UBuildingSubsystem::LinkNeighbours(FBuildingPieceRecord& _Record)
{
	const float Tolerance = UBuildingSettings::Get().SocketMergeTolerance;

	TArray<TPair<FBuildConnection, FVector>> Points;
	GatherConnectionPoints(_Record, Points);

	TArray<FBuildConnection> Found;
	for (const TPair<FBuildConnection, FVector>& Point : Points)
	{
		const FIntVector Centre = QuantisePoint(Point.Value);

		for (int32 X = -1; X <= 1; ++X)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 Z = -1; Z <= 1; ++Z)
				{
					Found.Reset();
					ConnectionGrid.MultiFind(Centre + FIntVector(X, Y, Z), Found);

					for (const FBuildConnection& Other : Found)
					{
						if (Other.PieceId == _Record.PieceId) { continue; }

						FVector OtherLocation;
						if (!GetConnectionWorldLocation(Other, OtherLocation)) { continue; }

						if (FVector::DistSquared(OtherLocation, Point.Value) > Tolerance * Tolerance) { continue; }

						// Both directions, always. A one-sided edge is a
						// stability walk into a piece that does not know it is
						// being leaned on.
						_Record.Neighbours.AddUnique(Other.PieceId);
						if (FBuildingPieceRecord* OtherRecord = Records.Find(Other.PieceId))
						{
							OtherRecord->Neighbours.AddUnique(_Record.PieceId);
						}
					}
				}
			}
		}
	}
}

void UBuildingSubsystem::UnlinkNeighbours(FBuildingPieceRecord& _Record)
{
	for (const uint32 NeighbourId : _Record.Neighbours)
	{
		if (FBuildingPieceRecord* Neighbour = Records.Find(NeighbourId))
		{
			Neighbour->Neighbours.Remove(_Record.PieceId);
		}
	}

	_Record.Neighbours.Reset();
}

bool UBuildingSubsystem::IsGroundSupported(const FBuildingPieceRecord& _Record) const
{
	// Being able to free-place is what makes a piece a foundation, and a
	// foundation stands on the ground whether it was put down on open terrain or
	// snapped to a neighbour. Not the same question as whether the record
	// currently has a parent.
	const UBuildingPieceAsset* Asset = GetAsset(_Record.AssetIndex);
	return Asset != nullptr && Asset->CanFreePlace();
}

void UBuildingSubsystem::RecomputeSupport(const TArray<uint32>& _Seeds)
{
	TArray<uint32> Queue = _Seeds;
	int32 Steps = 0;

	while (Queue.Num() > 0 && Steps++ < MaxSupportRelaxations)
	{
		const uint32 PieceId = Queue.Pop();

		FBuildingPieceRecord* Record = Records.Find(PieceId);
		if (Record == nullptr) { continue; }

		uint8 NewLevel = UnsupportedLevel;
		if (IsGroundSupported(*Record))
		{
			NewLevel = 0;
		}
		else
		{
			uint8 Best = UnsupportedLevel;
			for (const uint32 NeighbourId : Record->Neighbours)
			{
				if (const FBuildingPieceRecord* Neighbour = Records.Find(NeighbourId))
				{
					Best = FMath::Min(Best, Neighbour->SupportLevel);
				}
			}

			NewLevel = (Best >= UnsupportedLevel - 1) ? UnsupportedLevel : static_cast<uint8>(Best + 1);
		}

		if (NewLevel == Record->SupportLevel) { continue; }

		Record->SupportLevel = NewLevel;

		// Only a piece whose own level moved can move anyone else's, so the
		// walk dies out as soon as the numbers stop changing
		for (const uint32 NeighbourId : Record->Neighbours)
		{
			Queue.Add(NeighbourId);
		}
	}
}

//
// Placement
//

uint32 UBuildingSubsystem::CommitPiece(FBuildingPieceRecord&& _Record)
{
	_Record.PieceId = NextPieceId++;

	const uint32 PieceId = _Record.PieceId;
	FBuildingPieceRecord& Record = Records.Add(PieceId, MoveTemp(_Record));

	const FIntPoint Chunk = ChunkCoordFor(Record.WorldTransform.GetLocation());
	ChunkPieces.FindOrAdd(Chunk).Add(PieceId);

	if (Record.OwnerPlayerId != INDEX_NONE)
	{
		++PieceCountByOwner.FindOrAdd(Record.OwnerPlayerId);
	}

	// The socket this piece took is now spoken for. Recorded against the named
	// socket, so the other socket sharing that same edge position — the one a
	// wall would stand on — stays free.
	if (Record.ParentId != InvalidPieceId && Record.ParentSocket != INDEX_NONE)
	{
		SocketClaims.Add(MakeSocketKey(Record.ParentId, Record.ParentSocket), PieceId);
	}

	IndexConnections(Record);
	LinkNeighbours(Record);

	// Parent and child are attached whatever the geometry says. Linking it
	// explicitly rather than leaving it to coincident points means a mount that
	// sits a hair off its socket still produces the edge.
	if (FBuildingPieceRecord* Parent = Records.Find(Record.ParentId))
	{
		Record.Neighbours.AddUnique(Record.ParentId);
		Parent->Neighbours.AddUnique(PieceId);
	}

	RecomputeSupport({ PieceId });

	// Placed within reach of a player by definition, so it wants an actor now
	// rather than on the next hydration sweep
	if (HydratedChunks.Contains(Chunk))
	{
		HydratePiece(Record);
	}

	return PieceId;
}

uint32 UBuildingSubsystem::PlaceRooted(int32 _AssetIndex, const FVector& _Location, float _Yaw, int32 _OwnerPlayerId)
{
	if (!HasAuthority()) { return InvalidPieceId; }

	const UBuildingPieceAsset* Asset = GetAsset(_AssetIndex);
	if (Asset == nullptr || !Asset->CanFreePlace()) { return InvalidPieceId; }

	const FBuildingTier* Tier = Asset->GetTier(0);
	if (Tier == nullptr) { return InvalidPieceId; }

	FBuildingPieceRecord Record;
	Record.AssetIndex = static_cast<uint16>(_AssetIndex);
	Record.Tier = 0;
	Record.SetHealth(Tier->MaxHealth);
	Record.ParentId = InvalidPieceId;
	Record.ParentSocket = INDEX_NONE;
	Record.RootLocation = _Location;
	Record.RootYaw = _Yaw;
	Record.OwnerPlayerId = _OwnerPlayerId;
	Record.WorldTransform = FTransform(FRotator(0.0f, _Yaw, 0.0f), _Location);

	return CommitPiece(MoveTemp(Record));
}

uint32 UBuildingSubsystem::PlaceAttached(int32 _AssetIndex, uint32 _ParentId, int32 _SocketIndex, int32 _MountIndex,
                                        int32 _OwnerPlayerId)
{
	if (!HasAuthority()) { return InvalidPieceId; }

	const UBuildingPieceAsset* Asset = GetAsset(_AssetIndex);
	if (Asset == nullptr) { return InvalidPieceId; }

	const FBuildingTier* Tier = Asset->GetTier(0);
	if (Tier == nullptr) { return InvalidPieceId; }

	// Nothing else may already be hanging off that socket
	if (IsSocketClaimed(_ParentId, _SocketIndex)) { return InvalidPieceId; }

	// Derived here, from the server's own copy of the parent. The client named
	// a piece, a socket and one of its own mounts, so this is the only number
	// that can decide where the piece ends up.
	FTransform WorldTransform;
	if (!SolveAttachedTransform(Asset, _MountIndex, _ParentId, _SocketIndex, WorldTransform))
	{
		return InvalidPieceId;
	}

	// The socket being free says only that nothing hangs off it. The piece that
	// closes an L into a square consumes one socket and comes to rest against
	// another, and that second one stays unclaimed, so whether the space is
	// actually empty has to be asked separately.
	const FBuildingPieceRecord* ParentRecord = Records.Find(_ParentId);
	const ABuildingPiece* ParentActor = ParentRecord != nullptr ? ParentRecord->LiveActor.Get() : nullptr;
	if (WouldOverlapPlacedPiece(Asset, WorldTransform, ParentActor)) { return InvalidPieceId; }

	FBuildingPieceRecord Record;
	Record.AssetIndex = static_cast<uint16>(_AssetIndex);
	Record.Tier = 0;
	Record.SetHealth(Tier->MaxHealth);
	Record.ParentId = _ParentId;
	Record.ParentSocket = _SocketIndex;
	Record.MountIndex = _MountIndex;
	Record.OwnerPlayerId = _OwnerPlayerId;
	Record.WorldTransform = WorldTransform;

	return CommitPiece(MoveTemp(Record));
}

bool UBuildingSubsystem::UpgradePiece(uint32 _PieceId, int32 _NewTier)
{
	if (!HasAuthority()) { return false; }

	FBuildingPieceRecord* Record = Records.Find(_PieceId);
	if (Record == nullptr) { return false; }

	const UBuildingPieceAsset* Asset = GetAsset(Record->AssetIndex);
	const FBuildingTier* Tier = Asset != nullptr ? Asset->GetTier(_NewTier) : nullptr;
	if (Tier == nullptr) { return false; }

	Record->Tier = static_cast<uint8>(_NewTier);

	// An upgrade heals as well as hardens, which is what makes repairing by
	// upgrading worthwhile and what stops a half-broken wall staying half
	// broken at four times the durability
	Record->SetHealth(Tier->MaxHealth);

	if (ABuildingPiece* Actor = Record->LiveActor.Get())
	{
		Actor->ApplyTier(_NewTier, Record->GetHealth());
	}

	return true;
}

void UBuildingSubsystem::SetRecordHealth(uint32 _PieceId, float _Health)
{
	if (FBuildingPieceRecord* Record = Records.Find(_PieceId))
	{
		Record->SetHealth(_Health);
	}
}

void UBuildingSubsystem::DamagePiece(uint32 _PieceId, float _Damage)
{
	if (!HasAuthority()) { return; }

	FBuildingPieceRecord* Record = Records.Find(_PieceId);
	if (Record == nullptr) { return; }

	const float NewHealth = Record->GetHealth() - _Damage;
	Record->SetHealth(FMath::Max(0.0f, NewHealth));

	if (NewHealth <= 0.0f)
	{
		RemovePiece(_PieceId);
	}
}

void UBuildingSubsystem::RemovePiece(uint32 _PieceId)
{
	if (!HasAuthority()) { return; }

	FBuildingPieceRecord* Record = Records.Find(_PieceId);
	if (Record == nullptr) { return; }

	// Kept before the record goes, because these are the pieces whose support
	// has to be reconsidered afterwards
	TArray<uint32> FormerNeighbours(Record->Neighbours);

	UnindexConnections(*Record);
	UnlinkNeighbours(*Record);

	const FIntPoint Chunk = ChunkCoordFor(Record->WorldTransform.GetLocation());
	if (TSet<uint32>* Pieces = ChunkPieces.Find(Chunk))
	{
		Pieces->Remove(_PieceId);
		if (Pieces->Num() == 0) { ChunkPieces.Remove(Chunk); }
	}

	if (int32* OwnedCount = PieceCountByOwner.Find(Record->OwnerPlayerId))
	{
		*OwnedCount = FMath::Max(0, *OwnedCount - 1);
	}

	// Anything hanging off this piece keeps where it is, but stops claiming a
	// parent that no longer exists. It does not thereby become ground
	// supported — that is decided by the asset, not by having no parent — so a
	// wall orphaned this way is left for the stability pass to judge.
	//
	// Only the former neighbours are looked at, never every record. A child's
	// mount sits on this piece's socket, so a child is always a neighbour, and
	// a raid dropping fifty pieces must not walk a hundred thousand records
	// fifty times to discover that.
	for (const uint32 NeighbourId : FormerNeighbours)
	{
		FBuildingPieceRecord* Child = Records.Find(NeighbourId);
		if (Child == nullptr || Child->ParentId != _PieceId) { continue; }

		Child->ParentId = InvalidPieceId;
		Child->ParentSocket = INDEX_NONE;
		Child->MountIndex = INDEX_NONE;
		Child->RootLocation = Child->WorldTransform.GetLocation();
		Child->RootYaw = Child->WorldTransform.Rotator().Yaw;
	}

	// Both directions of claim go with the piece: the socket it was hanging off
	// is free again, and its own sockets stop being claimed by the children just
	// re-rooted above.
	SocketClaims.Remove(MakeSocketKey(Record->ParentId, Record->ParentSocket));

	if (const UBuildingPieceAsset* Asset = GetAsset(Record->AssetIndex))
	{
		for (int32 SocketIndex = 0; SocketIndex < Asset->Sockets.Num(); ++SocketIndex)
		{
			SocketClaims.Remove(MakeSocketKey(_PieceId, SocketIndex));
		}
	}

	if (ABuildingPiece* Actor = Record->LiveActor.Get())
	{
		Record->LiveActor.Reset();
		Actor->Destroy();
	}

	Records.Remove(_PieceId);

	RecomputeSupport(FormerNeighbours);
}

void UBuildingSubsystem::NotifyPieceActorEnded(uint32 _PieceId, const ABuildingPiece* _Actor)
{
	FBuildingPieceRecord* Record = Records.Find(_PieceId);
	if (Record == nullptr) { return; }

	// Guarded, so a stale actor tearing down after its replacement has already
	// been hydrated does not clear the live one
	if (Record->LiveActor.Get() == _Actor)
	{
		Record->LiveActor.Reset();
	}
}

int32 UBuildingSubsystem::CountPiecesOwnedBy(int32 _PlayerId) const
{
	// Kept as a running tally rather than counted on demand. The budget is
	// checked on every placement attempt, and sixty-four players placing
	// against a hundred thousand records would otherwise make the anti-abuse
	// check the most expensive thing on the server.
	const int32* Count = PieceCountByOwner.Find(_PlayerId);
	return Count != nullptr ? *Count : 0;
}

//
// Hydration
//

void UBuildingSubsystem::HydratePiece(FBuildingPieceRecord& _Record)
{
	if (_Record.LiveActor.IsValid()) { return; }

	UWorld* World = GetWorld();
	if (World == nullptr || PieceActorClass == nullptr) { return; }

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ABuildingPiece* Actor = World->SpawnActor<ABuildingPiece>(
		PieceActorClass, _Record.WorldTransform, Params);
	if (Actor == nullptr) { return; }

	Actor->InitialiseFromRecord(_Record.PieceId, _Record.AssetIndex, _Record.Tier, _Record.MountIndex,
	                            _Record.GetHealth());
	_Record.LiveActor = Actor;
}

void UBuildingSubsystem::DehydratePiece(FBuildingPieceRecord& _Record)
{
	ABuildingPiece* Actor = _Record.LiveActor.Get();
	if (Actor == nullptr) { return; }

	// Cleared first so the actor's EndPlay, which runs inside Destroy, does not
	// see a record still pointing at it
	_Record.LiveActor.Reset();
	Actor->Destroy();
}

void UBuildingSubsystem::HydrateChunk(const FIntPoint& _Chunk)
{
	const TSet<uint32>* Pieces = ChunkPieces.Find(_Chunk);
	if (Pieces == nullptr) { return; }

	for (const uint32 PieceId : *Pieces)
	{
		if (FBuildingPieceRecord* Record = Records.Find(PieceId))
		{
			HydratePiece(*Record);
		}
	}
}

void UBuildingSubsystem::DehydrateChunk(const FIntPoint& _Chunk)
{
	const TSet<uint32>* Pieces = ChunkPieces.Find(_Chunk);
	if (Pieces == nullptr) { return; }

	for (const uint32 PieceId : *Pieces)
	{
		if (FBuildingPieceRecord* Record = Records.Find(PieceId))
		{
			DehydratePiece(*Record);
		}
	}
}

void UBuildingSubsystem::UpdateHydration()
{
	UWorld* World = GetWorld();
	if (World == nullptr || !HasAuthority()) { return; }

	const UBuildingSettings& Settings = UBuildingSettings::Get();
	const float ChunkSize = Settings.ChunkSize;
	const int32 ChunkRadius = FMath::CeilToInt(Settings.HydrationRadius / ChunkSize);

	// Which chunks should have actors this sweep: a square of cells around
	// every player. Cheap enough at 64 players that it does not need to be
	// incremental — it is a few hundred integer additions on a half-second
	// timer.
	TSet<FIntPoint> Wanted;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const APawn* Pawn = Controller != nullptr ? Controller->GetPawn() : nullptr;
		if (Pawn == nullptr) { continue; }

		const FIntPoint Centre = ChunkCoordFor(Pawn->GetActorLocation());
		for (int32 X = -ChunkRadius; X <= ChunkRadius; ++X)
		{
			for (int32 Y = -ChunkRadius; Y <= ChunkRadius; ++Y)
			{
				Wanted.Add(Centre + FIntPoint(X, Y));
			}
		}
	}

	for (const FIntPoint& Chunk : Wanted)
	{
		if (!HydratedChunks.Contains(Chunk))
		{
			HydrateChunk(Chunk);
		}
	}

	TArray<FIntPoint> ToDehydrate;
	for (const FIntPoint& Chunk : HydratedChunks)
	{
		if (!Wanted.Contains(Chunk))
		{
			ToDehydrate.Add(Chunk);
		}
	}

	for (const FIntPoint& Chunk : ToDehydrate)
	{
		DehydrateChunk(Chunk);
		HydratedChunks.Remove(Chunk);
	}

	HydratedChunks.Append(Wanted);
}
