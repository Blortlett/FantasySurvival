// Fill out your copyright notice in the Description page of Project Settings.


#include "HotbarWidget.h"
#include "HotbarComponent.h"
#include "SlotWidget.h"

void UHotbarWidget::OnInventorySourceChanged()
{
    Super::OnInventorySourceChanged();

    // Null for anything that isn't a hotbar, which leaves this widget behaving
    // exactly like the inventory it derives from
    Hotbar = Cast<UHotbarComponent>(InventoryComponent);

    if (IsValid(Hotbar))
    {
        Hotbar->OnActiveSlotChanged.AddUniqueDynamic(this, &UHotbarWidget::HandleActiveSlotChanged);
    }
}

void UHotbarWidget::UnbindFromInventory()
{
    if (IsValid(Hotbar))
    {
        Hotbar->OnActiveSlotChanged.RemoveDynamic(this, &UHotbarWidget::HandleActiveSlotChanged);
    }

    Hotbar = nullptr;

    Super::UnbindFromInventory();
}

void UHotbarWidget::UpdateSlotVisual(int32 SlotIndex)
{
    Super::UpdateSlotVisual(SlotIndex);

    if (!SlotWidgets.IsValidIndex(SlotIndex)) { return; }

    USlotWidget* SlotWidget = SlotWidgets[SlotIndex];
    if (!IsValid(SlotWidget)) { return; }

    // Read off the component every time rather than tracked here, so a widget
    // built after the active slot replicated still comes up highlighted. A
    // hotbar with empty hands has an active index of INDEX_NONE, which matches
    // no slot and so highlights none of them.
    const bool bActive = IsValid(Hotbar) && Hotbar->GetActiveSlotIndex() == SlotIndex;

    SlotWidget->SetActiveHighlight(bActive);
}

void UHotbarWidget::HandleActiveSlotChanged(int32 NewSlotIndex, int32 OldSlotIndex)
{
    // Either index can be INDEX_NONE — putting an item away, or taking the first
    // one out. UpdateSlotVisual ignores an index that isn't a real slot.
    UpdateSlotVisual(OldSlotIndex);
    UpdateSlotVisual(NewSlotIndex);
}

void UHotbarWidget::HandleSlotClicked(int32 SlotIndex)
{
    if (!IsValid(Hotbar)) { return; }

    // Screened because a failed Server_UseSlot validation would kick us
    if (SlotIndex < 0 || SlotIndex >= Hotbar->GetNumSlots()) { return; }

    // Same entry point as the number keys. The server decides whether that
    // means equipping the item, eating it, or nothing at all.
    Hotbar->Server_UseSlot(SlotIndex);
}
