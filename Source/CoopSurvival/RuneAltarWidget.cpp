// Fill out your copyright notice in the Description page of Project Settings.


#include "RuneAltarWidget.h"
#include "PlayerCharacterController.h"
#include "RuneAltar.h"
#include "RuneAltarInventoryComponent.h"
#include "SlotWidget.h"

#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"

void URuneAltarWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    if (IsValid(StartInfusionButton))
    {
        StartInfusionButton->OnClicked.AddUniqueDynamic(this, &URuneAltarWidget::HandleStartInfusionClicked);
    }
}

void URuneAltarWidget::NativeDestruct()
{
    // The panel outlives any one altar, so the binding has to go with the altar
    if (Altar.IsValid())
    {
        Altar->OnInfusingChanged.RemoveDynamic(this, &URuneAltarWidget::HandleInfusingChanged);
    }

    Super::NativeDestruct();
}

void URuneAltarWidget::SetContainerActor(AActor* _Container)
{
    ARuneAltar* NewAltar = Cast<ARuneAltar>(_Container);
    if (Altar.Get() == NewAltar) { return; }

    // Stop listening to the altar we were showing, otherwise one that keeps
    // working after we walk away goes on repainting a hidden panel
    if (Altar.IsValid())
    {
        Altar->OnInfusingChanged.RemoveDynamic(this, &URuneAltarWidget::HandleInfusingChanged);
    }

    Altar = NewAltar;

    if (Altar.IsValid())
    {
        Altar->OnInfusingChanged.AddUniqueDynamic(this, &URuneAltarWidget::HandleInfusingChanged);
    }

    RefreshInfusionControls();
}

void URuneAltarWidget::BuildSlotGrid(int32 NumSlots)
{
    if (!InputSlotBox || !OutputSlotBox) { return; }

    // Already the right size. Rebuilding would throw away the widgets we want
    // to keep updating in place.
    if (SlotWidgets.Num() == NumSlots) { return; }

    InputSlotBox->ClearChildren();
    OutputSlotBox->ClearChildren();
    SlotWidgets.Reset();

    for (int32 i = 0; i < NumSlots; ++i)
    {
        USlotWidget* NewSlot = CreateSlotWidget();

        // Bail rather than skip — the array index has to stay equal to the slot
        // index. A short array just means we try again next refresh.
        if (!IsValid(NewSlot))
        {
            UE_LOG(LogTemp, Warning, TEXT("URuneAltarWidget: failed to create slot widget %d"), i);
            return;
        }

        UPanelWidget* Destination = (i == URuneAltarInventoryComponent::InputSlotIndex) ? InputSlotBox : OutputSlotBox;

        Destination->AddChild(NewSlot);

        SlotWidgets.Add(NewSlot);
    }
}

void URuneAltarWidget::HandleSlotChanged(int32 SlotIndex)
{
    Super::HandleSlotChanged(SlotIndex);

    // Both slots decide whether the altar can work — one runs out, the other
    // fills up — so either moving is a reason to re-read the button
    RefreshInfusionControls();
}

void URuneAltarWidget::HandleInfusingChanged(bool _bIsInfusing)
{
    RefreshInfusionControls();
}

void URuneAltarWidget::HandleStartInfusionClicked()
{
    if (!Altar.IsValid()) { return; }

    APlayerCharacterController* Controller = Cast<APlayerCharacterController>(GetOwningPlayer());
    if (!IsValid(Controller)) { return; }

    // Asked for, not done. Nothing on this panel moves until the altar's own
    // state replicates back and fires OnInfusingChanged.
    Controller->Server_SetRuneAltarInfusing(Altar.Get(), !Altar->IsInfusing());
}

void URuneAltarWidget::RefreshInfusionControls()
{
    if (!IsValid(StartInfusionButton)) { return; }

    const bool bValidAltar = Altar.IsValid();
    const bool bInfusing = bValidAltar && Altar->IsInfusing();

    // A running altar can always be stopped; a stopped one needs a whole tick's
    // worth of raw rune and somewhere to put the result
    StartInfusionButton->SetIsEnabled(bValidAltar && (bInfusing || Altar->CanInfuse()));

    if (IsValid(StartInfusionLabel))
    {
        StartInfusionLabel->SetText(bInfusing ? StopText : StartText);
    }
}
