// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InventoryWidget.h"
#include "HotbarWidget.generated.h"

class UHotbarComponent;

/**
 * The six slots along the bottom of the screen.
 *
 * Everything about drawing slots, keeping them in step with replication and
 * dragging items between them is inherited from UInventoryWidget. The hotbar
 * adds only the two things the backpack has no concept of: a highlight on the
 * slot currently held, and clicking a slot meaning "use this".
 *
 * Point it at a UHotbarComponent through SetInventorySource, the same as any
 * other inventory.
 */
UCLASS()
class COOPSURVIVAL_API UHotbarWidget : public UInventoryWidget
{
    GENERATED_BODY()

protected:
    virtual void OnInventorySourceChanged() override;
    virtual void UnbindFromInventory() override;

    // Paints the held-slot highlight on top of whatever the base class drew
    virtual void UpdateSlotVisual(int32 SlotIndex) override;

    // Clicking a slot goes through the same path as its number key
    virtual void HandleSlotClicked(int32 SlotIndex) override;

    // Bound to UHotbarComponent::OnActiveSlotChanged
    UFUNCTION()
    void HandleActiveSlotChanged(int32 NewSlotIndex, int32 OldSlotIndex);

private:
    // The same object as InventoryComponent, kept pre-cast. Null if this widget
    // was handed a plain inventory rather than a hotbar.
    UPROPERTY()
    TObjectPtr<UHotbarComponent> Hotbar = nullptr;
};
