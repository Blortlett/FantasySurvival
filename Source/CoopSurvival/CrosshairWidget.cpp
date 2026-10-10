// Fill out your copyright notice in the Description page of Project Settings.


#include "CrosshairWidget.h"

#include "Components/Widget.h"

void UCrosshairWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Everything starts collapsed; the first SetState that asks for a child
	// brings it up
	SetVisibility(ESlateVisibility::Collapsed);
	Crosshair->SetVisibility(ESlateVisibility::Collapsed);
	InteractPrompt->SetVisibility(ESlateVisibility::Collapsed);
	IsCrosshairShown = false;
	IsPromptShown = false;
}

void UCrosshairWidget::SetState(bool _ShowCrosshair, bool _ShowPrompt)
{
	if (_ShowCrosshair == IsCrosshairShown && _ShowPrompt == IsPromptShown) { return; }

	// Hit test invisible while up: the widget sits across the middle of the
	// screen, and one that took clicks would eat the shot lined up through it
	if (_ShowCrosshair != IsCrosshairShown)
	{
		Crosshair->SetVisibility(_ShowCrosshair
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}

	if (_ShowPrompt != IsPromptShown)
	{
		InteractPrompt->SetVisibility(_ShowPrompt
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}

	SetVisibility((_ShowCrosshair || _ShowPrompt)
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);

	IsCrosshairShown = _ShowCrosshair;
	IsPromptShown = _ShowPrompt;
}
