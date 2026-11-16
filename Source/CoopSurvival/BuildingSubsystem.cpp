// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingSubsystem.h"

#include "BuildRestrictionVolume.h"
#include "BuildingCatalog.h"
#include "BuildingPiece.h"
#include "BuildingPieceAsset.h"
#include "BuildingSettings.h"
#include "DeployableAsset.h"
#include "DeployableComponent.h"
#include "DoorPiece.h"
#include "PlaceableAsset.h"
#include "QuestComponent.h"
#include "WardStone.h"
#include "WorkbenchComponent.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Landscape.h"
#include "TimerManager.h"

namespace
{
	// Connection points are bucketed at this size. Larger than the merge
	// tolerance on purpose: a three-cell scan around a query then covers every
	// point that could possibly match, so no pair is missed by falling either
	// side of a cell boundary.
	constexpr float ConnectionCellSize = 25.0f;

	// How far above and below the reference point the footprint probes reach.
	// Comfortably clears the tallest placeable sunk to the floor of its window
	// plus whatever the terrain does across a footprint.
	constexpr float FootprintProbeSpan = 2000.0f;

	// Slack on the aimed-placement ceiling, so ground sitting exactly at the
	// slope cap is not lost to a rounding error
	constexpr float FootprintCeilingSlack = 2.0f;

	// The ceiling is derived from the placeable's slope cap, and tan() of an
	// angle any nearer 90 than this is a ceiling so high as to be none at all.
	// Clamped rather than special-cased, since the ceiling is only ever an upper
	// bound: an asset authored to stand on near-vertical ground has declared
	// that almost anything is ground for it.
	constexpr float MaxCeilingSlopeDegrees = 85.0f;

	// Stability never wraps. A joint costing more than reaches it leaves nothing,
	// rather than a very large number — which is also what makes BlockedSupport
	// work without a special case, being larger than any stability there is.
	uint8 SupportedThrough(uint8 _Stability, uint8 _Loss)
	{
		return _Loss >= _Stability ? 0 : static_cast<uint8>(_Stability - _Loss);
	}

	// Whether a point lies within a box centred on a transform's origin and
	// turned with it
	bool IsPointInBox(const FVector& _Point, const FTransform& _BoxTransform, const FVector& _HalfExtent)
	{
		const FVector Local = _BoxTransform.InverseTransformPosition(_Point);

		return FMath::Abs(Local.X) <= _HalfExtent.X
			&& FMath::Abs(Local.Y) <= _HalfExtent.Y
			&& FMath::Abs(Local.Z) <= _HalfExtent.Z;
	}

	// Whether some edge normal of A separates the two convex polygons
	bool HasSeparatingAxis(const FVector2D* _A, int32 _NumA, const FVector2D* _B, int32 _NumB)
	{
		for (int32 Index = 0; Index < _NumA; ++Index)
		{
			const FVector2D Edge = _A[(Index + 1) % _NumA] - _A[Index];
			const FVector2D Axis(-Edge.Y, Edge.X);

			double MinA = TNumericLimits<double>::Max();
			double MaxA = TNumericLimits<double>::Lowest();
			for (int32 Point = 0; Point < _NumA; ++Point)
			{
				const double Projected = FVector2D::DotProduct(_A[Point], Axis);
				MinA = FMath::Min(MinA, Projected);
				MaxA = FMath::Max(MaxA, Projected);
			}

			double MinB = TNumericLimits<double>::Max();
			double MaxB = TNumericLimits<double>::Lowest();
			for (int32 Point = 0; Point < _NumB; ++Point)
			{
				const double Projected = FVector2D::DotProduct(_B[Point], Axis);
				MinB = FMath::Min(MinB, Projected);
				MaxB = FMath::Max(MaxB, Projected);
			}

			if (MaxA <= MinB || MaxB <= MinA) { return true; }
		}

		return false;
	}

	// Whether two slabs' inset outlines overlap, and their heights overlap too.
	// Vertically each slab spans its ClearanceExtent.Z either side of its origin,
	// the same interval the origin-in-box test uses, so a floor a storey above a
	// foundation never counts against it.
	// Whether a slope passes through a level slab. The slope is cut at the
	// slab's mid-height, and the strip of its outline lying at that height, as
	// wide as the inset either side, is compared with the slab's outline. A slab
	// level with the low or high edge gets a strip pinched to nothing at the
	// edge of the outline, so it only touches.
	bool DoesSlopeCrossSlab(const UBuildingPieceAsset* _Slope, const FTransform& _SlopeTransform,
	                        const UBuildingPieceAsset* _Slab, const FTransform& _SlabTransform, float _Inset)
	{
		const double HalfRun = _Slope->FootprintExtent.X;
		const double HalfWidth = _Slope->FootprintExtent.Y;
		const double SlopeRise = _Slope->PieceHeight;
		if (HalfRun <= 0.0 || SlopeRise <= 0.0) { return false; }

		// Where along the run the surface reaches the slab's height
		const double Height = _SlabTransform.GetLocation().Z - _SlopeTransform.GetLocation().Z;
		const double Crossing = Height / SlopeRise * 2.0 * HalfRun - HalfRun;

		const double Low = FMath::Max(Crossing - _Inset, -HalfRun + _Inset);
		const double High = FMath::Min(Crossing + _Inset, HalfRun - _Inset);
		const double Side = FMath::Max(HalfWidth - _Inset, 1.0);
		if (High <= Low) { return false; }

		const FVector2D LocalStrip[] =
		{
			FVector2D(High, Side), FVector2D(Low, Side), FVector2D(Low, -Side), FVector2D(High, -Side)
		};

		FVector2D Strip[4];
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector World = _SlopeTransform.TransformPosition(FVector(LocalStrip[Index], 0.0));
			Strip[Index] = FVector2D(World.X, World.Y);
		}

		FVector2D Slab[MaxFootprintPoints];
		const int32 NumSlab = _Slab->GetFootprintPolygon(_SlabTransform, _Inset, Slab);
		if (NumSlab == 0) { return false; }

