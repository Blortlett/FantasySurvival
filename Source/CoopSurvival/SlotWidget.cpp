// Fill out your copyright notice in the Description page of Project Settings.


#include "SlotWidget.h"
#include "InventoryComponent.h"
#include "ItemDefinition.h"
#include "ItemDragDropOperation.h"
#include "QuickMoveComponent.h"
#include "Components/Image.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/TextBlock.h"
#include "ArmourComponent.h"
#include "GameFramework/Pawn.h"

void USlotWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    // A UserWidget defaults to SelfHitTestInvisible, which would mean none of
    // the mouse overrides below ever fire. Forced here rather than left to the
    // WBP so a slot can't be made undraggable by a designer setting.
    SetVisibility(ESlateVisibility::Visible);

    SetDropHighlightVisible(false);
    SetActiveHighlightVisible(false);
    SetQuickMoveRingVisible(false);
}

void USlotWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    if (!QuickMoveRing) { return; }

    if (!QuickMove.IsValid())
    {
        const APlayerController* Owner = GetOwningPlayer();
        QuickMove = IsValid(Owner) ? Owner->FindComponentByClass<UQuickMoveComponent>() : nullptr;
    }

    const float Remaining = QuickMove.IsValid()
        ? QuickMove->GetRemainingFraction(OwningInventory.Get(), SlotIndex)
        : -1.0f;

    if (Remaining < 0.0f)
    {
        if (bQuickMoveRingShown) { SetQuickMoveRingVisible(false); }
        return;
    }

    if (!bQuickMoveRingShown) { SetQuickMoveRingVisible(true); }

    if (UMaterialInstanceDynamic* Material = QuickMoveRing->GetDynamicMaterial())
    {
        Material->SetScalarParameterValue(QuickMoveRingParameter, Remaining);
    }
}

void USlotWidget::SetOwningInventory(UInventoryComponent* InInventoryComponent)
{
    OwningInventory = InInventoryComponent;
}

void USlotWidget::SetActiveHighlight(bool bActive)
{
    SetActiveHighlightVisible(bActive);
}

void USlotWidget::SetSlotData(int32 InSlotIndex, UItemDefinition* InItemData, int32 InCount)
{
    SlotIndex = InSlotIndex;
    ItemData = InItemData;
    ItemCount = InCount;

    // Any repaint means the slot's contents are authoritative again, so drop
    // whatever drag-in-progress dimming was applied.
    SetDraggedAppearance(false);

    // Empty slot: clear the icon and hide the count.
    if (!InItemData || InCount <= 0)
    {
        ItemData = nullptr;
        ItemCount = 0;

        if (ItemIcon)
        {
            ItemIcon->SetBrushFromSoftTexture(nullptr);
            ItemIcon->SetVisibility(ESlateVisibility::Hidden);
        }
        if (StackCount)
        {
            StackCount->SetVisibility(ESlateVisibility::Hidden);
        }
        return;
    }

    if (ItemIcon)
    {
        ItemIcon->SetBrushFromSoftTexture(InItemData->Icon);
        ItemIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
    }

    if (StackCount)
    {
        // Only show a stack count for stackable items with more than one.
        if (InCount > 1)
        {
            StackCount->SetText(FText::AsNumber(InCount));
            StackCount->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
        else
        {
            StackCount->SetVisibility(ESlateVisibility::Hidden);
        }
    }
}

FReply USlotWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);

    // On the press, so the countdown starts the moment the button goes down
    if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
    {
        if (IsSlotEmpty()) { return FReply::Unhandled(); }

        OnSlotRightClicked.Broadcast(SlotIndex);
        return FReply::Handled();
    }

    if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
    {
        return FReply::Unhandled();
    }

    bPressed = true;

    // Arms drag detection without committing to it. Slate decides whether this
    // press became a drag or a click once the mouse moves (or doesn't).
    return FReply::Handled().DetectDrag(TakeWidget(), EKeys::LeftMouseButton);
}

FReply USlotWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);

    if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed)
    {
        return FReply::Unhandled();
    }

    bPressed = false;

    // Released without ever crossing the drag threshold — that's a click
    OnSlotClicked.Broadcast(SlotIndex);

    return FReply::Handled().ReleaseMouseCapture();
}

