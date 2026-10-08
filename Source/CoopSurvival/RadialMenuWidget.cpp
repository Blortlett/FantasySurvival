// Fill out your copyright notice in the Description page of Project Settings.


#include "RadialMenuWidget.h"

#include "RadialMenuEntryWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"

void URadialMenuWidget::NativeConstruct()
{
    Super::NativeConstruct();

    // Options can be set before the widget is constructed, in which case there
    // was no canvas to build them into at the time
    RebuildEntries();
}

void URadialMenuWidget::SetOptions(const TArray<FRadialMenuOption>& _Options)
{
    Options = _Options;

    RebuildEntries();
    ResetPointer();

    OnOptionsChanged();
}

void URadialMenuWidget::SetLayout(const FRadialMenuLayout& _Layout)
{
    Layout = _Layout;

    PositionEntries();
    RefreshRing();
    RefreshHighlight();
    UpdatePointerWidget();
}

void URadialMenuWidget::ResetPointer()
{
    SetPointerOffset(FVector2D::ZeroVector);
}

void URadialMenuWidget::AddPointerDelta(const FVector2D& _Delta)
{
    SetPointerOffset(PointerOffset + _Delta);
}

void URadialMenuWidget::SetPointerOffset(const FVector2D& _Offset)
{
    // Clamped to the ring rather than left to run off, so that coming back from
    // an option always costs the same travel as going to it
    PointerOffset = _Offset.GetClampedToMaxSize(FMath::Max(1.f, Layout.Radius));

    RefreshHighlight();
    UpdatePointerWidget();
}

int32 URadialMenuWidget::GetSelectedIndex() const
{
    if (!Options.IsValidIndex(HighlightedIndex)) { return INDEX_NONE; }

    return Options[HighlightedIndex].bSelectable ? HighlightedIndex : INDEX_NONE;
}

int32 URadialMenuWidget::CommitSelection()
{
    const int32 SelectedIndex = GetSelectedIndex();
    if (SelectedIndex == INDEX_NONE) { return INDEX_NONE; }

    OnOptionChosen.Broadcast(SelectedIndex, Options[SelectedIndex]);

    return SelectedIndex;
}

void URadialMenuWidget::RebuildEntries()
{
    if (!IsValid(EntryCanvas)) { return; }

    // Only the widgets this built are taken out. Clearing the canvas would
    // throw away whatever the designer also put in it — the pointer, a centre
    // label, the ring artwork.
    for (URadialMenuEntryWidget* Entry : EntryWidgets)
    {
        if (IsValid(Entry))
        {
            Entry->RemoveFromParent();
        }
    }

    EntryWidgets.Reset();

    // The ring is still live without entry widgets — the hit test runs off the
    // option count, and a Blueprint is free to draw the wedges itself
    if (!IsValid(EntryWidgetClass))
    {
        if (Options.Num() > 0)
        {
            UE_LOG(LogTemp, Warning,
                TEXT("%s has options but no EntryWidgetClass, so the ring will be empty."), *GetName());
        }

        HighlightedIndex = INDEX_NONE;

        RefreshRing();
        RefreshCentreText();

        return;
    }

    EntryWidgets.Reserve(Options.Num());

    for (int32 Index = 0; Index < Options.Num(); ++Index)
    {
        URadialMenuEntryWidget* Entry = CreateWidget<URadialMenuEntryWidget>(this, EntryWidgetClass);
        if (!IsValid(Entry)) { continue; }

        EntryCanvas->AddChildToCanvas(Entry);

        // Nothing in the ring is clicked — the pointer is virtual, and the
        // choice is made by where it is on release
        Entry->SetVisibility(ESlateVisibility::HitTestInvisible);
        Entry->SetOption(Options[Index], Index);

        EntryWidgets.Add(Entry);
    }

    // Re-added widgets come back unhighlighted, so the stored index no longer
    // describes anything on screen
    HighlightedIndex = INDEX_NONE;

    PositionEntries();
    RefreshRing();
    RefreshCentreText();

    if (IsValid(PointerWidget))
    {
        CentreSlot(PointerWidget);
    }
}

