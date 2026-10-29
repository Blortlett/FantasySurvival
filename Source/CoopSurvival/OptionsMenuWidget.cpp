// Fill out your copyright notice in the Description page of Project Settings.


#include "OptionsMenuWidget.h"

#include "ConfirmDialogWidget.h"
#include "CoopGameUserSettings.h"
#include "KeyBindings.h"
#include "OptionRowWidgets.h"
#include "OptionsCatalog.h"
#include "OptionsSettings.h"
#include "OptionsTabButtonWidget.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "HAL/PlatformTime.h"

#define LOCTEXT_NAMESPACE "Options"

void UOptionsMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// Escape and key capture both arrive as key events, which need focus
	SetIsFocusable(true);

	ApplyButton->OnClicked.AddUniqueDynamic(this, &UOptionsMenuWidget::HandleApplyClicked);
	BackButton->OnClicked.AddUniqueDynamic(this, &UOptionsMenuWidget::HandleBackClicked);
	ResetButton->OnClicked.AddUniqueDynamic(this, &UOptionsMenuWidget::HandleResetClicked);

	if (!IsValid(TabButtonClass))
	{
		UE_LOG(LogTemp, Warning, TEXT("UOptionsMenuWidget: TabButtonClass is unset, so there are no tabs."));
		return;
	}

	TabBar->ClearChildren();

	for (int32 Index = 0; Index < static_cast<int32>(EOptionsTab::Count); ++Index)
	{
		UOptionsTabButtonWidget* Button = CreateWidget<UOptionsTabButtonWidget>(this, TabButtonClass);
		Button->Setup(Index, OptionsCatalog::GetTabName(static_cast<EOptionsTab>(Index)), this);
		TabBar->AddChild(Button);
		TabButtons.Add(Button);
	}
}

UCoopGameUserSettings* UOptionsMenuWidget::GetSettings() const
{
	return UCoopGameUserSettings::Get();
}

void UOptionsMenuWidget::Open()
{
	bDirty = false;
	bCloseAfterDisplayConfirm = false;
	CaptureSlot = INDEX_NONE;

	if (GetSettings() == nullptr)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UOptionsMenuWidget: GameUserSettingsClassName is not UCoopGameUserSettings, so there is nothing to show."));
	}

	SelectTab(0);
	UpdateButtons();

	// The list arrives a moment later. Until then the device row offers only
	// the system default.
	FOnAudioOutputDevicesObtained OnDevices;
	OnDevices.BindDynamic(this, &UOptionsMenuWidget::HandleOutputDevicesObtained);
	UAudioMixerBlueprintLibrary::GetAvailableAudioOutputDevices(this, OnDevices);

	SetKeyboardFocus();
}

void UOptionsMenuWidget::HandleOutputDevicesObtained(const TArray<FAudioOutputDeviceInfo>& _Devices)
{
	OutputDeviceNames.Reset();
	OutputDeviceIds.Reset();

	for (const FAudioOutputDeviceInfo& Device : _Devices)
	{
		OutputDeviceNames.Add(Device.Name);
		OutputDeviceIds.Add(Device.DeviceId);
	}

	RefreshRows();
}

void UOptionsMenuWidget::SelectTab(int32 _TabIndex)
{
	CaptureSlot = INDEX_NONE;
	CurrentTab = FMath::Clamp(_TabIndex, 0, static_cast<int32>(EOptionsTab::Count) - 1);

	for (int32 Index = 0; Index < TabButtons.Num(); ++Index)
	{
		TabButtons[Index]->SetSelected(Index == CurrentTab);
	}

	BuildRows();
	ClearDescription();
	RowList->ScrollToStart();
}

void UOptionsMenuWidget::BuildRows()
{
	RowList->ClearChildren();
	Rows.Reset();

	const TArray<FOptionEntryRef> Entries = OptionsCatalog::BuildTab(static_cast<EOptionsTab>(CurrentTab), GetSettings(), this);

	for (const FOptionEntryRef& Entry : Entries)
	{
		TSubclassOf<UOptionRowWidget> RowClass;
		switch (Entry->Kind)
		{
		case EOptionKind::Header:  RowClass = HeaderRowClass; break;
		case EOptionKind::Choice:  RowClass = ChoiceRowClass; break;
		case EOptionKind::Slider:  RowClass = SliderRowClass; break;
		case EOptionKind::Toggle:  RowClass = ToggleRowClass; break;
		case EOptionKind::Button:  RowClass = ButtonRowClass; break;
		case EOptionKind::KeyBind: RowClass = KeyBindRowClass; break;
		}

		if (!IsValid(RowClass))
		{
			UE_LOG(LogTemp, Warning, TEXT("UOptionsMenuWidget: no row class for '%s'. Set every row class in the WBP's Class Defaults."),
				*Entry->Label.ToString());
			continue;
		}

		UOptionRowWidget* Row = CreateWidget<UOptionRowWidget>(this, RowClass);
		Row->Setup(Entry, this);
		RowList->AddChild(Row);
		Rows.Add(Row);
	}
}

