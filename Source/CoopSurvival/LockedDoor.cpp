#include "LockedDoor.h"

#include "Components/StaticMeshComponent.h"
#include "HotbarComponent.h"
#include "InventoryComponent.h"
#include "ItemDefinition.h"
#include "Net/UnrealNetwork.h"
#include "PlayerCharacter.h"
#include "QuestComponent.h"

ALockedDoor::ALockedDoor()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;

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

    bIsOpen = true;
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
    OnDoorStateChanged(bIsOpen);
    OnOpenChanged.Broadcast(bIsOpen);
}

void ALockedDoor::Multicast_LockedFeedback_Implementation()
{
    OnLockedAttempt();
}
