#pragma once
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "ItemDefinition.generated.h"

struct FLootRollResult;

UCLASS(BlueprintType)
class COOPSURVIVAL_API UItemDefinition : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    FText DisplayName;

    // Shown in the crafting detail panel
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (MultiLine = true))
    FText Description;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    TSoftObjectPtr<UTexture2D> Icon;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    int32 MaxStackSize = 1;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    FGameplayTag ItemType;

    // Whatever comes packed in with this item when a loot roll produces it,
    // appended to the roll's results. Server only, and random. Called by
    // ULootTable::RollLoot once the roll is done, so extras never take one of
    // the table's MaxStacks places.
    virtual void AppendLootExtras(TArray<FLootRollResult>& _OutResults) const {}

    // Whether a quick-move out of a container tries the hotbar before the
    // backpack. True for anything the player holds in hand.
    virtual bool PrefersHotbar() const { return false; }
};