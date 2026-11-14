// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"

#include "MainMenuPlayerController.generated.h"

class UMainMenuWidget;

/**
 * The controller in L_MainMenu. It looks through the menu scene's camera and
 * puts the main menu up with the mouse free.
 *
 * The menu level only ever runs standalone on a player's machine, never on a
 * server, so nothing here replicates. The camera is found by tag once at
 * start rather than referenced, so the scene can be re-dressed without
 * touching this class.
 */
UCLASS()
class COOPSURVIVAL_API AMainMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AMainMenuPlayerController();

protected:
	virtual void BeginPlay() override;

	// Assign WBP_MainMenu
	UPROPERTY(EditDefaultsOnly, Category = "Main Menu")
	TSubclassOf<UMainMenuWidget> MainMenuWidgetClass;

	// Tag on the camera actor the menu is seen through. With none found, the
	// view stays wherever the controller spawned.
	UPROPERTY(EditDefaultsOnly, Category = "Main Menu")
	FName MenuCameraTag = TEXT("MenuCamera");

	UPROPERTY(Transient)
	TObjectPtr<UMainMenuWidget> MainMenuWidget;
};
