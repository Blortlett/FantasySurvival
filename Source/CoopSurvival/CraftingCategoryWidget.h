// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "CraftingCategoryWidget.generated.h"

class UButton;
class UTextBlock;
class UCraftingCategoryWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCraftingCategoryClicked, UCraftingCategoryWidget*, Category);

/**
 * One row of the crafting menu's category list — "Tools  6".
 *
 * An empty tag is the Common category, which lists flagged recipes from every
 * other category.
 *
 * Reparent WBP_CraftingCategory to this.
 */
UCLASS()
class COOPSURVIVAL_API UCraftingCategoryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetCategory(const FGameplayTag& _Tag, const FText& _DisplayName, int32 _RecipeCount);

    UFUNCTION(BlueprintCallable, Category = "Crafting")
    void SetSelected(bool _bSelected);

    UFUNCTION(BlueprintPure, Category = "Crafting")
    FGameplayTag GetCategoryTag() const { return CategoryTag; }

    UPROPERTY(BlueprintAssignable, Category = "Crafting")
    FOnCraftingCategoryClicked OnClicked;

protected:
    virtual void NativeOnInitialized() override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> NameText;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> CountText;

    // Shown while this category is selected, if the WBP has one
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UWidget> SelectedHighlight;

    UFUNCTION(BlueprintImplementableEvent, Category = "Crafting")
    void OnSelectionChanged(bool _bSelected);

private:
    UFUNCTION()
    void HandleButtonClicked();

    FGameplayTag CategoryTag;
};
