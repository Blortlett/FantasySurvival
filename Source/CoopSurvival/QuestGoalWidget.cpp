// Fill out your copyright notice in the Description page of Project Settings.


#include "QuestGoalWidget.h"

#include "Components/TextBlock.h"

void UQuestGoalWidget::SetGoal(const FText& _Description, int32 _Current, int32 _Required)
{
	const int32 Current = FMath::Max(0, _Current);
	const bool bHasCount = _Required > 0;
	const bool bComplete = bHasCount ? Current >= _Required : Current > 0;

	if (IsValid(ObjectiveText))
	{
		ObjectiveText->SetText(_Description);
	}

	if (IsValid(RemainingText))
	{
		// Formatted here rather than by each row's Blueprint so every line on
		// the panel reads the same
		RemainingText->SetText(bHasCount
			? FText::Format(NSLOCTEXT("Quest", "GoalRemaining", "{0} / {1}"),
				FText::AsNumber(FMath::Min(Current, _Required)), FText::AsNumber(_Required))
			: FText::GetEmpty());
	}

	// The rows are refreshed on every count that ticks anywhere in the chapter,
	// so the event is gated on the flip rather than on being told
	if (bComplete != bWasComplete || !bStateEverSet)
	{
		bWasComplete = bComplete;
		bStateEverSet = true;
		OnGoalStateChanged(bComplete);
	}
}
