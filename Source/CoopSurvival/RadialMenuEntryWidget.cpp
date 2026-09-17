// Fill out your copyright notice in the Description page of Project Settings.


#include "RadialMenuEntryWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"

void URadialMenuEntryWidget::SetOption(const FRadialMenuOption& _Option, int32 _Index)
{
    Option = _Option;
    OptionIndex = _Index;

    if (IsValid(IconImage))
    {
        // Collapsed rather than left showing the brush's default texture, so an
        // option with no icon is a gap instead of a white square
        if (IsValid(Option.Icon))
        {
            IconImage->SetBrushFromTexture(Option.Icon);
            IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
        else
        {
            IconImage->SetVisibility(ESlateVisibility::Collapsed);
        }
    }

    if (IsValid(LabelText))
    {
        LabelText->SetText(Option.Label);
    }

    OnOptionSet(Option, OptionIndex);
}

void URadialMenuEntryWidget::SetHighlighted(bool _bHighlighted)
{
    if (bHighlighted == _bHighlighted) { return; }

    bHighlighted = _bHighlighted;

    OnHighlightChanged(bHighlighted);
}
