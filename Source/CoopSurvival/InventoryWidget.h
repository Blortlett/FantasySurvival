// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InventoryWidget.generated.h"

class UImage;
class UUniformGridPanel;
class USlotWidget;
class UInventoryComponent;

/**
 *
 */
UCLASS()
class COOPSURVIVAL_API UInventoryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    virtual void RefreshInventoryUI();

    // Called once to tell this widget which inventory to display.
    // lets you point it at a chest/container instead of the player.
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    void SetInventorySource(UInventoryComponent* InInventoryComponent);

    // Whatever this widget is currently displaying. Null until something
    // calls SetInventorySource.
    UFUNCTION(BlueprintPure, Category = "Inventory")
    UInventoryComponent* GetInventorySource() const { return InventoryComponent; }

    // Handed the actor whose panel this is, just before the source is set, and
    // null again when the panel closes. A plain inventory has no use for it; a
    // panel with controls on it as well as slots needs the actor those controls
    // act on, which the inventory component alone doesn't give it.
    virtual void SetContainerActor(AActor* _Container) {}

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;

    // Pushes GetProcessFraction into ProcessArrow's material. Returns at once on
    // a panel without the arrow.
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // A station panel's progress arrow, between its input and output. Its brush
    // should be M_ProcessArrow (or anything with a 0-1 scalar named by
    // ProcessArrowParameter). Optional: plain inventories have none.
    UPROPERTY(meta = (BindWidgetOptional))
    UImage* ProcessArrow;

    UPROPERTY(EditDefaultsOnly, Category = "Inventory|Process Arrow")
    FName ProcessArrowParameter = TEXT("Percent");

    // How far through its current item the station behind this panel is, 0 to
    // 1, or below 0 when it's idle, which shows the arrow empty
    virtual float GetProcessFraction() const { return -1.0f; }

    // Takes any item drop that lands on the panel but not on a slot, and does
    // nothing with it. The panel's background has to be hit-testable for the
    // drop to get here; otherwise it falls through to UWorldDropZoneWidget
    // underneath and the stack is put on the ground.
    virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

    // Optional so a panel that lays its slots out some other way — labelled
    // boxes rather than one grid — can leave it out entirely
    UPROPERTY(meta = (BindWidgetOptional))
    UUniformGridPanel* SlotGrid;

    // Assign WBP_InventorySlot to this in the widget's Class Defaults
    UPROPERTY(EditDefaultsOnly, Category = "Inventory")
    TSubclassOf<USlotWidget> SlotWidgetClass;

    UPROPERTY(EditDefaultsOnly, Category = "Inventory")
    int32 ColumnCount = 6;

    UPROPERTY()
    UInventoryComponent* InventoryComponent;

    // One slot widget per inventory slot. The array index IS the slot index,
    // so a slot change only has to repaint a single widget instead of
    // rebuilding the whole grid.
    UPROPERTY()
    TArray<TObjectPtr<USlotWidget>> SlotWidgets;

    // Runs when SetInventorySource has swapped the component, before anything
    // is repainted, so a subclass can cache its own view of the new source and
    // have it ready for the first UpdateSlotVisual call.
    virtual void OnInventorySourceChanged();

    // Creates the slot widgets and lays them out in the grid.
    // Does nothing if the grid already matches the requested slot count.
    // Overridden by a panel whose slots don't all go in the same container.
    virtual void BuildSlotGrid(int32 NumSlots);

    // Builds one slot widget and wires its click and drop delegates. What it
    // gets parented to is the caller's business.
    USlotWidget* CreateSlotWidget();

    // Pushes one slot's current contents into its widget
    virtual void UpdateSlotVisual(int32 SlotIndex);

    // Stops listening to the current source and clears it
    virtual void UnbindFromInventory();

    UFUNCTION()
    virtual void HandleSlotClicked(int32 SlotIndex);

    // Starts or cancels the slot's quick-move countdown on the controller's
    // UQuickMoveComponent
    UFUNCTION()
    void HandleSlotRightClicked(int32 SlotIndex);

    // Bound to every slot's USlotWidget::OnSlotDroppedOn. The slots report the
    // gesture, this decides what it means for the inventories behind them.
    UFUNCTION()
    virtual void HandleSlotDroppedOn(UInventoryComponent* SourceInventory, int32 FromSlotIndex, int32 ToSlotIndex);

    // Bound to UInventoryComponent::OnSlotChanged
    UFUNCTION()
    virtual void HandleSlotChanged(int32 SlotIndex);

    // Whether a server RPC sent on this component would reach the server
    // Only true for components on an actor this client owns
    bool IsLocallyOwned(const UInventoryComponent* Component) const;
};