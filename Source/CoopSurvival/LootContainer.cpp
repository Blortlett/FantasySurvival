// Fill out your copyright notice in the Description page of Project Settings.


#include "LootContainer.h"
#include "ContainerInventoryComponent.h"
#include "ItemDefinition.h"
#include "LootTable.h"

ALootContainer::ALootContainer(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
}

void ALootContainer::OnBeforeOpened(AActor* _Instigator)
{
    SpawnLoot();
}

void ALootContainer::SpawnLoot()
{
    if (bLootSpawned) { return; }

    // Marked before the roll rather than after, so a table that happens to
    // produce nothing still counts as stocked and the chest doesn't re-roll
    // every time somebody opens it
    bLootSpawned = true;

    if (!IsValid(LootTable) || !IsValid(Inventory)) { return; }

    TArray<FLootRollResult> RolledLoot;
    LootTable->RollLoot(RolledLoot);

    for (const FLootRollResult& Result : RolledLoot)
    {
        if (!IsValid(Result.ItemDef) || Result.Quantity <= 0) { continue; }

        // AddItem splits the roll across slots and respects MaxStackSize, so a
        // quantity larger than one stack still lands correctly
        int32 Remainder = 0;
        Inventory->AddItem(Result.ItemDef, Result.Quantity, Remainder);

        if (Remainder > 0)
        {
            UE_LOG(LogTemp, Warning, TEXT("%s: loot roll dropped %d x %s — the chest has no room left"),
                *GetName(), Remainder, *Result.ItemDef->GetName());
        }
    }
}
