// Fill out your copyright notice in the Description page of Project Settings.


#include "InteractableContainer.h"
#include "ContainerInventoryComponent.h"
#include "PlayerCharacterController.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"

AInteractableContainer::AInteractableContainer(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    PrimaryActorTick.bCanEverTick = false;

    // The inventory is a replicated component, so the actor carrying it has to
    // replicate too
    bReplicates = true;

    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    SetRootComponent(Mesh);

    // Blocks the Visibility channel, which is what the player's interact trace
    // runs on — anything the trace passes straight through can't be opened
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));

    SoundReplicationComponent = CreateDefaultSubobject<USoundReplicationComponent>(TEXT("SoundReplicationComponent"));

    // Named rather than typed, so a subclass can swap the class through
    // SetDefaultSubobjectClass and keep everything below pointing at it
    Inventory = CreateDefaultSubobject<UContainerInventoryComponent>(TEXT("Inventory"));
}

TArray<UContainerInventoryComponent*> AInteractableContainer::GetInventories() const
{
    TArray<UContainerInventoryComponent*> Inventories;

    if (IsValid(Inventory)) { Inventories.Add(Inventory); }

    return Inventories;
}

void AInteractableContainer::OnInteract_Implementation(AActor* _Instigator)
{
    // Reached by way of the instigator's server RPC. Everything below — the
    // viewer list, whatever OnBeforeOpened does — exists only on the server.
    if (!HasAuthority()) { return; }
    if (!IsValid(Inventory) || !IsValid(_Instigator)) { return; }

    OnBeforeOpened(_Instigator);

    // Granted before the panel opens, so the first item the player drags is
    // already allowed through. Every inventory this actor shows, not just the
    // one the panel is pointed at — a bag's second half is reached through a
    // nested panel and needs the same permission.
    for (UContainerInventoryComponent* ContainerInventory : GetInventories())
    {
        ContainerInventory->AddViewer(_Instigator);
    }

    // Sent to the one client who opened it rather than multicast — nobody
    // else's screen is involved in this
    const APawn* InstigatorPawn = Cast<APawn>(_Instigator);
    APlayerCharacterController* Controller = InstigatorPawn ? Cast<APlayerCharacterController>(InstigatorPawn->GetController()) : nullptr;

    if (IsValid(Controller))
    {
        if (IsValid(SoundReplicationComponent) && IsValid(OpenSound))
        {
            SoundReplicationComponent->PlaySoundAtLocation(OpenSound, GetActorLocation());
        }

        Controller->Client_OpenContainer(this);
    }
}

void AInteractableContainer::CloseFor(AActor* _Viewer)
{
    if (!HasAuthority()) { return; }

    for (UContainerInventoryComponent* ContainerInventory : GetInventories())
    {
        ContainerInventory->RemoveViewer(_Viewer);
    }
}
