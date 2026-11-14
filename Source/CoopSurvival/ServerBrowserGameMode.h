// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "ServerBrowserGameMode.generated.h"

/**
 * The game mode of L_MainMenu. No pawn is spawned: the player looks through
 * the menu scene's camera via AMainMenuPlayerController.
 */
UCLASS()
class COOPSURVIVAL_API AServerBrowserGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AServerBrowserGameMode();

	UFUNCTION(BlueprintImplementableEvent)
	void UpdateServerBrowser(const TArray<FString>& _SearchResult);
};
