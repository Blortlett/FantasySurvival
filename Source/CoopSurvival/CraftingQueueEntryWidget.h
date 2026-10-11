// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CraftingComponent.h"
#include "CraftingQueueEntryWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCraftingQueueEntryClicked, int32, EntryId);

/**
 * One entry in the crafting queue panel: the output's icon, the crafts left,
 * and a countdown while it is the one being crafted. Clicking it asks for the
 * entry to be cancelled.
 *
 * Reparent WBP_CraftingQueueEntry to this.
 */
UCLASS()
class COOPSURVIVAL_API UCraftingQueueEntryWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetEntry(const FCraftingQueueEntry& _Entry, UCraftingComponent* _Crafting);

    UPROPERTY(BlueprintAssignable, Category = "Crafting")
    FOnCraftingQueueEntryClicked OnClicked;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UButton> Button;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> Icon;

    // Crafts left. Hidden when there is only one.
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> CountText;

    // Seconds left on the craft in progress. Hidden until the entry starts.
    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> TimeText;

private:
    UFUNCTION()
    void HandleButtonClicked();

    void UpdateTimeText();

    FCraftingQueueEntry Entry;

    TWeakObjectPtr<UCraftingComponent> Crafting;
};
