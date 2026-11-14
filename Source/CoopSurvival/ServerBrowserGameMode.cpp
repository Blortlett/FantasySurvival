// Fill out your copyright notice in the Description page of Project Settings.


#include "ServerBrowserGameMode.h"

#include "MainMenuPlayerController.h"

AServerBrowserGameMode::AServerBrowserGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = AMainMenuPlayerController::StaticClass();
}
