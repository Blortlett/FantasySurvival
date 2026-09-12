// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "QuestTypes.h"

#include "QuestChapter.generated.h"

/**
 * One panel-full of goals, all live at once and in no particular order.
 *
 * A chapter is its own asset rather than an element of an array inside the quest
 * line, because a .uasset is a binary file that cannot be merged — one asset
 * holding every chapter means any two people touching any two chapters conflict.
 *
 * There are no prerequisite links between the goals in a chapter. Ordering is
 * enforced by the world: you cannot unlock the door without the key, and cannot
 * reach the lever without opening the door.
 */
UCLASS(BlueprintType)
class COOPSURVIVAL_API UQuestChapter : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Shown as the panel's heading while this chapter is current
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Quest")
	FText Title;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Quest")
	TArray<FQuestGoal> Goals;
};
