// Fill out your copyright notice in the Description page of Project Settings.

#include "InventoryWidget.h"
#include "SlotWidget.h"
#include "ItemDragDropOperation.h"
#include "QuickMoveComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/Image.h"
#include "Components/UniformGridPanel.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/UniformGridSlot.h"
#include "InventoryComponent.h"
#include "InventoryTypes.h"

void UInventoryWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
}

void UInventoryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    if (!ProcessArrow) { return; }

    if (UMaterialInstanceDynamic* Material = ProcessArrow->GetDynamicMaterial())
    {
        Material->SetScalarParameterValue(ProcessArrowParameter, FMath::Max(GetProcessFraction(), 0.0f));
    }
}

bool UInventoryWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
    Super::NativeOnDrop(InGeometry, InDragDropEvent, InOperation);

    return Cast<UItemDragDropOperation>(InOperation) != nullptr;
}

void UInventoryWidget::NativeConstruct()
{
    Super::NativeConstruct();

    // The source is pushed in from outside via SetInventorySource, so there
    // may not be one yet. If there is, repaint — the inventory could have
    // changed while this widget was hidden.
    RefreshInventoryUI();
}

void UInventoryWidget::SetInventorySource(UInventoryComponent* InInventoryComponent)
{
    // Already showing this one, just make sure it's up to date
    if (InventoryComponent == InInventoryComponent)
    {
        RefreshInventoryUI();
        return;
    }

    // Stop listening to the previous source, otherwise a chest we've closed
    // keeps repainting this widget after we've switched back to the player
    UnbindFromInventory();

    InventoryComponent = InInventoryComponent;

    if (IsValid(InventoryComponent))
    {
        InventoryComponent->OnSlotChanged.AddUniqueDynamic(this, &UInventoryWidget::HandleSlotChanged);
    }

    // Before the repaint — a subclass painting extra state per slot needs its
    // own pointer to the new source by the time UpdateSlotVisual runs
    OnInventorySourceChanged();

    RefreshInventoryUI();
}

void UInventoryWidget::OnInventorySourceChanged()
{
}

void UInventoryWidget::UnbindFromInventory()
{
    if (IsValid(InventoryComponent))
    {
        InventoryComponent->OnSlotChanged.RemoveDynamic(this, &UInventoryWidget::HandleSlotChanged);
    }

    InventoryComponent = nullptr;
}

void UInventoryWidget::RefreshInventoryUI()
{
    // The grid itself isn't checked here — a subclass may be laying its slots
    // out somewhere else entirely, and BuildSlotGrid is what knows where
    if (!SlotWidgetClass || !IsValid(InventoryComponent))
    {
        return;
    }

    BuildSlotGrid(InventoryComponent->GetNumSlots());

    for (int32 i = 0; i < SlotWidgets.Num(); ++i)
    {
        // Re-stamped on every refresh rather than once at creation. BuildSlotGrid
        // reuses the existing widgets when the slot count hasn't changed, so
        // after a respawn these would otherwise still name the dead pawn's
        // inventory and a drag out of them would carry the wrong source.
        if (IsValid(SlotWidgets[i]))
        {
            SlotWidgets[i]->SetOwningInventory(InventoryComponent);
        }

        UpdateSlotVisual(i);
    }
}

USlotWidget* UInventoryWidget::CreateSlotWidget()
{
    USlotWidget* NewSlot = CreateWidget<USlotWidget>(this, SlotWidgetClass);
    if (!IsValid(NewSlot)) { return nullptr; }

    NewSlot->OnSlotClicked.AddUniqueDynamic(this, &UInventoryWidget::HandleSlotClicked);
    NewSlot->OnSlotDroppedOn.AddUniqueDynamic(this, &UInventoryWidget::HandleSlotDroppedOn);
    NewSlot->OnSlotRightClicked.AddUniqueDynamic(this, &UInventoryWidget::HandleSlotRightClicked);

    return NewSlot;
}

void UInventoryWidget::BuildSlotGrid(int32 NumSlots)
{
    if (!SlotGrid) { return; }

    // Already the right size. Rebuilding would throw away the widgets we
    // want to keep updating in place.
    if (SlotWidgets.Num() == NumSlots) { return; }

    SlotGrid->ClearChildren();
    SlotWidgets.Reset();

    const int32 Columns = FMath::Max(1, ColumnCount);

    for (int32 i = 0; i < NumSlots; ++i)
    {
        USlotWidget* NewSlot = CreateSlotWidget();

        // Bail rather than skip — the array index has to stay equal to the
        // slot index. A short array just means we try again next refresh.
        if (!IsValid(NewSlot))
        {
            UE_LOG(LogTemp, Warning, TEXT("UInventoryWidget: failed to create slot widget %d"), i);
            return;
        }

        if (UUniformGridSlot* GridSlot = SlotGrid->AddChildToUniformGrid(NewSlot))
        {
            GridSlot->SetRow(i / Columns);
            GridSlot->SetColumn(i % Columns);
        }

        SlotWidgets.Add(NewSlot);
    }
}