		return !HasSeparatingAxis(Strip, 4, Slab, NumSlab) && !HasSeparatingAxis(Slab, NumSlab, Strip, 4);
	}

	bool DoSlabsOverlap(const UBuildingPieceAsset* _A, const FTransform& _TransformA,
	                    const UBuildingPieceAsset* _B, const FTransform& _TransformB, float _Inset)
	{
		const bool bSlopeA = _A->FootprintShape == EBuildFootprintShape::Slope;
		const bool bSlopeB = _B->FootprintShape == EBuildFootprintShape::Slope;

		// Two slopes on the storey lattice either share a low edge and an origin,
		// or sit a whole cell or storey apart, so the origin-in-box test settles
		// them as it does walls
		if (bSlopeA && bSlopeB)
		{
			return IsPointInBox(_TransformA.GetLocation(), _TransformB, _B->ClearanceExtent)
				|| IsPointInBox(_TransformB.GetLocation(), _TransformA, _A->ClearanceExtent);
		}

		if (bSlopeA) { return DoesSlopeCrossSlab(_A, _TransformA, _B, _TransformB, _Inset); }
		if (bSlopeB) { return DoesSlopeCrossSlab(_B, _TransformB, _A, _TransformA, _Inset); }

		const double Rise = FMath::Abs(_TransformA.GetLocation().Z - _TransformB.GetLocation().Z);
		if (Rise >= _A->ClearanceExtent.Z + _B->ClearanceExtent.Z) { return false; }

		FVector2D PolygonA[MaxFootprintPoints];
		FVector2D PolygonB[MaxFootprintPoints];
		const int32 NumA = _A->GetFootprintPolygon(_TransformA, _Inset, PolygonA);
		const int32 NumB = _B->GetFootprintPolygon(_TransformB, _Inset, PolygonB);
		if (NumA == 0 || NumB == 0) { return false; }

		return !HasSeparatingAxis(PolygonA, NumA, PolygonB, NumB)
			&& !HasSeparatingAxis(PolygonB, NumB, PolygonA, NumA);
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

	_World.GetTimerManager().SetTimer(
		CollapseTimer, this, &UBuildingSubsystem::DrainCollapseQueue,
		Settings.CollapseInterval, true);
}

void UBuildingSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HydrationTimer);
		World->GetTimerManager().ClearTimer(CollapseTimer);
	}

	Records.Empty();
	Deployables.Empty();
	ChunkDeployables.Empty();
	ConnectionGrid.Empty();
	ChunkPieces.Empty();
	HydratedChunks.Empty();
	PieceCountByOwner.Empty();
	SocketClaims.Empty();
	WardStones.Empty();
	Workbenches.Empty();
	CollapseQueue.Empty();
	CollapseQueued.Empty();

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

UDeployableAsset* UBuildingSubsystem::GetDeployableAsset(int32 _CatalogIndex) const
{
	return Catalog != nullptr ? Catalog->GetDeployable(_CatalogIndex) : nullptr;
}

uint32 UBuildingSubsystem::PlaceDeployable(int32 _CatalogIndex, const FTransform& _Transform, uint32 _ParentPieceId,
                                           int32 _OwnerPlayerId)
{
	if (!HasAuthority()) { return InvalidPieceId; }

	UWorld* World = GetWorld();
	const UDeployableAsset* Asset = GetDeployableAsset(_CatalogIndex);
	if (World == nullptr || Asset == nullptr) { return InvalidPieceId; }

	// Synchronous, and deliberately so. The class is soft to keep the catalog
	// from dragging every deployable Blueprint into memory, but by the time a
	// player has committed a placement the thing has to exist this frame.
	UClass* ActorClass = Asset->ActorClass.LoadSynchronous();
	if (ActorClass == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UBuildingSubsystem: deployable %d has no loadable ActorClass, so nothing was placed."),
			_CatalogIndex);
		return InvalidPieceId;
	}

	FDeployableRecord Record;
	Record.DeployableId = NextPieceId++;
	Record.CatalogIndex = static_cast<uint16>(_CatalogIndex);
	Record.SetHealth(Asset->MaxHealth);
	Record.WorldTransform = _Transform;
	Record.ParentPieceId = _ParentPieceId;
	Record.OwnerPlayerId = _OwnerPlayerId;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* Actor = World->SpawnActor<AActor>(ActorClass, _Transform, Params);
	if (Actor == nullptr) { return InvalidPieceId; }

	// The component is what makes the actor the view of this record. Added here
	// when the Blueprint does not already carry one, so a deployable can be
	// authored as a plain actor and still be tracked.
	UDeployableComponent* Deployable = Actor->FindComponentByClass<UDeployableComponent>();
	if (Deployable == nullptr)
	{
		Deployable = NewObject<UDeployableComponent>(Actor, TEXT("Deployable"));
		Deployable->RegisterComponent();
	}

	Record.LiveActor = Actor;

	const uint32 DeployableId = Record.DeployableId;
	const float RecordHealth = Record.GetHealth();
	Deployables.Add(DeployableId, MoveTemp(Record));

	// Indexed by chunk for the save path rather than for spawning — a deployable
	// always has its actor
	ChunkDeployables.FindOrAdd(ChunkCoordFor(_Transform.GetLocation())).Add(DeployableId);

	// After the record is registered, so that anything the component tells about
	// the placement can already look the deployable up by the id it is handed
	Deployable->InitialiseFromRecord(DeployableId, _CatalogIndex, _OwnerPlayerId, RecordHealth);

	if (Asset->PlacedEventTag.IsValid())
	{
		UQuestComponent::ReportQuestEvent(this, Asset->PlacedEventTag);
	}

	return DeployableId;
}

void UBuildingSubsystem::SetDeployableRecordHealth(uint32 _DeployableId, float _Health)
{
	if (FDeployableRecord* Record = Deployables.Find(_DeployableId))
	{
		Record->SetHealth(_Health);
	}
}

void UBuildingSubsystem::RemoveDeployable(uint32 _DeployableId)
{
	if (!HasAuthority()) { return; }

	FDeployableRecord* Record = Deployables.Find(_DeployableId);
	if (Record == nullptr) { return; }

	if (AActor* Actor = Record->LiveActor.Get()) { Actor->Destroy(); }

	if (TSet<uint32>* Cell = ChunkDeployables.Find(ChunkCoordFor(Record->WorldTransform.GetLocation())))
	{
		Cell->Remove(_DeployableId);
	}

	Deployables.Remove(_DeployableId);
}

