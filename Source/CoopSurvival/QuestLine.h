// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "QuestLine.generated.h"

class UQuestChapter;

/**
 * The whole game's worth of chapters, in order.
 *
 * Set on BP_CoopGameState's quest component. A class default, so it is identical
 * on every machine and never has to replicate — only the index into it does.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UQuestLine : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// In order. Running off the end of this retires the quest panel; the game
	// itself carries on with no win state.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Quest")
	TArray<TObjectPtr<UQuestChapter>> Chapters;
};
