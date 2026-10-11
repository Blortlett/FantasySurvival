// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "CraftingCatalog.generated.h"

class UCraftingRecipe;

USTRUCT(BlueprintType)
struct FCraftingCategory
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crafting", meta = (Categories = "Craft.Category"))
    FGameplayTag Tag;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crafting")
    FText DisplayName;
};

/**
 * Every craftable recipe, and the order the menu lists categories in.
 *
 * A craft request names its recipe by index into Recipes, so **entries are
 * append-only** while a server is running against clients built from the same
 * asset. Retiring a recipe means leaving a null hole.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UCraftingCatalog : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
    TArray<TObjectPtr<UCraftingRecipe>> Recipes;

    // Top to bottom in the menu, after Common
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Catalog")
    TArray<FCraftingCategory> Categories;

    UCraftingRecipe* Get(int32 _Index) const
    {
        return Recipes.IsValidIndex(_Index) ? Recipes[_Index].Get() : nullptr;
    }

    // INDEX_NONE if the recipe is not catalogued
    int32 IndexOf(const UCraftingRecipe* _Recipe) const
    {
        return Recipes.IndexOfByPredicate(
            [_Recipe](const TObjectPtr<UCraftingRecipe>& _Entry) { return _Entry.Get() == _Recipe; });
    }

    int32 Num() const { return Recipes.Num(); }
};
