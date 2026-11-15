// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "CraftingRecipe.generated.h"

class UItemDefinition;

USTRUCT(BlueprintType)
struct FCraftingIngredient
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crafting")
    TObjectPtr<UItemDefinition> Item = nullptr;

    // Per craft, not per output item
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crafting", meta = (ClampMin = "1"))
    int32 Quantity = 1;
};

/**
 * One thing the player can make from the crafting menu.
 *
 * A craft takes every ingredient once and produces OutputQuantity of Output
 * after CraftTime seconds. Crafting an amount of N runs that N times in a row.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UCraftingRecipe : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting")
    TObjectPtr<UItemDefinition> Output = nullptr;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting", meta = (ClampMin = "1"))
    int32 OutputQuantity = 1;

    // Seconds per craft
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting", meta = (ClampMin = "0.0"))
    float CraftTime = 10.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting")
    TArray<FCraftingIngredient> Ingredients;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting", meta = (Categories = "Craft.Category"))
    FGameplayTag Category;

    // Also listed under the Common category, on top of its own
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting")
    bool bCommon = false;

    // 0 crafts anywhere. 1 to 3 can only be queued within range of a workbench
    // of at least this level — see UWorkbenchComponent.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting", meta = (ClampMin = "0", ClampMax = "3"))
    int32 WorkbenchLevel = 0;

    // Whether there is an output to make and every ingredient names an item
    bool IsValidRecipe() const
    {
        if (!Output || OutputQuantity <= 0) { return false; }

        for (const FCraftingIngredient& Ingredient : Ingredients)
        {
            if (!Ingredient.Item || Ingredient.Quantity <= 0) { return false; }
        }

        return true;
    }
};
