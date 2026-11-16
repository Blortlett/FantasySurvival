// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "RadialMenuTypes.h"
#include "RadialMenuWidget.h"

#include "RadialMenuComponent.generated.h"

class APlayerController;

/**
 * Drives a URadialMenuWidget from a held key.
 *
 * Lives on the player controller. Press opens the ring, mouse movement pushes
 * the pointer around it, and a left click while the key is still held commits
 * whatever the pointer is over. Releasing the key without clicking is a cancel:
 * the ring goes down and nothing is chosen.
 *
 * The mouse is never shown and the input mode is never swapped. The menu reads
 * the look axis instead, which is why ConsumeLookInput has to be called from
 * the controller's look handler: while the ring is up, that movement steers the
 * pointer and the camera stays put.
 *
 * The component has no idea what it is listing. Hand OpenMenu the options and
 * bind OnOptionChosen for the answer.
 */
UCLASS(ClassGroup = (UI), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API URadialMenuComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URadialMenuComponent();

	virtual void EndPlay(const EEndPlayReason::Type _Reason) override;

	// Raises the ring. Refused, and the menu left down, when there is nothing
	// to list — a menu with no options can only ever be cancelled.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	bool OpenMenu(const TArray<FRadialMenuOption>& _Options);

	// Takes the ring down, choosing the option under the pointer first if asked
	// to. Committing with the pointer in the dead zone chooses nothing.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	void CloseMenu(bool _bCommitSelection);

	// The confirm click. With a selectable option under the pointer it is
	// chosen and the ring goes down; in the dead zone or over a greyed option
	// the ring stays up so the player can move on and click again. True when
	// something was chosen.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	bool ConfirmSelection();

	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	bool IsOpen() const { return bIsOpen; }

	// Steers the pointer with a look delta and reports having taken it. Call it
	// first thing in the controller's look handler and return on true, or the
	// camera will swing about while the player is picking.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	bool ConsumeLookInput(const FVector2D& _LookDelta);

	// Places the pointer from a thumbstick, which reads as a position rather
	// than a movement. A centred stick leaves the pointer in the dead zone, so
	// letting go of both chooses nothing.
	UFUNCTION(BlueprintCallable, Category = "Radial Menu")
	bool ConsumeAnalogInput(const FVector2D& _Axes);

	// The widget, once one has been built. Null before the first open.
	UFUNCTION(BlueprintPure, Category = "Radial Menu")
	URadialMenuWidget* GetMenuWidget() const { return MenuWidget; }

	// Forwarded from the widget, so nothing outside has to wait for the widget
	// to exist before binding
	UPROPERTY(BlueprintAssignable, Category = "Radial Menu")
	FOnRadialOptionChosen OnOptionChosen;

protected:
	// Assign the WBP built on URadialMenuWidget
	UPROPERTY(EditDefaultsOnly, Category = "Radial Menu")
	TSubclassOf<URadialMenuWidget> MenuWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "Radial Menu")
	int32 WidgetZOrder = 10;

	// Pixels of pointer travel per unit of look input. The look axis is already
	// a distance in pixels, so one is one-to-one with the desktop mouse.
	UPROPERTY(EditDefaultsOnly, Category = "Radial Menu", meta = (ClampMin = "0.01"))
	float PointerSensitivity = 1.75f;

	// Screen Y grows downwards while a look axis usually grows upwards, so the
	// two disagree and one of them has to be flipped. True suits this project,
	// whose look Y is positive when the mouse moves forward — see
	// APlayerCharacterController::Look. Untick it for a mapping context that
	// negates the mouse Y on its way in.
	UPROPERTY(EditDefaultsOnly, Category = "Radial Menu")
	bool bInvertPointerY = true;

	// Built on the first open and kept for the rest of the session — the ring
	// goes up and down often enough that rebuilding it each time is waste
	UPROPERTY()
	TObjectPtr<URadialMenuWidget> MenuWidget;

	bool bIsOpen = false;

	// Builds the widget and puts it in the viewport hidden, or hands back the
	// one already built. Null when there is no class set, or the owner is not a
	// local controller with a viewport to draw into.
	URadialMenuWidget* GetOrCreateMenuWidget();

	// The owning controller, or null if this component has been put somewhere
	// that is not one
	APlayerController* GetOwningController() const;

	UFUNCTION()
	void HandleOptionChosen(int32 _OptionIndex, const FRadialMenuOption& _Option);
};
