// Fill out your copyright notice in the Description page of Project Settings.


#include "CampfireWidget.h"
#include "Campfire.h"
#include "CampfireInventoryComponent.h"
#include "PlayerCharacterController.h"
#include "SlotWidget.h"

#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"

void UCampfireWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    if (IsValid(ToggleFireButton))
    {
        ToggleFireButton->OnClicked.AddUniqueDynamic(this, &UCampfireWidget::HandleToggleFireClicked);
    }
}

void UCampfireWidget::NativeDestruct()
{
    // The panel outlives any one fire, so the binding has to go with the fire
    if (Campfire.IsValid())
    {
        Campfire->OnLitChanged.RemoveDynamic(this, &UCampfireWidget::HandleLitChanged);
    }

    Super::NativeDestruct();
}

void UCampfireWidget::SetContainerActor(AActor* _Container)
{
    ACampfire* NewCampfire = Cast<ACampfire>(_Container);
    if (Campfire.Get() == NewCampfire) { return; }

    // Stop listening to the fire we were showing, otherwise one that keeps
    // burning after we walk away goes on repainting a hidden panel
    if (Campfire.IsValid())
    {
        Campfire->OnLitChanged.RemoveDynamic(this, &UCampfireWidget::HandleLitChanged);
    }

    Campfire = NewCampfire;

    if (Campfire.IsValid())
    {
        Campfire->OnLitChanged.AddUniqueDynamic(this, &UCampfireWidget::HandleLitChanged);
    }

    RefreshFireControls();
}

void UCampfireWidget::BuildSlotGrid(int32 NumSlots)
{
    if (!FuelSlotBox || !InputSlotBox || !OutputSlotBox) { return; }

    // Already the right size. Rebuilding would throw away the widgets we want
    // to keep updating in place.
    if (SlotWidgets.Num() == NumSlots) { return; }

    FuelSlotBox->ClearChildren();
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
            UE_LOG(LogTemp, Warning, TEXT("UCampfireWidget: failed to create slot widget %d"), i);
            return;
        }

        UPanelWidget* Destination = OutputSlotBox;

        if (i == UCampfireInventoryComponent::FuelSlotIndex)       { Destination = FuelSlotBox; }
        else if (i == UCampfireInventoryComponent::InputSlotIndex) { Destination = InputSlotBox; }

        Destination->AddChild(NewSlot);

        SlotWidgets.Add(NewSlot);
    }
}

float UCampfireWidget::GetProcessFraction() const
{
    return Campfire.IsValid() ? Campfire->GetProcessFraction() : -1.0f;
}

void UCampfireWidget::HandleSlotChanged(int32 SlotIndex)
{
    Super::HandleSlotChanged(SlotIndex);

    // The switch greys out on an empty fuel slot, so it has to follow whatever
    // the fuel slot is doing — including the fire eating its own wood
    if (SlotIndex == UCampfireInventoryComponent::FuelSlotIndex)
    {
        RefreshFireControls();
    }
}

void UCampfireWidget::HandleLitChanged(bool _bIsLit)
{
    RefreshFireControls();
}

void UCampfireWidget::HandleToggleFireClicked()
{
    if (!Campfire.IsValid()) { return; }

    APlayerCharacterController* Controller = Cast<APlayerCharacterController>(GetOwningPlayer());
    if (!IsValid(Controller)) { return; }

    // Asked for, not done. Nothing on this panel moves until the fire's own
    // state replicates back and fires OnLitChanged.
    Controller->Server_SetCampfireLit(Campfire.Get(), !Campfire->IsLit());
}

void UCampfireWidget::RefreshFireControls()
{
    if (!IsValid(ToggleFireButton)) { return; }

    const bool bValidFire = Campfire.IsValid();
    const bool bLit = bValidFire && Campfire->IsLit();

    // A lit fire can always be put out; an unlit one needs something to burn
    ToggleFireButton->SetIsEnabled(bValidFire && (bLit || Campfire->CanBeLit()));

    if (IsValid(ToggleFireLabel))
    {
        ToggleFireLabel->SetText(bLit ? TurnOffText : TurnOnText);
    }
}
