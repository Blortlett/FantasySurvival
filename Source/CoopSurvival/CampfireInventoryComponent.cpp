// Fill out your copyright notice in the Description page of Project Settings.


#include "CampfireInventoryComponent.h"
#include "ItemDefinition.h"
#include "InventoryTypes.h"

UCampfireInventoryComponent::UCampfireInventoryComponent()
{
    // Players put wood and raw meat in, so the inherited gate has to be open.
    // Which slots take what is the filter's business, not this flag's.
    bAcceptsDeposits = true;

    // Overwritten in OnRegister once the Blueprint's NumOutputSlots is known.
    // A sane value in the meantime keeps the CDO consistent.
    NumSlots = FirstOutputSlotIndex + NumOutputSlots;
}

void UCampfireInventoryComponent::OnRegister()
{
    NumSlots = FirstOutputSlotIndex + FMath::Max(1, NumOutputSlots);

    Super::OnRegister();
}

ECampfireSlotRole UCampfireInventoryComponent::GetSlotRole(int32 _SlotIndex) const
{
    if (_SlotIndex == FuelSlotIndex) { return ECampfireSlotRole::Fuel; }
    if (_SlotIndex == InputSlotIndex) { return ECampfireSlotRole::Input; }

    return ECampfireSlotRole::Output;
}

const FCookingRecipe* UCampfireInventoryComponent::FindRecipe(const UItemDefinition* _ItemDef) const
{
    if (!IsValid(_ItemDef)) { return nullptr; }

    return Recipes.FindByPredicate([_ItemDef](const FCookingRecipe& Recipe)
    {
        return Recipe.Input == _ItemDef && IsValid(Recipe.Output) && Recipe.OutputQuantity > 0;
    });
}

bool UCampfireInventoryComponent::HasRoomForOutput(const FCookingRecipe& _Recipe) const
{
    if (!IsValid(_Recipe.Output)) { return false; }

    int32 Room = 0;

    for (int32 SlotIndex = FirstOutputSlotIndex; SlotIndex <= GetLastOutputSlotIndex(); ++SlotIndex)
    {
        const FInventorySlot* OutputSlot = GetSlot(SlotIndex);
        if (!OutputSlot) { continue; }

        if (OutputSlot->IsEmpty())                       { Room += _Recipe.Output->MaxStackSize; }
        else if (OutputSlot->ItemDef == _Recipe.Output)  { Room += _Recipe.Output->MaxStackSize - OutputSlot->Quantity; }

        if (Room >= _Recipe.OutputQuantity) { return true; }
    }

    return false;
}

int32 UCampfireInventoryComponent::GetFuelCount() const
{
    const FInventorySlot* FuelSlot = GetSlot(FuelSlotIndex);

    // On a client the slots may not have replicated yet, which reads the same
    // way as an empty fuel slot — the panel just shows the fire as unlightable
    // until they arrive
    return (FuelSlot && !FuelSlot->IsEmpty()) ? FuelSlot->Quantity : 0;
}

bool UCampfireInventoryComponent::CanAcceptItemInSlot(int32 _SlotIndex, const UItemDefinition* _ItemDef) const
{
    // A slot being emptied rather than filled. Nothing to vet.
    if (_ItemDef == nullptr) { return true; }

    switch (GetSlotRole(_SlotIndex))
    {
    case ECampfireSlotRole::Fuel:
        return FuelItemType.IsValid() && _ItemDef->ItemType.MatchesTag(FuelItemType);

    case ECampfireSlotRole::Input:
        return FindRecipe(_ItemDef) != nullptr;

    case ECampfireSlotRole::Output:
        // The cook tick writes here through AddItemToSlot, which never asks
        // this. So the only way in is the fire's own, and the only thing a
        // player can do is take.
        return false;
    }

    return false;
}
