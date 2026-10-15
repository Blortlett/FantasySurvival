// Fill out your copyright notice in the Description page of Project Settings.


#include "HotbarComponent.h"

#include "ConsumableItemData.h"
#include "EquippableItemData.h"
#include "ItemDefinition.h"
#include "ArmourItemData.h"
#include "Net/UnrealNetwork.h"

UHotbarComponent::UHotbarComponent()
{
	// The one thing the hotbar changes about an inventory. Everything else —
	// stacking, moving, replication — is whatever the base class already does.
	NumSlots = HotbarSlotCount;
}

void UHotbarComponent::BeginPlay()
{
	// Guards against a Blueprint subclass widening it. Super fills the slot
	// array from NumSlots, so this has to happen before it runs.
	NumSlots = HotbarSlotCount;

	Super::BeginPlay();

	// Only the server owns the active slot; clients receive it through
	// OnRep_ActiveSlotIndex, so they have nothing to re-validate.
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		OnSlotChanged.AddDynamic(this, &UHotbarComponent::HandleSlotChanged);
	}
}

void UHotbarComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Not owner-only — everyone needs to see what you're holding
	DOREPLIFETIME(UHotbarComponent, ActiveSlotIndex);
}

UItemDefinition* UHotbarComponent::GetActiveItem() const
{
	// GetSlot returns null for INDEX_NONE, so empty hands fall out of this
	const FInventorySlot* Slot = GetSlot(ActiveSlotIndex);

	return (Slot && !Slot->IsEmpty()) ? Slot->ItemDef : nullptr;
}

bool UHotbarComponent::Server_UseSlot_Validate(int32 SlotIndex)
{
	return SlotIndex >= 0 && SlotIndex < NumSlots;
}

void UHotbarComponent::Server_UseSlot_Implementation(int32 SlotIndex)
{
	const FInventorySlot* Slot = GetSlot(SlotIndex);

	// Pressing an empty slot is how you go back to bare hands
	if (!Slot || Slot->IsEmpty())
	{
		SetActiveSlotIndex(INDEX_NONE);
		return;
	}

	// Pressing the slot you're already holding puts the item away
	if (SlotIndex == ActiveSlotIndex)
	{
		SetActiveSlotIndex(INDEX_NONE);
		return;
	}

	UItemDefinition* ItemDef = Slot->ItemDef;

	if (ItemDef->IsA<UEquippableItemData>() || ItemDef->IsA<UArmourItemData>())
	{
		SetActiveSlotIndex(SlotIndex);
	}
	else if (ItemDef->IsA<UConsumableItemData>())
	{
		// Listeners get the item while it's still on the stack, since they need
		// to read the restore amounts off it
		OnItemUsed.Broadcast(ItemDef, SlotIndex);

		RemoveItem(SlotIndex, 1);
	}

	// Anything else is a plain resource like wood — its key does nothing
}

void UHotbarComponent::SetActiveSlotIndex(int32 NewSlotIndex)
{
	if (ActiveSlotIndex == NewSlotIndex) { return; }

	const int32 OldSlotIndex = ActiveSlotIndex;
	ActiveSlotIndex = NewSlotIndex;

	// Remember what's in there so HandleSlotChanged can spot the item leaving
	ActiveItemDef = GetActiveItem();

	// OnRep doesn't run on the machine that made the change, so fire here for
	// the server and the listen server host
	OnActiveSlotChanged.Broadcast(ActiveSlotIndex, OldSlotIndex);
}

void UHotbarComponent::OnRep_ActiveSlotIndex(int32 OldSlotIndex)
{
	OnActiveSlotChanged.Broadcast(ActiveSlotIndex, OldSlotIndex);
}

void UHotbarComponent::HandleSlotChanged(int32 SlotIndex)
{
	if (SlotIndex != ActiveSlotIndex) { return; }

	// The stack was dragged away, used up, or swapped for a different item, so
	// the player can't still be holding it. A change that leaves the same item
	// in place — topping the stack up, for instance — is left alone.
	if (GetActiveItem() != ActiveItemDef)
	{
		SetActiveSlotIndex(INDEX_NONE);
	}
}
