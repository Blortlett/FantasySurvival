// Fill out your copyright notice in the Description page of Project Settings.


#include "PlacementComponent.h"

#include "BuildingCatalog.h"
#include "BuildingDebugDraw.h"
#include "BuildingPiece.h"
#include "BuildingPieceAsset.h"
#include "BuildingPlanItemData.h"
#include "BuildingSettings.h"
#include "BuildingSubsystem.h"
#include "DeployableAsset.h"
#include "DeployableDebugDraw.h"
#include "PlaceableItemData.h"
#include "HotbarComponent.h"
#include "InventoryComponent.h"
#include "PlayerCharacter.h"
#include "SoundReplicationComponent.h"
#include "WardStoneAsset.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Landscape.h"

namespace
{
	// Yaw is carried as one byte, so a free-placed foundation can face any of
	// 256 directions — 1.4 degrees apart, which reads as "any angle" in the
	// hand and still costs nothing on the wire.
	constexpr float YawStepDegrees = 360.0f / 256.0f;

	float YawFromStep(uint8 _Step) { return _Step * YawStepDegrees; }

	// Slack on the server's check of the depth the client asked for. Covers
	// FVector_NetQuantize rounding the origin to whole centimetres and any
	// difference in landscape collision between the two machines.
	constexpr float FootprintDepthTolerance = 10.0f;
}

UPlacementComponent::UPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	SetIsReplicatedByDefault(true);
}

void UPlacementComponent::BeginPlay()
{
	Super::BeginPlay();

	const UBuildingSettings& Settings = UBuildingSettings::Get();
	GhostValidMaterial = Cast<UMaterialInterface>(Settings.GhostValidMaterial.TryLoad());
	GhostInvalidMaterial = Cast<UMaterialInterface>(Settings.GhostInvalidMaterial.TryLoad());

	// Said out loud, because the failure is otherwise invisible in the worst
	// way: the ghost comes up wearing the finished building's own material and
	// reads as a piece that is already there.
	if (GhostValidMaterial == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPlacementComponent: GhostValidMaterial did not load from '%s'. ")
			TEXT("Set it under Project Settings > Game > Building."),
			*Settings.GhostValidMaterial.ToString());
	}

	if (GhostInvalidMaterial == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPlacementComponent: GhostInvalidMaterial did not load from '%s'. ")
			TEXT("Set it under Project Settings > Game > Building."),
			*Settings.GhostInvalidMaterial.ToString());
	}

	if (APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner()))
	{
		if (UHotbarComponent* Hotbar = Player->GetHotbarComponent())
		{
			Hotbar->OnActiveSlotChanged.AddDynamic(this, &UPlacementComponent::HandleActiveSlotChanged);
		}
	}

#if ENABLE_DRAW_DEBUG
	// A pawn whose controller has not replicated yet picks the tick up on its
	// first hotbar change instead
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (Pawn != nullptr && Pawn->IsLocallyControlled())
	{
		SetComponentTickEnabled(true);
	}
#endif
}

void UPlacementComponent::HandleActiveSlotChanged(int32 _NewSlotIndex, int32 _OldSlotIndex)
{
	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());
	UHotbarComponent* Hotbar = Player != nullptr ? Player->GetHotbarComponent() : nullptr;
	if (Hotbar == nullptr) { return; }

	UItemDefinition* Active = Hotbar->GetActiveItem();

	// A deployable item names one thing and has no menu, so it bypasses the plan
	// entirely and selects its placeable directly
	if (const UPlaceableItemData* PlaceableItem = Cast<UPlaceableItemData>(Active))
	{
		ActivePlan = nullptr;
		SelectedPieceIndex = 0;
		SetSelectedAsset(PlaceableItem->Placeable);
		return;
	}

	// Anything that is not a plan takes the ghost down, so putting the plan
	// away and leaving placement mode are the same action
	SetActivePlan(Cast<UBuildingPlanItemData>(Active));
}

void UPlacementComponent::SetActivePlan(UBuildingPlanItemData* _Plan)
{
	ActivePlan = _Plan;
	SelectedPieceIndex = 0;

	if (ActivePlan == nullptr || ActivePlan->Pieces.Num() == 0)
	{
		SetSelectedAsset(nullptr);
		return;
	}

	SetSelectedAsset(ActivePlan->Pieces[0]);
}

void UPlacementComponent::CyclePiece(int32 _Delta)
{
	if (ActivePlan == nullptr) { return; }

	const int32 Count = ActivePlan->Pieces.Num();
	if (Count == 0) { return; }

	// Double modulo so a negative delta wraps to the end rather than to a
	// negative index
	SelectedPieceIndex = ((SelectedPieceIndex + _Delta) % Count + Count) % Count;
	SetSelectedAsset(ActivePlan->Pieces[SelectedPieceIndex]);
}

//
// Menu
//

void UPlacementComponent::GetBuildMenu(TArray<FBuildMenuCategory>& _OutCategories) const
{
	_OutCategories.Reset();
	if (ActivePlan == nullptr) { return; }

	// Rings first, in the order the plan lists them, so an empty category still
	// holds its place rather than the rings reshuffling as pieces are unlocked
	for (const FBuildPlanCategory& Authored : ActivePlan->Categories)
	{
		FBuildMenuCategory& Ring = _OutCategories.AddDefaulted_GetRef();
		Ring.Category = Authored.Category;
		Ring.DisplayName = Authored.DisplayName;
		Ring.Icon = Authored.Icon;
	}

	for (const TObjectPtr<UBuildingPieceAsset>& Piece : ActivePlan->Pieces)
	{
		if (Piece == nullptr) { continue; }

		int32 RingIndex = _OutCategories.IndexOfByPredicate(
			[&Piece](const FBuildMenuCategory& _Ring) { return _Ring.Category == Piece->Category; });

		if (RingIndex == INDEX_NONE)
		{
			// Untagged or unlisted pieces are visible rather than dropped, so a
			// kit half-way through being authored is obviously half-way through
			// rather than quietly short a piece. Searching the rings built so
			// far rather than only the last one keeps two unlisted pieces of the
			// same category together, and copes with a plan that lists no
			// categories at all.
			UE_LOG(LogTemp, Warning,
				TEXT("UPlacementComponent: building piece %s has category %s, which the held plan does not list. ")
				TEXT("Showing it in a trailing ring."),
				*Piece->GetName(), *Piece->Category.ToString());

			RingIndex = _OutCategories.AddDefaulted();
			_OutCategories[RingIndex].Category = Piece->Category;
		}

		_OutCategories[RingIndex].Pieces.Add(Piece);
	}
}

