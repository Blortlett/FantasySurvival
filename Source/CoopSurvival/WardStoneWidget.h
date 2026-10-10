// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InventoryWidget.h"

#include "WardStoneWidget.generated.h"

class AWardStone;
class UButton;

/**
 * The ward stone's panel: its slots in the ordinary grid, plus the buttons that
 * clear its authorisation list or take the viewer off it.
 *
 * Nothing here changes any state. Each button sends a request through the
 * player's controller, and the server closes this panel itself once the viewer
 * is no longer on the list.
 */
UCLASS()
class COOPSURVIVAL_API UWardStoneWidget : public UInventoryWidget
{
    GENERATED_BODY()

public:
    virtual void SetContainerActor(AActor* _Container) override;

protected:
    virtual void NativeOnInitialized() override;

    // Removes everyone from the list, the viewer included
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> ClearButton;

    // Removes the viewer alone
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UButton> DeauthorizeButton;

    UFUNCTION()
    void HandleClearClicked();

    UFUNCTION()
    void HandleDeauthorizeClicked();

    // Weak — the stone can be destroyed while its panel is still on screen
    TWeakObjectPtr<AWardStone> WardStone;
};
