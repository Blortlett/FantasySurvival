// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "QuestGoalWidget.generated.h"

class UTextBlock;
class UImage;

/**
 * One row of the quest panel — "Chop 10 wood    7 / 10" with a tick or a cross
 * beside it.
 *
 * Parent class for WBP_QuestGoal. The row owns no state beyond whether it was
 * complete last time it was told anything, which exists only to decide whether
 * to fire OnGoalStateChanged. It is told what to say and says it.
 *
 * The tick and the cross are set in UMG, not here. Status is bound Optional and
 * this class never touches its brush — the event fires and the Blueprint decides
 * what the row looks like.
 */
UCLASS()
class COOPSURVIVAL_API UQuestGoalWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Fills the row. Called every time the panel refreshes, so it overwrites
	// everything it sets. A Required of 0 means a goal with no count — the
	// remaining text is cleared rather than showing "1 / 1".
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void SetGoal(const FText& _Description, int32 _Current, int32 _Required);

protected:
	// The names match the widget variables already in the asset
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ObjectiveText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> RemainingText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Status;

	// Fired by SetGoal only when the row's completion actually flips, so a UMG
	// flourish plays once on the swing that finished the goal rather than on
	// every refresh after it.
	UFUNCTION(BlueprintImplementableEvent, Category = "Quest")
	void OnGoalStateChanged(bool _bComplete);

private:
	bool bWasComplete = false;

	// The first SetGoal always fires the event, so a row comes up showing its
	// real state rather than whatever the WBP was laid out with
	bool bStateEverSet = false;
};
