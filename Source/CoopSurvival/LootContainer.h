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
 */
UCLASS()
class COOPSURVIVAL_API ALootContainer : public AInteractableContainer
{
    GENERATED_BODY()

public:
    ALootContainer(const FObjectInitializer& ObjectInitializer);

protected:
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

    // Stocks the chest the first time it's opened
    virtual void OnBeforeOpened(AActor* _Instigator) override;

    // Rolls LootTable into the inventory. Server only, and does nothing once
    // the chest has already been stocked.
    void SpawnLoot();

    // Whether this chest has been stocked. Server side only — a client never
    // needs to know, it just sees the slots that came out of it.
    bool bLootSpawned = false;
};
