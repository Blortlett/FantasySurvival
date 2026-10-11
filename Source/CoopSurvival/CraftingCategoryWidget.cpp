// Fill out your copyright notice in the Description page of Project Settings.

#include "CraftingCategoryWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void UCraftingCategoryWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    if (Button)
    {
        Button->OnClicked.AddUniqueDynamic(this, &UCraftingCategoryWidget::HandleButtonClicked);
    }

    SetSelected(false);
}

void UCraftingCategoryWidget::SetCategory(const FGameplayTag& _Tag, const FText& _DisplayName, int32 _RecipeCount)
{
    CategoryTag = _Tag;

    if (NameText)
    {
        NameText->SetText(_DisplayName);
    }

    if (CountText)
    {
        CountText->SetText(FText::AsNumber(_RecipeCount));
    }
}

void UCraftingCategoryWidget::SetSelected(bool _bSelected)
{
    if (SelectedHighlight)
    {
        SelectedHighlight->SetVisibility(_bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }

    OnSelectionChanged(_bSelected);
}

void UCraftingCategoryWidget::HandleButtonClicked()
{
    OnClicked.Broadcast(this);
}
