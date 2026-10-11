// Fill out your copyright notice in the Description page of Project Settings.


#include "QuestComponent.h"

#include "CoopGameState.h"
#include "HotbarComponent.h"
#include "InventoryComponent.h"
#include "ItemDefinition.h"
#include "PlayerCharacter.h"
#include "QuestChapter.h"
#include "QuestLine.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

UQuestComponent::UQuestComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	SetIsReplicatedByDefault(true);
}

void UQuestComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UQuestComponent, Progress);
}

void UQuestComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetOwner() || !GetOwner()->HasAuthority()) { return; }

	// The first chapter may already be satisfied by whatever the debug loadout
	// handed out, so this is an evaluation and not just a sizing
	ResetProgressForCurrentChapter();
	EvaluateChapter();
}

void UQuestComponent::WatchPlayer(APlayerCharacter* _Player)
{
	if (!IsValid(_Player)) { return; }
	if (!GetOwner() || !GetOwner()->HasAuthority()) { return; }

	WatchedPlayers.AddUnique(_Player);

	if (UInventoryComponent* Inventory = _Player->GetInventoryComponent())
	{
		Inventory->OnSlotChanged.AddUniqueDynamic(this, &UQuestComponent::HandleSlotChanged);
	}

	if (UHotbarComponent* Hotbar = _Player->GetHotbarComponent())
	{
		Hotbar->OnSlotChanged.AddUniqueDynamic(this, &UQuestComponent::HandleSlotChanged);
	}

	// A player arriving changes the party total, so the counts move even though
	// no slot did
	EvaluateChapter();
}

void UQuestComponent::ReportEvent(FGameplayTag _EventTag)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) { return; }
	if (!_EventTag.IsValid()) { return; }

	UQuestChapter* Chapter = GetCurrentChapter();
	if (!IsValid(Chapter)) { return; }

	bool bTicked = false;

	for (int32 GoalIndex = 0; GoalIndex < Chapter->Goals.Num(); ++GoalIndex)
	{
		const FQuestGoal& Goal = Chapter->Goals[GoalIndex];

		if (Goal.Type != EQuestGoalType::WorldEvent) { continue; }
		if (Goal.EventTag != _EventTag) { continue; }
		if (!Progress.GoalProgress.IsValidIndex(GoalIndex)) { continue; }
		if (Progress.GoalProgress[GoalIndex] >= Goal.GetRequired()) { continue; }

		Progress.GoalProgress[GoalIndex] = Goal.GetRequired();
		bTicked = true;
	}

	// An event nothing is waiting on is not an error — the door reports itself
	// opening whether or not a quest is listening
	if (!bTicked) { return; }

	// EvaluateChapter leaves event goals alone, so what was just written here
	// survives it and only the item counts are recomputed
	EvaluateChapter();
}

void UQuestComponent::ReportQuestEvent(const UObject* _WorldContextObject, FGameplayTag _EventTag)
{
	if (UQuestComponent* Quests = FindQuestComponent(_WorldContextObject))
	{
		Quests->ReportEvent(_EventTag);
	}
}

void UQuestComponent::CompleteQuestLine(const UObject* _WorldContextObject)
{
	if (UQuestComponent* Quests = FindQuestComponent(_WorldContextObject))
	{
		Quests->CompleteLine();
	}
}

UQuestComponent* UQuestComponent::FindQuestComponent(const UObject* _WorldContextObject)
{
	if (!IsValid(_WorldContextObject)) { return nullptr; }

	UWorld* World = GEngine->GetWorldFromContextObject(_WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
	if (!World) { return nullptr; }

	ACoopGameState* GameState = World->GetGameState<ACoopGameState>();
	if (!IsValid(GameState)) { return nullptr; }

	return GameState->GetQuestComponent();
}

void UQuestComponent::CompleteLine()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) { return; }

	// Already finished, and finishing it twice would raise the win screen a
	// second time on everyone who is looking at it
	if (IsQuestLineComplete()) { return; }

	if (!IsValid(QuestLine) || QuestLine->Chapters.Num() == 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UQuestComponent: CompleteLine with no quest line, so there is no completed ")
			TEXT("state to move to and no win screen. Set QuestLine on BP_CoopGameState."));
		return;
	}

	// Set on the same handle a chapter advance uses, so an advance already
	// waiting out its delay is replaced rather than left to fire afterwards and
	// walk the index on past the end a second time. bAdvancePending holds
	// EvaluateChapter off in the meantime, exactly as it does for an advance.
	bAdvancePending = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			AdvanceTimer,
			FTimerDelegate::CreateUObject(this, &UQuestComponent::FinishQuestLine),
			FMath::Max(KINDA_SMALL_NUMBER, ChapterAdvanceDelay),
			/*bLoop=*/ false);
	}
	else
	{
		FinishQuestLine();
	}
}

void UQuestComponent::FinishQuestLine()
{
	bAdvancePending = false;

	if (!IsValid(QuestLine)) { return; }

	// Past the last chapter is what IsQuestLineComplete reads, and Progress
	// replicates off the game state — so every machine reaches the same reading
	// and each panel raises its own win screen, chapters skipped or not
	Progress.ChapterIndex = QuestLine->Chapters.Num();
	Progress.GoalProgress.Reset();

	// OnRep doesn't run on the machine that wrote the value
	OnQuestStateChanged.Broadcast();
	OnQuestLineCompleted.Broadcast();
}

UQuestChapter* UQuestComponent::GetCurrentChapter() const
{
	if (!IsValid(QuestLine)) { return nullptr; }
	if (!QuestLine->Chapters.IsValidIndex(Progress.ChapterIndex)) { return nullptr; }

	return QuestLine->Chapters[Progress.ChapterIndex];
}

