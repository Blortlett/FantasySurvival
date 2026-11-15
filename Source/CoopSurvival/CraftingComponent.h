// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CraftingComponent.generated.h"

class APlayerCharacter;
class UCraftingCatalog;
class UCraftingRecipe;
class UItemDefinition;

// Fired whenever the queue changes, on the server and on the owning client
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCraftingQueueChanged);

USTRUCT(BlueprintType)
struct FCraftingQueueEntry
{
    GENERATED_BODY()

    // Names the entry for a cancel request. Unique for the life of the component.
    UPROPERTY(BlueprintReadOnly, Category = "Crafting")
    int32 EntryId = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly, Category = "Crafting")
    TObjectPtr<UCraftingRecipe> Recipe = nullptr;

    // Crafts left to run, including the one in progress
    UPROPERTY(BlueprintReadOnly, Category = "Crafting")
    int32 UnitsRemaining = 0;

    // Server world time the craft in progress finishes. Zero until the entry
    // reaches the front of the queue.
    UPROPERTY(BlueprintReadOnly, Category = "Crafting")
    double UnitEndTime = 0.0;
};

/**
 * The player's crafting queue.
 *
 * Queueing a craft spends its whole cost up front, from the backpack and then
 * the hotbar. Only the entry at the front counts down; each finished craft is
 * stowed in the player's inventory, or dropped at their feet if there is no
 * room. Cancelling an entry refunds the crafts it has not finished yet.
 *
 * Lives on APlayerCharacter, whose inventories it pays from and delivers to.
 * The queue replicates to the owning client only.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UCraftingComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UCraftingComponent();

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // Spends Amount crafts' worth of the recipe's ingredients and queues them.
    // Ignored if the player cannot afford all of it or the queue is full.
    UFUNCTION(Server, Reliable, WithValidation)
    void Server_QueueCraft(int32 RecipeIndex, int32 Amount);

    // Removes the entry and refunds its unfinished crafts
    UFUNCTION(Server, Reliable, WithValidation)
    void Server_CancelCraft(int32 EntryId);

    // Server only. Cancels and refunds every entry.
    void CancelAll();

    UFUNCTION(BlueprintPure, Category = "Crafting")
    UCraftingCatalog* GetCatalog() const { return Catalog; }

    UFUNCTION(BlueprintPure, Category = "Crafting")
    const TArray<FCraftingQueueEntry>& GetQueue() const { return Queue; }

    UFUNCTION(BlueprintPure, Category = "Crafting")
    bool IsQueueFull() const { return Queue.Num() >= MaxQueueEntries; }

    UFUNCTION(BlueprintPure, Category = "Crafting")
    int32 GetMaxCraftAmount() const { return MaxCraftAmount; }

    // How many of _ItemDef the player carries, backpack and hotbar together
    UFUNCTION(BlueprintPure, Category = "Crafting")
    int32 CountCarried(const UItemDefinition* _ItemDef) const;

    // The most crafts of _Recipe the player can pay for right now, capped at
    // MaxCraftAmount
    UFUNCTION(BlueprintPure, Category = "Crafting")
    int32 GetMaxAffordable(const UCraftingRecipe* _Recipe) const;

    // The highest workbench level in range of the player, or 0 when no
    // workbench is. Read off the registry every machine keeps, so the owning
    // client and the server give the same answer.
    UFUNCTION(BlueprintPure, Category = "Crafting")
    int32 GetAvailableWorkbenchLevel() const;

    // Whether _Recipe's workbench requirement is met where the player stands.
    // Says nothing about whether they can afford it.
    UFUNCTION(BlueprintPure, Category = "Crafting")
    bool MeetsWorkbenchRequirement(const UCraftingRecipe* _Recipe) const;

    // Seconds left on the craft in progress for _Entry, or zero if it has not
    // started
    UFUNCTION(BlueprintPure, Category = "Crafting")
    float GetUnitTimeRemaining(const FCraftingQueueEntry& _Entry) const;

    UPROPERTY(BlueprintAssignable, Category = "Crafting")
    FOnCraftingQueueChanged OnQueueChanged;

protected:
    // Every recipe this player can craft. The same asset on every machine,
    // since requests name recipes by index into it.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting")
    TObjectPtr<UCraftingCatalog> Catalog;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting", meta = (ClampMin = "1"))
    int32 MaxQueueEntries = 8;

    // Crafts allowed in a single queue entry
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crafting", meta = (ClampMin = "1"))
    int32 MaxCraftAmount = 999;

    UPROPERTY(ReplicatedUsing = OnRep_Queue)
    TArray<FCraftingQueueEntry> Queue;

    UFUNCTION()
    void OnRep_Queue();

private:
    APlayerCharacter* GetPlayer() const;

    double GetServerTime() const;

    // The recipe's ingredients for _Amount crafts, one total per item
    static TMap<UItemDefinition*, int32> GetTotalCost(const UCraftingRecipe& _Recipe, int32 _Amount);

    // Starts the timer for the front entry, or stops it if the queue is empty
    void StartNextUnit();

    // Timer callback. Delivers one craft of the front entry and moves on.
    void FinishUnit();

    // Returns an entry's unfinished crafts to the player. Whatever does not fit
    // is added to _OutOverflow.
    void RefundEntry(const FCraftingQueueEntry& _Entry, TArray<TPair<UItemDefinition*, int32>>& _OutOverflow);

    void BroadcastQueueChanged();

    FTimerHandle UnitTimer;

    int32 NextEntryId = 0;
};
