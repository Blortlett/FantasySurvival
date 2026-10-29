// Fill out your copyright notice in the Description page of Project Settings.


#include "ConfirmDialogWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"

void UConfirmDialogWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	ConfirmButton->OnClicked.AddUniqueDynamic(this, &UConfirmDialogWidget::HandleConfirmClicked);
	CancelButton->OnClicked.AddUniqueDynamic(this, &UConfirmDialogWidget::HandleCancelClicked);

	if (IsValid(AlternateButton))
	{
		AlternateButton->OnClicked.AddUniqueDynamic(this, &UConfirmDialogWidget::HandleAlternateClicked);
	}

	SetVisibility(ESlateVisibility::Collapsed);
}

void UConfirmDialogWidget::Show(const FText& _Title, const FText& _Body, const FText& _ConfirmLabel, const FText& _AlternateLabel,
	const FText& _CancelLabel, TFunction<void(EConfirmDialogResult)> _OnResult)
{
	TitleText->SetText(_Title);
	BodyText->SetText(_Body);
	ConfirmText->SetText(_ConfirmLabel);
	CancelText->SetText(_CancelLabel);
	CancelButton->SetVisibility(_CancelLabel.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);

	if (IsValid(AlternateButton))
	{
		AlternateButton->SetVisibility(_AlternateLabel.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	if (IsValid(AlternateText))
	{
		AlternateText->SetText(_AlternateLabel);
	}

	OnResult = MoveTemp(_OnResult);
	bIsOpen = true;

	// Visible, not self-hit-test-invisible: the dialog's backdrop eats clicks
	// so nothing behind it can be pressed while it is up
	SetVisibility(ESlateVisibility::Visible);
	ConfirmButton->SetKeyboardFocus();
}

void UConfirmDialogWidget::SetBody(const FText& _Body)
{
	BodyText->SetText(_Body);
}

void UConfirmDialogWidget::Answer(EConfirmDialogResult _Result)
{
	if (!bIsOpen) { return; }

	bIsOpen = false;
	SetVisibility(ESlateVisibility::Collapsed);

	// Moved out first, since the callback may open the dialog again with a
	// new question
	TFunction<void(EConfirmDialogResult)> Callback = MoveTemp(OnResult);
	OnResult = nullptr;

	if (Callback)
	{
		Callback(_Result);
	}
}

void UConfirmDialogWidget::HandleConfirmClicked()
{
	Answer(EConfirmDialogResult::Confirm);
}

void UConfirmDialogWidget::HandleAlternateClicked()
{
	Answer(EConfirmDialogResult::Alternate);
}

void UConfirmDialogWidget::HandleCancelClicked()
{
	Answer(EConfirmDialogResult::Cancel);
}
