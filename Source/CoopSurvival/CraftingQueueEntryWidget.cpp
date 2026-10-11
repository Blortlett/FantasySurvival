// Fill out your copyright notice in the Description page of Project Settings.

#include "CraftingQueueEntryWidget.h"
#include "CraftingRecipe.h"
#include "ItemDefinition.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

void UCraftingQueueEntryWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    if (Button)
    {
        Button->OnClicked.AddUniqueDynamic(this, &UCraftingQueueEntryWidget::HandleButtonClicked);
    }
}

void UCraftingQueueEntryWidget::SetEntry(const FCraftingQueueEntry& _Entry, UCraftingComponent* _Crafting)
{
    Entry = _Entry;
    Crafting = _Crafting;

    if (Icon)
    {
        const UItemDefinition* Output = Entry.Recipe ? Entry.Recipe->Output.Get() : nullptr;
        Icon->SetBrushFromSoftTexture(Output ? Output->Icon : TSoftObjectPtr<UTexture2D>());
    }

    if (CountText)
    {
        CountText->SetText(FText::AsNumber(Entry.UnitsRemaining));
        CountText->SetVisibility(Entry.UnitsRemaining > 1 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }

    UpdateTimeText();
}

void UCraftingQueueEntryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    UpdateTimeText();
}

void UCraftingQueueEntryWidget::UpdateTimeText()
{
    if (!TimeText) { return; }

    const UCraftingComponent* CraftingComponent = Crafting.Get();

    if (!CraftingComponent || Entry.UnitEndTime <= 0.0)
    {
        TimeText->SetVisibility(ESlateVisibility::Collapsed);
        return;
    }

    const float Remaining = CraftingComponent->GetUnitTimeRemaining(Entry);

    FNumberFormattingOptions Format;
    Format.MinimumFractionalDigits = 0;
    Format.MaximumFractionalDigits = 0;
    Format.RoundingMode = ERoundingMode::FromZero;

    TimeText->SetText(FText::Format(NSLOCTEXT("Crafting", "QueueSeconds", "{0}s"), FText::AsNumber(Remaining, &Format)));
    TimeText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UCraftingQueueEntryWidget::HandleButtonClicked()
{
    OnClicked.Broadcast(Entry.EntryId);
}
