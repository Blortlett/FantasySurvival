// Fill out your copyright notice in the Description page of Project Settings.


#include "OptionRowWidgets.h"

#include "CoopGameUserSettings.h"
#include "KeyBindings.h"
#include "OptionsMenuWidget.h"

#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "Options"

//
// Base
//

void UOptionRowWidget::Setup(const TSharedRef<FOptionEntry>& _Entry, UOptionsMenuWidget* _Menu)
{
	Entry = _Entry;
	Menu = _Menu;

	if (IsValid(LabelText))
	{
		LabelText->SetText(_Entry->Label);
	}

	Refresh();
}

void UOptionRowWidget::Refresh()
{
	if (!Entry.IsValid()) { return; }

	SetIsEnabled(!Entry->IsEnabled || Entry->IsEnabled());
}

void UOptionRowWidget::NativeOnMouseEnter(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent)
{
	Super::NativeOnMouseEnter(_InGeometry, _InMouseEvent);

	if (Entry.IsValid() && Menu.IsValid())
	{
		Menu->ShowDescription(*Entry);
	}
}

void UOptionRowWidget::NotifyChanged()
{
	if (Menu.IsValid())
	{
		Menu->HandleRowChanged();
	}
}

//
// Choice
//

void UOptionChoiceRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	PrevButton->OnClicked.AddUniqueDynamic(this, &UOptionChoiceRowWidget::HandlePrevClicked);
	NextButton->OnClicked.AddUniqueDynamic(this, &UOptionChoiceRowWidget::HandleNextClicked);
}

void UOptionChoiceRowWidget::Refresh()
{
	Super::Refresh();
	if (!Entry.IsValid() || !Entry->GetChoices || !Entry->GetChoiceIndex) { return; }

	const TArray<FText> Choices = Entry->GetChoices();
	const int32 Index = Entry->GetChoiceIndex();

	ValueText->SetText(Choices.IsValidIndex(Index) ? Choices[Index] : FText::GetEmpty());
}

FReply UOptionChoiceRowWidget::NativeOnMouseWheel(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent)
{
	// Unhandled while disabled, so the list still scrolls under the cursor
	if (!GetIsEnabled()) { return Super::NativeOnMouseWheel(_InGeometry, _InMouseEvent); }

	Step(_InMouseEvent.GetWheelDelta() > 0.f ? 1 : -1);
	return FReply::Handled();
}

void UOptionChoiceRowWidget::HandlePrevClicked()
{
	Step(-1);
}

void UOptionChoiceRowWidget::HandleNextClicked()
{
	Step(1);
}

void UOptionChoiceRowWidget::Step(int32 _Direction)
{
	if (!Entry.IsValid() || !Entry->GetChoices || !Entry->SetChoiceIndex) { return; }

	const int32 Count = Entry->GetChoices().Num();
	if (Count <= 0) { return; }

	const int32 Current = FMath::Max(Entry->GetChoiceIndex(), 0);
	Entry->SetChoiceIndex((Current + _Direction + Count) % Count);

	NotifyChanged();
}

//
// Slider
//

void UOptionSliderRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	Slider->OnValueChanged.AddUniqueDynamic(this, &UOptionSliderRowWidget::HandleValueChanged);
}

void UOptionSliderRowWidget::Refresh()
{
	Super::Refresh();
	if (!Entry.IsValid() || !Entry->GetValue) { return; }

	Slider->SetMinValue(Entry->Min);
	Slider->SetMaxValue(Entry->Max);
	Slider->SetStepSize(Entry->Step > 0.f ? Entry->Step : (Entry->Max - Entry->Min) / 100.f);

	const float Value = Entry->GetValue();
	Slider->SetValue(Value);
	ValueText->SetText(Entry->FormatValue ? Entry->FormatValue(Value) : FText::AsNumber(Value));
}

void UOptionSliderRowWidget::HandleValueChanged(float _Value)
{
	if (!Entry.IsValid() || !Entry->SetValue) { return; }

	float Value = FMath::Clamp(_Value, Entry->Min, Entry->Max);
	if (Entry->Step > 0.f)
	{
		Value = Entry->Min + FMath::RoundToFloat((Value - Entry->Min) / Entry->Step) * Entry->Step;
	}

	Entry->SetValue(Value);
	NotifyChanged();
}