//
// Ward stones
//

void UBuildingSubsystem::RegisterWardStone(AWardStone* _Stone)
{
	if (IsValid(_Stone)) { WardStones.AddUnique(_Stone); }
}

void UBuildingSubsystem::UnregisterWardStone(AWardStone* _Stone)
{
	WardStones.RemoveAll([_Stone](const TWeakObjectPtr<AWardStone>& Stone)
	{
		return !Stone.IsValid() || Stone.Get() == _Stone;
	});
}

TArray<AWardStone*> UBuildingSubsystem::GetWardStones() const
{
	TArray<AWardStone*> Live;
	Live.Reserve(WardStones.Num());

	for (const TWeakObjectPtr<AWardStone>& Stone : WardStones)
	{
		if (Stone.IsValid()) { Live.Add(Stone.Get()); }
	}

	return Live;
}

//
// Workbenches
//

void UBuildingSubsystem::RegisterWorkbench(UWorkbenchComponent* _Workbench)
{
	if (IsValid(_Workbench)) { Workbenches.AddUnique(_Workbench); }
}

void UBuildingSubsystem::UnregisterWorkbench(UWorkbenchComponent* _Workbench)
{
	Workbenches.RemoveAll([_Workbench](const TWeakObjectPtr<UWorkbenchComponent>& Workbench)
	{
		return !Workbench.IsValid() || Workbench.Get() == _Workbench;
	});
}

int32 UBuildingSubsystem::GetWorkbenchLevelAt(const FVector& _Location) const
{
	int32 Level = 0;

	for (const TWeakObjectPtr<UWorkbenchComponent>& WeakWorkbench : Workbenches)
	{
		const UWorkbenchComponent* Workbench = WeakWorkbench.Get();
		if (Workbench == nullptr || Workbench->GetLevel() <= Level) { continue; }

		if (Workbench->CoversLocation(_Location)) { Level = Workbench->GetLevel(); }
	}

	return Level;
}

void UBuildingSubsystem::RegisterRestrictionVolume(ABuildRestrictionVolume* _Volume)
{
	if (IsValid(_Volume)) { RestrictionVolumes.AddUnique(_Volume); }
}

void UBuildingSubsystem::UnregisterRestrictionVolume(ABuildRestrictionVolume* _Volume)
{
	RestrictionVolumes.RemoveAll([_Volume](const TWeakObjectPtr<ABuildRestrictionVolume>& Volume)
	{
		return !Volume.IsValid() || Volume.Get() == _Volume;
	});
}

EBuildPrivilege UBuildingSubsystem::GetBuildPrivilege(const APlayerState* _Player, const FVector& _Location) const
{
	// Restriction volumes outrank every ward stone, so they are asked first
	for (const TWeakObjectPtr<ABuildRestrictionVolume>& WeakVolume : RestrictionVolumes)
	{
		const ABuildRestrictionVolume* Volume = WeakVolume.Get();
		if (Volume != nullptr && Volume->EncompassesPoint(_Location)) { return EBuildPrivilege::Blocked; }
	}

	EBuildPrivilege Privilege = EBuildPrivilege::None;

	for (const TWeakObjectPtr<AWardStone>& WeakStone : WardStones)
	{
		const AWardStone* Stone = WeakStone.Get();
		if (Stone == nullptr || !Stone->CoversLocation(_Location)) { continue; }

		if (!Stone->IsAuthorized(_Player)) { return EBuildPrivilege::Blocked; }

		Privilege = EBuildPrivilege::Authorized;
	}

	return Privilege;
}

bool UBuildingSubsystem::IsWardPlacementBlocked(const APlayerState* _Player, const FVector& _Location) const
{
	// Two claims overlap when their centres are closer than both radii together
	const float Reach = 2.0f * UBuildingSettings::Get().WardRadius;

	for (const TWeakObjectPtr<AWardStone>& WeakStone : WardStones)
	{
		const AWardStone* Stone = WeakStone.Get();
		if (Stone == nullptr) { continue; }

		const FVector Offset = _Location - Stone->GetActorLocation();
		if (FVector2D(Offset.X, Offset.Y).SizeSquared() > FMath::Square(Reach)) { continue; }

		if (!Stone->IsAuthorized(_Player)) { return true; }
	}

	return false;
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
	if (_Asset->bIgnoresClearance) { return false; }

	const FVector Origin = _Transform.GetLocation();

	// Answered from actors rather than records, which everything else here
	// avoids. It is sound on this one path: hydration is a square of chunks two
	// cells deep around every player and a chunk is over a hundred metres, while
	// a piece can only be placed a few metres from the player asking for it.
	// Everything inside a candidate's box therefore has an actor.
	const UBuildingSettings& Settings = UBuildingSettings::Get();
	const float SearchRadius = _Asset->ClearanceExtent.Size() + Settings.SocketSearchRadius;
	const float Inset = Settings.FootprintOverlapInset;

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
		if (OtherAsset == nullptr || OtherAsset->bIgnoresClearance) { continue; }

		const FTransform OtherTransform = Other->GetActorTransform();

		// Two slabs are compared by outline, since squares and triangles mixed
		// together can overlap partially with neither origin inside the other
		if (_Asset->HasFootprintShape() && OtherAsset->HasFootprintShape())
		{
			if (DoSlabsOverlap(_Asset, _Transform, OtherAsset, OtherTransform, Inset)) { return true; }
			continue;
		}

		// Both directions, because the two pieces need not be the same size. A
		// small piece dropped inside a large one is caught by the first test and
		// a large one laid over a small one by the second.
		if (IsPointInBox(Origin, OtherTransform, OtherAsset->ClearanceExtent)) { return true; }
		if (IsPointInBox(OtherTransform.GetLocation(), _Transform, _Asset->ClearanceExtent)) { return true; }
	}

	return false;
}