void UInventoryWidget::UpdateSlotVisual(int32 SlotIndex)
{
    if (!SlotWidgets.IsValidIndex(SlotIndex)) { return; }

    USlotWidget* SlotWidget = SlotWidgets[SlotIndex];
    if (!IsValid(SlotWidget)) { return; }

    // On a client the replicated slot array can still be empty this frame,
    // so a missing slot just means "nothing to show here yet".
    // Named InventorySlot because UWidget already has a member called Slot.
    const FInventorySlot* InventorySlot = IsValid(InventoryComponent) ? InventoryComponent->GetSlot(SlotIndex) : nullptr;

    if (InventorySlot)
    {
        SlotWidget->SetSlotData(SlotIndex, InventorySlot->ItemDef, InventorySlot->Quantity);
    }
    else
    {
        SlotWidget->SetSlotData(SlotIndex, nullptr, 0);
    }
}

void UInventoryWidget::HandleSlotClicked(int32 SlotIndex)
{
    // Handle slot click — open context menu, select item, etc.
    // Moving items lives here (or in drag & drop) via InventoryComponent->Server_MoveItem.
}

void UInventoryWidget::HandleSlotDroppedOn(UInventoryComponent* SourceInventory, int32 FromSlotIndex, int32 ToSlotIndex)
{
    if (!IsValid(InventoryComponent) || !IsValid(SourceInventory)) { return; }

    // The RPCs' own validation would reject these anyway, but a failed
    // validation kicks the client off the server, so screen them here first.
    // Each index is checked against the inventory it actually belongs to.
    if (FromSlotIndex < 0 || FromSlotIndex >= SourceInventory->GetNumSlots()) { return; }
    if (ToSlotIndex < 0 || ToSlotIndex >= InventoryComponent->GetNumSlots()) { return; }

    const bool bSameInventory = SourceInventory == InventoryComponent;
    if (bSameInventory && FromSlotIndex == ToSlotIndex) { return; }

    // Nothing repaints yet — the slots update when the server's change
    // replicates back and fires OnSlotChanged.
    if (bSameInventory)
    {
        InventoryComponent->Server_MoveItem(FromSlotIndex, ToSlotIndex);
    }
    else if (IsLocallyOwned(InventoryComponent))
    {
        // Taking something out of a crate. Sent on the destination, which is
        // one of ours, so the RPC has an owned actor to travel through.
        InventoryComponent->Server_TransferItem(SourceInventory, FromSlotIndex, ToSlotIndex);
    }
    else if (IsLocallyOwned(SourceInventory))
    {
        // Putting something into a crate. The destination belongs to the world
        // rather than to us, so the same move is sent from the source end.
        SourceInventory->Server_TransferItemTo(InventoryComponent, FromSlotIndex, ToSlotIndex);
    }
    else
    {
        // Neither end is ours — nothing this client sends could be routed
        UE_LOG(LogTemp, Warning, TEXT("UInventoryWidget: no owned route for a transfer between two remote inventories"));
    }
}

void UInventoryWidget::HandleSlotRightClicked(int32 SlotIndex)
{
    if (!IsValid(InventoryComponent)) { return; }
    if (SlotIndex < 0 || SlotIndex >= InventoryComponent->GetNumSlots()) { return; }

    const APlayerController* Owner = GetOwningPlayer();
    UQuickMoveComponent* QuickMove = IsValid(Owner) ? Owner->FindComponentByClass<UQuickMoveComponent>() : nullptr;

    if (IsValid(QuickMove))
    {
        QuickMove->Toggle(InventoryComponent, SlotIndex);
    }
}

bool UInventoryWidget::IsLocallyOwned(const UInventoryComponent* Component) const
{
    if (!IsValid(Component)) { return false; }

    const AActor* ComponentOwner = Component->GetOwner();
    if (!IsValid(ComponentOwner)) { return false; }

    // The controller as well as the pawn, since an inventory doesn't have to
    // live on the pawn to belong to the player
    return ComponentOwner == GetOwningPlayerPawn() || ComponentOwner == GetOwningPlayer();
}

void UInventoryWidget::HandleSlotChanged(int32 SlotIndex)
{
    // A slot can replicate in before the grid has been built
    if (!SlotWidgets.IsValidIndex(SlotIndex))
    {
        RefreshInventoryUI();
        return;
    }

    UpdateSlotVisual(SlotIndex);
}