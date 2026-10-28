// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "QuickMoveComponent.generated.h"

class UInventoryComponent;
class UItemDefinition;

/**
 * The countdowns behind right-click quick-moves. Right-clicking a slot starts
 * one, and when it runs out the item is sent wherever it belongs — see
 * APlayerCharacter::Server_QuickMoveItem and Docs/SlicePolishPass1.md.
 *
 * Lives on the controller, so every panel's slots share the one list and
 * closing any panel can cancel the lot. Client side only: nothing reaches the
 * server until a countdown finishes, and then it is a single RPC. A countdown
 * cancelled by closing the panel costs the server nothing.
 *
 * A countdown is dropped when the panel closes, when its slot stops holding the
 * item it started on, or when the same slot is right-clicked again. Any number
 * of slots can count down at once.
 *
 * Ticks only while a countdown is running.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UQuickMoveComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UQuickMoveComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Starts a countdown on the slot, or cancels the one already running there.
	// Does nothing for an empty slot.
	void Toggle(UInventoryComponent* _Inventory, int32 _SlotIndex);

	// Drops every countdown without moving anything
	void CancelAll();

	// How much of the slot's countdown is left, from 1 at the click down to 0,
	// or a negative number with none running. What the slot's ring is drawn
	// from.
	float GetRemainingFraction(const UInventoryComponent* _Inventory, int32 _SlotIndex) const;

private:
	struct FPendingMove
	{
		TWeakObjectPtr<UInventoryComponent> Inventory;
		int32 SlotIndex = INDEX_NONE;

		// What the slot held at the click. The countdown is dropped if the slot
		// holds anything else, and the server refuses the move on the same terms.
		TWeakObjectPtr<UItemDefinition> ItemDef;

		double StartTime = 0.0;
	};

	TArray<FPendingMove> PendingMoves;

	int32 FindPending(const UInventoryComponent* _Inventory, int32 _SlotIndex) const;

	// Sends the move to the server through the possessed pawn
	void Commit(const FPendingMove& _Move);

	double GetNow() const;
	float GetDuration() const;
};