void UOptionsMenuWidget::RefreshRows()
{
	for (UOptionRowWidget* Row : Rows)
	{
		if (IsValid(Row)) { Row->Refresh(); }
	}
}

void UOptionsMenuWidget::UpdateButtons()
{
	ApplyButton->SetIsEnabled(bDirty);
}

void UOptionsMenuWidget::HandleRowChanged()
{
	bDirty = true;

	// Every row rather than the one that changed: a quality preset moves the
	// rows under it, and window mode greys out resolution
	RefreshRows();
	UpdateButtons();
}

void UOptionsMenuWidget::ShowDescription(const FOptionEntry& _Entry)
{
	if (_Entry.Kind == EOptionKind::Header) { return; }

	DescriptionTitle->SetText(_Entry.Label);
	DescriptionText->SetText(_Entry.Description);
}

void UOptionsMenuWidget::ClearDescription()
{
	DescriptionTitle->SetText(FText::GetEmpty());
	DescriptionText->SetText(FText::GetEmpty());
}

//
// Back, Apply, Discard
//

void UOptionsMenuWidget::HandleBack()
{
	if (CaptureSlot != INDEX_NONE)
	{
		CaptureSlot = INDEX_NONE;
		RowList->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
		RefreshRows();
		return;
	}

	// Cancel is the safe answer to every dialog here, and on the display
	// confirm it reverts
	if (ConfirmDialog->IsOpen())
	{
		ConfirmDialog->Answer(EConfirmDialogResult::Cancel);
		return;
	}

	if (!bDirty)
	{
		Close();
		return;
	}

	ConfirmDialog->Show(
		LOCTEXT("UnappliedTitle", "Unapplied changes"),
		LOCTEXT("UnappliedBody", "Apply your changes before leaving?"),
		LOCTEXT("Apply", "Apply"),
		LOCTEXT("Discard", "Discard"),
		LOCTEXT("Cancel", "Cancel"),
		[this](EConfirmDialogResult _Result)
		{
			if (_Result == EConfirmDialogResult::Confirm)
			{
				// A display change opens its own confirm, and the menu closes
				// once that is answered
				bCloseAfterDisplayConfirm = true;
				Apply();

				if (!ConfirmDialog->IsOpen())
				{
					bCloseAfterDisplayConfirm = false;
					Close();
				}
			}
			else if (_Result == EConfirmDialogResult::Alternate)
			{
				Discard();
				Close();
			}
		});
}

void UOptionsMenuWidget::HandleApplyClicked()
{
	Apply();
}

void UOptionsMenuWidget::HandleBackClicked()
{
	HandleBack();
}

void UOptionsMenuWidget::HandleResetClicked()
{
	const FText TabName = OptionsCatalog::GetTabName(static_cast<EOptionsTab>(CurrentTab));

	ConfirmDialog->Show(
		LOCTEXT("ResetTitle", "Reset to defaults"),
		FText::Format(LOCTEXT("ResetBody", "Reset every {0} setting to its default? You can still discard this before applying."), TabName),
		LOCTEXT("Reset", "Reset"),
		FText::GetEmpty(),
		LOCTEXT("Cancel", "Cancel"),
		[this](EConfirmDialogResult _Result)
		{
			UCoopGameUserSettings* Settings = GetSettings();
			if (_Result != EConfirmDialogResult::Confirm || Settings == nullptr) { return; }

			const EOptionsTab Tab = static_cast<EOptionsTab>(CurrentTab);
			OptionsCatalog::ResetTab(Tab, *Settings);

			if (Tab == EOptionsTab::Sound)
			{
				Settings->ApplySoundSettings(this);
			}

			HandleRowChanged();
		});
}

