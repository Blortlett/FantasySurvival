// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CrosshairWidget.generated.h"

class UWidget;

/**
 * The middle of the screen: a crosshair, and the "'E' To Interact" prompt
 * under it.
 *
 * The crosshair is up while the player holds a wand, so there is something to
 * aim a cast with, and while they look at anything they can interact with. The
 * prompt is up only for the latter. With neither, the whole widget collapses.
 *
 * Client side, one per local player. Fed by APlayerCharacterController from
 * Tick — this widget decides nothing itself.
 */
UCLASS()
class COOPSURVIVAL_API UCrosshairWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Shows the crosshair and the prompt independently. Only touches the
	// children whose state actually changed, since setting a visibility that
	// hasn't changed still invalidates the layout.
	void SetState(bool _ShowCrosshair, bool _ShowPrompt);

	// From the options menu. Hiding the crosshair leaves the prompt alone.
	void ApplyOptions(bool _bCrosshairEnabled, const FLinearColor& _Color, float _Scale);

protected:
	virtual void NativeConstruct() override;

	// The reticle image, centred on the screen
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> Crosshair;

	// The "'E' To Interact" text
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> InteractPrompt;

private:
	bool IsCrosshairShown = false;
	bool IsPromptShown = false;

	bool bCrosshairEnabled = true;
};
