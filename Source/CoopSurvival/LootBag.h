// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InteractableContainer.h"

#include "LootBag.generated.h"

class UInventoryComponent;

/**
 * What a player leaves on the ground when they die.
 *
 * Two inventories rather than one. The player had a backpack and a hotbar, and
 * the bag keeps them apart so that walking back to your body means reading the
 * same two grids you were looking at when you died, in the same slot positions —
 * not one pile you have to sort out again. The inherited Inventory is the
 * backpack, since that is the one the controller points the panel at without
 * being told anything; ULootBagWidget puts the hotbar half in a nested panel.
 *
 * Nothing may be put in. Both inventories leave UContainerInventoryComponent's
 * bAcceptsDeposits off, so the only things that ever reach a bag are the ones
 * TakeContentsFrom moved in on the server at the moment of death. That refusal
 * covers the bag's own two halves as well — an item in the hotbar grid cannot be
 * dragged into the backpack grid, which is the whole point of keeping them apart.
 *
 * A bag is sized to what it is about to hold, which it cannot be by the time it
 * exists: the slots are built in BeginPlay. So it is spawned deferred — see
 * APlayerCharacter::DropLootBag, which is the only thing that makes one.
 *
 * It goes when it is empty and nobody is looking in it, or when Lifetime runs
 * out, whichever comes first.
 */
UCLASS()
class COOPSURVIVAL_API ALootBag : public AInteractableContainer
{
    GENERATED_BODY()

public:
    ALootBag(const FObjectInitializer& ObjectInitializer);

    virtual void BeginPlay() override;

    // Both halves, so a viewer opening the bag is registered against each of
    // them and closing it drops both
    virtual TArray<UContainerInventoryComponent*> GetInventories() const override;

    // The dead player's backpack. The inherited inventory, so the panel the
    // controller opens shows this half without any of it knowing about bags.
    UFUNCTION(BlueprintPure, Category = "Loot Bag")
    UContainerInventoryComponent* GetBackpackInventory() const { return Inventory; }

    UFUNCTION(BlueprintPure, Category = "Loot Bag")
    UContainerInventoryComponent* GetHotbarInventory() const { return HotbarInventory; }

    // Server only, and before FinishSpawning — the slots are built in BeginPlay
    // and there is no resizing them afterwards. Sizing the bag to the player it
    // came off rather than to a number typed into its Blueprint is what stops a
    // backpack that grows later from quietly dropping its last few slots.
    void PrepareForContents(int32 _BackpackSlots, int32 _HotbarSlots);

    // Server only. Empties both of the player's inventories into this bag, slot
    // for slot, so their things are laid out the way they left them.
    void TakeContentsFrom(UInventoryComponent* _Backpack, UInventoryComponent* _Hotbar);

    // Re-checks whether there is anything left once a looter closes the panel
    virtual void CloseFor(AActor* _Viewer) override;

protected:
    // The dead player's hotbar. Separate from the inherited inventory rather
    // than a reserved range of slots inside it, because "these six are the
    // hotbar" is a rule every transfer would have to be taught, and two
    // components already say it.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot Bag")
    TObjectPtr<UContainerInventoryComponent> HotbarInventory;

    // How long a bag nobody has touched stays in the world, or forever at zero.
    // Opening it starts the clock again, so a bag is never pulled out from under
    // somebody looting it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot Bag", meta = (ClampMin = "0.0"))
    float Lifetime = 300.0f;

    // Keeps the bag alive while it is being looted
    virtual void OnBeforeOpened(AActor* _Instigator) override;

    // Bound to both inventories on the server, so the last item leaving is what
    // takes the bag with it
    UFUNCTION()
    void HandleSlotChanged(int32 _SlotIndex);

    // Whether both halves are empty
    bool IsEmpty() const;

    // Destroys the bag once there is nothing left in it and nobody has it open.
    // The viewer check is what stops a bag vanishing out from under the panel
    // of the player who just took the last thing out of it.
    void DestroyIfSpent();

private:
    // Moves every non-empty slot of _From into the same slot index of _To.
    // Server only, and both components have to be the same size for the slot
    // positions to survive — anything that will not fit its own index goes
    // wherever there is room rather than being left on the body.
    static void MoveContents(UInventoryComponent* _From, UInventoryComponent* _To);
};