FFootprintSupport UBuildingSubsystem::SampleFootprintSupport(const UPlaceableAsset* _Asset, const FVector& _Centre,
                                                            float _Yaw, EPlaceableSurface _Surfaces,
                                                            const AActor* _IgnoreActor,
                                                            EFootprintProbe _Probe) const
{
	FFootprintSupport Support;

	const UWorld* World = GetWorld();
	if (World == nullptr || _Asset == nullptr) { return Support; }

	const FVector2D Extent = _Asset->FootprintExtent;

	// Centre, corners, edge midpoints, in the piece's own frame
	const FVector2D LocalOffsets[FootprintSampleCount] = {
		FVector2D(0.0, 0.0),
		FVector2D(-Extent.X, -Extent.Y), FVector2D(Extent.X, -Extent.Y),
		FVector2D(Extent.X, Extent.Y), FVector2D(-Extent.X, Extent.Y),
		FVector2D(Extent.X, 0.0), FVector2D(-Extent.X, 0.0),
		FVector2D(0.0, Extent.Y), FVector2D(0.0, -Extent.Y)
	};

	const FQuat Rotation(FRotator(0.0f, _Yaw, 0.0f));

	// Generous downward, because on the server the reference Z arrives already
	// buried by however far the player sank the thing. Upward it is the start a
	// full-span probe uses; an aimed one starts at its own ceiling instead.
	const double ProbeAbove = FootprintProbeSpan;
	const double ProbeBelow = FootprintProbeSpan;

	// How steeply the ground may rise across the footprint, which is what turns
	// a run into a ceiling below
	const double CeilingTangent = FMath::Tan(FMath::DegreesToRadians(
		FMath::Min(_Asset->MaxGroundSlopeDegrees, MaxCeilingSlopeDegrees)));

	FCollisionQueryParams Params;
	if (_IgnoreActor != nullptr) { Params.AddIgnoredActor(_IgnoreActor); }

	for (const FVector2D& LocalOffset : LocalOffsets)
	{
		const FVector Offset = Rotation.RotateVector(FVector(LocalOffset.X, LocalOffset.Y, 0.0));
		const FVector Column(_Centre.X + Offset.X, _Centre.Y + Offset.Y, _Centre.Z);

		// Where the column starts, rather than a filter on what it finds.
		//
		// A channel trace stops dead at the first blocking hit — "no tests will
		// be done after that" — and a building piece blocks every channel, so a
		// column dropped from overhead inside a base comes back holding the roof
		// and nothing else. Filtering the roof out of that would leave the column
		// with no candidates at all rather than with the foundation under it.
		//
		// Starting at the ceiling instead cannot lose legal ground, because the
		// ceiling *is* the highest ground this column could stand on.
		const double CeilingZ = _Probe == EFootprintProbe::AimedSurface
			                        ? _Centre.Z + LocalOffset.Size() * CeilingTangent + FootprintCeilingSlack
			                        : _Centre.Z + ProbeAbove;

		TArray<FHitResult> Hits;
		World->LineTraceMultiByChannel(
			Hits,
			FVector(Column.X, Column.Y, CeilingZ),
			Column - FVector(0.0, 0.0, ProbeBelow),
			ECC_Visibility, Params);

		// Multi rather than single, and the first hit this placeable will *stand
		// on* rather than the first hit of any kind: a floor piece is ground for a
		// bed but not for the foundation that would start a base.
		//
		// It reaches past a hit the placeable cannot stand on only while that hit
		// does not block ECC_Visibility, since the trace itself stops at the first
		// blocking one. So a blocking rock under one corner refuses the placement
		// rather than being read past to the terrain beneath it.
		const FHitResult* Ground = nullptr;
		for (const FHitResult& Hit : Hits)
		{
			const AActor* HitActor = Hit.GetActor();
			if (HitActor == nullptr) { continue; }

			// A column whose XY falls inside a wall starts its trace inside that
			// wall, and a trace beginning in geometry reports either nothing or a
			// hit at its own origin. Dropped, so the column falls through to
			// whatever the wall is standing on.
			if (Hit.bStartPenetrating) { continue; }

			const bool bLandscape = HitActor->IsA<ALandscape>();
			const bool bPiece = HitActor->IsA<ABuildingPiece>();

			const bool bAccepted =
				(bLandscape && EnumHasAnyFlags(_Surfaces, EPlaceableSurface::Landscape))
				|| (bPiece && EnumHasAnyFlags(_Surfaces, EPlaceableSurface::BuildingPiece));

			// The height compare is a guard rather than the mechanism — the
			// start does that work — and catches a hit reported at the trace's
			// own origin
			if (bAccepted && Hit.ImpactPoint.Z <= CeilingZ)
			{
				Ground = &Hit;
				break;
			}
		}

		// One sample over a hole is enough to refuse the placement outright:
		// there is nothing there for the bottom face to be covered by
		if (Ground == nullptr) { return FFootprintSupport(); }

		Support.Samples.Add(Ground->ImpactPoint);
	}

	Support.bSupported = true;
	Support.GroundMinZ = TNumericLimits<float>::Max();
	Support.GroundMaxZ = TNumericLimits<float>::Lowest();

	for (const FVector& Sample : Support.Samples)
	{
		Support.GroundMinZ = FMath::Min(Support.GroundMinZ, static_cast<float>(Sample.Z));
		Support.GroundMaxZ = FMath::Max(Support.GroundMaxZ, static_cast<float>(Sample.Z));
	}

	// Every pair, because the steepest part of the ground need not run between
	// the highest and lowest samples — a cliff cutting across the middle of the
	// footprint is short and sharp, and reading it over the full diagonal would
	// flatten it into nothing
	for (int32 i = 0; i < Support.Samples.Num(); ++i)
	{
		for (int32 j = i + 1; j < Support.Samples.Num(); ++j)
		{
			const FVector Delta = Support.Samples[j] - Support.Samples[i];
			const double Run = FVector2D(Delta.X, Delta.Y).Size();
			if (Run <= UE_KINDA_SMALL_NUMBER) { continue; }

			const float Degrees = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Delta.Z), Run));
			Support.SlopeDegrees = FMath::Max(Support.SlopeDegrees, Degrees);
		}
	}

	return Support;
}

