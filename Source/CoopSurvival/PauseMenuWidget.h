// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "PauseMenuWidget.generated.h"

class UButton;
class UConfirmDialogWidget;
class UOptionsMenuWidget;
class UTextBlock;

/**
 * Escape's menu in game: Resume, Options, Exit to Menu and Exit Game.
 *
 * The game keeps running behind it. The server does not pause for one player,
 * so the menu is an overlay and the character stays in the world.
 *
 * The options menu is a child of this widget rather than a panel of its own,
 * so APlayerCharacterController keeps a single EUIPanel::PauseMenu state and
 * asks HandleBack what Escape should do. Both exits ask first, and the host of
 * a listen server is told that leaving ends the game for everyone.
 */
UCLASS()
class COOPSURVIVAL_API UPauseMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Back to the four buttons, with focus, each time the menu goes up
	void Open();

	// One step back inside the menu. False when there was nothing to back out
	// of, and the menu itself should close.
	bool HandleBack();

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent) override;

	// The column of four buttons, hidden while options are up
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> MainPanel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ResumeButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> OptionsButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ExitToMenuButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ExitGameButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UOptionsMenuWidget> OptionsMenu;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UConfirmDialogWidget> ConfirmDialog;

	UFUNCTION()
	void HandleResumeClicked();

	UFUNCTION()
	void HandleOptionsClicked();

	UFUNCTION()
	void HandleExitToMenuClicked();

	UFUNCTION()
	void HandleExitGameClicked();

	UFUNCTION()
	void HandleOptionsClosed();

private:
	void ClosePauseMenu();

	// Whether this machine is the listen server host, whose leaving ends the
	// session for every client
	bool IsHosting() const;
};
