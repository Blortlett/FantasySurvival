// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CrosshairWidget.generated.h"

class UTextBlock;
class UWidget;

/**
 * The middle of the screen: a crosshair, and the interact prompt above it.
 *
 * The crosshair is up while the player holds a wand, so there is something to
 * aim a cast with, and while they look at anything they can interact with. The
 * prompt is up only for the latter. With neither, the whole widget collapses.
 *
 * The prompt reads whatever the interactable's GetInteractPrompt returns (a
 * dropped item gives its name), or the designer's "'E' To Interact" when that
 * is empty.
 *
 * Client side, one per local player. Fed by APlayerCharacterController from
 * Tick — this widget decides nothing itself.
 */
UCLASS()
class COOPSURVIVAL_API UCrosshairWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Shows the crosshair and the prompt independently. _PromptText replaces
	// the default prompt; empty restores it. Only touches what actually
	// changed, since setting a visibility or text that hasn't changed still
	// invalidates the layout.
	void SetState(bool _ShowCrosshair, bool _ShowPrompt, const FText& _PromptText = FText::GetEmpty());

	// From the options menu. Hiding the crosshair leaves the prompt alone.
	void ApplyOptions(bool _bCrosshairEnabled, const FLinearColor& _Color, float _Scale);

protected:
	virtual void NativeConstruct() override;

	// The reticle image, centred on the screen
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> Crosshair;

	// The prompt text. Its designer text is the default prompt.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> InteractPrompt;

private:
	bool IsCrosshairShown = false;
	bool IsPromptShown = false;

	// The designer's text, read once on construct
	FText DefaultPromptText;

	// What the prompt says now, so an unchanged text is not set again
	FText ShownPromptText;

	bool bCrosshairEnabled = true;
};
