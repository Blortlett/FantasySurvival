// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CraftingRecipeTileWidget.generated.h"

class UButton;
class UImage;
class UCraftingRecipe;
class UCraftingRecipeTileWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCraftingRecipeClicked, UCraftingRecipeTileWidget*, Tile);

/**
 * One recipe in the crafting menu's grid, shown as its output's icon. Dimmed
 * while the player cannot afford a single craft of it.
 *
 * Reparent WBP_CraftingRecipeTile to this.
 */
UCLASS()
class COOPSURVIVAL_API UCraftingRecipeTileWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetRecipe(UCraftingRecipe* _Recipe, int32 _RecipeIndex);

    UFUNCTION(BlueprintPure, Category = "Crafting")
    UCraftingRecipe* GetRecipe() const { return Recipe; }

    // Index into the catalog, which is how a craft request names the recipe
    UFUNCTION(BlueprintPure, Category = "Crafting")
    int32 GetRecipeIndex() const { return RecipeIndex; }

    UFUNCTION(BlueprintCallable, Category = "Crafting")
    void SetAffordable(bool _bAffordable);

    UFUNCTION(BlueprintCallable, Category = "Crafting")
    void SetSelected(bool _bSelected);

    UPROPERTY(BlueprintAssignable, Category = "Crafting")
    FOnCraftingRecipeClicked OnClicked;

protected:
    virtual void NativeOnInitialized() override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Icon;

    // Shown while this recipe is selected, if the WBP has one
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> SelectedHighlight;

    // Icon opacity while the player cannot afford one craft
    UPROPERTY(EditDefaultsOnly, Category = "Crafting", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float UnaffordableOpacity = 0.35f;

    UFUNCTION(BlueprintImplementableEvent, Category = "Crafting")
    void OnSelectionChanged(bool _bSelected);

private:
    UFUNCTION()
    void HandleButtonClicked();

    UPROPERTY()
    TObjectPtr<UCraftingRecipe> Recipe;

    int32 RecipeIndex = INDEX_NONE;
};
