// Fill out your copyright notice in the Description page of Project Settings.


#include "Bed.h"

#include "BuildingTypes.h"
#include "CoopPlayerState.h"
#include "DeployableComponent.h"
#include "HealthComponent.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/GameStateBase.h"

ABed::ABed()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	bAlwaysRelevant = false;

	// A bed never moves once it is down, so the movement path is skipped. It is
	// not spawned dormant the way a building piece is: there are a few hundred
	// deployables on a map against a hundred thousand pieces, so the dormancy
	// bookkeeping buys nothing and a flush missed on a damage event would leave
	// a bed standing on clients after it had been destroyed.
	SetReplicateMovement(false);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;

	// The building object type, matching ABuildingPiece: it is what the
	// placement ghost's clearance overlap queries and what a tool's hit trace
	// looks for, so a bed both refuses to be built inside and can be hit.
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionObjectType(ECC_Building);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetMobility(EComponentMobility::Movable);

	RespawnPoint = CreateDefaultSubobject<USceneComponent>(TEXT("RespawnPoint"));
	RespawnPoint->SetupAttachment(Mesh);

	// A guess at mattress height, so a bed authored without moving this still
	// respawns a player above the bed rather than inside it
	RespawnPoint->SetRelativeLocation(FVector(0.0f, 0.0f, 60.0f));

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

	// Created here rather than left to UBuildingSubsystem::PlaceDeployable,
	// which adds one to any deployable actor that arrives without it. Having it
	// as a default subobject is what lets the bed subscribe to OnPlaced before
	// the subsystem initialises it.
	DeployableComponent = CreateDefaultSubobject<UDeployableComponent>(TEXT("Deployable"));
}

void ABed::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (IsValid(DeployableComponent))
	{
		DeployableComponent->OnPlaced.AddDynamic(this, &ABed::HandlePlaced);
	}
}

FVector ABed::GetRespawnLocation() const
{
	return IsValid(RespawnPoint) ? RespawnPoint->GetComponentLocation() : GetActorLocation();
}

void ABed::HandlePlaced(int32 _OwnerPlayerId)
{
	if (!HasAuthority()) { return; }

	ACoopPlayerState* PlacerState = FindPlayerStateById(_OwnerPlayerId);
	if (PlacerState == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ABed: placed by player id %d, who has no player state, so nobody respawns here."),
			_OwnerPlayerId);
		return;
	}

	OwningState = PlacerState;
	PlacerState->SetHomeBed(this);
}

void ABed::EndPlay(const EEndPlayReason::Type _Reason)
{
	// Covers every way a bed can leave — destroyed by damage, removed by the
	// subsystem, level unload, travel and PIE shutdown — with one path. Guarded
	// on still being the current bed, so an orphaned older bed's death does not
	// clear the claim of the one that replaced it.
	if (ACoopPlayerState* State = OwningState.Get())
	{
		State->ClearHomeBedIfCurrent(this);
	}

	Super::EndPlay(_Reason);
}

ACoopPlayerState* ABed::FindPlayerStateById(int32 _PlayerId) const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World != nullptr ? World->GetGameState() : nullptr;
	if (GameState == nullptr || _PlayerId == INDEX_NONE) { return nullptr; }

	// By id rather than by being handed the player state at placement, because
	// the id is what a deployable record carries and what a save file will carry
	// after it. Resolving it the same way here and in the eventual load path
	// means one lookup to keep correct.
	for (APlayerState* State : GameState->PlayerArray)
	{
		if (IsValid(State) && State->GetPlayerId() == _PlayerId)
		{
			return Cast<ACoopPlayerState>(State);
		}
	}

	return nullptr;
}
