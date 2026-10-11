// Fill out your copyright notice in the Description page of Project Settings.


#include "QuestPanelWidget.h"

#include "CoopGameState.h"
#include "QuestChapter.h"
#include "QuestComponent.h"
#include "QuestGoalWidget.h"

#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UQuestPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (TryBind()) { return; }

	// On a client the GameState actor may not have replicated down yet, so
	// GetGameState() legitimately returns null here. This is a poll, and it is
	// worth being honest that it is one — it stops after the first frame or two
	// of the session, and the alternatives all need something else to know about
	// widgets.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			BindRetryTimer,
			FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (TryBind())
				{
					if (UWorld* TimerWorld = GetWorld())
					{
						TimerWorld->GetTimerManager().ClearTimer(BindRetryTimer);
					}
				}
			}),
			BindRetryInterval,
			/*bLoop=*/ true);
	}
}

void UQuestPanelWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BindRetryTimer);
	}

	if (UQuestComponent* Quests = QuestComponent.Get())
	{
		Quests->OnQuestStateChanged.RemoveDynamic(this, &UQuestPanelWidget::HandleQuestStateChanged);
	}

	QuestComponent = nullptr;

	Super::NativeDestruct();
}

bool UQuestPanelWidget::TryBind()
{
	if (QuestComponent.IsValid()) { return true; }

	UWorld* World = GetWorld();
	if (!World) { return false; }

	ACoopGameState* GameState = World->GetGameState<ACoopGameState>();
	if (!IsValid(GameState)) { return false; }

	UQuestComponent* Quests = GameState->GetQuestComponent();
	if (!IsValid(Quests)) { return false; }

	QuestComponent = Quests;
	Quests->OnQuestStateChanged.AddUniqueDynamic(this, &UQuestPanelWidget::HandleQuestStateChanged);

	// The chapter is usually already underway by the time this binds, so the
	// panel is filled in once here rather than waiting for the next change
	HandleQuestStateChanged();

	return true;
}

void UQuestPanelWidget::HandleQuestStateChanged()
{
	UQuestComponent* Quests = QuestComponent.Get();
	if (!IsValid(Quests)) { return; }

	// The line running out is not the end of the game, only the end of the
	// guidance, so the panel takes itself off screen and play carries on
	if (Quests->IsQuestLineComplete())
	{
		SetVisibility(ESlateVisibility::Collapsed);
		RebuildRows(nullptr);

		if (IsValid(QuestTitle))
		{
			QuestTitle->SetText(FText::GetEmpty());
		}

		if (!bReportedLineComplete)
		{
			bReportedLineComplete = true;
			OnQuestLineComplete();
		}

		return;
	}

	UQuestChapter* Chapter = Quests->GetCurrentChapter();

	if (Chapter != DisplayedChapter)
	{
		RebuildRows(Chapter);

		if (IsValid(QuestTitle))
		{
			QuestTitle->SetText(IsValid(Chapter) ? Chapter->Title : FText::GetEmpty());
		}

		OnChapterChanged();
	}

	UpdateRows(Chapter, Quests->GetAllGoalProgress());
}

void UQuestPanelWidget::DebugShowChapter(UQuestChapter* _Chapter, const TArray<int32>& _GoalProgress)
{
	RebuildRows(_Chapter);

	if (IsValid(QuestTitle))
	{
		QuestTitle->SetText(IsValid(_Chapter) ? _Chapter->Title : FText::GetEmpty());
	}

	OnChapterChanged();

	UpdateRows(_Chapter, _GoalProgress);
}

void UQuestPanelWidget::RebuildRows(UQuestChapter* _Chapter)
{
	DisplayedChapter = _Chapter;
	Rows.Reset();

	if (!IsValid(GoalBox))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UQuestPanelWidget: no GoalBox. The WBP needs its VerticalBox named 'GoalBox' ")
			TEXT("with Is Variable ticked for the goal rows to have anywhere to go."));
		return;
	}

	GoalBox->ClearChildren();

	if (!IsValid(_Chapter)) { return; }

	if (!IsValid(GoalWidgetClass))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UQuestPanelWidget: GoalWidgetClass is unset. Set it to WBP_QuestGoal in the ")
			TEXT("panel's Class Defaults."));
		return;
	}

	APlayerController* OwningPlayer = GetOwningPlayer();
	if (!IsValid(OwningPlayer)) { return; }

	for (int32 GoalIndex = 0; GoalIndex < _Chapter->Goals.Num(); ++GoalIndex)
	{
		UQuestGoalWidget* Row = CreateWidget<UQuestGoalWidget>(OwningPlayer, GoalWidgetClass);
		if (!IsValid(Row)) { continue; }

		GoalBox->AddChildToVerticalBox(Row);
		Rows.Add(Row);
	}
}

void UQuestPanelWidget::UpdateRows(UQuestChapter* _Chapter, const TArray<int32>& _GoalProgress)
{
	if (!IsValid(_Chapter)) { return; }

	for (int32 GoalIndex = 0; GoalIndex < Rows.Num(); ++GoalIndex)
	{
		UQuestGoalWidget* Row = Rows[GoalIndex];
		if (!IsValid(Row) || !_Chapter->Goals.IsValidIndex(GoalIndex)) { continue; }

		const FQuestGoal& Goal = _Chapter->Goals[GoalIndex];

		// The progress array can be a chapter behind for a frame on a client
		// that has just been handed a new chapter, so a missing entry reads as
		// nothing done rather than as an index off the end
		const int32 Current = _GoalProgress.IsValidIndex(GoalIndex) ? _GoalProgress[GoalIndex] : 0;

		Row->SetGoal(Goal.Description, Current, Goal.GetRequired());
	}
}
