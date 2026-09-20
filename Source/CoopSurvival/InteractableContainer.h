// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractionInterface.h"
#include "SoundReplicationComponent.h"

#include "InteractableContainer.generated.h"

class UContainerInventoryComponent;
class UInventoryWidget;
class UStaticMeshComponent;

/**
 * A world actor the player opens a panel on: a chest, a campfire, anything
 * with slots the player reaches into while standing next to it.
 *
 * Everything here happens on the server. The client traces for the actor and
 * asks; the server decides who's allowed to reach in and tells that one client
 * to put its panel up. What the panel looks like is the actor's own business —
 * a campfire and a loot chest are both "a container the player has open", and
 * only the widget class tells them apart.
 */
UCLASS(Abstract)
class COOPSURVIVAL_API AInteractableContainer : public AActor, public IInteractionInterface
{
    GENERATED_BODY()

public:
    AInteractableContainer(const FObjectInitializer& ObjectInitializer);

    // IInteractionInterface. Reached through Execute_OnInteract on the server,
    // never called directly by the client that started the interaction.
    virtual void OnInteract_Implementation(AActor* _Instigator) override;

    UFUNCTION(BlueprintPure, Category = "Container")
    UContainerInventoryComponent* GetInventory() const { return Inventory; }

    // Every inventory opening this actor grants access to. One for almost
    // everything here — a loot bag hands back two, because the dead player's
    // hotbar and backpack stay apart. The open and close paths go through this
    // rather than through Inventory, so a subclass that adds one is reached
    // without either of them knowing about it.
    virtual TArray<UContainerInventoryComponent*> GetInventories() const;

    // The panel this actor puts up when opened. Left unset, the controller
    // falls back to its own default, which is what a plain chest wants.
    UFUNCTION(BlueprintPure, Category = "Container")
    TSubclassOf<UInventoryWidget> GetContainerWidgetClass() const { return ContainerWidgetClass; }

    // Drops a viewer registered by OnInteract. Server only — the client asks
    // for this through its controller when it closes the panel.
    virtual void CloseFor(AActor* _Viewer);

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container")
    TObjectPtr<UStaticMeshComponent> Mesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Container")
    TObjectPtr<UContainerInventoryComponent> Inventory;

    // Assign the WBP that shows this actor's slots. A subclass whose panel has
    // controls on it as well as slots sets its own here.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Container")
    TSubclassOf<UInventoryWidget> ContainerWidgetClass;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
    TObjectPtr<USoundReplicationComponent> SoundReplicationComponent;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Sound")
    TObjectPtr<USoundBase> OpenSound;

    // Server side, run just before the viewer is registered and the panel goes
    // up. A loot chest rolls its table here.
    virtual void OnBeforeOpened(AActor* _Instigator) {}
};
