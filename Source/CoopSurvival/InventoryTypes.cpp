#include "InventoryTypes.h"
#include "InventoryComponent.h"

void FInventorySlot::PostReplicatedAdd(const FInventoryList& InArraySerializer)
{
    if (InArraySerializer.OwnerComponent.IsValid())
        InArraySerializer.OwnerComponent->BroadcastSlotChanged(SlotIndex);
}

void FInventorySlot::PostReplicatedChange(const FInventoryList& InArraySerializer)
{
    if (InArraySerializer.OwnerComponent.IsValid())
        InArraySerializer.OwnerComponent->BroadcastSlotChanged(SlotIndex);
}

void FInventorySlot::PreReplicatedRemove(const FInventoryList& InArraySerializer)
{
    if (InArraySerializer.OwnerComponent.IsValid())
        InArraySerializer.OwnerComponent->BroadcastSlotChanged(SlotIndex);
}

FInventorySlot* FInventoryList::FindSlot(int32 SlotIndex)
{
    for (FInventorySlot& Slot : Slots)
    {
        if (Slot.SlotIndex == SlotIndex) return &Slot;
    }
    return nullptr;
}