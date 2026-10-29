// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "ConfirmDialogWidget.generated.h"

class UButton;
class UTextBlock;

enum class EConfirmDialogResult : uint8
{
	Confirm,
	// The optional middle button, e.g. Discard in Apply / Discard / Cancel
	Alternate,
	Cancel
};

/**
 * A question with up to three answers, drawn over the menu that asked it.
 *
 * Placed in a menu's WBP as a hidden child rather than created on demand, so
 * it sits in that menu's own layer and Escape reaches it through the menu. The
 * asker passes a callback with the question. Cancel is what Escape answers.
 */
UCLASS()
class COOPSURVIVAL_API UConfirmDialogWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// An empty _AlternateLabel hides the middle button, and an empty
	// _CancelLabel hides Cancel (for a dialog that only says OK)
	void Show(const FText& _Title, const FText& _Body, const FText& _ConfirmLabel, const FText& _AlternateLabel,
		const FText& _CancelLabel, TFunction<void(EConfirmDialogResult)> _OnResult);

	// For a dialog whose text changes while it is up, like a countdown
	void SetBody(const FText& _Body);

	// Closes and answers the callback
	void Answer(EConfirmDialogResult _Result);

	bool IsOpen() const { return bIsOpen; }

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> BodyText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ConfirmButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ConfirmText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> AlternateButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AlternateText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CancelButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CancelText;

	UFUNCTION()
	void HandleConfirmClicked();

	UFUNCTION()
	void HandleAlternateClicked();

	UFUNCTION()
	void HandleCancelClicked();

private:
	TFunction<void(EConfirmDialogResult)> OnResult;
	bool bIsOpen = false;
};