int32 UQuestComponent::GetGoalProgress(int32 _GoalIndex) const
{
	return Progress.GoalProgress.IsValidIndex(_GoalIndex) ? Progress.GoalProgress[_GoalIndex] : 0;
}

bool UQuestComponent::IsQuestLineComplete() const
{
	return IsValid(QuestLine)
		&& QuestLine->Chapters.Num() > 0
		&& Progress.ChapterIndex >= QuestLine->Chapters.Num();
}

void UQuestComponent::OnRep_Progress()
{
	OnQuestStateChanged.Broadcast();
}

void UQuestComponent::HandleSlotChanged(int32 _SlotIndex)
{
	EvaluateChapter();
}

void UQuestComponent::EvaluateChapter()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) { return; }

	// Nothing to evaluate once the line is finished, and nothing to evaluate
	// while the finished chapter is still on screen
	if (bAdvancePending) { return; }

	UQuestChapter* Chapter = GetCurrentChapter();
	if (!IsValid(Chapter)) { return; }

	// A chapter with nothing in it would complete on the spot and walk the rest
	// of the line with it. Held here instead, and reported once by
	// ResetProgressForCurrentChapter rather than on every slot that moves.
	if (Chapter->Goals.Num() == 0) { return; }

	// A chapter edited while the session is running, or a progress array that
	// never got sized, would otherwise be indexed off the end
	if (Progress.GoalProgress.Num() != Chapter->Goals.Num())
	{
		Progress.GoalProgress.SetNumZeroed(Chapter->Goals.Num());
	}

	bool bChanged = false;
	bool bChapterComplete = true;

	for (int32 GoalIndex = 0; GoalIndex < Chapter->Goals.Num(); ++GoalIndex)
	{
		const FQuestGoal& Goal = Chapter->Goals[GoalIndex];
		const int32 Required = Goal.GetRequired();
		const int32 Old = Progress.GoalProgress[GoalIndex];

		// Only item goals are recomputed. An event goal's count is written by
		// ReportEvent and there is nothing to read it back off.
		int32 Counted = 0;

		if (Goal.Type == EQuestGoalType::ItemCount)
		{
			Counted = CountPartyItems(Goal.Item);

			for (const UItemDefinition* Alternate : Goal.AlternateItems)
			{
				Counted += CountPartyItems(Alternate);
			}
		}

		// The high-water mark, and the single most important line in the system.
		// An item count is not monotonic — the party holds 10 wood, the goal
		// ticks, someone builds a wall and now the party holds 2. Without the
		// max the goal un-ticks and a chapter like "gather 10 wood, then build a
		// shelter" is impossible to finish, because the second goal consumes the
		// first. Clamped as well as maxed so the panel never reads "20 / 10".
		const int32 New = FMath::Max(Old, FMath::Min(Counted, Required));

		if (New != Old)
		{
			Progress.GoalProgress[GoalIndex] = New;
			bChanged = true;
		}

		bChapterComplete &= New >= Required;
	}

	if (bChanged)
	{
		// OnRep doesn't run on the machine that wrote the value
		OnQuestStateChanged.Broadcast();
	}

	if (!bChapterComplete) { return; }

	OnChapterCompleted.Broadcast(Chapter);

	bAdvancePending = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			AdvanceTimer,
			FTimerDelegate::CreateUObject(this, &UQuestComponent::AdvanceChapter),
			FMath::Max(KINDA_SMALL_NUMBER, ChapterAdvanceDelay),
			/*bLoop=*/ false);
	}
	else
	{
		AdvanceChapter();
	}
}

void UQuestComponent::AdvanceChapter()
{
	bAdvancePending = false;

	Progress.ChapterIndex++;
	ResetProgressForCurrentChapter();

	OnQuestStateChanged.Broadcast();

	if (IsQuestLineComplete())
	{
		OnQuestLineCompleted.Broadcast();
		return;
	}

	// The new chapter may already be met — the party can be carrying 20 wood
	// when "gather 10 wood" opens. This terminates because each advance moves
	// the index forward and the index only ever goes up.
	EvaluateChapter();
}

void UQuestComponent::ResetProgressForCurrentChapter()
{
	Progress.GoalProgress.Reset();
	Progress.GoalProgress.SetNumZeroed(GetCurrentGoalCount());

	const UQuestChapter* Chapter = GetCurrentChapter();

	if (IsValid(Chapter) && Chapter->Goals.Num() == 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("UQuestComponent: chapter '%s' has no goals, so the quest line stops here. ")
			TEXT("Give it at least one goal."),
			*Chapter->GetName());
	}
}

int32 UQuestComponent::GetCurrentGoalCount() const
{
	const UQuestChapter* Chapter = GetCurrentChapter();
	return IsValid(Chapter) ? Chapter->Goals.Num() : 0;
}

int32 UQuestComponent::CountPartyItems(const UItemDefinition* _ItemDef) const
{
	if (!IsValid(_ItemDef)) { return 0; }

	int32 Total = 0;

	// Reverse so a pawn that has gone away can be dropped without disturbing the
	// indices still to be visited
	for (int32 Index = WatchedPlayers.Num() - 1; Index >= 0; --Index)
	{
		APlayerCharacter* Player = WatchedPlayers[Index].Get();

		if (!IsValid(Player))
		{
			WatchedPlayers.RemoveAt(Index);
			continue;
		}

		if (const UInventoryComponent* Inventory = Player->GetInventoryComponent())
		{
			Total += Inventory->GetItemCount(_ItemDef);
		}

		if (const UHotbarComponent* Hotbar = Player->GetHotbarComponent())
		{
			Total += Hotbar->GetItemCount(_ItemDef);
		}
	}

	return Total;
}
