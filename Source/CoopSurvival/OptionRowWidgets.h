// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "OptionsTypes.h"

#include "OptionRowWidgets.generated.h"

class UButton;
class UCheckBox;
class USlider;
class UTextBlock;
class UOptionsMenuWidget;

/**
 * One row of the options menu. A row draws an FOptionEntry and does nothing
 * else: it reads its value through the entry's getter on every Refresh and
 * writes through the setter, then tells the menu, which refreshes every row
 * (a quality preset moves six other rows).
 *
 * The four kinds of control are subclasses below, one WBP each. They share
 * this base so the menu can build any tab from one list.
 */
UCLASS(Abstract)
class COOPSURVIVAL_API UOptionRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const TSharedRef<FOptionEntry>& _Entry, UOptionsMenuWidget* _Menu);

	// Re-reads the value and the enabled state
	virtual void Refresh();

protected:
	virtual void NativeOnMouseEnter(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent) override;

	void NotifyChanged();

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	TSharedPtr<FOptionEntry> Entry;
	TWeakObjectPtr<UOptionsMenuWidget> Menu;
};

// A heading over a group of rows. Only LabelText.
UCLASS()
class COOPSURVIVAL_API UOptionHeaderWidget : public UOptionRowWidget
{
	GENERATED_BODY()
};

// ◀ value ▶. The mouse wheel over the row steps through it too.
UCLASS()
class COOPSURVIVAL_API UOptionChoiceRowWidget : public UOptionRowWidget
{
	GENERATED_BODY()

public:
	virtual void Refresh() override;

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnMouseWheel(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> PrevButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> NextButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ValueText;

	UFUNCTION()
	void HandlePrevClicked();

	UFUNCTION()
	void HandleNextClicked();

	// Wraps at both ends
	void Step(int32 _Direction);
};

UCLASS()
class COOPSURVIVAL_API UOptionSliderRowWidget : public UOptionRowWidget
{
	GENERATED_BODY()

public:
	virtual void Refresh() override;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<USlider> Slider;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ValueText;

	UFUNCTION()
	void HandleValueChanged(float _Value);
};

UCLASS()
class COOPSURVIVAL_API UOptionToggleRowWidget : public UOptionRowWidget
{
	GENERATED_BODY()

public:
	virtual void Refresh() override;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCheckBox> CheckBox;

	// "On" / "Off" beside the box
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StateText;

	UFUNCTION()
	void HandleCheckStateChanged(bool _bIsChecked);
};

// A row whose control is a single button, like Auto-detect
UCLASS()
class COOPSURVIVAL_API UOptionButtonRowWidget : public UOptionRowWidget
{
	GENERATED_BODY()

public:
	virtual void Refresh() override;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ActionButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ButtonText;

	UFUNCTION()
	void HandleClicked();
};

// A primary and a secondary key. Clicking one asks the menu to capture the
// next key pressed; right-clicking one clears it.
UCLASS()
class COOPSURVIVAL_API UOptionKeyBindRowWidget : public UOptionRowWidget
{
	GENERATED_BODY()

public:
	virtual void Refresh() override;

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& _InGeometry, const FPointerEvent& _InMouseEvent) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> PrimaryButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PrimaryText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SecondaryButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SecondaryText;

	UFUNCTION()
	void HandlePrimaryClicked();

	UFUNCTION()
	void HandleSecondaryClicked();
};
