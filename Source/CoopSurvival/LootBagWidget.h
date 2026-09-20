// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InventoryWidget.h"

#include "LootBagWidget.generated.h"

/**
 * The loot bag's panel: the dead player's backpack and hotbar, side by side and
 * never mixing.
 *
 * The controller only ever points a container panel at one inventory, which is
 * the backpack — everything for that half is inherited and none of it knows a
 * bag from a chest. The hotbar half is a second UInventoryWidget nested inside
 * this one, given its own source here. That is the whole class: a nested panel
 * already does slots, drags, repainting and the routing of a transfer, so none
 * of it is written twice.
 *
 * Nothing here refuses a drag into the bag. That is the bag's own decision, made
 * on the server in UContainerInventoryComponent::CanTransferFrom — a panel that
 * politely declined would still leave the RPC to answer.
 */
UCLASS()
class COOPSURVIVAL_API ULootBagWidget : public UInventoryWidget
{
    GENERATED_BODY()

public:
    // Where the hotbar half gets its source. Called with the bag just before
    // the inherited half is pointed at the backpack, and with null when the
    // panel closes.
    virtual void SetContainerActor(AActor* _Container) override;

protected:
    // A WBP whose parent class is UInventoryWidget, placed inside this one.
    // BindWidget, so a bag panel built without one is a compile error in the
    // editor rather than half a bag at runtime.
    UPROPERTY(meta = (BindWidget))
    UInventoryWidget* HotbarPanel;
};
