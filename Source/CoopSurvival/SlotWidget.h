// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SlotWidget.generated.h"

class UImage;
class UTextBlock;
class UInventoryComponent;
class UItemDefinition;
class UDragDropOperation;
class UQuickMoveComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSlotClicked, int32, SlotIndex);

// Fired on the slot that was dropped ONTO, not the one the drag started from.
// FromSlotIndex indexes SourceInventory, which may be a different component to
// the one behind the slot receiving the drop. UInventoryWidget decides what the
// gesture means; the slot only reports it, and never calls into either
// inventory itself.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnSlotDroppedOn, UInventoryComponent*, SourceInventory, int32, FromSlotIndex, int32, ToSlotIndex);

/**
 *
 */
UCLASS()
class COOPSURVIVAL_API USlotWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    void SetSlotData(int32 InSlotIndex, UItemDefinition* InItemData, int32 InCount);

    // Tells the slot which inventory its index belongs to. Set once when the
    // slot is created; carried into the drag operation so a drop can tell which
    // inventory the item came out of.
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    void SetOwningInventory(UInventoryComponent* InInventoryComponent);

    UFUNCTION(BlueprintPure, Category = "Inventory")
    UInventoryComponent* GetOwningInventory() const { return OwningInventory.Get(); }

    // Marks this slot as the one currently held. Does nothing if the WBP has no
    // ActiveHighlight image, so ordinary inventory slots can ignore it.
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    void SetActiveHighlight(bool bActive);

    UFUNCTION(BlueprintPure, Category = "Inventory")
    int32 GetSlotIndex() const { return SlotIndex; }

    UFUNCTION(BlueprintPure, Category = "Inventory")
    bool IsSlotEmpty() const { return ItemData == nullptr || ItemCount <= 0; }

    UPROPERTY(BlueprintAssignable, Category = "Inventory")
    FOnSlotClicked OnSlotClicked;

    UPROPERTY(BlueprintAssignable, Category = "Inventory")
    FOnSlotDroppedOn OnSlotDroppedOn;

    // Right mouse pressed on a slot with something in it. UInventoryWidget
    // starts or cancels the quick-move countdown.
    UPROPERTY(BlueprintAssignable, Category = "Inventory")
    FOnSlotClicked OnSlotRightClicked;

protected:
    virtual void NativeOnInitialized() override;

    // Draws the quick-move ring while this slot has a countdown running
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // Clicks and drags both start here rather than from a Button
    virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

    virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation) override;
    virtual bool NativeOnDragOver(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
    virtual void NativeOnDragEnter(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
    virtual void NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
    virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

    // BindWidget requires the variable name to EXACTLY match
    // the widget name in the WBP designer tree
    UPROPERTY(meta = (BindWidget))
    UImage* ItemIcon;

    UPROPERTY(meta = (BindWidget))
    UTextBlock* StackCount;

    // Optional. Shown while a drag is hovering this slot, hidden otherwise.
    UPROPERTY(meta = (BindWidgetOptional))
    UImage* DropHighlight;

    // Optional. Shown while this slot is the held one. Only the hotbar's slots
    // have a use for it, so an inventory WBP can leave it out entirely.
    UPROPERTY(meta = (BindWidgetOptional))
    UImage* ActiveHighlight;

    // Optional. The ring drawn over the slot while a right-click quick-move
    // counts down. Its brush is a radial material with a scalar parameter
    // (QuickMoveRingParameter) that runs from 1, a full circle, down to 0.
    // Hidden when no countdown is running.
    UPROPERTY(meta = (BindWidgetOptional))
    UImage* QuickMoveRing;

    UPROPERTY(EditDefaultsOnly, Category = "Inventory|Quick Move")
    FName QuickMoveRingParameter = TEXT("Percent");

    // Widget class for the icon that follows the cursor during a drag.
    // Left unset, the slot clones its own class — so the thing you drag looks
    // exactly like the slot it came from.
    UPROPERTY(EditDefaultsOnly, Category = "Inventory|Drag")
    TSubclassOf<USlotWidget> DragVisualClass;

    // How far the icon fades in the source slot while its item is in flight
    UPROPERTY(EditDefaultsOnly, Category = "Inventory|Drag", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DragSourceOpacity = 0.3f;

private:
    int32 SlotIndex = -1;

    // Weak because the inventory lives on the pawn, which dies and respawns
    // while this widget stays in the viewport
    TWeakObjectPtr<UInventoryComponent> OwningInventory = nullptr;

    // Cached so a drag can rebuild the item's appearance without going back
    // to the inventory component
    UPROPERTY()
    TObjectPtr<UItemDefinition> ItemData = nullptr;

    int32 ItemCount = 0;

    // True between a press on this slot and the matching release. Cleared when
    // the press turns into a drag, so the release doesn't also read as a click.
    bool bPressed = false;

    // Builds the widget that follows the cursor
    USlotWidget* CreateDragVisual();

    void SetDraggedAppearance(bool bBeingDragged);
    void SetDropHighlightVisible(bool bVisible);
    void SetActiveHighlightVisible(bool bVisible);
    void SetQuickMoveRingVisible(bool bVisible);

    // Found on the owning controller the first time it is needed
    TWeakObjectPtr<UQuickMoveComponent> QuickMove;

    bool bQuickMoveRingShown = false;

    // Bound to the drag operation's own OnDrop/OnDragCancelled so the source
    // slot un-dims no matter how the drag ends — including a drop the server
    // ends up rejecting, which produces no replication to repaint us.
    UFUNCTION()
    void HandleDragFinished(UDragDropOperation* Operation);
};
