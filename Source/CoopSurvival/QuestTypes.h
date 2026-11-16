// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

#include "QuestTypes.generated.h"

class UItemDefinition;

UENUM(BlueprintType)
enum class EQuestGoalType : uint8
{
	// Satisfied by the party holding enough of an item, counted across every
	// connected player's backpack and hotbar
	ItemCount   UMETA(DisplayName = "Item Count"),

	// Satisfied by something in the world reporting a tag — a door opening, a
	// lever thrown, a place reached
	WorldEvent  UMETA(DisplayName = "World Event"),
};

/**
 * One line on the quest panel.
 *
 * Which fields matter depends on Type, and the ones that don't are hidden in the
 * details panel rather than left sitting there to be filled in wrongly.
 */
USTRUCT(BlueprintType)
struct FQuestGoal
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	EQuestGoalType Type = EQuestGoalType::ItemCount;

	// What the row says. Authored rather than built from the item and the
	// count — "Chop 10 wood" reads better than "Wood: 10", and a phrase that
	// varies with the fiction is worth having.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest",
		meta = (EditCondition = "Type == EQuestGoalType::ItemCount", EditConditionHides))
	TObjectPtr<UItemDefinition> Item = nullptr;

	// Further items that count towards the goal alongside Item, summed with it.
	// "Find a wand or staff" is Item = wand, AlternateItems = { staff }.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest",
		meta = (EditCondition = "Type == EQuestGoalType::ItemCount", EditConditionHides))
	TArray<TObjectPtr<UItemDefinition>> AlternateItems;

	// For an item goal, how many to hold. For a world event goal, how many
	// reports it takes — "Place 4 walls" is four reports of the wall tag.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest", meta = (ClampMin = "1"))
	int32 RequiredCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest",
		meta = (EditCondition = "Type == EQuestGoalType::WorldEvent", EditConditionHides))
	FGameplayTag EventTag;

	// Further tags that count towards the goal alongside EventTag. "Place a
	// floor or roof" is EventTag = Build.Category.Floor,
	// AlternateEventTags = { Build.Category.Roof }.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quest",
		meta = (EditCondition = "Type == EQuestGoalType::WorldEvent", EditConditionHides))
	TArray<FGameplayTag> AlternateEventTags;

	int32 GetRequired() const
	{
		return FMath::Max(1, RequiredCount);
	}

	// Whether a reported tag counts towards this goal. Exact matches only, so a
	// parent tag in the chapter never swallows every child reported under it.
	bool MatchesEvent(const FGameplayTag& _EventTag) const
	{
		return Type == EQuestGoalType::WorldEvent
			&& (EventTag == _EventTag || AlternateEventTags.Contains(_EventTag));
	}
};

/**
 * Where the party has got to. The one replicated thing in the whole system.
 *
 * The chapter index and the progress array have to arrive together. As two
 * separate replicated properties their OnReps fire independently, and there is a
 * frame where the client holds the new chapter's index alongside the old
 * chapter's progress array — an array of the wrong length being indexed by goal,
 * so a crash rather than a flicker. One struct with one OnRep makes that
 * impossible.
 */
USTRUCT()
struct FQuestProgress
{
	GENERATED_BODY()

	UPROPERTY()
	int32 ChapterIndex = 0;

	// One entry per goal in the current chapter
	UPROPERTY()
	TArray<int32> GoalProgress;
};