bool UPlacementComponent::SelectPiece(UBuildingPieceAsset* _Asset)
{
	if (ActivePlan == nullptr) { return false; }

	// Found by identity rather than trusted from the caller, so a piece that is
	// not in the held plan selects nothing instead of desyncing the index
	return SelectPieceByIndex(ActivePlan->Pieces.IndexOfByKey(_Asset));
}

bool UPlacementComponent::SelectPieceByIndex(int32 _Index)
{
	if (ActivePlan == nullptr) { return false; }

	if (!ActivePlan->Pieces.IsValidIndex(_Index)) { return false; }

	SelectedPieceIndex = _Index;
	SetSelectedAsset(ActivePlan->Pieces[_Index]);

	return true;
}

bool UPlacementComponent::CanAfford(const UBuildingPieceAsset* _Piece) const
{
	return CanAffordTier(_Piece, 0);
}

bool UPlacementComponent::CanAffordTier(const UBuildingPieceAsset* _Piece, int32 _TierIndex) const
{
	if (_Piece == nullptr) { return false; }

	const FBuildingTier* Tier = _Piece->GetTier(_TierIndex);
	if (Tier == nullptr) { return false; }

	const UInventoryComponent* Inventory = GetOwnerInventory();
	if (Inventory == nullptr) { return false; }

	for (const FBuildingCost& Line : Tier->Cost)
	{
		if (Line.Item == nullptr) { continue; }
		if (Inventory->GetItemCount(Line.Item) < Line.Count) { return false; }
	}

	return true;
}

//
// Owner accessors
//

UInventoryComponent* UPlacementComponent::GetOwnerInventory() const
{
	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());
	return Player != nullptr ? Player->GetInventoryComponent() : nullptr;
}

UCameraComponent* UPlacementComponent::GetOwnerCamera() const
{
	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());
	return Player != nullptr ? Player->GetCamera() : nullptr;
}

int32 UPlacementComponent::GetOwnerPlayerId() const
{
	const APlayerState* State = GetOwnerPlayerState();
	return State != nullptr ? State->GetPlayerId() : INDEX_NONE;
}

const APlayerState* UPlacementComponent::GetOwnerPlayerState() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn != nullptr ? Pawn->GetPlayerState() : nullptr;
}

bool UPlacementComponent::IsPrivilegeBlocked(const UPlaceableAsset* _Asset, const FVector& _Location) const
{
	const UWorld* World = GetWorld();
	const UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (Subsystem == nullptr) { return true; }

	const APlayerState* State = GetOwnerPlayerState();

	if (Subsystem->GetBuildPrivilege(State, _Location) == EBuildPrivilege::Blocked) { return true; }

	// A ward stone also may not claim ground that overlaps someone else's claim
	return Cast<UWardStoneAsset>(_Asset) != nullptr && Subsystem->IsWardPlacementBlocked(State, _Location);
}

//
// Selection and ghost lifetime
//

UBuildingPieceAsset* UPlacementComponent::GetSelectedPiece() const
{
	return Cast<UBuildingPieceAsset>(SelectedAsset);
}

UDeployableAsset* UPlacementComponent::GetSelectedDeployable() const
{
	return Cast<UDeployableAsset>(SelectedAsset);
}

void UPlacementComponent::SetSelectedAsset(UPlaceableAsset* _Asset)
{
	SelectedAsset = _Asset;

	const APawn* Pawn = Cast<APawn>(GetOwner());
	const bool bLocal = Pawn != nullptr && Pawn->IsLocallyControlled();

	// The ghost is a local preview, so it exists only on the machine whose
	// player is aiming it. A server copy of it would be an invisible actor
	// nobody looks at, and a copy on another client would be someone else's
	// cursor rendered in your world.
	if (!bLocal)
	{
		SetComponentTickEnabled(false);
		return;
	}

	if (SelectedAsset == nullptr)
	{
		DestroyGhost();
		Solution = FPlacementSolution();

		// The socket and mount debug draw runs off this tick and is wanted
		// whether or not a plan is in hand. A shipping build has no debug
		// drawing, so there the tick goes away with the ghost.
#if ENABLE_DRAW_DEBUG
		SetComponentTickEnabled(true);
#else
		SetComponentTickEnabled(false);
#endif
		return;
	}

	if (Ghost == nullptr)
	{
		Ghost = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("PlacementGhost"));
		Ghost->SetupAttachment(GetOwner()->GetRootComponent());

		// Absolute, so the ghost stays where the solve put it rather than being
		// dragged around by the player it hangs off
		Ghost->SetAbsolute(true, true, true);
		Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Ghost->SetCastShadow(false);
		Ghost->RegisterComponent();
	}

	// A piece shows the mesh of the tier it will be built in; a deployable shows
	// the preview mesh authored beside its actor class, so that putting a ghost
	// up costs no Blueprint load
	UStaticMesh* GhostMesh = nullptr;
	if (const UBuildingPieceAsset* Piece = GetSelectedPiece())
	{
		if (const FBuildingTier* Tier = Piece->GetTier(0)) { GhostMesh = Tier->Mesh; }
	}
	else if (const UDeployableAsset* Deployable = GetSelectedDeployable())
	{
		GhostMesh = Deployable->GhostMesh;
	}

	Ghost->SetStaticMesh(GhostMesh);

	// The new mesh arrives with its own slots and its own materials, so nothing
	// is on the ghost until the next solve puts it there
	AppliedGhostMaterial = nullptr;

	SetComponentTickEnabled(true);
}