void URadialMenuWidget::PositionEntries()
{
    for (int32 Index = 0; Index < EntryWidgets.Num(); ++Index)
    {
        URadialMenuEntryWidget* Entry = EntryWidgets[Index];
        if (!IsValid(Entry)) { continue; }

        CentreSlot(Entry);

        if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Entry->Slot))
        {
            const float Angle = RadialMenuGeometry::AngleForOption(Index, EntryWidgets.Num(), Layout);

            CanvasSlot->SetAutoSize(true);
            CanvasSlot->SetPosition(RadialMenuGeometry::OffsetFromAngle(Angle) * Layout.Radius);
        }
    }
}

void URadialMenuWidget::RefreshHighlight()
{
    const int32 NewIndex = RadialMenuGeometry::HitTest(PointerOffset, Options.Num(), Layout);
    if (NewIndex == HighlightedIndex) { return; }

    const int32 OldIndex = HighlightedIndex;
    HighlightedIndex = NewIndex;

    if (EntryWidgets.IsValidIndex(OldIndex) && IsValid(EntryWidgets[OldIndex]))
    {
        EntryWidgets[OldIndex]->SetHighlighted(false);
    }

    if (EntryWidgets.IsValidIndex(NewIndex) && IsValid(EntryWidgets[NewIndex]))
    {
        EntryWidgets[NewIndex]->SetHighlighted(true);
    }

    if (IsValid(Ring))
    {
        Ring->SetHighlightedIndex(NewIndex);
    }

    RefreshCentreText();

    BP_OnHighlightChanged(NewIndex, OldIndex);
    OnHighlightChanged.Broadcast(NewIndex, OldIndex);
}

void URadialMenuWidget::RefreshRing()
{
    if (!IsValid(EntryCanvas)) { return; }

    if (!IsValid(Ring))
    {
        Ring = WidgetTree->ConstructWidget<URadialMenuRing>(URadialMenuRing::StaticClass());
        if (!IsValid(Ring)) { return; }

        Ring->SetVisibility(ESlateVisibility::HitTestInvisible);

        if (UCanvasPanelSlot* RingSlot = EntryCanvas->AddChildToCanvas(Ring))
        {
            // Under the entries, the pointer and anything the designer added
            RingSlot->SetZOrder(-100);
            RingSlot->SetAutoSize(true);
        }

        CentreSlot(Ring);
    }

    TArray<bool> Selectable;
    Selectable.Reserve(Options.Num());

    for (const FRadialMenuOption& Option : Options)
    {
        Selectable.Add(Option.bSelectable);
    }

    Ring->SetRingStyle(RingStyle);
    Ring->SetLayout(Layout);
    Ring->SetOptions(Selectable);
    Ring->SetHighlightedIndex(HighlightedIndex);
}

void URadialMenuWidget::RefreshCentreText()
{
    const FRadialMenuOption* Highlighted = Options.IsValidIndex(HighlightedIndex) ? &Options[HighlightedIndex] : nullptr;

    if (IsValid(CentreLabelText))
    {
        CentreLabelText->SetText(Highlighted != nullptr ? Highlighted->Label : FText::GetEmpty());
    }

    if (IsValid(CentreDescriptionText))
    {
        CentreDescriptionText->SetText(Highlighted != nullptr ? Highlighted->Description : FText::GetEmpty());
    }
}

void URadialMenuWidget::UpdatePointerWidget()
{
    if (!IsValid(PointerWidget)) { return; }

    if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(PointerWidget->Slot))
    {
        CanvasSlot->SetPosition(PointerOffset);
    }

    const bool bInDeadZone = PointerOffset.SizeSquared() <= FMath::Square(FMath::Max(0.f, Layout.DeadZoneRadius));

    PointerWidget->SetVisibility(bInDeadZone ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
}

void URadialMenuWidget::CentreSlot(UWidget* _Widget)
{
    UCanvasPanelSlot* CanvasSlot = _Widget ? Cast<UCanvasPanelSlot>(_Widget->Slot) : nullptr;
    if (!CanvasSlot) { return; }

    // Anchored to the panel's middle and aligned on its own, so the slot
    // position is a plain offset from the centre of the ring
    CanvasSlot->SetAnchors(FAnchors(0.5f, 0.5f));
    CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
}
