// Fill out your copyright notice in the Description page of Project Settings.


#include "RuneAltarInventoryComponent.h"
#include "InventoryTypes.h"
#include "ItemDefinition.h"
#include "RuneItemData.h"

bool FRuneInfusionRecipe::IsComplete() const
{
    return IsValid(RawRune) && IsValid(InfusedRune) && RawRuneCost > 0 && InfusedRuneYield > 0;
}

URuneAltarInventoryComponent::URuneAltarInventoryComponent()
{
    // Players feed the altar by hand, so the inherited gate has to be open.
    // Which slots take what is the filter's business, not this flag's.
    bAcceptsDeposits = true;

    // One in, one out. The roles are read off the index, so this count is the
    // layout rather than a capacity anyone should tune.
    NumSlots = 2;
}

void URuneAltarInventoryComponent::PostLoad()
{
    Super::PostLoad();

#if WITH_EDITORONLY_DATA
    if (Recipes.Num() == 0 && Infusion.IsComplete())
    {
        Recipes.Add(Infusion);
    }
#endif
}

const FRuneInfusionRecipe* URuneAltarInventoryComponent::GetRecipe(int32 _Index) const
{
    return Recipes.IsValidIndex(_Index) ? &Recipes[_Index] : nullptr;
}

ERuneAltarSlotRole URuneAltarInventoryComponent::GetSlotRole(int32 _SlotIndex) const
{
    return (_SlotIndex == InputSlotIndex) ? ERuneAltarSlotRole::Input : ERuneAltarSlotRole::Output;
}

int32 URuneAltarInventoryComponent::GetRawRuneCount() const
{
    const FInventorySlot* InputSlot = GetSlot(InputSlotIndex);

    // On a client the slots may not have replicated yet, which reads the same
    // way as an empty input slot — the panel just shows the altar as unable to
    // start until they arrive
    return (InputSlot && !InputSlot->IsEmpty()) ? InputSlot->Quantity : 0;
}

bool URuneAltarInventoryComponent::HasRoomForYield(const FRuneInfusionRecipe& _Recipe) const
{
    if (!_Recipe.IsComplete()) { return false; }

    const FInventorySlot* OutputSlot = GetSlot(OutputSlotIndex);
    if (!OutputSlot) { return false; }

    // A leftover of some other element blocks the slot outright. Nothing clears
    // it but a player taking it out.
    if (!OutputSlot->IsEmpty() && OutputSlot->ItemDef != _Recipe.InfusedRune) { return false; }

    const int32 Existing = OutputSlot->IsEmpty() ? 0 : OutputSlot->Quantity;

    return _Recipe.InfusedRune->MaxStackSize - Existing >= _Recipe.InfusedRuneYield;
}

bool URuneAltarInventoryComponent::CanAcceptItemInSlot(int32 _SlotIndex, const UItemDefinition* _ItemDef) const
{
    // A slot being emptied rather than filled. Nothing to vet.
    if (_ItemDef == nullptr) { return true; }

    switch (GetSlotRole(_SlotIndex))
    {
    case ERuneAltarSlotRole::Input:
        // Matched against the recipes' own inputs, so an altar takes the raw
        // materials it has been given recipes for and nothing else
        return Recipes.ContainsByPredicate([_ItemDef](const FRuneInfusionRecipe& Recipe)
        {
            return IsValid(Recipe.RawRune) && Recipe.RawRune == _ItemDef;
        });

    case ERuneAltarSlotRole::Output:
        // The infusion tick writes here through AddItemToSlot, which never asks
        // this. So the only way in is the altar's own, and the only thing a
        // player can do is take.
        return false;
    }

    return false;
}