void UPlacementComponent::DestroyGhost()
{
	if (Ghost != nullptr)
	{
		Ghost->DestroyComponent();
		Ghost = nullptr;
	}
}

void UPlacementComponent::RotateGhost(bool _bClockwise)
{
	// Wraps on its own, being a byte, which is exactly the behaviour wanted
	RootYawStep += _bClockwise ? 1 : -1;
}

void UPlacementComponent::EndPlay(const EEndPlayReason::Type _Reason)
{
	DestroyGhost();
	Super::EndPlay(_Reason);
}

void UPlacementComponent::TickComponent(float _DeltaTime, ELevelTick _TickType,
                                        FActorComponentTickFunction* _ThisTickFunction)
{
	Super::TickComponent(_DeltaTime, _TickType, _ThisTickFunction);

	// Ahead of the early-out, so the sockets and mounts of a standing base can
	// be read with the plan put away
	BuildingDebug::Draw(this);

	// Its own toggle and its own pass, so the deployables' extents can be read
	// without the building draw's sockets and mounts over the top of them
	DeployableDebug::Draw(this);

	if (SelectedAsset == nullptr) { return; }

	SolvePlacement();

	// After the geometry, so a placement refused by a ward stone still follows
	// the player's aim in red rather than falling back to wherever it was last
	// legal
	if (Solution.bValid && IsPrivilegeBlocked(SelectedAsset, Solution.Transform.GetLocation()))
	{
		Solution.FallbackTransform = Solution.Transform;
		Solution.bValid = false;
	}

	UpdateGhost();
}

//
// Client-side solve
//

void UPlacementComponent::GatherNearbyPieces(const FVector& _Point, TArray<ABuildingPiece*>& _OutPieces) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr) { return; }

	const float Radius = UBuildingSettings::Get().SocketSearchRadius;

	// The engine's broadphase is the spatial index. Everything a player can
	// build against is within a few metres of them and therefore hydrated, so
	// there is nothing here a second hand-written grid would find.
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Building);

	World->OverlapMultiByObjectType(
		Overlaps, _Point, FQuat::Identity, ObjectParams, FCollisionShape::MakeSphere(Radius));

	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (ABuildingPiece* Piece = Cast<ABuildingPiece>(Overlap.GetActor()))
		{
			_OutPieces.AddUnique(Piece);
		}
	}
}

bool UPlacementComponent::IsSocketTakenLocally(const FTransform& _SocketWorld, const FGameplayTag& _SocketType,
                                               const TArray<ABuildingPiece*>& _Nearby) const
{
	// The solve lines a mount's frame up with its socket's exactly, so an
	// occupant faces the socket's way to within rounding
	constexpr float FacingTolerance = 0.9998f;

	const float Tolerance = UBuildingSettings::Get().SocketMergeTolerance;
	const FVector SocketLocation = _SocketWorld.GetLocation();
	const FVector SocketForward = _SocketWorld.GetRotation().GetForwardVector();

	for (const ABuildingPiece* Piece : _Nearby)
	{
		const UBuildingPieceAsset* Asset = Piece->GetAsset();
		if (Asset == nullptr) { continue; }

		// A free-placed piece hangs off nothing and so claims nothing
		const FBuildMount* Mount = Asset->GetMount(Piece->GetMountIndex());
		if (Mount == nullptr) { continue; }

		// Sitting at the same spot is not enough. A wall standing on a
		// foundation's edge takes the wall socket; the join socket beside it is
		// still free for the next foundation.
		if (!Mount->AcceptedSockets.HasTag(_SocketType)) { continue; }

		const FTransform MountWorld = Mount->LocalTransform * Piece->GetActorTransform();
		if (FVector::DistSquared(MountWorld.GetLocation(), SocketLocation) > Tolerance * Tolerance) { continue; }

		// Nor is sitting there with the right type. A wall top offers a floor
		// socket facing each way from one point, and a floor hanging off one
		// side leaves the other free.
		if (FVector::DotProduct(MountWorld.GetRotation().GetForwardVector(), SocketForward) >= FacingTolerance)
		{
			return true;
		}
	}

	return false;
}

bool UPlacementComponent::SolveSnapped(const FVector& _TracePoint, const TArray<ABuildingPiece*>& _Nearby,
                                       FPlacementSolution& _Out) const
{
	float BestDistanceSq = TNumericLimits<float>::Max();

	const UBuildingPieceAsset* Placing = GetSelectedPiece();
	if (Placing == nullptr) { return false; }

	const int32 NumMounts = Placing->GetNumMounts();

	for (ABuildingPiece* Piece : _Nearby)
	{
		const UBuildingPieceAsset* Asset = Piece->GetAsset();
		if (Asset == nullptr) { continue; }

		const FTransform PieceTransform = Piece->GetActorTransform();

		for (int32 SocketIndex = 0; SocketIndex < Asset->Sockets.Num(); ++SocketIndex)
		{
			const FBuildSocket& Socket = Asset->Sockets[SocketIndex];
			const FTransform SocketWorld = Socket.LocalTransform * PieceTransform;
			if (IsSocketTakenLocally(SocketWorld, Socket.SocketType, _Nearby)) { continue; }

			for (int32 MountIndex = 0; MountIndex < NumMounts; ++MountIndex)
			{
				if (!Placing->MountAcceptsSocket(MountIndex, Socket.SocketType)) { continue; }

				const FBuildMount* Mount = Placing->GetMount(MountIndex);
				const FTransform Candidate = Mount->LocalTransform.Inverse() * SocketWorld;

				// Scored on where the piece itself lands rather than on where
				// the socket is. With several mounts one socket yields several
				// different results, and the one the player wants is the one
				// nearest where they are pointing.
				const float DistanceSq = FVector::DistSquared(Candidate.GetLocation(), _TracePoint);
				if (DistanceSq >= BestDistanceSq) { continue; }

				BestDistanceSq = DistanceSq;

				_Out.bValid = true;
				_Out.bRooted = false;
				_Out.Parent = Piece;
				_Out.SocketIndex = SocketIndex;
				_Out.MountIndex = MountIndex;
				_Out.Transform = Candidate;
			}
		}
	}

	return _Out.bValid;
}

