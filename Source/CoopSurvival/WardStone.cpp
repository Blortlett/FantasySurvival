// Fill out your copyright notice in the Description page of Project Settings.


#include "WardStone.h"

#include "BuildingSettings.h"
#include "BuildingSubsystem.h"
#include "BuildingTypes.h"
#include "ContainerInventoryComponent.h"
#include "CoopPlayerState.h"
#include "DeployableComponent.h"
#include "HealthComponent.h"
#include "PlayerCharacterController.h"
#include "QuestComponent.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

AWardStone::AWardStone(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bAlwaysRelevant = false;
	SetReplicateMovement(false);

	// The building object type, matching ABed: what the placement ghost's
	// clearance overlap queries and what a tool's hit trace looks for. Blocking
	// every channel keeps Visibility blocked for the interact trace.
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionObjectType(ECC_Building);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);

	// Plain storage until upkeep arrives to spend it
	Inventory->bAcceptsDeposits = true;
	Inventory->NumSlots = 6;

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));

	// A default subobject so the stone is subscribed to OnPlaced before the
	// subsystem initialises it
	DeployableComponent = CreateDefaultSubobject<UDeployableComponent>(TEXT("Deployable"));
}

void AWardStone::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (IsValid(DeployableComponent))
	{
		DeployableComponent->OnPlaced.AddDynamic(this, &AWardStone::HandlePlaced);
	}
}

void AWardStone::BeginPlay()
{
	Super::BeginPlay();

	// On every machine. Clients answer privilege from the same registry, against
	// their own AuthorizedWardStones.
	if (UBuildingSubsystem* Subsystem = GetWorld()->GetSubsystem<UBuildingSubsystem>())
	{
		Subsystem->RegisterWardStone(this);
	}
}

void AWardStone::EndPlay(const EEndPlayReason::Type _Reason)
{
	if (UBuildingSubsystem* Subsystem = GetWorld()->GetSubsystem<UBuildingSubsystem>())
	{
		Subsystem->UnregisterWardStone(this);
	}

	if (HasAuthority())
	{
		TArray<ACoopPlayerState*> States;
		GatherAuthorizedStates(States);

		for (ACoopPlayerState* State : States)
		{
			State->RemoveAuthorizedWardStone(this);
		}
	}

	Super::EndPlay(_Reason);
}

void AWardStone::OnInteract_Implementation(AActor* _Instigator)
{
	if (!HasAuthority() || !IsValid(_Instigator)) { return; }

	const APawn* Pawn = Cast<APawn>(_Instigator);
	APlayerState* State = Pawn != nullptr ? Pawn->GetPlayerState() : nullptr;
	if (State == nullptr) { return; }

	if (IsAuthorized(State))
	{
		Super::OnInteract_Implementation(_Instigator);
		return;
	}

	Authorize(State);

	if (IsValid(SoundReplicationComponent) && IsValid(AuthorizeSound))
	{
		SoundReplicationComponent->PlaySoundAtLocation(AuthorizeSound, GetActorLocation());
	}
}

bool AWardStone::CoversLocation(const FVector& _Location) const
{
	const FVector Offset = _Location - GetActorLocation();
	return FVector2D(Offset.X, Offset.Y).SizeSquared() <= FMath::Square(UBuildingSettings::Get().WardRadius);
}

bool AWardStone::IsAuthorized(const APlayerState* _Player) const
{
	if (_Player == nullptr) { return false; }

	if (HasAuthority())
	{
		return AuthorizedIds.Contains(GetAuthorizationId(_Player));
	}

	const ACoopPlayerState* CoopState = Cast<ACoopPlayerState>(_Player);
	return CoopState != nullptr && CoopState->IsAuthorizedOnWardStone(this);
}

void AWardStone::Authorize(APlayerState* _Player)
{
	if (!HasAuthority() || _Player == nullptr) { return; }

	const FString Id = GetAuthorizationId(_Player);
	if (Id.IsEmpty()) { return; }

	AuthorizedIds.AddUnique(Id);

	if (ACoopPlayerState* CoopState = Cast<ACoopPlayerState>(_Player))
	{
		CoopState->AddAuthorizedWardStone(this);
	}
}

