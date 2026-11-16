// Fill out your copyright notice in the Description page of Project Settings.


#include "CrosshairWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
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

	DefaultPromptText = InteractPrompt->GetText();
	ShownPromptText = DefaultPromptText;
}

void UCrosshairWidget::ApplyOptions(bool _bCrosshairEnabled, const FLinearColor& _Color, float _Scale)
{
	bCrosshairEnabled = _bCrosshairEnabled;

	// The reticle is an image in WBP_InteractableUI, but only its being a
	// widget is required, so the tint is skipped for anything else
	if (UImage* Image = Cast<UImage>(Crosshair))
	{
		Image->SetColorAndOpacity(_Color);
	}

	Crosshair->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	Crosshair->SetRenderScale(FVector2D(_Scale, _Scale));

	// A crosshair already on screen goes away now rather than on the next
	// change of state
	if (!bCrosshairEnabled && IsCrosshairShown)
	{
		SetState(false, IsPromptShown, ShownPromptText);
	}
}

void UCrosshairWidget::SetState(bool _ShowCrosshair, bool _ShowPrompt, const FText& _PromptText)
{
	_ShowCrosshair = _ShowCrosshair && bCrosshairEnabled;

	// The text is only worth updating while the prompt is up. Compared by
	// content, since a data asset's FText and the copy handed back here are
	// separate instances.
	if (_ShowPrompt)
	{
		const FText& Wanted = _PromptText.IsEmpty() ? DefaultPromptText : _PromptText;
		if (!Wanted.EqualTo(ShownPromptText))
		{
			InteractPrompt->SetText(Wanted);
			ShownPromptText = Wanted;
		}
	}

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
