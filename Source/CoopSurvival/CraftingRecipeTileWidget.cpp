// Fill out your copyright notice in the Description page of Project Settings.

#include "CraftingRecipeTileWidget.h"
#include "CraftingRecipe.h"
#include "ItemDefinition.h"
#include "Components/Button.h"
#include "Components/Image.h"

void UCraftingRecipeTileWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    if (Button)
    {
        Button->OnClicked.AddUniqueDynamic(this, &UCraftingRecipeTileWidget::HandleButtonClicked);
    }

    SetSelected(false);
}

void UCraftingRecipeTileWidget::SetRecipe(UCraftingRecipe* _Recipe, int32 _RecipeIndex)
{
    Recipe = _Recipe;
    RecipeIndex = _RecipeIndex;

    if (Icon)
    {
        const UItemDefinition* Output = Recipe ? Recipe->Output.Get() : nullptr;
        Icon->SetBrushFromSoftTexture(Output ? Output->Icon : TSoftObjectPtr<UTexture2D>());
    }
}

void UCraftingRecipeTileWidget::SetAffordable(bool _bAffordable)
{
    if (Icon)
    {
        Icon->SetRenderOpacity(_bAffordable ? 1.0f : UnaffordableOpacity);
    }
}

void UCraftingRecipeTileWidget::SetSelected(bool _bSelected)
{
    if (SelectedHighlight)
    {
        SelectedHighlight->SetVisibility(_bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }

    OnSelectionChanged(_bSelected);
}

void UCraftingRecipeTileWidget::HandleButtonClicked()
{
    OnClicked.Broadcast(this);
}
