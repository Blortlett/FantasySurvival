#include "LootTable.h"
#include "ItemDefinition.h"

namespace
{
    // Turns an entry into a result, rolling its quantity range
    void AppendRoll(TArray<FLootRollResult>& OutResults, const FLootTableEntry& Entry)
    {
        const int32 Min = FMath::Max(1, Entry.MinQuantity);
        const int32 Max = FMath::Max(Min, Entry.MaxQuantity);

        FLootRollResult& Result = OutResults.AddDefaulted_GetRef();
        Result.ItemDef = Entry.ItemDef;
        Result.Quantity = FMath::RandRange(Min, Max);
    }
}

void ULootTable::RollLoot(TArray<FLootRollResult>& OutResults) const
{
    OutResults.Reset();

    RollStacks(OutResults);

    // Asked after the stacks are settled, so whatever an item brings with it
    // rides along on top of the table's ceiling. Only the items the table
    // rolled are asked — the extras just added are not, so an extra can't
    // bring extras of its own.
    const int32 NumRolled = OutResults.Num();

    for (int32 i = 0; i < NumRolled; ++i)
    {
        if (const UItemDefinition* ItemDef = OutResults[i].ItemDef)
        {
            ItemDef->AppendLootExtras(OutResults);
        }
    }
}

void ULootTable::RollStacks(TArray<FLootRollResult>& OutResults) const
{
    const int32 Ceiling = FMath::Max(1, MaxStacks);
    const int32 Floor = FMath::Clamp(MinStacks, 0, Ceiling);

    // Indices rather than copies, so the entries themselves are read straight
    // out of the asset. Split by kind — guaranteed entries are taken first and
    // never re-attempted, the rest are drawn from repeatedly.
    TArray<int32> Guaranteed;
    TArray<int32> Optional;

    for (int32 i = 0; i < Entries.Num(); ++i)
    {
        // An entry with no item can't produce anything, and would otherwise
        // take up one of the MaxStacks places
        if (!IsValid(Entries[i].ItemDef)) { continue; }

        if (Entries[i].bGuaranteed)
        {
            Guaranteed.Add(i);
        }
        else
        {
            Optional.Add(i);
        }
    }

    for (const int32 Index : Guaranteed)
    {
        if (OutResults.Num() >= Ceiling) { return; }

        AppendRoll(OutResults, Entries[Index]);
    }

    // Shuffled so the ceiling isn't handed to whichever entries the designer
    // happened to list first
    for (int32 i = Optional.Num() - 1; i > 0; --i)
    {
        Optional.Swap(i, FMath::RandRange(0, i));
    }

    // The first pass is the real roll. Any pass after it exists only to drag
    // the result up to Floor, and stops the moment that's reached.
    int32 Passes = 0;

    while (OutResults.Num() < Ceiling && Optional.Num() > 0 && Passes < MaxRollPasses)
    {
        ++Passes;

        for (int32 i = 0; i < Optional.Num() && OutResults.Num() < Ceiling; )
        {
            const FLootTableEntry& Entry = Entries[Optional[i]];

            if (FMath::FRand() <= Entry.SpawnChance)
            {
                AppendRoll(OutResults, Entry);

                // Drawn entries leave the pool, so the same item can't fill the
                // whole chest across repeated passes
                if (!bAllowDuplicates)
                {
                    Optional.RemoveAt(i);
                    continue;
                }
            }

            ++i;
        }

        if (OutResults.Num() >= Floor) { break; }

        // Every entry left is a zero chance, so further passes would produce
        // nothing no matter how many we ran
        const bool bAnyRollable = Optional.ContainsByPredicate([this](const int32 Index)
        {
            return Entries[Index].SpawnChance > 0.0f;
        });

        if (!bAnyRollable) { break; }
    }
}