bool UPlacementComponent::SolveRooted(const FVector& _TraceStart, const FVector& _TraceEnd,
                                      FPlacementSolution& _Out) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr) { return false; }

	const UBuildingSubsystem* Subsystem = World->GetSubsystem<UBuildingSubsystem>();
	const UBuildingPieceAsset* Piece = GetSelectedPiece();
	if (Subsystem == nullptr || Piece == nullptr) { return false; }

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(GetOwner());

	// A free-placed piece starts a base, so it goes on the ground and nowhere
	// else. Anything solid in the way is refused here; landscape is not in the
	// way, it is what the piece is being put on, and a miss is the player
	// looking out past the ground rather than at nothing.
	if (World->LineTraceSingleByChannel(Hit, _TraceStart, _TraceEnd, ECC_Visibility, Params)
	    && !Hit.GetActor()->IsA<ALandscape>())
	{
		return false;
	}

	const float Yaw = YawFromStep(RootYawStep);

	// The end of the aim ray rather than where it met the ground, and this is
	// the whole of the depth control. The endpoint sits at a fixed distance from
	// the camera, so pitching down swings it nearer *and* below the surface
	// while pitching up lifts it back into the air: one movement the player is
	// making anyway, giving position and depth together.
	const FVector Proposed = _TraceEnd;

	FFootprintSupport Support =
		Subsystem->SampleFootprintSupport(Piece, Proposed, Yaw, EPlaceableSurface::Landscape, GetOwner());

	Subsystem->FillDepthWindow(Support, Piece);

	_Out.Support = Support;

	// The two bounds are not the same kind of thing, and clamping to both was
	// the bug this replaces.
	//
	// The floor is a stop. Pitching further down past it moves nothing, and the
	// piece reads as having bottomed out in the ground.
	//
	// The ceiling is not. Pitching up carries the ghost off the ground and into
	// the air exactly as aimed, where it goes red and refuses to be built —
	// showing the player a piece they cannot place says far more than pinning it
	// to the surface with no explanation.
	const float OriginZ = Support.bSupported
		                      ? FMath::Max(static_cast<float>(Proposed.Z), Support.DeepestOriginZ)
		                      : static_cast<float>(Proposed.Z);

	// Written before the legality tests, so the ghost tracks the aim whatever
	// they decide. Anything that returns false below is drawn from here.
	_Out.FallbackTransform =
		FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(Proposed.X, Proposed.Y, OriginZ));

	// Nothing under a corner, ground too broken for the piece to bridge, or a
	// hillside no base belongs on
	if (!Support.bSupported || !Support.bHasWindow) { return false; }
	if (Support.SlopeDegrees > Piece->MaxGroundSlopeDegrees) { return false; }

	// Lifted clear of the ground, so there is no longer enough piece to cover its
	// own bottom face
	if (OriginZ > Support.CoveringOriginZ) { return false; }

	_Out.bValid = true;
	_Out.bRooted = true;
	_Out.Transform = _Out.FallbackTransform;
	return true;
}

bool UPlacementComponent::SolveDeployable(const FVector& _TraceStart, const FVector& _TraceEnd,
                                          FPlacementSolution& _Out) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr) { return false; }

	const UBuildingSubsystem* Subsystem = World->GetSubsystem<UBuildingSubsystem>();
	const UDeployableAsset* Asset = GetSelectedDeployable();
	if (Subsystem == nullptr || Asset == nullptr) { return false; }

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(GetOwner());

	// Furniture goes where the player is looking, so unlike a foundation this
	// wants the point the aim ray actually met rather than the ray's far end. A
	// miss is a miss: there is no surface out there to stand it on.
	if (!World->LineTraceSingleByChannel(Hit, _TraceStart, _TraceEnd, ECC_Visibility, Params)) { return false; }

	_Out.bAimHitSurface = true;

	const float Yaw = YawFromStep(RootYawStep);

	// Aimed rather than full span: the impact point is the surface the player is
	// pointing at, and a floor above it is not a candidate for standing on
	const FFootprintSupport Support = Subsystem->SampleFootprintSupport(
		Asset, Hit.ImpactPoint, Yaw, Asset->GetAllowedSurfaces(), GetOwner(),
		EFootprintProbe::AimedSurface);

	_Out.Support = Support;

	// Resting on the *highest* ground under the footprint rather than the
	// lowest, so a bed on rumpled terrain stands clear of the rise instead of
	// having its corner swallowed. The slope cap is what refuses ground too
	// uneven for that to look like anything.
	const FVector Origin(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Support.GroundMaxZ);

	_Out.FallbackTransform = FTransform(FRotator(0.0f, Yaw, 0.0f), Origin);

	if (!Support.bSupported) { return false; }
	if (Support.SlopeDegrees > Asset->MaxGroundSlopeDegrees) { return false; }

	_Out.bValid = true;
	_Out.bRooted = true;
	_Out.Transform = _Out.FallbackTransform;
	return true;
}

