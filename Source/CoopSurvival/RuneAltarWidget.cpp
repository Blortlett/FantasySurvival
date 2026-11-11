// Fill out your copyright notice in the Description page of Project Settings.


#include "RuneAltarWidget.h"
#include "PlayerCharacterController.h"
#include "RuneAltar.h"
#include "RuneAltarInventoryComponent.h"
#include "RuneItemData.h"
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

    if (IsValid(PreviousRecipeButton))
    {
        PreviousRecipeButton->OnClicked.AddUniqueDynamic(this, &URuneAltarWidget::HandlePreviousRecipeClicked);
    }

    if (IsValid(NextRecipeButton))
    {
        NextRecipeButton->OnClicked.AddUniqueDynamic(this, &URuneAltarWidget::HandleNextRecipeClicked);
    }
}

void URuneAltarWidget::NativeDestruct()
{
    // The panel outlives any one altar, so the binding has to go with the altar
    if (Altar.IsValid())
    {
        Altar->OnInfusingChanged.RemoveDynamic(this, &URuneAltarWidget::HandleInfusingChanged);
        Altar->OnRecipeChanged.RemoveDynamic(this, &URuneAltarWidget::HandleRecipeChanged);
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
        Altar->OnRecipeChanged.RemoveDynamic(this, &URuneAltarWidget::HandleRecipeChanged);
    }

    Altar = NewAltar;

    if (Altar.IsValid())
    {
        Altar->OnInfusingChanged.AddUniqueDynamic(this, &URuneAltarWidget::HandleInfusingChanged);
        Altar->OnRecipeChanged.AddUniqueDynamic(this, &URuneAltarWidget::HandleRecipeChanged);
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

float URuneAltarWidget::GetProcessFraction() const
{
    return Altar.IsValid() ? Altar->GetProcessFraction() : -1.0f;
}

void URuneAltarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    if (!SpeedLabel) { return; }

    const float Speed = (Altar.IsValid() && Altar->IsInfusing())
        ? FMath::RoundToFloat(Altar->GetSpeedMultiplier() * 10.0f) / 10.0f
        : -1.0f;

    if (Speed == ShownSpeed) { return; }
    ShownSpeed = Speed;

    if (Speed < 0.0f)
    {
        SpeedLabel->SetText(FText::GetEmpty());
        return;
    }

    FNumberFormattingOptions OneDecimal;
    OneDecimal.MinimumFractionalDigits = 1;
    OneDecimal.MaximumFractionalDigits = 1;

    SpeedLabel->SetText(FText::Format(SpeedFormat, FText::AsNumber(Speed, &OneDecimal)));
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

void URuneAltarWidget::HandlePreviousRecipeClicked()
{
    StepRecipe(-1);
}

void URuneAltarWidget::HandleNextRecipeClicked()
{
    StepRecipe(1);
}

void URuneAltarWidget::HandleRecipeChanged()
{
    RefreshInfusionControls();
}

void URuneAltarWidget::StepRecipe(int32 _Step)
{
    if (!Altar.IsValid()) { return; }

    const URuneAltarInventoryComponent* AltarInventory = Altar->GetAltarInventory();
    if (!IsValid(AltarInventory)) { return; }

    const int32 NumRecipes = AltarInventory->Recipes.Num();
    if (NumRecipes < 2) { return; }

    APlayerCharacterController* Controller = Cast<APlayerCharacterController>(GetOwningPlayer());
    if (!IsValid(Controller)) { return; }

    const int32 NextIndex = ((Altar->GetSelectedRecipeIndex() + _Step) % NumRecipes + NumRecipes) % NumRecipes;

    // Asked for, not done. The label moves when the altar's choice replicates
    // back and fires OnRecipeChanged.
    Controller->Server_SetRuneAltarRecipe(Altar.Get(), NextIndex);
}

void URuneAltarWidget::RefreshInfusionControls()
{
    const bool bValidAltar = Altar.IsValid();

    if (IsValid(RecipeLabel))
    {
        const URuneItemData* Rune = bValidAltar ? Altar->GetSelectedRune() : nullptr;

        RecipeLabel->SetText(IsValid(Rune) ? Rune->DisplayName : FText::GetEmpty());
    }

    const URuneAltarInventoryComponent* AltarInventory = bValidAltar ? Altar->GetAltarInventory() : nullptr;
    const bool bHasChoice = IsValid(AltarInventory) && AltarInventory->Recipes.Num() > 1;

    for (UButton* StepButton : { PreviousRecipeButton, NextRecipeButton })
    {
        if (IsValid(StepButton))
        {
            StepButton->SetIsEnabled(bHasChoice);
        }
    }

    if (!IsValid(StartInfusionButton)) { return; }

    const bool bInfusing = bValidAltar && Altar->IsInfusing();

    // A running altar can always be stopped; a stopped one needs a whole tick's
    // worth of raw rune and somewhere to put the result
    StartInfusionButton->SetIsEnabled(bValidAltar && (bInfusing || Altar->CanInfuse()));

    if (IsValid(StartInfusionLabel))
    {
        StartInfusionLabel->SetText(bInfusing ? StopText : StartText);
    }
}
