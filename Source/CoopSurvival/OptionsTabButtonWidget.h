// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "OptionsTabButtonWidget.generated.h"

class UButton;
class UTextBlock;
class UOptionsMenuWidget;

/**
 * One tab along the top of the options menu. Made by the menu, one per tab.
 */
UCLASS()
class COOPSURVIVAL_API UOptionsTabButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(int32 _TabIndex, const FText& _Label, UOptionsMenuWidget* _Menu);

	void SetSelected(bool _bSelected);

protected:
	virtual void NativeOnInitialized() override;

	// For the WBP to restyle the label or play an animation
	UFUNCTION(BlueprintImplementableEvent, Category = "Options")
	void OnSelectedChanged(bool _bSelected);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> TabButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> LabelText;

	// The underline under the selected tab
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SelectedIndicator;

	// Label colours for the two states
	UPROPERTY(EditAnywhere, Category = "Options")
	FSlateColor SelectedColor = FSlateColor(FLinearColor::White);

	UPROPERTY(EditAnywhere, Category = "Options")
	FSlateColor UnselectedColor = FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.5f));

	UFUNCTION()
	void HandleClicked();

private:
	int32 TabIndex = 0;
	TWeakObjectPtr<UOptionsMenuWidget> Menu;
};
