// Fill out your copyright notice in the Description page of Project Settings.


#include "BuildingPiece.h"

#include "BuildingPieceAsset.h"
#include "BuildingSubsystem.h"
#include "HealthComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"

ABuildingPiece::ABuildingPiece()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	bAlwaysRelevant = false;

	// A piece never moves once placed, so the movement path can be skipped
	// entirely and the actor can start dormant. It is woken by
	// FlushNetDormancy on the things that ever change: damage, tier and shape.
	SetReplicateMovement(false);
	NetDormancy = DORM_Initial;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionObjectType(ECC_Building);

	// Blocks everything, so the ghost's object query finds it, the hammer's
	// visibility trace hits it, and players cannot walk through it. Set as
	// responses rather than as a profile, which would put the object type back
	// to whatever the profile names.
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetMobility(EComponentMobility::Movable);

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
}

void ABuildingPiece::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ABuildingPiece, AssetIndex);
	DOREPLIFETIME(ABuildingPiece, Tier);
	DOREPLIFETIME(ABuildingPiece, MountIndex);
	DOREPLIFETIME(ABuildingPiece, Shape);
}

void ABuildingPiece::InitialiseFromRecord(uint32 _PieceId, int32 _AssetIndex, int32 _Tier,
                                          int32 _MountIndex, float _Health, EBuildPieceShape _Shape)
{
	PieceId = _PieceId;
	AssetIndex = _AssetIndex;
	Tier = _Tier;
	MountIndex = _MountIndex;
	Shape = _Shape;

	RefreshVisuals();

	const UBuildingPieceAsset* Asset = GetAsset();
	const FBuildingTier* TierData = Asset ? Asset->GetTier(Tier) : nullptr;
	if (TierData != nullptr && IsValid(HealthComponent))
	{
		HealthComponent->InitialiseHealth(TierData->MaxHealth, _Health);
		HealthComponent->OnHit.AddDynamic(this, &ABuildingPiece::HandleHit);
		HealthComponent->OnDeath.AddDynamic(this, &ABuildingPiece::HandleDeath);
	}
}

void ABuildingPiece::ApplyTier(int32 _NewTier, float _Health)
{
	Tier = _NewTier;
	RefreshVisuals();

	const UBuildingPieceAsset* Asset = GetAsset();
	const FBuildingTier* TierData = Asset ? Asset->GetTier(Tier) : nullptr;
	if (TierData != nullptr && IsValid(HealthComponent))
	{
		HealthComponent->InitialiseHealth(TierData->MaxHealth, _Health);
	}

	// The tier is one of the things a dormant piece has to speak up about
	FlushNetDormancy();
}

void ABuildingPiece::ApplyShape(EBuildPieceShape _NewShape)
{
	if (Shape == _NewShape) { return; }

	Shape = _NewShape;
	RefreshVisuals();

	FlushNetDormancy();
}

UBuildingPieceAsset* ABuildingPiece::GetAsset() const
{
	const UWorld* World = GetWorld();
	if (World == nullptr) { return nullptr; }

	UBuildingSubsystem* Subsystem = World->GetSubsystem<UBuildingSubsystem>();
	return Subsystem != nullptr ? Subsystem->GetAsset(AssetIndex) : nullptr;
}

void ABuildingPiece::OnRep_PieceState()
{
	RefreshVisuals();
}

void ABuildingPiece::RefreshVisuals()
{
	const UBuildingPieceAsset* Asset = GetAsset();
	if (Asset == nullptr || !IsValid(Mesh)) { return; }

	const FBuildingTier* TierData = Asset->GetTier(Tier);
	if (TierData == nullptr) { return; }

	// A tier with no gable mesh draws the full one whatever the shape says
	const bool bGable = Shape != EBuildPieceShape::Full && TierData->GableMesh != nullptr;
	Mesh->SetStaticMesh(bGable ? TierData->GableMesh : TierData->Mesh);

	// The gable's tall end is at the piece's +Y. Sloping the other way is the
	// same mesh turned half a circle about the piece's own origin.
	FTransform MeshTransform = TierData->MeshOffset;
	if (bGable && Shape == EBuildPieceShape::GableRisingNegativeY)
	{
		MeshTransform = MeshTransform * FTransform(FRotator(0.0f, 180.0f, 0.0f));
	}
	Mesh->SetRelativeTransform(MeshTransform);

	if (IsValid(TierData->Material))
	{
		Mesh->SetMaterial(0, TierData->Material);
	}
}

void ABuildingPiece::HandleHit(AActor* _Attacker)
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (Subsystem == nullptr) { return; }

	// Written through rather than held here, so the damage survives this actor
	// being dehydrated the moment the attacker walks out of range
	Subsystem->SetRecordHealth(PieceId, HealthComponent->GetHealth());

	FlushNetDormancy();
}

void ABuildingPiece::HandleDeath(AActor* _Attacker)
{
	UWorld* World = GetWorld();
	UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr;
	if (Subsystem == nullptr) { return; }

	// The record goes, which unlinks the neighbours, reindexes the connection
	// points and destroys this actor on the way out
	Subsystem->RemovePiece(PieceId);
}

void ABuildingPiece::EndPlay(const EEndPlayReason::Type _Reason)
{
	// Unregistered here rather than by whoever destroyed it, so that a
	// dehydration, a level unload, travel and PIE shutdown are all covered by
	// the one path
	UWorld* World = GetWorld();
	if (UBuildingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UBuildingSubsystem>() : nullptr)
	{
		if (HasAuthority() && IsValid(HealthComponent))
		{
			Subsystem->SetRecordHealth(PieceId, HealthComponent->GetHealth());
		}
		Subsystem->NotifyPieceActorEnded(PieceId, this);
	}

	Super::EndPlay(_Reason);
}