void AWardStone::Deauthorize(APlayerState* _Player)
{
	if (!HasAuthority() || _Player == nullptr) { return; }

	AuthorizedIds.Remove(GetAuthorizationId(_Player));

	if (ACoopPlayerState* CoopState = Cast<ACoopPlayerState>(_Player))
	{
		CoopState->RemoveAuthorizedWardStone(this);
	}

	EvictViewer(_Player->GetPawn());
}

void AWardStone::ClearAuthorization()
{
	if (!HasAuthority()) { return; }

	TArray<ACoopPlayerState*> States;
	GatherAuthorizedStates(States);

	for (ACoopPlayerState* State : States)
	{
		State->RemoveAuthorizedWardStone(this);
	}

	AuthorizedIds.Reset();

	// Copied, since evicting a viewer edits the list being walked
	if (IsValid(Inventory))
	{
		const TArray<TWeakObjectPtr<AActor>> Viewers = Inventory->GetViewers();

		for (const TWeakObjectPtr<AActor>& Viewer : Viewers)
		{
			EvictViewer(Viewer.Get());
		}
	}
}

void AWardStone::SyncAuthorizationTo(ACoopPlayerState* _Player)
{
	if (!HasAuthority() || _Player == nullptr) { return; }

	if (AuthorizedIds.Contains(GetAuthorizationId(_Player)))
	{
		_Player->AddAuthorizedWardStone(this);
	}
}

FString AWardStone::GetAuthorizationId(const APlayerState* _Player)
{
	if (_Player == nullptr) { return FString(); }

	const FUniqueNetIdRepl& UniqueId = _Player->GetUniqueId();
	if (UniqueId.IsValid())
	{
		return UniqueId.ToString();
	}

	// Prefixed so a session id can never collide with a Steam id
	return FString::Printf(TEXT("Session:%d"), _Player->GetPlayerId());
}

void AWardStone::SaveAuthorization(TArray<uint8>& _OutState) const
{
	FMemoryWriter Writer(_OutState);
	TArray<FString> Ids = AuthorizedIds;
	Writer << Ids;
}

void AWardStone::LoadAuthorization(const TArray<uint8>& _State)
{
	if (!HasAuthority()) { return; }

	FMemoryReader Reader(_State);
	TArray<FString> Ids;
	Reader << Ids;
	if (Reader.IsError()) { return; }

	AuthorizedIds = MoveTemp(Ids);

	// Players already connected learn which of them the loaded list names
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World != nullptr ? World->GetGameState() : nullptr;
	if (GameState == nullptr) { return; }

	for (APlayerState* State : GameState->PlayerArray)
	{
		SyncAuthorizationTo(Cast<ACoopPlayerState>(State));
	}
}

void AWardStone::HandlePlaced(int32 _OwnerPlayerId)
{
	if (!HasAuthority()) { return; }

	if (PlacedEventTag.IsValid())
	{
		UQuestComponent::ReportQuestEvent(this, PlacedEventTag);
	}

	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World != nullptr ? World->GetGameState() : nullptr;
	if (GameState == nullptr || _OwnerPlayerId == INDEX_NONE) { return; }

	for (APlayerState* State : GameState->PlayerArray)
	{
		if (IsValid(State) && State->GetPlayerId() == _OwnerPlayerId)
		{
			Authorize(State);
			return;
		}
	}
}

void AWardStone::EvictViewer(AActor* _Viewer)
{
	if (!IsValid(_Viewer)) { return; }

	CloseFor(_Viewer);

	const APawn* Pawn = Cast<APawn>(_Viewer);
	APlayerCharacterController* Controller =
		Pawn != nullptr ? Cast<APlayerCharacterController>(Pawn->GetController()) : nullptr;

	if (IsValid(Controller))
	{
		Controller->Client_CloseContainer(this);
	}
}

void AWardStone::GatherAuthorizedStates(TArray<ACoopPlayerState*>& _OutStates) const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World != nullptr ? World->GetGameState() : nullptr;
	if (GameState == nullptr) { return; }

	for (APlayerState* State : GameState->PlayerArray)
	{
		ACoopPlayerState* CoopState = Cast<ACoopPlayerState>(State);
		if (CoopState != nullptr && AuthorizedIds.Contains(GetAuthorizationId(CoopState)))
		{
			_OutStates.Add(CoopState);
		}
	}
}
