// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"

#include "Net/VoiceConfig.h"
#include "CoopVOIPTalker.h"
#include "PlayerCharacter.h"

#include "CoopPlayerState.generated.h"

/**
 * 
 */
UCLASS()
class COOPSURVIVAL_API ACoopPlayerState : public APlayerState
{
	GENERATED_BODY()
	
public:
	ACoopPlayerState();

	virtual void BeginPlay() override;

protected:
	// For proximity voice chat
	UPROPERTY(VisibleAnywhere, Category = "Voice")
	TObjectPtr<UCoopVOIPTalker> VOIPTalkerComponent;

	bool bRegistered = false;
public:
	TObjectPtr<UCoopVOIPTalker> GetVOIPTalker();

	void SetupVoiceComponent(APlayerCharacter* _Character);
};