void UPlacementComponent::SolvePlacement()
{
	Solution = FPlacementSolution();

	const UCameraComponent* Camera = GetOwnerCamera();
	if (Camera == nullptr || SelectedAsset == nullptr) { return; }

	const float MaxDistance = UBuildingSettings::Get().MaxBuildDistance;
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * MaxDistance;

	// Where the player is pointing, whether or not anything is there. Aiming
	// into the empty gap a wall should fill is the normal way to place one, so
	// a miss is not a failure — it is just a point in the air.
	const UWorld* World = GetWorld();
	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(GetOwner());

	const FVector TracePoint =
		(World != nullptr && World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
			? Hit.ImpactPoint
			: End;

	const FTransform Fallback(FRotator(0.0f, YawFromStep(RootYawStep), 0.0f), TracePoint);
	Solution.FallbackTransform = Fallback;

	// A deployable has no lattice to snap into and no depth to dial, so it takes
	// the short path and is done
	if (GetSelectedDeployable() != nullptr)
	{
		SolveDeployable(Start, End, Solution);
		return;
	}

	const UBuildingPieceAsset* Piece = GetSelectedPiece();
	if (Piece == nullptr) { return; }

	// A snap wins wherever one is on offer. Walking up to a standing base and
	// having the next foundation click into place is the whole feel of it, and
	// open ground is the fallback rather than the other way round.
	if (Piece->CanSnap())
	{
		TArray<ABuildingPiece*> Nearby;
		GatherNearbyPieces(TracePoint, Nearby);

		if (SolveSnapped(TracePoint, Nearby, Solution))
		{
			// The solve scores sockets and knows nothing about the space beyond
			// them. A snap whose piece would come to rest inside one that is
			// already standing is dropped, so the ghost reddens on the player's
			// aim rather than clicking into a placement the server will refuse.
			const UBuildingSubsystem* Subsystem =
				World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;

			if (Subsystem == nullptr
			    || !Subsystem->WouldOverlapPlacedPiece(Piece, Solution.Transform, Solution.Parent.Get()))
			{
				return;
			}

			// Cleared rather than kept, so a foundation falls through to free
			// placement exactly as it would with no snap on offer
			Solution = FPlacementSolution();
			Solution.FallbackTransform = Fallback;
		}
	}

	if (Piece->CanFreePlace())
	{
		SolveRooted(Start, End, Solution);
	}
}

void UPlacementComponent::UpdateGhost()
{
	if (Ghost == nullptr || SelectedAsset == nullptr) { return; }

	// The same offset the placed thing will use, so what the ghost shows is where
	// the art actually lands rather than where its origin is
	FTransform MeshOffset = FTransform::Identity;
	if (const UBuildingPieceAsset* Piece = GetSelectedPiece())
	{
		if (const FBuildingTier* Tier = Piece->GetTier(0)) { MeshOffset = Tier->MeshOffset; }
	}
	else if (const UDeployableAsset* Deployable = GetSelectedDeployable())
	{
		MeshOffset = Deployable->MeshOffset;
	}

	Ghost->SetVisibility(true);
	Ghost->SetWorldTransform(MeshOffset * (Solution.bValid ? Solution.Transform : Solution.FallbackTransform));

	UMaterialInterface* Wanted = Solution.bValid ? GhostValidMaterial : GhostInvalidMaterial;
	if (Wanted != AppliedGhostMaterial)
	{
		ApplyGhostMaterial(Wanted);
		AppliedGhostMaterial = Wanted;
	}
}

void UPlacementComponent::ApplyGhostMaterial(UMaterialInterface* _Material)
{
	if (Ghost == nullptr || _Material == nullptr) { return; }

	// Every slot, because a piece whose mesh is split into wood and metal would
	// otherwise show the ghost on one of them and the finished article on the
	// rest
	const int32 SlotCount = Ghost->GetNumMaterials();
	for (int32 Slot = 0; Slot < SlotCount; ++Slot)
	{
		Ghost->SetMaterial(Slot, _Material);
	}
}

//
// Commit
//

bool UPlacementComponent::CommitPlacement()
{
	if (SelectedAsset == nullptr || !Solution.bValid) { return false; }

	const UWorld* World = GetWorld();
	const UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	const UBuildingCatalog* Catalog = Subsystem != nullptr ? Subsystem->GetCatalog() : nullptr;
	if (Catalog == nullptr) { return false; }

	// A deployable is named out of the catalog second array, so its index means
	// nothing in the pieces numbering and vice versa
	if (const UDeployableAsset* Deployable = GetSelectedDeployable())
	{
		const int32 DeployableIndex = Catalog->IndexOfDeployable(Deployable);
		if (DeployableIndex == INDEX_NONE)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("UPlacementComponent: %s is not in the building catalog Deployables list, so it cannot be placed."),
				*Deployable->GetName());
			return false;
		}

		Server_PlaceDeployable(static_cast<uint16>(DeployableIndex), Solution.Transform.GetLocation(), RootYawStep);
		return true;
	}

	const UBuildingPieceAsset* Piece = GetSelectedPiece();
	if (Piece == nullptr) { return false; }

	const int32 AssetIndex = Catalog->IndexOf(Piece);
	if (AssetIndex == INDEX_NONE) { return false; }

	if (Solution.bRooted)
	{
		Server_PlaceFoundation(static_cast<uint16>(AssetIndex),
		                       Solution.Transform.GetLocation(), RootYawStep);
		return true;
	}

	ABuildingPiece* Parent = Solution.Parent.Get();
	if (Parent == nullptr) { return false; }

	Server_PlaceAttached(static_cast<uint16>(AssetIndex), Parent,
	                     static_cast<uint8>(Solution.SocketIndex),
	                     static_cast<uint8>(Solution.MountIndex));
	return true;
}

//
// Server
//

bool UPlacementComponent::ServerCanPlace(const UPlaceableAsset* _Asset, const FVector& _Location) const
{
	if (_Asset == nullptr) { return false; }

	const UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (World == nullptr || Owner == nullptr) { return false; }

	const UBuildingSettings& Settings = UBuildingSettings::Get();

	// Measured against where the server has the player standing, never against
	// anything the client said about itself
	const float Reach = Settings.MaxBuildDistance + Settings.ServerDistanceSlack;
	if (FVector::DistSquared(Owner->GetActorLocation(), _Location) > Reach * Reach) { return false; }

	const UBuildingSubsystem* Subsystem = World->GetSubsystem<UBuildingSubsystem>();
	if (Subsystem == nullptr) { return false; }

	// One group cannot make the map unplayable with a million twig foundations
	const int32 PlayerId = GetOwnerPlayerId();
	if (Subsystem->CountPiecesOwnedBy(PlayerId) >= Settings.MaxPiecesPerPlayer) { return false; }

	return !IsPrivilegeBlocked(_Asset, _Location);
}

