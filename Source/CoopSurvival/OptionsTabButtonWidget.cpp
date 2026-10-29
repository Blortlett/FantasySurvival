// Fill out your copyright notice in the Description page of Project Settings.


#include "OptionsTabButtonWidget.h"

#include "OptionsMenuWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"

void UOptionsTabButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	TabButton->OnClicked.AddUniqueDynamic(this, &UOptionsTabButtonWidget::HandleClicked);
}

void UOptionsTabButtonWidget::Setup(int32 _TabIndex, const FText& _Label, UOptionsMenuWidget* _Menu)
{
	TabIndex = _TabIndex;
	Menu = _Menu;
	LabelText->SetText(_Label);
	SetSelected(false);
}

void UOptionsTabButtonWidget::SetSelected(bool _bSelected)
{
	LabelText->SetColorAndOpacity(_bSelected ? SelectedColor : UnselectedColor);

	if (IsValid(SelectedIndicator))
	{
		SelectedIndicator->SetVisibility(_bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}

	OnSelectedChanged(_bSelected);
}

void UOptionsTabButtonWidget::HandleClicked()
{
	if (Menu.IsValid())
	{
		Menu->SelectTab(TabIndex);
	}
}
