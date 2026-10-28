// Fill out your copyright notice in the Description page of Project Settings.


#include "QuickMoveComponent.h"

#include "InventoryComponent.h"
#include "InventorySettings.h"
#include "InventoryTypes.h"
#include "ItemDefinition.h"
#include "PlayerCharacter.h"
#include "PlayerCharacterController.h"

#include "Engine/World.h"

UQuickMoveComponent::UQuickMoveComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UQuickMoveComponent::Toggle(UInventoryComponent* _Inventory, int32 _SlotIndex)
{
	if (!IsValid(_Inventory)) { return; }

	const int32 Existing = FindPending(_Inventory, _SlotIndex);
	if (Existing != INDEX_NONE)
	{
		PendingMoves.RemoveAtSwap(Existing);
		return;
	}

	const FInventorySlot* Slot = _Inventory->GetSlot(_SlotIndex);
	if (!Slot || Slot->IsEmpty()) { return; }

	FPendingMove& Move = PendingMoves.AddDefaulted_GetRef();
	Move.Inventory = _Inventory;
	Move.SlotIndex = _SlotIndex;
	Move.ItemDef = Slot->ItemDef;
	Move.StartTime = GetNow();

	SetComponentTickEnabled(true);
}

void UQuickMoveComponent::CancelAll()
{
	PendingMoves.Reset();
	SetComponentTickEnabled(false);
}

float UQuickMoveComponent::GetRemainingFraction(const UInventoryComponent* _Inventory, int32 _SlotIndex) const
{
	const int32 Index = FindPending(_Inventory, _SlotIndex);
	if (Index == INDEX_NONE) { return -1.0f; }

	const float Duration = GetDuration();
	if (Duration <= 0.0f) { return 0.0f; }

	const float Elapsed = static_cast<float>(GetNow() - PendingMoves[Index].StartTime);
	return FMath::Clamp(1.0f - Elapsed / Duration, 0.0f, 1.0f);
}

void UQuickMoveComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const double Now = GetNow();
	const float Duration = GetDuration();

	// Backwards, since finished and stale countdowns come out as it goes
	for (int32 i = PendingMoves.Num() - 1; i >= 0; --i)
	{
		const FPendingMove& Move = PendingMoves[i];

		// Read from the replicated slot, so a stack that moved, emptied or was
		// swapped for something else during the countdown is let go here rather
		// than sent and refused
		const UInventoryComponent* Inventory = Move.Inventory.Get();
		const FInventorySlot* Slot = IsValid(Inventory) ? Inventory->GetSlot(Move.SlotIndex) : nullptr;

		if (!Slot || Slot->IsEmpty() || Slot->ItemDef != Move.ItemDef.Get())
		{
			PendingMoves.RemoveAtSwap(i);
			continue;
		}

		if (Now - Move.StartTime >= Duration)
		{
			Commit(Move);
			PendingMoves.RemoveAtSwap(i);
		}
	}

	if (PendingMoves.Num() == 0)
	{
		SetComponentTickEnabled(false);
	}
}

int32 UQuickMoveComponent::FindPending(const UInventoryComponent* _Inventory, int32 _SlotIndex) const
{
	return PendingMoves.IndexOfByPredicate([_Inventory, _SlotIndex](const FPendingMove& _Move)
	{
		return _Move.Inventory.Get() == _Inventory && _Move.SlotIndex == _SlotIndex;
	});
}

void UQuickMoveComponent::Commit(const FPendingMove& _Move)
{
	APlayerCharacterController* Controller = Cast<APlayerCharacterController>(GetOwner());
	APlayerCharacter* Player = IsValid(Controller) ? Cast<APlayerCharacter>(Controller->GetPawn()) : nullptr;
	if (!IsValid(Player)) { return; }

	Player->Server_QuickMoveItem(_Move.Inventory.Get(), _Move.SlotIndex, _Move.ItemDef.Get(), Controller->GetOpenContainer());
}

double UQuickMoveComponent::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.0;
}

float UQuickMoveComponent::GetDuration() const
{
	return UInventorySettings::Get().QuickMoveSeconds;
}