bool UPlacementComponent::ServerCheckRateLimit()
{
	const UWorld* World = GetWorld();
	if (World == nullptr) { return false; }

	// A scripted client spam-placing is a denial of service against the
	// stability walk and the save system at once, so the gate comes before any
	// work is done
	const double Now = World->GetTimeSeconds();
	if (Now - RateWindowStart >= 1.0)
	{
		RateWindowStart = Now;
		RateWindowCount = 0;
	}

	return ++RateWindowCount <= UBuildingSettings::Get().MaxPlacementsPerSecond;
}

bool UPlacementComponent::ServerValidateGround(const UBuildingPieceAsset* _Asset, const FVector& _Location,
                                               float _Yaw, FFootprintSupport& _OutSupport) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || _Asset == nullptr) { return false; }

	const UBuildingSubsystem* Subsystem = World->GetSubsystem<UBuildingSubsystem>();
	if (Subsystem == nullptr) { return false; }

	// The client sent an origin it claims it was entitled to. Rather than probe
	// around that point — which finds nothing at all once the piece is sunk, the
	// probe starting inside the landscape — the footprint is re-sampled from the
	// server's own terrain and the range the client had to be inside is derived
	// again from scratch.
	_OutSupport = Subsystem->SampleFootprintSupport(
		_Asset, _Location, _Yaw, EPlaceableSurface::Landscape, GetOwner());

	Subsystem->FillDepthWindow(_OutSupport, _Asset);

	if (!_OutSupport.bSupported || !_OutSupport.bHasWindow)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPlacementComponent: foundation refused, ground under the footprint is %s."),
			_OutSupport.bSupported ? TEXT("too broken for the piece to bridge") : TEXT("missing"));
		return false;
	}

	if (_OutSupport.SlopeDegrees > _Asset->MaxGroundSlopeDegrees)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPlacementComponent: foundation refused, ground slopes %.1f degrees against a cap of %.1f."),
			_OutSupport.SlopeDegrees, _Asset->MaxGroundSlopeDegrees);
		return false;
	}

	// Burying a foundation until nothing can shoot it is the raid-proofing trick
	// this bound exists for. The tolerance covers FVector_NetQuantize rounding
	// and any difference in landscape collision between the two machines, and is
	// small enough to be worth nothing to a cheat.
	if (_Location.Z < _OutSupport.DeepestOriginZ - FootprintDepthTolerance
	    || _Location.Z > _OutSupport.CoveringOriginZ + FootprintDepthTolerance)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPlacementComponent: foundation refused, origin Z %.0f is outside the depth the ground allows ")
			TEXT("(%.0f to %.0f)."),
			_Location.Z, _OutSupport.DeepestOriginZ, _OutSupport.CoveringOriginZ);
		return false;
	}

	// Clipping a foundation into a rock to make a base nothing can be raided
	// through is the standard exploit here, so the space the piece will occupy
	// has to actually be empty — but only the space it occupies *above ground*.
	//
	// The buried part is not free space and was never meant to be. Sinking the
	// piece is the whole point of free placement, and the volume it sinks into
	// is by construction full: the terrain itself, the sunk half of every rock
	// resting on it, the base of a foliage instance. Sweeping that volume
	// refuses every deep placement and guards nothing, because the exploit this
	// box exists for is clipping *sideways* into a rock face — and a rock face
	// stands above the ground, where the box still reaches it.
	const double ExposedBottom = FMath::Max(_Location.Z, static_cast<double>(_OutSupport.GroundMaxZ));
	const double ExposedTop = _Location.Z + 2.0 * _Asset->ClearanceExtent.Z;

	// A piece with nothing above ground has no space to claim. MinExposedHeight
	// already forbids it; this only keeps the box from inverting if it ever did.
	if (ExposedTop <= ExposedBottom) { return true; }

	const FVector BoxCentre(_Location.X, _Location.Y, (ExposedBottom + ExposedTop) * 0.5);
	const FVector BoxExtent(_Asset->ClearanceExtent.X, _Asset->ClearanceExtent.Y,
	                        (ExposedTop - ExposedBottom) * 0.5);

	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_Building);

	World->OverlapMultiByObjectType(
		Overlaps, BoxCentre, FQuat(FRotator(0.0f, _Yaw, 0.0f)), ObjectParams,
		FCollisionShape::MakeBox(BoxExtent));

	for (const FOverlapResult& Overlap : Overlaps)
	{
		const AActor* Other = Overlap.GetActor();
		if (Other == nullptr || Other->IsA<ALandscape>()) { continue; }

		UE_LOG(LogTemp, Warning,
			TEXT("UPlacementComponent: foundation refused, %s is standing in the space above ground. ")
			TEXT("Origin Z %.0f, ground %.0f."),
			*Other->GetName(), _Location.Z, _OutSupport.GroundMaxZ);

		return false;
	}

	return true;
}

bool UPlacementComponent::ServerTryPayCost(const TArray<FBuildingCost>& _Cost) const
{
	UInventoryComponent* Inventory = GetOwnerInventory();
	if (Inventory == nullptr) { return false; }

	// Checked in full before anything is spent, so a player who can afford the
	// wood but not the stone keeps both
	for (const FBuildingCost& Line : _Cost)
	{
		if (Line.Item == nullptr) { continue; }
		if (Inventory->GetItemCount(Line.Item) < Line.Count) { return false; }
	}

	for (const FBuildingCost& Line : _Cost)
	{
		if (Line.Item == nullptr) { continue; }
		Inventory->ConsumeItem(Line.Item, Line.Count);
	}

	return true;
}

bool UPlacementComponent::Server_PlaceFoundation_Validate(uint16 _AssetIndex, FVector_NetQuantize _Location,
                                                          uint8 _YawStep)
{
	return !_Location.ContainsNaN();
}