void UBuildingSubsystem::FillDepthWindow(FFootprintSupport& _Support, const UBuildingPieceAsset* _Piece) const
{
	if (!_Support.bSupported || _Piece == nullptr) { return; }

	const UBuildingSettings& Settings = UBuildingSettings::Get();

	// Where the bottom face stops being covered by ground. The placement is
	// illegal above this; the ghost is not stopped by it.
	_Support.CoveringOriginZ = _Support.GroundMinZ + Settings.MaxFreePlaceLift;

	// Where the piece bottoms out. The authored depth is what the player feels,
	// and the exposure backstop is what keeps a piece too short to afford that
	// depth from vanishing into the hill — so the shallower of the two wins.
	_Support.DeepestOriginZ = FMath::Max(
		_Support.GroundMinZ - Settings.MaxFreePlaceDepth,
		_Support.GroundMaxZ + Settings.MinExposedHeight - _Piece->PieceHeight);

	_Support.bHasWindow = _Support.DeepestOriginZ <= _Support.CoveringOriginZ;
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

uint32 UBuildingSubsystem::GetSocketOccupant(uint32 _ParentId, int32 _SocketIndex) const
{
	const uint32* Occupant = SocketClaims.Find(MakeSocketKey(_ParentId, _SocketIndex));
	return Occupant != nullptr ? *Occupant : InvalidPieceId;
}

bool UBuildingSubsystem::IsSocketClaimed(uint32 _ParentId, int32 _SocketIndex) const
{
	return SocketClaims.Contains(MakeSocketKey(_ParentId, _SocketIndex));
}

uint8 UBuildingSubsystem::GetConnectionSupportLoss(const FBuildConnection& _Connection) const
{
	// A mount is the hanging end of a joint, so nothing draws support back
	// through it
	if (_Connection.IsMount()) { return BlockedSupport; }

	const FBuildingPieceRecord* Record = Records.Find(_Connection.PieceId);
	const UBuildingPieceAsset* Asset = Record != nullptr ? GetAsset(Record->AssetIndex) : nullptr;
	if (Asset == nullptr || !Asset->Sockets.IsValidIndex(_Connection.SocketIndex)) { return BlockedSupport; }

	const int32 Loss = Asset->Sockets[_Connection.SocketIndex].SupportLoss;
	return static_cast<uint8>(FMath::Clamp(Loss, 0, static_cast<int32>(GroundStability)));
}

bool UBuildingSubsystem::CanConnectionsJoin(const FBuildConnection& _A, const FBuildConnection& _B) const
{
	// Two pieces hanging from the same point hold neither of each other up
	if (_A.IsMount() && _B.IsMount()) { return false; }

	const FBuildingPieceRecord* RecordA = Records.Find(_A.PieceId);
	const FBuildingPieceRecord* RecordB = Records.Find(_B.PieceId);
	const UBuildingPieceAsset* AssetA = RecordA != nullptr ? GetAsset(RecordA->AssetIndex) : nullptr;
	const UBuildingPieceAsset* AssetB = RecordB != nullptr ? GetAsset(RecordB->AssetIndex) : nullptr;
	if (AssetA == nullptr || AssetB == nullptr) { return false; }

	// A mount joins only the sockets it would have accepted
	if (_A.IsMount() || _B.IsMount())
	{
		const bool bMountIsA = _A.IsMount();
		const FBuildingPieceRecord& MountRecord = bMountIsA ? *RecordA : *RecordB;
		const UBuildingPieceAsset* MountAsset = bMountIsA ? AssetA : AssetB;
		const UBuildingPieceAsset* SocketAsset = bMountIsA ? AssetB : AssetA;
		const int32 SocketIndex = bMountIsA ? _B.SocketIndex : _A.SocketIndex;

		return SocketAsset->Sockets.IsValidIndex(SocketIndex)
			&& MountAsset->MountAcceptsSocket(MountRecord.MountIndex, SocketAsset->Sockets[SocketIndex].SocketType);
	}

	// Two sockets join when they are the same kind and each piece could have
	// mounted to the other's by it: two foundations or two floors resting edge
	// to edge. Their wall sockets coincide as well, and carry nothing between
	// them, since neither piece could ever stand on one.
	if (!AssetA->Sockets.IsValidIndex(_A.SocketIndex) || !AssetB->Sockets.IsValidIndex(_B.SocketIndex))
	{
		return false;
	}

	const FGameplayTag& Type = AssetA->Sockets[_A.SocketIndex].SocketType;
	if (Type != AssetB->Sockets[_B.SocketIndex].SocketType) { return false; }

	auto AnyMountAccepts = [&Type](const UBuildingPieceAsset* _Asset)
	{
		for (int32 MountIndex = 0; MountIndex < _Asset->GetNumMounts(); ++MountIndex)
		{
			if (_Asset->MountAcceptsSocket(MountIndex, Type)) { return true; }
		}
		return false;
	};

	return AnyMountAccepts(AssetA) && AnyMountAccepts(AssetB);
}

uint8 UBuildingSubsystem::GetEdgeLoss(uint32 _From, uint32 _To) const
{
	const FBuildingPieceRecord* Record = Records.Find(_To);
	if (Record == nullptr) { return BlockedSupport; }

	for (const FBuildNeighbour& Neighbour : Record->Neighbours)
	{
		if (Neighbour.PieceId == _From) { return Neighbour.SupportLoss; }
	}

	return BlockedSupport;
}

void UBuildingSubsystem::LinkOneWay(FBuildingPieceRecord& _Record, uint32 _NeighbourId, uint8 _Loss)
{
	for (FBuildNeighbour& Neighbour : _Record.Neighbours)
	{
		if (Neighbour.PieceId != _NeighbourId) { continue; }

		// Two pieces can meet at several points at once. Stability is a max
		// over neighbours, so the cheapest of those joints is the one that
		// matters and the others never come up.
		Neighbour.SupportLoss = FMath::Min(Neighbour.SupportLoss, _Loss);
		return;
	}

	_Record.Neighbours.Add(FBuildNeighbour{ _NeighbourId, _Loss });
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

						if (!CanConnectionsJoin(Point.Key, Other)) { continue; }

						// Both directions, always. A one-sided edge is a
						// stability walk into a piece that does not know it is
						// being leaned on.
						//
						// Each direction costs whatever the *other* side put
						// into the joint: a socket carries its authored loss, a
						// mount carries nothing. So a wall standing on a
						// foundation draws from it freely and the foundation
						// draws nothing back, while two foundations resting
						// against each other carry both ways.
						LinkOneWay(_Record, Other.PieceId, GetConnectionSupportLoss(Other));

						if (FBuildingPieceRecord* OtherRecord = Records.Find(Other.PieceId))
						{
							LinkOneWay(*OtherRecord, _Record.PieceId, GetConnectionSupportLoss(Point.Key));
						}
					}
				}
			}
		}
	}
}

