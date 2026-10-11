// Fill out your copyright notice in the Description page of Project Settings.

#include "CraftingIngredientRowWidget.h"
#include "ItemDefinition.h"
#include "Components/TextBlock.h"

void UCraftingIngredientRowWidget::SetIngredient(const UItemDefinition* _Item, int32 _PerCraft, int32 _CraftAmount, int32 _Have)
{
    const int32 Total = _PerCraft * _CraftAmount;

    if (AmountText)
    {
        AmountText->SetText(FText::AsNumber(_PerCraft));
    }

    if (ItemNameText)
    {
        ItemNameText->SetText(_Item ? _Item->DisplayName : FText::GetEmpty());
    }

    if (TotalText)
    {
        TotalText->SetText(FText::AsNumber(Total));
    }

    if (HaveText)
    {
        HaveText->SetText(FText::AsNumber(_Have));
        HaveText->SetColorAndOpacity(_Have >= Total ? EnoughColor : ShortColor);
    }
}
