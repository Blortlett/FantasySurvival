// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InventoryWidget.h"

#include "RuneAltarWidget.generated.h"

class ARuneAltar;
class UButton;
class UPanelWidget;
class UTextBlock;

/**
 * The altar's panel: raw rune on the left, infused rune on the right, and the
 * button that sets it going.
 *
 * Nothing here changes any state. The button sends a request through the
 * player's controller and the panel repaints when the altar's own replicated
 * state comes back, the same way the slots repaint when the inventory does.
 */
UCLASS()
class COOPSURVIVAL_API URuneAltarWidget : public UInventoryWidget
{
    GENERATED_BODY()

public:
    virtual void SetContainerActor(AActor* _Container) override;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeDestruct() override;

    // Slot 0 goes in the first, everything after it in the second
    UPROPERTY(meta = (BindWidget))
    UPanelWidget* InputSlotBox;

    UPROPERTY(meta = (BindWidget))
    UPanelWidget* OutputSlotBox;

    UPROPERTY(meta = (BindWidget))
    UButton* StartInfusionButton;

    UPROPERTY(meta = (BindWidgetOptional))
    UTextBlock* StartInfusionLabel;

    UPROPERTY(EditDefaultsOnly, Category = "Rune Altar")
    FText StartText = NSLOCTEXT("RuneAltar", "Start", "START");

    UPROPERTY(EditDefaultsOnly, Category = "Rune Altar")
    FText StopText = NSLOCTEXT("RuneAltar", "Stop", "STOP");

    // Step through the runes the altar can make, wrapping at either end. Both
    // optional: a panel without them makes whichever rune is first.
    UPROPERTY(meta = (BindWidgetOptional))
    UButton* PreviousRecipeButton;

    UPROPERTY(meta = (BindWidgetOptional))
    UButton* NextRecipeButton;

    // Names the rune the altar is set to make
    UPROPERTY(meta = (BindWidgetOptional))
    UTextBlock* RecipeLabel;

    // How far the altar has ramped up, e.g. "×2.6". Empty while idle.
    UPROPERTY(meta = (BindWidgetOptional))
    UTextBlock* SpeedLabel;

    // {0} is the speed multiplier, to one decimal place
    UPROPERTY(EditDefaultsOnly, Category = "Rune Altar")
    FText SpeedFormat = NSLOCTEXT("RuneAltar", "Speed", "×{0}");

    // Updates SpeedLabel from the altar's ramp
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // The multiplier SpeedLabel shows, rounded to what it displays, or below 0
    // while it's empty. Text is only rebuilt when this changes.
    float ShownSpeed = -1.0f;

    virtual void BuildSlotGrid(int32 NumSlots) override;

    virtual float GetProcessFraction() const override;

    // Repaints the slot and then the button, which greys out on an empty input
    // slot or a full output one and so has to follow both
    virtual void HandleSlotChanged(int32 SlotIndex) override;

    UFUNCTION()
    void HandleStartInfusionClicked();

    UFUNCTION()
    void HandleInfusingChanged(bool _bIsInfusing);

    UFUNCTION()
    void HandlePreviousRecipeClicked();

    UFUNCTION()
    void HandleNextRecipeClicked();

    UFUNCTION()
    void HandleRecipeChanged();

    // Asks for the recipe _Step places along from the current one
    void StepRecipe(int32 _Step);

    // Labels and enabled states, all read off the altar and its slots
    void RefreshInfusionControls();

    // Weak — the altar can be destroyed while its panel is still on screen
    TWeakObjectPtr<ARuneAltar> Altar;
};
