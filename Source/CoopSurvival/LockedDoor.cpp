#include "LockedDoor.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/GameStateBase.h"
#include "HotbarComponent.h"
#include "InventoryComponent.h"
#include "ItemDefinition.h"
#include "Net/UnrealNetwork.h"
#include "PlayerCharacter.h"
#include "QuestComponent.h"

ALockedDoor::ALockedDoor()
{
    // Ticks only while swinging
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    bReplicates = true;
    SetReplicateMovement(false);

    // Not dormant, because a dormant actor has no open channel to carry the
    // locked-handle multicast. The state changes once per session, so a low
    // update rate is enough and opening pushes an update straight away.
    SetNetUpdateFrequency(1.f);

    DoorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorRoot"));
    SetRootComponent(DoorRoot);

    DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
    DoorMesh->SetupAttachment(DoorRoot);

    // The interact trace runs on ECC_Visibility, as every trace in this project
    // does, so the mesh has to block it or the player cannot point at the door.
    DoorMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    DoorMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

    DoorMesh->SetMobility(EComponentMobility::Movable);
}

void ALockedDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(ALockedDoor, bIsOpen);
    DOREPLIFETIME(ALockedDoor, OpenedAtServerTime);
}

void ALockedDoor::PostInitializeComponents()
{
    Super::PostInitializeComponents();

    ClosedRotation = DoorMesh->GetRelativeRotation().Quaternion();
}

bool ALockedDoor::HasKey(AActor* _Actor) const
{
    // An unset key is an unlocked door
    if (!IsValid(RequiredKey)) { return true; }

    APlayerCharacter* Player = Cast<APlayerCharacter>(_Actor);
    if (!IsValid(Player)) { return false; }

    // Backpack and hotbar both count — a key held in hand is still held
    if (const UInventoryComponent* Inventory = Player->GetInventoryComponent())
    {
        if (Inventory->GetItemCount(RequiredKey) > 0) { return true; }
    }

    if (const UHotbarComponent* Hotbar = Player->GetHotbarComponent())
    {
        if (Hotbar->GetItemCount(RequiredKey) > 0) { return true; }
    }

    return false;
}

void ALockedDoor::OnInteract_Implementation(AActor* _Instigator)
{
    if (!HasAuthority()) { return; }

    // Opening is one way. A second interact on an open door is an ordinary
    // miss, not an error, and must not report the event again.
    if (bIsOpen) { return; }

    if (!HasKey(_Instigator))
    {
        Multicast_LockedFeedback();
        return;
    }

    // The key is used up by opening. Backpack first, so a key held in hand is
    // only taken when it is the only one. If neither take succeeds the door
    // stays shut rather than opening for free.
    if (IsValid(RequiredKey))
    {
        APlayerCharacter* Player = Cast<APlayerCharacter>(_Instigator);
        UInventoryComponent* Inventory = Player ? Player->GetInventoryComponent() : nullptr;
        UHotbarComponent* Hotbar = Player ? Player->GetHotbarComponent() : nullptr;

        const bool bTaken = (Inventory && Inventory->ConsumeItem(RequiredKey, 1))
            || (Hotbar && Hotbar->ConsumeItem(RequiredKey, 1));

        if (!bTaken) { return; }
    }

    const AGameStateBase* GameState = GetWorld()->GetGameState();
    OpenedAtServerTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    bIsOpen = true;
    ForceNetUpdate();

    ApplyOpenState();

    // Last, and nothing below depends on it. The door has already opened by the
    // time the quest system hears about it.
    if (OpenedEventTag.IsValid())
    {
        UQuestComponent::ReportQuestEvent(this, OpenedEventTag);
    }
}

void ALockedDoor::OnRep_IsOpen()
{
    ApplyOpenState();
}

void ALockedDoor::ApplyOpenState()
{
    if (bIsOpen)
    {
        // How long ago the server opened it. Zero on the server itself; on a
        // client it covers the trip over the network, or the whole wait for
        // someone who joined after the door was opened.
        double Elapsed = 0.0;
        if (const AGameStateBase* GameState = GetWorld()->GetGameState())
        {
            Elapsed = FMath::Max(0.0, GameState->GetServerWorldTimeSeconds() - OpenedAtServerTime);
        }
        else
        {
            // No game state yet means the client is still joining, so the
            // door was opened before it arrived
            Elapsed = SwingDuration;
        }

        SwingAlpha = SwingDuration > 0.f ? FMath::Clamp(static_cast<float>(Elapsed / SwingDuration), 0.f, 1.f) : 1.f;
        SetSwingAlpha(SwingAlpha);
        SetActorTickEnabled(SwingAlpha < 1.f);
    }
    else
    {
        SwingAlpha = 0.f;
        SetSwingAlpha(0.f);
        SetActorTickEnabled(false);
    }

    OnDoorStateChanged(bIsOpen);
    OnOpenChanged.Broadcast(bIsOpen);
}

void ALockedDoor::Tick(float _DeltaSeconds)
{
    Super::Tick(_DeltaSeconds);

    SwingAlpha = SwingDuration > 0.f ? FMath::Min(1.f, SwingAlpha + _DeltaSeconds / SwingDuration) : 1.f;
    SetSwingAlpha(SwingAlpha);

    if (SwingAlpha >= 1.f)
    {
        SetActorTickEnabled(false);
    }
}

void ALockedDoor::SetSwingAlpha(float _Alpha)
{
    // Eased so the door starts with a shove and settles at the end
    const float Eased = FMath::InterpEaseOut(0.f, 1.f, _Alpha, 2.f);
    const FQuat Swing(FVector::UpVector, FMath::DegreesToRadians(OpenYaw * Eased));

    DoorMesh->SetRelativeRotation(Swing * ClosedRotation);
}

void ALockedDoor::Multicast_LockedFeedback_Implementation()
{
    OnLockedAttempt();
}
