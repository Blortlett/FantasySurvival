// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "ServerBrowserGameMode.generated.h"

/**
 * 
 */
UCLASS()
class COOPSURVIVAL_API AServerBrowserGameMode : public AGameMode
{
	GENERATED_BODY()
	
public:
	UFUNCTION(BlueprintImplementableEvent)
	void UpdateServerBrowser(const TArray<FString>& _SearchResult);
};