void UBuildingSubsystem::UnlinkNeighbours(FBuildingPieceRecord& _Record)
{
	for (const FBuildNeighbour& Neighbour : _Record.Neighbours)
	{
		if (FBuildingPieceRecord* Other = Records.Find(Neighbour.PieceId))
		{
			Other->Neighbours.RemoveAll(
				[Id = _Record.PieceId](const FBuildNeighbour& _N) { return _N.PieceId == Id; });
		}
	}

	_Record.Neighbours.Reset();
}

void UBuildingSubsystem::FindConnectionsAt(const FVector& _WorldLocation,
                                           TArray<FBuildConnection>& _OutConnections) const
{
	const float Tolerance = UBuildingSettings::Get().SocketMergeTolerance;
	const FIntVector Centre = QuantisePoint(_WorldLocation);

	TArray<FBuildConnection> Found;
	for (int32 X = -1; X <= 1; ++X)
	{
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 Z = -1; Z <= 1; ++Z)
			{
				Found.Reset();
				ConnectionGrid.MultiFind(Centre + FIntVector(X, Y, Z), Found);

				for (const FBuildConnection& Connection : Found)
				{
					FVector Location;
					if (!GetConnectionWorldLocation(Connection, Location)) { continue; }
					if (FVector::DistSquared(Location, _WorldLocation) > Tolerance * Tolerance) { continue; }

					_OutConnections.Add(Connection);
				}
			}
		}
	}
}

EBuildPieceShape UBuildingSubsystem::SolveShape(const FBuildingPieceRecord& _Record) const
{
	const UBuildingPieceAsset* Asset = GetAsset(_Record.AssetIndex);
	if (Asset == nullptr || !Asset->HasGableForm()) { return EBuildPieceShape::Full; }

	const UBuildingSettings& Settings = UBuildingSettings::Get();
	TArray<FBuildConnection> Found;

	// A piece standing on one of the cancelling sockets on top. Asked of the
	// position rather than the socket claim, so a wall that reached this spot
	// off a neighbouring floor's edge counts the same as one stacked here.
	for (int32 SocketIndex = 0; SocketIndex < Asset->Sockets.Num(); ++SocketIndex)
	{
		const FBuildSocket& Socket = Asset->Sockets[SocketIndex];
		if (!Settings.GableCancellingSockets.HasTagExact(Socket.SocketType)) { continue; }

		const FBuildConnection Own{ _Record.PieceId, SocketIndex };
		const FVector Location = (Socket.LocalTransform * _Record.WorldTransform).GetLocation();

		Found.Reset();
		FindConnectionsAt(Location, Found);
		for (const FBuildConnection& Other : Found)
		{
			if (Other.PieceId != _Record.PieceId && Other.IsMount() && CanConnectionsJoin(Own, Other))
			{
				return EBuildPieceShape::Full;
			}
		}
	}

	// The base is the mount the piece hangs by. A piece re-rooted after its
	// parent went has none, and falls back to its first mount, which for a
	// wall is the same point.
	const FBuildMount* Mount = Asset->GetMount(_Record.MountIndex);
	if (Mount == nullptr) { Mount = Asset->GetMount(0); }
	if (Mount == nullptr) { return EBuildPieceShape::Full; }

	const FVector Base = (Mount->LocalTransform * _Record.WorldTransform).GetLocation();
	const FVector PieceY = _Record.WorldTransform.GetUnitAxis(EAxis::Y);

	bool bRisesPositive = false;
	bool bRisesNegative = false;

	Found.Reset();
	FindConnectionsAt(Base, Found);
	for (const FBuildConnection& Other : Found)
	{
		if (Other.PieceId == _Record.PieceId || Other.IsMount()) { continue; }

		const FBuildingPieceRecord* OtherRecord = Records.Find(Other.PieceId);
		const UBuildingPieceAsset* OtherAsset = OtherRecord != nullptr ? GetAsset(OtherRecord->AssetIndex) : nullptr;
		if (OtherAsset == nullptr || !OtherAsset->Sockets.IsValidIndex(Other.SocketIndex)) { continue; }

		const FBuildSocket& Socket = OtherAsset->Sockets[Other.SocketIndex];
		if (Socket.SocketType != Settings.GableSocketType) { continue; }

		const FVector Rise = (Socket.LocalTransform * OtherRecord->WorldTransform).GetUnitAxis(EAxis::X);
		if (FVector::DotProduct(Rise, PieceY) >= 0.0f) { bRisesPositive = true; }
		else { bRisesNegative = true; }
	}

	if (bRisesPositive == bRisesNegative) { return EBuildPieceShape::Full; }

	return bRisesPositive ? EBuildPieceShape::GableRisingPositiveY : EBuildPieceShape::GableRisingNegativeY;
}

void UBuildingSubsystem::RefreshShape(uint32 _PieceId)
{
	FBuildingPieceRecord* Record = Records.Find(_PieceId);
	if (Record == nullptr) { return; }

	const EBuildPieceShape Shape = SolveShape(*Record);
	if (Shape == Record->Shape) { return; }

	Record->Shape = Shape;

	if (ABuildingPiece* Actor = Record->LiveActor.Get())
	{
		Actor->ApplyShape(Shape);
	}
}

