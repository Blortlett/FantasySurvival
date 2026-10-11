// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CraftingIngredientRowWidget.generated.h"

class UTextBlock;
class UItemDefinition;

/**
 * One line of the crafting detail panel's cost table:
 * Amount | Item Type | Total | Have.
 *
 * Reparent WBP_CraftingIngredientRow to this.
 */
UCLASS()
class COOPSURVIVAL_API UCraftingIngredientRowWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // _PerCraft of _Item for each of _CraftAmount crafts, with _Have carried
    void SetIngredient(const UItemDefinition* _Item, int32 _PerCraft, int32 _CraftAmount, int32 _Have);

protected:
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> AmountText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> ItemNameText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TotalText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> HaveText;

    UPROPERTY(EditDefaultsOnly, Category = "Crafting")
    FSlateColor EnoughColor = FSlateColor(FLinearColor::White);

    // Have, while it is less than Total
    UPROPERTY(EditDefaultsOnly, Category = "Crafting")
    FSlateColor ShortColor = FSlateColor(FLinearColor(0.9f, 0.2f, 0.15f));
};
