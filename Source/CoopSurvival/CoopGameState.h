// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"

#include "CoopGameState.generated.h"

class UQuestComponent;

/**
 *
 */
UCLASS()
class COOPSURVIVAL_API ACoopGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ACoopGameState();

protected:
	// The party's shared quest progress. Here rather than on the character
	// because it has to survive a death and respawn, and because one player
	// flicking the lever finishes the game for everyone.
	//
	// Set its QuestLine on BP_CoopGameState.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Quest")
	TObjectPtr<UQuestComponent> QuestComponent;

public:
	UFUNCTION(BlueprintPure, Category = "Quest")
	UQuestComponent* GetQuestComponent() const { return QuestComponent; }
};
