// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "OptionsTypes.h"

#include "OptionsMenuWidget.generated.h"

class UButton;
class UConfirmDialogWidget;
class UCoopGameUserSettings;
class UOptionRowWidget;
class UOptionsTabButtonWidget;
class UPanelWidget;
class UScrollBox;
class UTextBlock;
struct FAudioOutputDeviceInfo;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnOptionsMenuClosed);

/**
 * The options menu: five tabs of rows, a description panel, and Apply, Back
 * and Reset to defaults.
 *
 * One widget for both the main menu and the pause menu. Whoever holds it calls
 * Open when it goes up and listens to OnClosed to take it down again.
 *
 * Rows write straight into UCoopGameUserSettings, so the menu's only state is
 * whether anything changed since the last Apply. Apply applies and saves.
 * Discard reloads GameUserSettings.ini over what the rows wrote. Sound is the
 * exception that is heard before Apply, and Discard puts it back too.
 *
 * A change of resolution or window mode asks "Keep these display settings?"
 * and reverts unless kept within UOptionsSettings::DisplayRevertSeconds.
 *
 * Escape backs out one step: a key capture, then a dialog, then the
 * unapplied-changes prompt, then the menu itself.
 */
UCLASS()
class COOPSURVIVAL_API UOptionsMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Builds the first tab from the saved settings and takes keyboard focus
	UFUNCTION(BlueprintCallable, Category = "Options")
	void Open();

	// One step back, as Escape. Closing the menu broadcasts OnClosed.
	UFUNCTION(BlueprintCallable, Category = "Options")
	void HandleBack();

	UPROPERTY(BlueprintAssignable, Category = "Options")
	FOnOptionsMenuClosed OnClosed;

	UCoopGameUserSettings* GetSettings() const;

	void SelectTab(int32 _TabIndex);

	// From the rows
	void HandleRowChanged();
	void ShowDescription(const FOptionEntry& _Entry);
	void BeginKeyCapture(FName _BindingId, int32 _Slot);
	void ClearKey(FName _BindingId, int32 _Slot);
	bool IsCapturingKey(FName _BindingId, int32 _Slot) const;

	const TArray<FString>& GetOutputDeviceNames() const { return OutputDeviceNames; }
	const TArray<FString>& GetOutputDeviceIds() const { return OutputDeviceIds; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& _MyGeometry, float _InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent) override;

	// Key capture listens on the preview path, so the key reaches it before any
	// button or the scroll box can act on it
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent) override;

	// A horizontal box the tab buttons are made into
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> TabBar;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UScrollBox> RowList;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DescriptionTitle;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DescriptionText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ApplyButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> BackButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ResetButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UConfirmDialogWidget> ConfirmDialog;

	UPROPERTY(EditDefaultsOnly, Category = "Options")
	TSubclassOf<UOptionsTabButtonWidget> TabButtonClass;

	UPROPERTY(EditDefaultsOnly, Category = "Options")
	TSubclassOf<UOptionRowWidget> HeaderRowClass;

	UPROPERTY(EditDefaultsOnly, Category = "Options")
	TSubclassOf<UOptionRowWidget> ChoiceRowClass;

	UPROPERTY(EditDefaultsOnly, Category = "Options")
	TSubclassOf<UOptionRowWidget> SliderRowClass;

	UPROPERTY(EditDefaultsOnly, Category = "Options")
	TSubclassOf<UOptionRowWidget> ToggleRowClass;

	UPROPERTY(EditDefaultsOnly, Category = "Options")
	TSubclassOf<UOptionRowWidget> ButtonRowClass;

	UPROPERTY(EditDefaultsOnly, Category = "Options")
	TSubclassOf<UOptionRowWidget> KeyBindRowClass;

	UFUNCTION()
	void HandleApplyClicked();

	UFUNCTION()
	void HandleBackClicked();

	UFUNCTION()
	void HandleResetClicked();

	UFUNCTION()
	void HandleOutputDevicesObtained(const TArray<FAudioOutputDeviceInfo>& _Devices);

private:
	void BuildRows();
	void RefreshRows();
	void UpdateButtons();
	void ClearDescription();

	void Apply();
	void Discard();
	void Close();

	void ShowDisplayConfirm();
	void FinishDisplayConfirm(bool _bKeep);
	FText GetDisplayConfirmBody() const;

	void FinishKeyCapture(const FKey& _Key);
	void AssignKey(FName _BindingId, int32 _Slot, const FKey& _Key);

	UPROPERTY()
	TArray<TObjectPtr<UOptionsTabButtonWidget>> TabButtons;

	UPROPERTY()
	TArray<TObjectPtr<UOptionRowWidget>> Rows;

	int32 CurrentTab = 0;

	// Anything changed since the menu opened or was last applied
	bool bDirty = false;

	// Set when Apply from the leave prompt is waiting on the display confirm
	bool bCloseAfterDisplayConfirm = false;

	// When the display confirm reverts on its own. Zero while it is not up.
	double DisplayRevertTime = 0.0;
	int32 LastShownRevertSeconds = INDEX_NONE;

	FName CaptureBindingId;
	int32 CaptureSlot = INDEX_NONE;

	TArray<FString> OutputDeviceNames;
	TArray<FString> OutputDeviceIds;
};
