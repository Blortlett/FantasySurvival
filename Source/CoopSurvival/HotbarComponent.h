// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InventoryComponent.h"

#include "HotbarComponent.generated.h"

class UItemDefinition;

// Fired when the held item changes, on the server and on every client — remote
// players need this too, so their copy of you shows the right thing in hand.
// A NewSlotIndex of INDEX_NONE means nothing is held.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnActiveSlotChanged, int32, NewSlotIndex, int32, OldSlotIndex);

// Fired on the server only, just before the item is taken off the stack, so
// listeners can still read its data.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHotbarItemUsed, UItemDefinition*, ItemDef, int32, SlotIndex);

/**
 * A six-slot inventory the player triggers with the number keys.
 *
 * Slots, stacking, moving and replication are all inherited unchanged, so the
 * hotbar holds full stacks exactly like the backpack does. The only things
 * added are the active (held) slot and the "slot N was pressed" entry point.
 *
 * What pressing a slot actually *does* is deliberately not decided here. This
 * component works out whether the item is held or used up, tracks which slot
 * is active, and hands the item to whoever is listening — see
 * UEquipmentComponent for the end of that chain.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UHotbarComponent : public UInventoryComponent
{
	GENERATED_BODY()

public:
	UHotbarComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	// The hotbar is always exactly this many slots
	static constexpr int32 HotbarSlotCount = 6;

	// A number key was pressed. Safe to call from the owning client — the
	// server decides what happens.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_UseSlot(int32 SlotIndex);

	// Which slot is currently held, or INDEX_NONE if the player's hands are empty
	UFUNCTION(BlueprintPure, Category = "Hotbar")
	int32 GetActiveSlotIndex() const { return ActiveSlotIndex; }

	// Item in the active slot, or null if nothing is held
	UFUNCTION(BlueprintPure, Category = "Hotbar")
	UItemDefinition* GetActiveItem() const;

	UPROPERTY(BlueprintAssignable, Category = "Hotbar")
	FOnActiveSlotChanged OnActiveSlotChanged;

	UPROPERTY(BlueprintAssignable, Category = "Hotbar")
	FOnHotbarItemUsed OnItemUsed;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_ActiveSlotIndex)
	int32 ActiveSlotIndex = INDEX_NONE;

	UFUNCTION()
	void OnRep_ActiveSlotIndex(int32 OldSlotIndex);

	// Server side. Broadcasts and replicates the change, does nothing if the
	// slot is already active.
	void SetActiveSlotIndex(int32 NewSlotIndex);

	// Bound to the inherited OnSlotChanged so the held item can't outlive being
	// dragged out of its slot, used up, or swapped for something else.
	UFUNCTION()
	void HandleSlotChanged(int32 SlotIndex);

private:
	// What the active slot held last time it changed. Lets HandleSlotChanged
	// tell "the item was swapped out" apart from "the stack count moved",
	// which shouldn't unequip anything.
	UPROPERTY()
	TObjectPtr<UItemDefinition> ActiveItemDef = nullptr;
};
