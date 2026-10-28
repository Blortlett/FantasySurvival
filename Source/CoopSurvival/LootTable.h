#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "LootTable.generated.h"

class UItemDefinition;

// One item a table can produce, and the odds it does.
USTRUCT(BlueprintType)
struct FLootTableEntry
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot")
    TObjectPtr<UItemDefinition> ItemDef = nullptr;

    // Odds this entry produces anything, rolled once per attempt
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float SpawnChance = 0.5f;

    // Stack size when it does produce. Rolled evenly between the two.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "1"))
    int32 MinQuantity = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "1"))
    int32 MaxQuantity = 1;

    // Skips the chance roll entirely. Guaranteed entries are still counted
    // against MaxStacks, and are taken before anything else.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot")
    bool bGuaranteed = false;
};

// A single rolled entry: what to spawn and how much of it.
USTRUCT(BlueprintType)
struct FLootRollResult
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Loot")
    TObjectPtr<UItemDefinition> ItemDef = nullptr;

    UPROPERTY(BlueprintReadOnly, Category = "Loot")
    int32 Quantity = 0;
};

// A weighted list of items, rolled to stock a container.
 
UCLASS(BlueprintType)
class COOPSURVIVAL_API ULootTable : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot")
    TArray<FLootTableEntry> Entries;

    // Fewest stacks a roll settles for
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "0"))
    int32 MinStacks = 1;

    // Ceiling on stacks produced, counting guaranteed entries
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "1"))
    int32 MaxStacks = 4;

    // Whether one entry can be drawn more than once in the same roll
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot")
    bool bAllowDuplicates = false;

    // Rolls the table. Server only — the result is random
    // Two machines rolling the same table will give different outcome
    UFUNCTION(BlueprintCallable, Category = "Loot")
    void RollLoot(TArray<FLootRollResult>& OutResults) const;

private:
    // The table's own roll: guaranteed entries, then chance rolls up to
    // MaxStacks. RollLoot adds each rolled item's extras on top.
    void RollStacks(TArray<FLootRollResult>& OutResults) const;

    // Guards the re-attempt loop. A table of very low chances would otherwise
    // spin for a long time trying to reach MinStacks.
    static constexpr int32 MaxRollPasses = 32;
};