void UPlacementComponent::Server_PlaceFoundation_Implementation(uint16 _AssetIndex, FVector_NetQuantize _Location,
                                                                uint8 _YawStep)
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (Subsystem == nullptr) { return; }

	if (!ServerCheckRateLimit()) { return; }

	const UBuildingPieceAsset* Asset = Subsystem->GetAsset(_AssetIndex);
	if (Asset == nullptr || !Asset->CanFreePlace()) { return; }

	const FBuildingTier* Tier = Asset->GetTier(0);
	if (Tier == nullptr) { return; }

	const float Yaw = YawFromStep(_YawStep);

	FFootprintSupport Support;
	if (!ServerValidateGround(Asset, _Location, Yaw, Support)) { return; }

	// Reach is measured against the ground the piece is standing on rather than
	// against its origin, which on a deeply sunk foundation is metres further
	// away than the player ever was from the spot they were pointing at
	const FVector ReachPoint(_Location.X, _Location.Y, Support.GroundMaxZ);
	if (!ServerCanPlace(Asset, ReachPoint)) { return; }

	if (!ServerPayForPlacement(Asset, Tier->Cost)) { return; }

	const uint32 PieceId = Subsystem->PlaceRooted(_AssetIndex, _Location, Yaw, GetOwnerPlayerId());
	if (PieceId == InvalidPieceId) { return; }

	Client_PlacementConfirmed(_Location);
}

bool UPlacementComponent::ServerValidateDeployableGround(const UDeployableAsset* _Asset, const FVector& _Location,
                                                        float _Yaw, FFootprintSupport& _OutSupport) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || _Asset == nullptr) { return false; }

	const UBuildingSubsystem* Subsystem = World->GetSubsystem<UBuildingSubsystem>();
	if (Subsystem == nullptr) { return false; }

	// The same probe the client solved with. Its reference Z is the height the
	// client says the thing rests at, which is at most the legal rise above the
	// surface it was aiming at, so every ceiling here is the same or a little
	// looser — the server cannot refuse a placement the ghost showed as good.
	// Where the geometry is tight enough for the two to pick different surfaces,
	// they disagree about GroundMaxZ and the height check below refuses the
	// placement outright.
	_OutSupport = Subsystem->SampleFootprintSupport(
		_Asset, _Location, _Yaw, _Asset->GetAllowedSurfaces(), GetOwner(),
		EFootprintProbe::AimedSurface);

	if (!_OutSupport.bSupported)
	{
		UE_LOG(LogTemp, Warning, TEXT("UPlacementComponent: deployable refused, nothing under its footprint."));
		return false;
	}

	if (_OutSupport.SlopeDegrees > _Asset->MaxGroundSlopeDegrees)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPlacementComponent: deployable refused, ground slopes %.1f degrees against a cap of %.1f."),
			_OutSupport.SlopeDegrees, _Asset->MaxGroundSlopeDegrees);
		return false;
	}

	// A deployable rests on the ground rather than choosing a height, so there is
	// one legal Z and the client either sent it or did not
	if (!FMath::IsNearlyEqual(static_cast<float>(_Location.Z), _OutSupport.GroundMaxZ, FootprintDepthTolerance))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UPlacementComponent: deployable refused, Z %.0f is not the ground at %.0f."),
			_Location.Z, _OutSupport.GroundMaxZ);
		return false;
	}

	return true;
}

bool UPlacementComponent::Server_PlaceDeployable_Validate(uint16 _CatalogIndex, FVector_NetQuantize _Location,
                                                          uint8 _YawStep)
{
	return !_Location.ContainsNaN();
}

void UPlacementComponent::Server_PlaceDeployable_Implementation(uint16 _CatalogIndex, FVector_NetQuantize _Location,
                                                                uint8 _YawStep)
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (Subsystem == nullptr) { return; }

	if (!ServerCheckRateLimit()) { return; }

	const UDeployableAsset* Asset = Subsystem->GetDeployableAsset(_CatalogIndex);
	if (Asset == nullptr) { return; }

	const float Yaw = YawFromStep(_YawStep);

	FFootprintSupport Support;
	if (!ServerValidateDeployableGround(Asset, _Location, Yaw, Support)) { return; }

	const FVector ReachPoint(_Location.X, _Location.Y, Support.GroundMaxZ);
	if (!ServerCanPlace(Asset, ReachPoint)) { return; }

	if (!ServerPayForPlacement(Asset, Asset->Cost)) { return; }

	const FTransform Transform(FRotator(0.0f, Yaw, 0.0f), FVector(_Location.X, _Location.Y, Support.GroundMaxZ));

	const uint32 DeployableId =
		Subsystem->PlaceDeployable(_CatalogIndex, Transform, InvalidPieceId, GetOwnerPlayerId());
	if (DeployableId == InvalidPieceId) { return; }

	Client_PlacementConfirmed(Transform.GetLocation());
}

bool UPlacementComponent::ServerPayForPlacement(const UPlaceableAsset* _Asset, const TArray<FBuildingCost>& _Cost)
{
	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());
	UHotbarComponent* Hotbar = Player != nullptr ? Player->GetHotbarComponent() : nullptr;
	if (Hotbar == nullptr) { return false; }

	// Decided from what the server sees in the player's hand, never from a field
	// on the RPC. A flag saying "this came from the plan" is one a client would
	// simply always set, and placing from a plan is the path that does not spend
	// an item.
	UItemDefinition* Held = Hotbar->GetActiveItem();

	if (const UPlaceableItemData* PlaceableItem = Cast<UPlaceableItemData>(Held))
	{
		if (PlaceableItem->Placeable != _Asset)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("UPlacementComponent: placement refused, the held item does not name what was placed."));
			return false;
		}

		// The hotbar, not the backpack. Materials come out of the backpack,
		// which is what ServerTryPayCost does and is right for them — but the
		// thing being placed *is* the item in the player's hand, and being in
		// the active hotbar slot is what put it there.
		//
		// By slot rather than by item: the slot is already known, and searching
		// by item would let a second stack of the same thing elsewhere in the
		// hotbar pay for this one.
		const int32 Slot = Hotbar->GetActiveSlotIndex();
		if (!Hotbar->RemoveItem(Slot, 1))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("UPlacementComponent: placement refused, hotbar slot %d would not give up the item."), Slot);
			return false;
		}

		return true;
	}

	// Placed from the building plan, which spends materials instead
	if (Cast<UBuildingPlanItemData>(Held) != nullptr) { return ServerTryPayCost(_Cost); }

	UE_LOG(LogTemp, Warning,
		TEXT("UPlacementComponent: placement refused, nothing in hand that places anything."));
	return false;
}

