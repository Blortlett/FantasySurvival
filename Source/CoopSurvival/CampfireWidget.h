// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InventoryWidget.h"

#include "CampfireWidget.generated.h"

class ACampfire;
class UButton;
class UPanelWidget;
class UTextBlock;

/**
 * The campfire's panel: fuel, input and output laid out as three labelled
 * regions rather than one grid, plus the switch that lights the fire.
 *
 * Nothing here changes any state. The switch sends a request through the
 * player's controller and the panel repaints when the fire's own replicated
 * state comes back, the same way the slots repaint when the inventory does.
 */
UCLASS()
class COOPSURVIVAL_API UCampfireWidget : public UInventoryWidget
{
    GENERATED_BODY()

public:
    virtual void SetContainerActor(AActor* _Container) override;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeDestruct() override;

    // Slot 0 goes in the first, slot 1 in the second, everything after that in
    // the third
    UPROPERTY(meta = (BindWidget))
    UPanelWidget* FuelSlotBox;

    UPROPERTY(meta = (BindWidget))
    UPanelWidget* InputSlotBox;

    UPROPERTY(meta = (BindWidget))
    UPanelWidget* OutputSlotBox;

    UPROPERTY(meta = (BindWidget))
    UButton* ToggleFireButton;

    UPROPERTY(meta = (BindWidgetOptional))
    UTextBlock* ToggleFireLabel;

    UPROPERTY(EditDefaultsOnly, Category = "Campfire")
    FText TurnOnText = NSLOCTEXT("Campfire", "TurnOn", "TURN ON");

    UPROPERTY(EditDefaultsOnly, Category = "Campfire")
    FText TurnOffText = NSLOCTEXT("Campfire", "TurnOff", "TURN OFF");

    virtual void BuildSlotGrid(int32 NumSlots) override;

    virtual float GetProcessFraction() const override;

    // Repaints the slot and then the switch, which greys out on an empty fuel
    // slot and so has to follow the fuel slot's contents
    virtual void HandleSlotChanged(int32 SlotIndex) override;

    UFUNCTION()
    void HandleToggleFireClicked();

    UFUNCTION()
    void HandleLitChanged(bool _bIsLit);

    // Label and enabled state, both read off the fire and its fuel slot
    void RefreshFireControls();

    // Weak — the fire can be destroyed while its panel is still on screen
    TWeakObjectPtr<ACampfire> Campfire;
};
