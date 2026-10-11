// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "QuestTypes.h"

#include "QuestComponent.generated.h"

class APlayerCharacter;
class UItemDefinition;
class UQuestChapter;
class UQuestLine;

// Fires on the server and on every client, for any change at all — a count
// ticking up, or the chapter swapping. The panel rebuilds from this.
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnQuestStateChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnChapterCompleted, UQuestChapter*, Chapter);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnQuestLineCompleted);

/**
 * The party's progress through the quest line. Lives on ACoopGameState — server
 * evaluates, everyone displays.
 *
 * The one rule this system obeys: it observes, it never gates. The door is not
 * locked because a quest says so — the door checks for the key in the player's
 * inventory itself, exactly as it would if there were no quest system at all,
 * and this watches that happen and ticks a box. A goal that fails to tick is
 * then a cosmetic problem rather than a party locked out of their own game.
 *
 * Progress is shared, not per-player. One player flicking the lever wins the
 * game for everyone, so there is no sensible per-player reading of it. The
 * GameState is also the only thing that survives a death and respawn, which
 * hands the player a brand-new pawn and a brand-new inventory component.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UQuestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UQuestComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	// Set on BP_CoopGameState. A class default, so it is identical on every
	// machine and never has to replicate.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Quest")
	TObjectPtr<UQuestLine> QuestLine;

	// How long the finished chapter stays on screen before the next one takes
	// its place. Not cosmetic padding — without it the panel swaps on the same
	// frame the last goal ticks, so the player never sees the thing they just
	// did get ticked off.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Quest", meta = (ClampMin = "0.0"))
	float ChapterAdvanceDelay = 2.0f;

	// Server only. Starts watching this player's backpack and hotbar, and adds
	// them to the party the item counts are summed over. Called by the pawn from
	// its own BeginPlay.
	void WatchPlayer(APlayerCharacter* _Player);

	// Server only. Something in the world happened. Ignored unless the current
	// chapter has an incomplete WorldEvent goal carrying this tag.
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void ReportEvent(FGameplayTag _EventTag);

	// Blueprint convenience so a door doesn't have to dig the game state out for
	// itself. Does nothing on a client, which is the right answer — the
	// interaction that opened the door already ran on the server.
	UFUNCTION(BlueprintCallable, Category = "Quest",
		meta = (WorldContext = "_WorldContextObject"))
	static void ReportQuestEvent(const UObject* _WorldContextObject, FGameplayTag _EventTag);

	// Server only. Ends the line from wherever it currently is, skipping every
	// chapter still outstanding. Takes ChapterAdvanceDelay first, the same as a
	// chapter completing normally, so whatever the pull just ticked is on screen
	// for a moment before the win screen covers it.
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void CompleteLine();

	// Blueprint convenience for CompleteLine, matching ReportQuestEvent
	UFUNCTION(BlueprintCallable, Category = "Quest",
		meta = (WorldContext = "_WorldContextObject"))
	static void CompleteQuestLine(const UObject* _WorldContextObject);

	//
	// What the panel reads. All valid on clients.
	//

	UFUNCTION(BlueprintPure, Category = "Quest")
	UQuestChapter* GetCurrentChapter() const;

	UFUNCTION(BlueprintPure, Category = "Quest")
	int32 GetGoalProgress(int32 _GoalIndex) const;

	// Every goal's progress at once, indexed to match the chapter's Goals array.
	// What the panel refreshes from, so it reads one array rather than calling
	// across per row.
	const TArray<int32>& GetAllGoalProgress() const { return Progress.GoalProgress; }

	UFUNCTION(BlueprintPure, Category = "Quest")
	bool IsQuestLineComplete() const;

	UPROPERTY(BlueprintAssignable, Category = "Quest")
	FOnQuestStateChanged OnQuestStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "Quest")
	FOnChapterCompleted OnChapterCompleted;

	// Fires once the last chapter is done. The game carries on afterwards.
	UPROPERTY(BlueprintAssignable, Category = "Quest")
	FOnQuestLineCompleted OnQuestLineCompleted;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_Progress)
	FQuestProgress Progress;

	UFUNCTION()
	void OnRep_Progress();

	// Bound to every watched player's inventory and hotbar. Ignores the slot and
	// re-evaluates the lot — a chapter has a handful of goals and a player has
	// thirty slots, so working out whether a re-evaluation was needed costs more
	// than running one.
	UFUNCTION()
	void HandleSlotChanged(int32 _SlotIndex);

private:
	// Server. Recomputes every goal in the current chapter and starts the
	// advance if they are all met. The only thing that writes Progress.
	void EvaluateChapter();

	// Sum of this item across every live watched player's backpack and hotbar
	int32 CountPartyItems(const UItemDefinition* _ItemDef) const;

	// Server. Moves to the next chapter, sizes its progress array and evaluates
	// it — a new chapter can already be partly or wholly done the moment it
	// starts, if the party is already carrying the goods.
	void AdvanceChapter();

	// Server. Puts the index past the last chapter and announces it. What
	// CompleteLine's timer lands on.
	void FinishQuestLine();

	// The game state's quest component, or null if the game state hasn't
	// replicated down yet. What both static helpers look up through.
	static UQuestComponent* FindQuestComponent(const UObject* _WorldContextObject);

	// Sets the progress array to the current chapter's goal count, zeroed
	void ResetProgressForCurrentChapter();

	// Number of goals in the current chapter, or 0 if there isn't one
	int32 GetCurrentGoalCount() const;

	// Weak, and pruned as they go null. A dead player's pawn is destroyed and
	// drops out of the count on its own, and the respawned one registers itself
	// in its own BeginPlay — which is why nothing here ever unregisters.
	//
	// Mutable so the pruning can happen inside CountPartyItems, which is the
	// only place that walks the list and so the only place that finds out an
	// entry has gone.
	mutable TArray<TWeakObjectPtr<APlayerCharacter>> WatchedPlayers;

	// Set while the finished chapter is being left on screen, so a further
	// evaluation during the delay doesn't queue a second advance
	bool bAdvancePending = false;

	FTimerHandle AdvanceTimer;
};