bool UPlacementComponent::Server_PlaceAttached_Validate(uint16 _AssetIndex, ABuildingPiece* _Parent,
                                                        uint8 _SocketIndex, uint8 _MountIndex)
{
	return true;
}

void UPlacementComponent::Server_PlaceAttached_Implementation(uint16 _AssetIndex, ABuildingPiece* _Parent,
                                                              uint8 _SocketIndex, uint8 _MountIndex)
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (Subsystem == nullptr || !IsValid(_Parent)) { return; }

	if (!ServerCheckRateLimit()) { return; }

	const UBuildingPieceAsset* Asset = Subsystem->GetAsset(_AssetIndex);
	if (Asset == nullptr || !Asset->CanSnap()) { return; }

	const FBuildingTier* Tier = Asset->GetTier(0);
	if (Tier == nullptr) { return; }

	// Derived from the server's own copy of the parent. The client named a
	// piece, one of its sockets and one of its own mounts; where that puts the
	// wall is not its decision.
	FTransform Transform;
	if (!Subsystem->SolveAttachedTransform(Asset, _MountIndex, _Parent->GetPieceId(), _SocketIndex, Transform))
	{
		return;
	}

	if (!ServerCanPlace(Asset, Transform.GetLocation())) { return; }
	if (!ServerPayForPlacement(Asset, Tier->Cost)) { return; }

	// Occupancy is rechecked inside PlaceAttached against the claim table,
	// which knows about pieces the client's overlap could not see
	const uint32 PieceId = Subsystem->PlaceAttached(
		_AssetIndex, _Parent->GetPieceId(), _SocketIndex, _MountIndex, GetOwnerPlayerId());
	if (PieceId == InvalidPieceId) { return; }

	Client_PlacementConfirmed(Transform.GetLocation());
}

ABuildingPiece* UPlacementComponent::TraceForBuildingPiece(float _Reach) const
{
	const UCameraComponent* Camera = GetOwnerCamera();
	const UWorld* World = GetWorld();
	if (Camera == nullptr || World == nullptr) { return nullptr; }

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(GetOwner());

	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * _Reach;

	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)) { return nullptr; }

	return Cast<ABuildingPiece>(Hit.GetActor());
}

bool UPlacementComponent::UpgradeTarget(float _Reach)
{
	ABuildingPiece* Target = TraceForBuildingPiece(_Reach);
	if (Target == nullptr) { return false; }

	return UpgradeTargetTo(Target, Target->GetTier() + 1);
}

bool UPlacementComponent::UpgradeTargetTo(ABuildingPiece* _Target, int32 _TargetTier)
{
	if (!IsValid(_Target)) { return false; }

	const UBuildingPieceAsset* Asset = _Target->GetAsset();
	if (Asset == nullptr || Asset->GetTier(_TargetTier) == nullptr) { return false; }

	Server_UpgradePiece(_Target, static_cast<uint8>(_TargetTier));
	return true;
}

bool UPlacementComponent::Server_UpgradePiece_Validate(ABuildingPiece* _Target, uint8 _TargetTier)
{
	return true;
}

void UPlacementComponent::Server_UpgradePiece_Implementation(ABuildingPiece* _Target, uint8 _TargetTier)
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	const AActor* Owner = GetOwner();
	if (Subsystem == nullptr || Owner == nullptr || !IsValid(_Target)) { return; }

	const UBuildingSettings& Settings = UBuildingSettings::Get();

	// Reach measured from where the server has the player, so naming a piece
	// across the map is worth nothing
	const float Reach = Settings.MaxBuildDistance + Settings.ServerDistanceSlack;
	if (FVector::DistSquared(Owner->GetActorLocation(), _Target->GetActorLocation()) > Reach * Reach) { return; }

	const FBuildingPieceRecord* Record = Subsystem->FindRecord(_Target->GetPieceId());
	if (Record == nullptr) { return; }

	const UBuildingPieceAsset* Asset = Subsystem->GetAsset(Record->AssetIndex);
	if (Asset == nullptr) { return; }

	if (IsPrivilegeBlocked(Asset, _Target->GetActorLocation())) { return; }

	// Only ever upwards, checked against the record rather than the tier the
	// client last saw replicated. A jump of several rungs pays the target
	// tier's cost alone.
	const int32 TargetTier = _TargetTier;
	if (TargetTier <= Record->Tier) { return; }

	const FBuildingTier* Tier = Asset->GetTier(TargetTier);
	if (Tier == nullptr) { return; }

	if (!ServerTryPayCost(Tier->Cost)) { return; }

	Subsystem->UpgradePiece(_Target->GetPieceId(), TargetTier);
}

void UPlacementComponent::Client_PlacementConfirmed_Implementation(FVector_NetQuantize _Location)
{
	APlayerCharacter* Player = Cast<APlayerCharacter>(GetOwner());
	if (Player == nullptr || PlaceSound == nullptr) { return; }

	// Only now, because a refused placement should leave no trace of having
	// been tried — including the sound of one being built
	if (USoundReplicationComponent* Sound = Player->GetSoundComponent())
	{
		Sound->PlaySoundAtLocation(PlaceSound, _Location);
	}
}
