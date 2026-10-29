// Fill out your copyright notice in the Description page of Project Settings.


#include "PauseMenuWidget.h"

#include "ConfirmDialogWidget.h"
#include "NetworkedGameInstance.h"
#include "OptionsMenuWidget.h"
#include "PlayerCharacterController.h"

#include "Components/Button.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "PauseMenu"

void UPauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	SetIsFocusable(true);

	ResumeButton->OnClicked.AddUniqueDynamic(this, &UPauseMenuWidget::HandleResumeClicked);
	OptionsButton->OnClicked.AddUniqueDynamic(this, &UPauseMenuWidget::HandleOptionsClicked);
	ExitToMenuButton->OnClicked.AddUniqueDynamic(this, &UPauseMenuWidget::HandleExitToMenuClicked);
	ExitGameButton->OnClicked.AddUniqueDynamic(this, &UPauseMenuWidget::HandleExitGameClicked);
	OptionsMenu->OnClosed.AddUniqueDynamic(this, &UPauseMenuWidget::HandleOptionsClosed);

	OptionsMenu->SetVisibility(ESlateVisibility::Collapsed);
}

void UPauseMenuWidget::Open()
{
	if (ConfirmDialog->IsOpen())
	{
		ConfirmDialog->Answer(EConfirmDialogResult::Cancel);
	}

	OptionsMenu->SetVisibility(ESlateVisibility::Collapsed);
	MainPanel->SetVisibility(ESlateVisibility::Visible);

	SetKeyboardFocus();
}

bool UPauseMenuWidget::HandleBack()
{
	if (OptionsMenu->IsVisible())
	{
		OptionsMenu->HandleBack();
		return true;
	}

	if (ConfirmDialog->IsOpen())
	{
		ConfirmDialog->Answer(EConfirmDialogResult::Cancel);
		return true;
	}

	return false;
}

FReply UPauseMenuWidget::NativeOnKeyDown(const FGeometry& _InGeometry, const FKeyEvent& _InKeyEvent)
{
	// Only reaches here when the options menu did not take it, so options
	// being up is not a case
	if (_InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (!HandleBack())
		{
			ClosePauseMenu();
		}

		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(_InGeometry, _InKeyEvent);
}

void UPauseMenuWidget::HandleResumeClicked()
{
	ClosePauseMenu();
}

void UPauseMenuWidget::HandleOptionsClicked()
{
	MainPanel->SetVisibility(ESlateVisibility::Collapsed);
	OptionsMenu->SetVisibility(ESlateVisibility::Visible);
	OptionsMenu->Open();
}

void UPauseMenuWidget::HandleOptionsClosed()
{
	OptionsMenu->SetVisibility(ESlateVisibility::Collapsed);
	MainPanel->SetVisibility(ESlateVisibility::Visible);

	SetKeyboardFocus();
}

void UPauseMenuWidget::HandleExitToMenuClicked()
{
	const FText Body = IsHosting()
		? LOCTEXT("ExitToMenuHostBody", "You are hosting. Leaving will disconnect every player on this server.")
		: LOCTEXT("ExitToMenuBody", "Leave this server and return to the main menu?");

	ConfirmDialog->Show(
		LOCTEXT("ExitToMenuTitle", "Exit to menu"),
		Body,
		LOCTEXT("Leave", "Leave"),
		FText::GetEmpty(),
		LOCTEXT("Cancel", "Cancel"),
		[this](EConfirmDialogResult _Result)
		{
			if (_Result != EConfirmDialogResult::Confirm) { return; }

			if (APlayerCharacterController* Controller = GetOwningPlayer<APlayerCharacterController>())
			{
				Controller->ReturnToMainMenu();
			}
		});
}

void UPauseMenuWidget::HandleExitGameClicked()
{
	const FText Body = IsHosting()
		? LOCTEXT("ExitGameHostBody", "You are hosting. Quitting will disconnect every player on this server.")
		: LOCTEXT("ExitGameBody", "Quit to the desktop?");

	ConfirmDialog->Show(
		LOCTEXT("ExitGameTitle", "Exit game"),
		Body,
		LOCTEXT("Quit", "Quit"),
		FText::GetEmpty(),
		LOCTEXT("Cancel", "Cancel"),
		[this](EConfirmDialogResult _Result)
		{
			if (_Result != EConfirmDialogResult::Confirm) { return; }

			if (UNetworkedGameInstance* GameInstance = GetGameInstance<UNetworkedGameInstance>())
			{
				GameInstance->QuitGame();
			}
		});
}

void UPauseMenuWidget::ClosePauseMenu()
{
	if (APlayerCharacterController* Controller = GetOwningPlayer<APlayerCharacterController>())
	{
		Controller->ClosePauseMenu();
	}
}

bool UPauseMenuWidget::IsHosting() const
{
	const UWorld* World = GetWorld();
	return World != nullptr && World->GetNetMode() == NM_ListenServer;
}

#undef LOCTEXT_NAMESPACE
