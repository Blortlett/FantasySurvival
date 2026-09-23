// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InteractableContainer.h"

#include "LootContainer.generated.h"

class ULootTable;

/**
 * A chest the player can loot.
 *
 * The loot is not placed in the level — the chest stocks itself from its loot
 * table the first time somebody opens it, so what's inside is decided at the
 * moment of opening rather than at level load.
 *
 * The opening itself, and everyone allowed to reach in, is AInteractableContainer's.
 *
 * Emptying one runs the same cycle a spent resource node does, for the same
 * reasons and through the same subsystem:
 *
 *   last item taken
 *     -> bEmptied, replicated
 *     -> ApplyEmptiedState() on the server and, through OnRep, everywhere else
 *     -> hidden, collision off, so an empty chest cannot be opened again
 *     -> DespawnDelay seconds, and however much longer somebody keeps its panel up
 *     -> the respawn subsystem is told, and the actor is destroyed
 *
 * What comes back is a **new actor of this class**, which is what makes the
 * restock free: bLootSpawned starts false on it, so the next player to open it
 * rolls a fresh batch. Nothing carries over and nothing has to be reset.
 */
UCLASS()
class COOPSURVIVAL_API ALootContainer : public AInteractableContainer
{
    GENERATED_BODY()

public:
    ALootContainer(const FObjectInitializer& ObjectInitializer);

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintPure, Category = "Container")
    bool IsEmptied() const { return bEmptied; }

protected:
    virtual void BeginPlay() override;

    // What this chest rolls when it stocks itself. Left unset, the chest opens
    // empty — useful for a plain storage box.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container")
    TObjectPtr<ULootTable> LootTable;

    // Whether emptying this container takes it out of the world for a while and
    // then restocks it. A chest that exists to hand out loot does; one the
    // players fill themselves is meant to sit there empty until somebody puts
    // something in it. Read by the restock cycle.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Container")
    bool bHideWhenEmptied = true;

    // How long the emptied chest stays before it is destroyed. Room for whatever
    // BP_OnEmptied wants to play; nothing is being animated, so it is much
    // shorter than a falling tree's.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Container", meta = (ClampMin = "0.0"))
    float DespawnDelay = 2.0f;

    // How long after that before a fresh one takes its place. Zero never
    // returns, on the same terms as AResourceNode::RespawnDelay.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Container", meta = (ClampMin = "0.0"))
    float RespawnDelay = 300.0f;

    // Set once the last item is out. Replicated rather than acted on in the
    // server-side handler alone, because hiding the chest and dropping its
    // collision has to happen on every machine — the same mistake the old tree
    // made when it swapped its meshes in a death handler only the host ran.
    UPROPERTY(ReplicatedUsing = OnRep_Emptied, BlueprintReadOnly, Category = "Container")
    bool bEmptied = false;

    UFUNCTION()
    void OnRep_Emptied();

    // Everything an emptied chest does to itself, on every machine. Collision
    // goes with the visibility: the interact trace runs on the visibility
    // channel, so a hidden chest left collidable is an invisible thing players
    // bump into and open.
    virtual void ApplyEmptiedState();

    // For the Blueprint half of the same moment — a puff of dust, a lid slam.
    // Fires on every machine, after ApplyEmptiedState has run.
    UFUNCTION(BlueprintImplementableEvent, Category = "Container", meta = (DisplayName = "On Emptied"))
    void BP_OnEmptied();

    // Bound to the inventory's OnSlotChanged on the server, which fires there on
    // every mutation as well as on clients when the slots replicate
    UFUNCTION()
    void HandleSlotChanged(int32 _SlotIndex);

    // Starts the cycle if this chest is stocked, empty, and one that hides.
    // Server only, and safe to call more than once.
    void CheckEmptied();

    // Books the return and destroys the actor. Server side, on the despawn
    // timer.
    void FinishDespawn();

    // Stocks the chest the first time it's opened
    virtual void OnBeforeOpened(AActor* _Instigator) override;

    // Rolls LootTable into the inventory. Server only, and does nothing once
    // the chest has already been stocked.
    void SpawnLoot();

    // Whether this chest has been stocked. Server side only — a client never
    // needs to know, it just sees the slots that came out of it.
    bool bLootSpawned = false;

    FTimerHandle DespawnTimer;

    // When the despawn stops waiting for the panel to close. An emptied chest is
    // held alive while somebody still has it open, since destroying the actor out
    // from under a panel leaves that panel painting slots whose component has
    // gone — but a viewer is only dropped when their client asks, so the wait
    // needs an end.
    double ViewerWaitDeadline = 0.0;

    // How often the despawn asks again whether the panel has closed
    static constexpr float ViewerRecheckDelay = 1.0f;

    // Longest the despawn will wait on an open panel before going anyway
    static constexpr float MaxViewerWaitSeconds = 30.0f;
};