void USlotWidget::NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation)
{
    Super::NativeOnDragDetected(InGeometry, InMouseEvent, OutOperation);

    // The press became a drag, so the eventual release isn't a click
    bPressed = false;
    OutOperation = nullptr;

    if (IsSlotEmpty()) { return; }

    UItemDragDropOperation* DragOp = NewObject<UItemDragDropOperation>(GetTransientPackage(), UItemDragDropOperation::StaticClass());
    if (!IsValid(DragOp)) { return; }

    DragOp->SourceInventory = OwningInventory.Get();
    DragOp->SourceSlotIndex = SlotIndex;
    DragOp->ItemDef = ItemData;
    DragOp->Quantity = ItemCount;
    DragOp->SourceSlot = this;
    DragOp->Pivot = EDragPivot::CenterCenter;
    DragOp->DefaultDragVisual = CreateDragVisual();

    DragOp->OnDrop.AddDynamic(this, &USlotWidget::HandleDragFinished);
    DragOp->OnDragCancelled.AddDynamic(this, &USlotWidget::HandleDragFinished);

    SetDraggedAppearance(true);

    OutOperation = DragOp;
}

USlotWidget* USlotWidget::CreateDragVisual()
{
    const TSubclassOf<USlotWidget> VisualClass = DragVisualClass ? DragVisualClass : TSubclassOf<USlotWidget>(GetClass());

    USlotWidget* Visual = CreateWidget<USlotWidget>(this, VisualClass);
    if (!IsValid(Visual)) { return nullptr; }

    Visual->SetSlotData(SlotIndex, ItemData, ItemCount);

    // Must come after construction — NativeOnInitialized forces Visible, and a
    // hit-testable widget glued to the cursor would intercept every drop.
    Visual->SetVisibility(ESlateVisibility::HitTestInvisible);

    return Visual;
}

bool USlotWidget::NativeOnDragOver(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
    Super::NativeOnDragOver(InGeometry, InDragDropEvent, InOperation);

    return Cast<UItemDragDropOperation>(InOperation) != nullptr;
}

void USlotWidget::NativeOnDragEnter(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
    Super::NativeOnDragEnter(InGeometry, InDragDropEvent, InOperation);

    if (Cast<UItemDragDropOperation>(InOperation))
    {
        SetDropHighlightVisible(true);
    }
}

void USlotWidget::NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
    Super::NativeOnDragLeave(InDragDropEvent, InOperation);

    SetDropHighlightVisible(false);
}

bool USlotWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
    Super::NativeOnDrop(InGeometry, InDragDropEvent, InOperation);

    SetDropHighlightVisible(false);

    const UItemDragDropOperation* DragOp = Cast<UItemDragDropOperation>(InOperation);
    if (!DragOp)
    {
        return false;
    }
    //Armour checks
    if (DragOp->bIsEquippedArmour)
    {
        UInventoryComponent* DestinationInventory = GetOwningInventory();
        const int32 DestinationSlotIndex = GetSlotIndex();
        
        if (!IsValid(DestinationInventory) || DestinationSlotIndex < 0)
        {
            return false;
        }
        
        APawn* Pawn = GetOwningPlayerPawn();
        UArmourComponent* ArmourComponent = Pawn ? Pawn->FindComponentByClass<UArmourComponent>() : nullptr;
        
        if (!IsValid(ArmourComponent))
        {
            return false;
        }
        
        ArmourComponent->Server_UnequipArmour(DragOp->ArmourSlot, DestinationInventory, DestinationSlotIndex);
        return true;
    }
    
    if (!DragOp || DragOp->SourceSlotIndex < 0 || SlotIndex < 0)
    {
        return false;
    }
    
    

    // Dropped back where it came from. Handled, so the operation completes
    // normally instead of being reported as cancelled. The inventories have to
    // match as well as the index — hotbar slot 2 and backpack slot 2 are both
    // "2" but are not the same slot.
    if (DragOp->SourceInventory == OwningInventory.Get() && DragOp->SourceSlotIndex == SlotIndex)
    {
        return true;
    }

    OnSlotDroppedOn.Broadcast(DragOp->SourceInventory, DragOp->SourceSlotIndex, SlotIndex);
    return true;
}

void USlotWidget::HandleDragFinished(UDragDropOperation* Operation)
{
    SetDraggedAppearance(false);
}

void USlotWidget::SetDraggedAppearance(bool bBeingDragged)
{
    if (!ItemIcon) { return; }

    ItemIcon->SetRenderOpacity(bBeingDragged ? DragSourceOpacity : 1.0f);

    if (StackCount)
    {
        StackCount->SetRenderOpacity(bBeingDragged ? DragSourceOpacity : 1.0f);
    }
}

void USlotWidget::SetDropHighlightVisible(bool bVisible)
{
    if (DropHighlight)
    {
        DropHighlight->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    }
}

void USlotWidget::SetQuickMoveRingVisible(bool bVisible)
{
    bQuickMoveRingShown = bVisible;

    if (QuickMoveRing)
    {
        QuickMoveRing->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    }
}

void USlotWidget::SetActiveHighlightVisible(bool bVisible)
{
    if (ActiveHighlight)
    {
        ActiveHighlight->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    }
}