void UOptionsMenuWidget::Apply()
{
	UCoopGameUserSettings* Settings = GetSettings();
	if (Settings == nullptr) { return; }

	const bool bDisplayModeChanged = Settings->IsScreenResolutionDirty() || Settings->IsFullscreenModeDirty();

	// Applies both halves and saves
	Settings->ApplySettings(/*bCheckForCommandLineOverrides=*/ false);
	Settings->ApplySoundSettings(this);

	bDirty = false;
	UpdateButtons();
	RefreshRows();

	if (bDisplayModeChanged)
	{
		ShowDisplayConfirm();
	}
}

void UOptionsMenuWidget::Discard()
{
	UCoopGameUserSettings* Settings = GetSettings();
	if (Settings == nullptr) { return; }

	// Defaults first, since LoadConfig leaves alone anything the file has no
	// line for, and a setting never saved would keep the discarded value
	Settings->SetToDefaults();
	Settings->LoadSettings(/*bForceReload=*/ true);

	Settings->ApplyNonResolutionSettings();
	Settings->ApplySoundSettings(this);

	bDirty = false;
	UpdateButtons();
	RefreshRows();
}

void UOptionsMenuWidget::Close()
{
	CaptureSlot = INDEX_NONE;
	RowList->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);

	OnClosed.Broadcast();
}

//
// Display confirm
//

void UOptionsMenuWidget::ShowDisplayConfirm()
{
	DisplayRevertTime = FPlatformTime::Seconds() + UOptionsSettings::Get().DisplayRevertSeconds;
	LastShownRevertSeconds = INDEX_NONE;

	ConfirmDialog->Show(
		LOCTEXT("KeepDisplayTitle", "Keep these display settings?"),
		GetDisplayConfirmBody(),
		LOCTEXT("Keep", "Keep"),
		FText::GetEmpty(),
		LOCTEXT("Revert", "Revert"),
		[this](EConfirmDialogResult _Result)
		{
			FinishDisplayConfirm(_Result == EConfirmDialogResult::Confirm);
		});
}

FText UOptionsMenuWidget::GetDisplayConfirmBody() const
{
	const int32 Seconds = FMath::Max(0, FMath::CeilToInt(DisplayRevertTime - FPlatformTime::Seconds()));
	return FText::Format(LOCTEXT("KeepDisplayBody", "Reverting in {0} seconds."), FText::AsNumber(Seconds));
}

void UOptionsMenuWidget::NativeTick(const FGeometry& _MyGeometry, float _InDeltaTime)
{
	Super::NativeTick(_MyGeometry, _InDeltaTime);

	if (DisplayRevertTime <= 0.0) { return; }

	// Real time rather than world time, which a hitch from the mode change
	// itself can stretch
	const int32 Seconds = FMath::CeilToInt(DisplayRevertTime - FPlatformTime::Seconds());

	if (Seconds <= 0)
	{
		ConfirmDialog->Answer(EConfirmDialogResult::Cancel);
		return;
	}

	if (Seconds != LastShownRevertSeconds)
	{
		LastShownRevertSeconds = Seconds;
		ConfirmDialog->SetBody(GetDisplayConfirmBody());
	}
}

void UOptionsMenuWidget::FinishDisplayConfirm(bool _bKeep)
{
	DisplayRevertTime = 0.0;

	if (UCoopGameUserSettings* Settings = GetSettings())
	{
		if (_bKeep)
		{
			Settings->ConfirmVideoMode();
		}
		else
		{
			Settings->RevertVideoMode();
			Settings->ApplyResolutionSettings(/*bCheckForCommandLineOverrides=*/ false);
		}

		Settings->SaveSettings();
	}

	RefreshRows();

	if (bCloseAfterDisplayConfirm)
	{
		bCloseAfterDisplayConfirm = false;
		Close();
	}
}

//
// Key capture
//

void UOptionsMenuWidget::BeginKeyCapture(FName _BindingId, int32 _Slot)
{
	CaptureBindingId = _BindingId;
	CaptureSlot = _Slot;

	// The wheel has no preview event. Letting it pass through the list is
	// what lets it reach NativeOnMouseWheel here and be bound.
	RowList->SetConsumeMouseWheel(EConsumeMouseWheel::Never);

	RefreshRows();
	SetKeyboardFocus();
}

bool UOptionsMenuWidget::IsCapturingKey(FName _BindingId, int32 _Slot) const
{
	return CaptureSlot == _Slot && CaptureBindingId == _BindingId;
}