void UBuildingSubsystem::GatherShapeNeighbours(const FBuildingPieceRecord& _Record, TArray<uint32>& _OutPieceIds) const
{
	TArray<TPair<FBuildConnection, FVector>> Points;
	GatherConnectionPoints(_Record, Points);

	TArray<FBuildConnection> Found;
	for (const TPair<FBuildConnection, FVector>& Point : Points)
	{
		Found.Reset();
		FindConnectionsAt(Point.Value, Found);

		for (const FBuildConnection& Other : Found)
		{
			if (Other.PieceId == _Record.PieceId || _OutPieceIds.Contains(Other.PieceId)) { continue; }

			const FBuildingPieceRecord* OtherRecord = Records.Find(Other.PieceId);
			const UBuildingPieceAsset* OtherAsset = OtherRecord != nullptr ? GetAsset(OtherRecord->AssetIndex) : nullptr;
			if (OtherAsset != nullptr && OtherAsset->HasGableForm())
			{
				_OutPieceIds.Add(Other.PieceId);
			}
		}
	}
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

void UBuildingSubsystem::PropagateStabilityGain(const TArray<uint32>& _Seeds)
{
	TArray<uint32> Queue = _Seeds;

	while (Queue.Num() > 0)
	{
		const uint32 PieceId = Queue.Pop();

		FBuildingPieceRecord* Record = Records.Find(PieceId);
		if (Record == nullptr) { continue; }

		uint8 Best = 0;
		if (IsGroundSupported(*Record))
		{
			Best = GroundStability;
		}
		else
		{
			for (const FBuildNeighbour& Neighbour : Record->Neighbours)
			{
				if (const FBuildingPieceRecord* Source = Records.Find(Neighbour.PieceId))
				{
					Best = FMath::Max(Best, SupportedThrough(Source->Stability, Neighbour.SupportLoss));
				}
			}
		}

		// Gains only. Placing a piece can never make anything worse, so the
		// value climbs, is bounded, and the walk dies out on its own.
		if (Best <= Record->Stability) { continue; }

		Record->Stability = Best;

		for (const FBuildNeighbour& Neighbour : Record->Neighbours)
		{
			Queue.Add(Neighbour.PieceId);
		}
	}
}


void UBuildingSubsystem::RebuildStabilityAfterRemoval(const TArray<FBuildNeighbour>& _FormerNeighbours,
                                                      uint8 _RemovedStability)
{
	const uint8 MinStability = static_cast<uint8>(
		FMath::Clamp(UBuildingSettings::Get().MinStability, 0, static_cast<int32>(GroundStability)));

	//
	// 1. Invalidate. A neighbour no better off than the route through the
	//    removed piece could have made it might have been standing on exactly
	//    that route, so it stops being trusted — and the same question is then
	//    asked outward from there. Anything better supported than that did not
	//    depend on the removed piece and is a boundary.
	//
	TSet<uint32> Dirty;
	TArray<uint32> Frontier;

	for (const FBuildNeighbour& Former : _FormerNeighbours)
	{
		const FBuildingPieceRecord* Record = Records.Find(Former.PieceId);
		if (Record == nullptr || IsGroundSupported(*Record)) { continue; }

		if (Record->Stability > SupportedThrough(_RemovedStability, Former.SupportLoss)) { continue; }

		bool bAlready = false;
		Dirty.Add(Former.PieceId, &bAlready);
		if (!bAlready) { Frontier.Add(Former.PieceId); }
	}

	for (int32 Index = 0; Index < Frontier.Num(); ++Index)
	{
		const uint32 PieceId = Frontier[Index];

		const FBuildingPieceRecord* Record = Records.Find(PieceId);
		if (Record == nullptr) { continue; }

		const uint8 Stability = Record->Stability;

		for (const FBuildNeighbour& Neighbour : Record->Neighbours)
		{
			if (Dirty.Contains(Neighbour.PieceId)) { continue; }

			// Ground never moves, so it is never invalidated and is always
			// left standing as something the re-seed can read from
			const FBuildingPieceRecord* Next = Records.Find(Neighbour.PieceId);
			if (Next == nullptr || IsGroundSupported(*Next)) { continue; }

			if (Next->Stability > SupportedThrough(Stability, GetEdgeLoss(PieceId, Neighbour.PieceId)))
			{
				continue;
			}

			Dirty.Add(Neighbour.PieceId);
			Frontier.Add(Neighbour.PieceId);
		}
	}

	if (Dirty.Num() == 0) { return; }

	//
	// 2. Re-seed. Neighbours outside the dirty set kept their values through all
	//    of this, so they are what the region gets rebuilt from.
	//
	TArray<TArray<uint32>> Buckets;
	Buckets.SetNum(GroundStability + 1);

	for (const uint32 PieceId : Dirty)
	{
		FBuildingPieceRecord* Record = Records.Find(PieceId);
		if (Record == nullptr) { continue; }

		uint8 Best = 0;
		for (const FBuildNeighbour& Neighbour : Record->Neighbours)
		{
			if (Dirty.Contains(Neighbour.PieceId)) { continue; }

			if (const FBuildingPieceRecord* Source = Records.Find(Neighbour.PieceId))
			{
				Best = FMath::Max(Best, SupportedThrough(Source->Stability, Neighbour.SupportLoss));
			}
		}

		Record->Stability = Best;
		if (Best >= MinStability) { Buckets[Best].Add(PieceId); }
	}

	//
	// 3. Relax inward, best first. Stability is a bounded integer, so the queue
	//    is one bucket per value rather than a heap and every step is constant
	//    time. Nothing below MinStability is carried: it is coming down whatever
	//    happens next, and stopping there is what bounds the walk in a tall
	//    structure.
	//
	for (int32 Level = GroundStability; Level >= MinStability; --Level)
	{
		// Indexed rather than ranged, because a joint that costs nothing puts
		// its neighbour back into the bucket being read
		for (int32 Index = 0; Index < Buckets[Level].Num(); ++Index)
		{
			const uint32 PieceId = Buckets[Level][Index];

			const FBuildingPieceRecord* Record = Records.Find(PieceId);

			// Raised again after it was queued, so this entry is stale and the
			// better one is already sitting in a higher bucket
			if (Record == nullptr || Record->Stability != Level) { continue; }

			for (const FBuildNeighbour& Neighbour : Record->Neighbours)
			{
				if (!Dirty.Contains(Neighbour.PieceId)) { continue; }

				FBuildingPieceRecord* Next = Records.Find(Neighbour.PieceId);
				if (Next == nullptr) { continue; }

				const uint8 Candidate =
					SupportedThrough(static_cast<uint8>(Level), GetEdgeLoss(PieceId, Neighbour.PieceId));
				if (Candidate <= Next->Stability) { continue; }

				Next->Stability = Candidate;
				if (Candidate >= MinStability) { Buckets[Candidate].Add(Neighbour.PieceId); }
			}
		}
	}

	//
	// 4. Whatever the relaxation never reached is standing on nothing
	//
	for (const uint32 PieceId : Dirty)
	{
		const FBuildingPieceRecord* Record = Records.Find(PieceId);
		if (Record != nullptr && Record->Stability < MinStability) { QueueCollapse(PieceId); }
	}
}

void UBuildingSubsystem::QueueCollapse(uint32 _PieceId)
{
	if (_PieceId == InvalidPieceId || !Records.Contains(_PieceId)) { return; }

	bool bAlready = false;
	CollapseQueued.Add(_PieceId, &bAlready);
	if (!bAlready) { CollapseQueue.Add(_PieceId); }
}

void UBuildingSubsystem::DrainCollapseQueue()
{
	if (!HasAuthority()) { return; }

	const UBuildingSettings& Settings = UBuildingSettings::Get();
	const int32 Budget = FMath::Max(1, Settings.CollapsePerStep);
	const uint8 MinStability = static_cast<uint8>(
		FMath::Clamp(Settings.MinStability, 0, static_cast<int32>(GroundStability)));

	for (int32 Taken = 0; Taken < Budget && CollapseQueue.Num() > 0; ++Taken)
	{
		const uint32 PieceId = CollapseQueue[0];
		CollapseQueue.RemoveAt(0);
		CollapseQueued.Remove(PieceId);

		// It may have been shored up since it was queued — somebody rebuilding
		// the foundation under it — in which case it stays up. Checked here
		// rather than by hunting the queue whenever stability rises.
		const FBuildingPieceRecord* Record = Records.Find(PieceId);
		if (Record == nullptr || Record->Stability >= MinStability) { continue; }

		// An ordinary removal, so the cascade needs no special case of its own:
		// unlinking this piece re-runs stability across whatever it was holding
		// up, and anything left standing on nothing lands back on this queue.
		RemovePiece(PieceId);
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
		LinkOneWay(Record, Record.ParentId,
		           GetConnectionSupportLoss(FBuildConnection{ Record.ParentId, Record.ParentSocket }));

		// The child hangs off the parent, so nothing travels back up
		LinkOneWay(*Parent, PieceId, BlockedSupport);
	}

	PropagateStabilityGain({ PieceId });

	// Put down with nothing holding it up. Allowed, because refusing it would
	// mean the ghost and the server having to agree about stability as well as
	// geometry — it simply does not last, and it refunds nothing.
	if (Record.Stability < UBuildingSettings::Get().MinStability) { QueueCollapse(PieceId); }

	// Solved before hydrating so the actor spawns in the right mesh. Then the
	// pieces it touches: the walls under a new roof's sides, or the gable a new
	// wall was stacked on.
	Record.Shape = SolveShape(Record);

	TArray<uint32> ShapeNeighbours;
	GatherShapeNeighbours(Record, ShapeNeighbours);
	for (const uint32 NeighbourId : ShapeNeighbours)
	{
		RefreshShape(NeighbourId);
	}

	// Placed within reach of a player by definition, so it wants an actor now
	// rather than on the next hydration sweep
	if (HydratedChunks.Contains(Chunk))
	{
		HydratePiece(Record);
	}

	// The quest line hears about the piece by its category, so every variant of
	// a wall or a roof counts as one without a tag of its own. Only the two
	// placement paths reach here, never a base being loaded.
	if (const UBuildingPieceAsset* Asset = GetAsset(Record.AssetIndex))
	{
		UQuestComponent::ReportQuestEvent(this, Asset->Category);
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

	// Kept before the record goes: which pieces have to be reconsidered, and what
	// it cost each of them to lean on this one, which is what decides whether
	// they were leaning on it at all.
	TArray<FBuildNeighbour> FormerNeighbours;
	FormerNeighbours.Reserve(Record->Neighbours.Num());
	for (const FBuildNeighbour& Neighbour : Record->Neighbours)
	{
		FormerNeighbours.Add(FBuildNeighbour{ Neighbour.PieceId, GetEdgeLoss(_PieceId, Neighbour.PieceId) });
	}

	const uint8 RemovedStability = Record->Stability;

	// It may already have been waiting its turn to fall when something else
	// took it out first
	if (CollapseQueued.Remove(_PieceId) > 0) { CollapseQueue.RemoveSingle(_PieceId); }

	// Found while this piece's points are still indexed, and solved again once
	// it is gone
	TArray<uint32> ShapeNeighbours;
	GatherShapeNeighbours(*Record, ShapeNeighbours);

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
	for (const FBuildNeighbour& Former : FormerNeighbours)
	{
		FBuildingPieceRecord* Child = Records.Find(Former.PieceId);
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

	for (const uint32 NeighbourId : ShapeNeighbours)
	{
		RefreshShape(NeighbourId);
	}

	RebuildStabilityAfterRemoval(FormerNeighbours, RemovedStability);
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

	// A piece that names its own actor gets it; everything else gets the one
	// from project settings. Loaded synchronously because hydration is what puts
	// a base in front of a player who has just walked up to it.
	UClass* SpawnClass = PieceActorClass;
	if (const UBuildingPieceAsset* Asset = GetAsset(_Record.AssetIndex))
	{
		if (!Asset->ActorClassOverride.IsNull())
		{
			if (UClass* Override = Asset->ActorClassOverride.LoadSynchronous()) { SpawnClass = Override; }
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ABuildingPiece* Actor = World->SpawnActor<ABuildingPiece>(
		SpawnClass, _Record.WorldTransform, Params);
	if (Actor == nullptr) { return; }

	Actor->InitialiseFromRecord(_Record.PieceId, _Record.AssetIndex, _Record.Tier, _Record.MountIndex,
	                            _Record.GetHealth(), _Record.Shape);
	_Record.LiveActor = Actor;

	// A lock rides on its door's swinging mesh. Door and lock hydrate in no
	// fixed order, so whichever comes up second makes the pairing: a new door
	// looks for a lock already standing on it, and a new child of a door hands
	// itself to that door, which ignores it unless it is on the lock socket.
	if (ADoorPiece* Door = Cast<ADoorPiece>(Actor))
	{
		Door->RefreshLockActor();
	}
	if (const FBuildingPieceRecord* Parent = Records.Find(_Record.ParentId))
	{
		if (ADoorPiece* ParentDoor = Cast<ADoorPiece>(Parent->LiveActor.Get()))
		{
			ParentDoor->RefreshLockActor();
		}
	}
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
