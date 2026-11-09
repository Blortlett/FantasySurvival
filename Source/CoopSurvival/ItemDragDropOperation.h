// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "ArmourItemData.h"
#include "ItemDragDropOperation.generated.h"

class UInventoryComponent;
class UItemDefinition;
class USlotWidget;
enum class EArmourEquipmentSlot :uint8;

/**
 * Payload carried while an item is being dragged between inventory slots.
 * Created by the slot the drag started from, read by the slot it's dropped on.
 */
UCLASS()
class COOPSURVIVAL_API UItemDragDropOperation : public UDragDropOperation
{
    GENERATED_BODY()

public:
    // Which inventory SourceSlotIndex is an index into. Without this a drop
    // target has no way to tell "slot 2 of my own inventory" apart from "slot 2
    // of the backpack", and would move the wrong item.
    UPROPERTY(BlueprintReadOnly, Category = "Inventory")
    TObjectPtr<UInventoryComponent> SourceInventory = nullptr;

    // Where the drag started, as an index into SourceInventory
    UPROPERTY(BlueprintReadOnly, Category = "Inventory")
    int32 SourceSlotIndex = INDEX_NONE;

    // What's being dragged. Not needed for the move itself, but a drop target
    // can use it to decide whether it will accept the item at all.
    UPROPERTY(BlueprintReadOnly, Category = "Inventory")
    TObjectPtr<UItemDefinition> ItemDef = nullptr;

    UPROPERTY(BlueprintReadOnly, Category = "Inventory")
    int32 Quantity = 0;

    // The slot widget the drag came from, so its dimmed appearance can be
    // restored when the drag ends. Hard reference — the operation only lives
    // for the duration of the drag.
    UPROPERTY(BlueprintReadOnly, Category = "Inventory")
    TObjectPtr<USlotWidget> SourceSlot = nullptr;
    
    //Equippable armours
    //This helps return the armour items to the player inventory when dragging out
    UPROPERTY(BlueprintReadOnly, Category = "Armour")
    bool bIsEquippedArmour = false;
    
    UPROPERTY(BlueprintReadOnly, Category = "Armour")
    EArmourEquipmentSlot ArmourSlot = EArmourEquipmentSlot::Head;
};
