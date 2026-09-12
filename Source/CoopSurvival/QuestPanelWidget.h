// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "QuestPanelWidget.generated.h"

class UQuestChapter;
class UQuestComponent;
class UQuestGoalWidget;
class UTextBlock;
class UVerticalBox;

/**
 * The panel in the corner listing the current chapter's goals.
 *
 * Parent class for WBP_QuestPanel. One per local player, up for the whole
 * session like the hotbar.
 *
 * Rows are rebuilt on a chapter change and updated in place otherwise — a count
 * ticking up touches two text blocks and allocates nothing. Only a chapter swap
 * clears GoalBox and builds rows again, which is a handful of widgets a handful
 * of times per playthrough, so there is no pool here.
 */
UCLASS()
class COOPSURVIVAL_API UQuestPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Drives the panel from a chapter asset and a made-up progress array, with
	// no game state and no component behind it. What the layout gets fixed
	// against before any of the gameplay exists.
	UFUNCTION(BlueprintCallable, Category = "Quest|Debug")
	void DebugShowChapter(UQuestChapter* _Chapter, const TArray<int32>& _GoalProgress);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> QuestTitle;

	// The vertical box inside the panel's border. Rows are added here.
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> GoalBox;

	// Assign WBP_QuestGoal
	UPROPERTY(EditDefaultsOnly, Category = "Quest")
	TSubclassOf<UQuestGoalWidget> GoalWidgetClass;

	// How often to look for the game state again while it hasn't replicated yet
	UPROPERTY(EditDefaultsOnly, Category = "Quest", meta = (ClampMin = "0.05"))
	float BindRetryInterval = 0.25f;

	UFUNCTION(BlueprintImplementableEvent, Category = "Quest")
	void OnChapterChanged();

	UFUNCTION(BlueprintImplementableEvent, Category = "Quest")
	void OnQuestLineComplete();

private:
	// Bound to the quest component. Updates the rows in place, or rebuilds them
	// if the chapter changed.
	UFUNCTION()
	void HandleQuestStateChanged();

	// Finds the quest component and binds. Returns false if the game state
	// hasn't replicated yet.
	bool TryBind();

	// Throws away the current rows and builds one per goal in _Chapter. Also the
	// way the panel is emptied — a null chapter leaves no rows.
	void RebuildRows(UQuestChapter* _Chapter);

	// Fills the existing rows from _GoalProgress, which is indexed by goal and
	// may be shorter than the chapter if it hasn't finished replicating
	void UpdateRows(UQuestChapter* _Chapter, const TArray<int32>& _GoalProgress);

	TWeakObjectPtr<UQuestComponent> QuestComponent;

	UPROPERTY()
	TArray<TObjectPtr<UQuestGoalWidget>> Rows;

	// The chapter the current rows were built for
	UPROPERTY()
	TObjectPtr<UQuestChapter> DisplayedChapter;

	// So the win event fires once rather than on every refresh after it
	bool bReportedLineComplete = false;

	FTimerHandle BindRetryTimer;
};