//
// Toggle
//

void UOptionToggleRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	CheckBox->OnCheckStateChanged.AddUniqueDynamic(this, &UOptionToggleRowWidget::HandleCheckStateChanged);
}

void UOptionToggleRowWidget::Refresh()
{
	Super::Refresh();
	if (!Entry.IsValid() || !Entry->GetBool) { return; }

	const bool bOn = Entry->GetBool();
	CheckBox->SetIsChecked(bOn);

	if (IsValid(StateText))
	{
		StateText->SetText(bOn ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off"));
	}
}

void UOptionToggleRowWidget::HandleCheckStateChanged(bool _bIsChecked)
{
	if (!Entry.IsValid() || !Entry->SetBool) { return; }

	Entry->SetBool(_bIsChecked);
	NotifyChanged();
}

//
// Button
//

void UOptionButtonRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	ActionButton->OnClicked.AddUniqueDynamic(this, &UOptionButtonRowWidget::HandleClicked);
}

void UOptionButtonRowWidget::Refresh()
{
	Super::Refresh();
	if (!Entry.IsValid()) { return; }

	if (IsValid(ButtonText))
	{
		ButtonText->SetText(Entry->ButtonText);
	}
}

void UOptionButtonRowWidget::HandleClicked()
{
	if (!Entry.IsValid() || !Entry->OnPressed) { return; }

	Entry->OnPressed();
	NotifyChanged();
}

//
// Key binding
//

void UOptionKeyBindRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	PrimaryButton->OnClicked.AddUniqueDynamic(this, &UOptionKeyBindRowWidget::HandlePrimaryClicked);
	SecondaryButton->OnClicked.AddUniqueDynamic(this, &UOptionKeyBindRowWidget::HandleSecondaryClicked);
}

void UOptionKeyBindRowWidget::Refresh()
{
	Super::Refresh();
	if (!Entry.IsValid() || !Menu.IsValid()) { return; }

	UCoopGameUserSettings* Settings = Menu->GetSettings();
	if (Settings == nullptr) { return; }

	FKey Keys[2];
	FKeyBindings::GetBoundKeys(*Settings, Entry->BindingId, Keys[0], Keys[1]);

	UTextBlock* Texts[2] = { PrimaryText, SecondaryText };
	for (int32 KeySlot = 0; KeySlot < 2; ++KeySlot)
	{
		if (Menu->IsCapturingKey(Entry->BindingId, KeySlot))
		{
			Texts[KeySlot]->SetText(LOCTEXT("PressAKey", "Press a key…"));
		}
		else
		{
			Texts[KeySlot]->SetText(Keys[KeySlot].IsValid() ? Keys[KeySlot].GetDisplayName(/*bLongDisplayName=*/ false) : LOCTEXT("Unbound", "—"));
		}
	}
}

FReply UOptionKeyBindRowWidget::NativeOnMouseButtonDown(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent)
{
	// A button only handles the left mouse button, so a right-click on one
	// arrives here
	if (_InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton && Entry.IsValid() && Menu.IsValid())
	{
		if (PrimaryButton->IsHovered())
		{
			Menu->ClearKey(Entry->BindingId, 0);
			return FReply::Handled();
		}

		if (SecondaryButton->IsHovered())
		{
			Menu->ClearKey(Entry->BindingId, 1);
			return FReply::Handled();
		}
	}

	return Super::NativeOnMouseButtonDown(_InGeometry, _InMouseEvent);
}

void UOptionKeyBindRowWidget::HandlePrimaryClicked()
{
	if (Entry.IsValid() && Menu.IsValid())
	{
		Menu->BeginKeyCapture(Entry->BindingId, 0);
	}
}

void UOptionKeyBindRowWidget::HandleSecondaryClicked()
{
	if (Entry.IsValid() && Menu.IsValid())
	{
		Menu->BeginKeyCapture(Entry->BindingId, 1);
	}
}

#undef LOCTEXT_NAMESPACE
