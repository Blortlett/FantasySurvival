// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PickupNotificationWidget.generated.h"

class UTextBlock;

/**
 * One line of the pickup stack — "Raw Meat  +3  (12)".
 *
 * The widget owns no timer and knows nothing about the other notifications on
 * screen. It is told what to say and when to appear, and everything about how
 * long it lasts belongs to UPickupNotificationListWidget, which is the only
 * thing that can see all of them at once.
 *
 * Reparent WBP_PickupNotification to this.
 */
UCLASS()
class COOPSURVIVAL_API UPickupNotificationWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Fills the three texts and fires OnNotificationShown. Called every time the
	// list takes this widget out of its pool, so everything it sets is written
	// unconditionally — a pooled widget still carries the last pickup's numbers.
	UFUNCTION(BlueprintCallable, Category = "Pickup Notification")
	void SetPickupData(const FText& _ItemName, int32 _Quantity, int32 _Total);

protected:
	// BindWidget requires the variable name to EXACTLY match the widget name in
	// the WBP designer tree
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ItemText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> QuantityText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TotalText;

	// Hook for a fade or a slide. Fired after the texts are set, every time the
	// widget is shown — including when it comes back out of the pool, which is
	// not a fresh Construct and so fires nothing else.
	UFUNCTION(BlueprintImplementableEvent, Category = "Pickup Notification")
	void OnNotificationShown();
};
