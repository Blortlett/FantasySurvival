// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "RadialMenuTypes.h"

#include "RadialMenuEntryWidget.generated.h"

class UImage;
class UTextBlock;

/**
 * One option's widget in the ring.
 *
 * URadialMenuWidget builds one of these per option and places it, so nothing
 * here decides where it sits or whether it is hovered — it is told both.
 *
 * Two levels of customisation, and a Blueprint can use either. Name an image
 * IconImage and a text block LabelText and they are filled in automatically;
 * override OnOptionSet and OnHighlightChanged to draw it any other way.
 */
UCLASS(Abstract)
class COOPSURVIVAL_API URadialMenuEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Called once when the ring is built
	void SetOption(const FRadialMenuOption& _Option, int32 _Index);

	// Called when the pointer moves onto or off this option. Cheap to call
	// with the value it already has — nothing happens.
	void SetHighlighted(bool _bHighlighted);

	const FRadialMenuOption& GetOption() const { return Option; }

	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	int32 GetOptionIndex() const { return OptionIndex; }

	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	bool IsHighlighted() const { return bHighlighted; }

protected:
	// Draw the option. The bound widgets below have already been filled in.
	UFUNCTION(BlueprintImplementableEvent, Category = "Radial Menu")
	void OnOptionSet(const FRadialMenuOption& _Option, int32 _Index);

	// Paint or clear the hover state
	UFUNCTION(BlueprintImplementableEvent, Category = "Radial Menu")
	void OnHighlightChanged(bool _bHighlighted);

	// Optional — filled from the option's Icon, and hidden when it has none
	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu", meta = (BindWidgetOptional))
	TObjectPtr<UImage> IconImage;

	// Optional — filled from the option's Label
	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu")
	FRadialMenuOption Option;

	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu")
	int32 OptionIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Radial Menu")
	bool bHighlighted = false;
};
