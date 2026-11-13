#pragma once
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "ItemDefinition.generated.h"

struct FLootRollResult;
class UStaticMesh;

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

    // What this item looks like lying on the ground. Optional: left empty, an
    // equippable item uses its third person mesh, and anything else shows as
    // UInventorySettings::PickupFallbackMesh.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pickup")
    TSoftObjectPtr<UStaticMesh> PickupMesh;

    // Applied to the ground mesh relative to the pickup, whose origin sits on
    // the floor. Lays a mesh authored for the hand on its side and lifts it
    // clear of the ground.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pickup")
    FTransform PickupMeshTransform = FTransform::Identity;

    // A player with this item anywhere in their hotbar is attacked by a dragon
    // that sees them within its AggroRadius.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Hostility")
    bool bProvokesDragon = false;

    // PickupMesh if set, otherwise whatever the item type falls back to. Null
    // means the caller shows the fallback sack. Loads synchronously.
    virtual UStaticMesh* GetPickupMesh() const;

    // Whatever comes packed in with this item when a loot roll produces it,
    // appended to the roll's results. Server only, and random. Called by
    // ULootTable::RollLoot once the roll is done, so extras never take one of
    // the table's MaxStacks places.
    virtual void AppendLootExtras(TArray<FLootRollResult>& _OutResults) const {}

    // Whether a quick-move out of a container tries the hotbar before the
    // backpack. True for anything the player holds in hand.
    virtual bool PrefersHotbar() const { return false; }
};