FReply UOptionsMenuWidget::NativeOnPreviewKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent)
{
	if (CaptureSlot != INDEX_NONE)
	{
		FinishKeyCapture(_InKeyEvent.GetKey());
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(_InGeometry, _InKeyEvent);
}

FReply UOptionsMenuWidget::NativeOnPreviewMouseButtonDown(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent)
{
	if (CaptureSlot != INDEX_NONE)
	{
		FinishKeyCapture(_InMouseEvent.GetEffectingButton());
		return FReply::Handled();
	}

	return Super::NativeOnPreviewMouseButtonDown(_InGeometry, _InMouseEvent);
}

FReply UOptionsMenuWidget::NativeOnMouseWheel(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent)
{
	if (CaptureSlot != INDEX_NONE)
	{
		FinishKeyCapture(_InMouseEvent.GetWheelDelta() > 0.f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown);
		return FReply::Handled();
	}

	return Super::NativeOnMouseWheel(_InGeometry, _InMouseEvent);
}

FReply UOptionsMenuWidget::NativeOnKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent)
{
	if (_InKeyEvent.GetKey() == EKeys::Escape)
	{
		HandleBack();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(_InGeometry, _InKeyEvent);
}

void UOptionsMenuWidget::FinishKeyCapture(const FKey& _Key)
{
	const FName BindingId = CaptureBindingId;
	const int32 KeySlot = CaptureSlot;

	CaptureSlot = INDEX_NONE;
	RowList->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
	RefreshRows();

	UCoopGameUserSettings* Settings = GetSettings();
	if (Settings == nullptr || _Key == EKeys::Escape || !_Key.IsValid()) { return; }

	if (FKeyBindings::IsKeyReserved(_Key))
	{
		ConfirmDialog->Show(
			LOCTEXT("ReservedTitle", "Key not available"),
			FText::Format(LOCTEXT("ReservedBody", "{0} is used by something that can't be rebound."), _Key.GetDisplayName(false)),
			LOCTEXT("OK", "OK"),
			FText::GetEmpty(),
			FText::GetEmpty(),
			nullptr);
		return;
	}

	FKey Keys[2];
	FKeyBindings::GetBoundKeys(*Settings, BindingId, Keys[0], Keys[1]);

	// Already this binding's other key: the two swap places
	if (Keys[1 - KeySlot] == _Key)
	{
		Keys[1 - KeySlot] = Keys[KeySlot];
		Keys[KeySlot] = _Key;
		FKeyBindings::SetBoundKeys(*Settings, BindingId, Keys[0], Keys[1]);
		HandleRowChanged();
		return;
	}

	int32 OtherSlot = INDEX_NONE;
	const FName OtherId = FKeyBindings::FindBindingUsingKey(*Settings, _Key, BindingId, OtherSlot);

	if (OtherId.IsNone())
	{
		AssignKey(BindingId, KeySlot, _Key);
		return;
	}

	const FRebindableAction* Other = FKeyBindings::FindAction(OtherId);
	const FText OtherName = Other != nullptr ? Other->DisplayName : FText::FromName(OtherId);
	const FKey Displaced = Keys[KeySlot];

	ConfirmDialog->Show(
		LOCTEXT("InUseTitle", "Key already in use"),
		FText::Format(LOCTEXT("InUseBody", "{0} is already bound to {1}. Swap the two?"), _Key.GetDisplayName(false), OtherName),
		LOCTEXT("Swap", "Swap"),
		FText::GetEmpty(),
		LOCTEXT("Cancel", "Cancel"),
		[this, BindingId, KeySlot, OtherId, OtherSlot, _Key, Displaced](EConfirmDialogResult _Result)
		{
			if (_Result != EConfirmDialogResult::Confirm) { return; }

			AssignKey(OtherId, OtherSlot, Displaced);
			AssignKey(BindingId, KeySlot, _Key);
		});
}

void UOptionsMenuWidget::ClearKey(FName _BindingId, int32 _Slot)
{
	AssignKey(_BindingId, _Slot, EKeys::Invalid);
}

void UOptionsMenuWidget::AssignKey(FName _BindingId, int32 _Slot, const FKey& _Key)
{
	UCoopGameUserSettings* Settings = GetSettings();
	if (Settings == nullptr || (_Slot != 0 && _Slot != 1)) { return; }

	FKey Keys[2];
	FKeyBindings::GetBoundKeys(*Settings, _BindingId, Keys[0], Keys[1]);
	Keys[_Slot] = _Key;
	FKeyBindings::SetBoundKeys(*Settings, _BindingId, Keys[0], Keys[1]);

	HandleRowChanged();
}

#undef LOCTEXT_NAMESPACE
