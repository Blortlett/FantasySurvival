// Fill out your copyright notice in the Description page of Project Settings.


#include "PickupNotificationWidget.h"

#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "PickupNotification"

void UPickupNotificationWidget::SetPickupData(const FText& _ItemName, int32 _Quantity, int32 _Total)
{
	if (IsValid(ItemText))
	{
		ItemText->SetText(_ItemName);
	}

	// Formatted here rather than in the WBP so every notification reads the same
	// whatever the designer does to the layout
	if (IsValid(QuantityText))
	{
		QuantityText->SetText(FText::Format(LOCTEXT("QuantityFormat", "+{0}"), FText::AsNumber(_Quantity)));
	}

	if (IsValid(TotalText))
	{
		TotalText->SetText(FText::Format(LOCTEXT("TotalFormat", "({0})"), FText::AsNumber(_Total)));
	}

	OnNotificationShown();
}

#undef LOCTEXT_NAMESPACE
