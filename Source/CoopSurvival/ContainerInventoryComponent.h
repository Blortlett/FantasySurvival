// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InventoryComponent.h"

#include "ContainerInventoryComponent.generated.h"

/**
 * An inventory that lives on a world actor instead of on a player.
 *
 *
 * A player's own components are reachable because the player owns them. Nobody
 * owns a container, so access is granted explicitly: a player is registered as
 * a viewer when they open it and dropped when they close it, walk away or die.
 * The viewer list is server side and never replicated — a client asking to move
 * an item can name any component it likes, so the answer has to be worked out
 * somewhere the client can't reach.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class COOPSURVIVAL_API UContainerInventoryComponent : public UInventoryComponent
{
    GENERATED_BODY()

public:
    UContainerInventoryComponent();

    // How close a viewer has to stay to keep reaching in. Re-checked on every
    // transfer, so walking away ends the transaction even while the panel is
    // still up on their screen.
    UPROPERTY(EditDefaultsOnly, Category = "Container")
    float MaxUseDistance = 400.0f;

    // Whether items may be put in, as opposed to only taken out. Off by default:
    // Loot chests should not accept items
    UPROPERTY(EditDefaultsOnly, Category = "Container")
    bool bAcceptsDeposits = false;

    virtual bool CanBeAccessedBy(const AActor* _Requester) const override;

    // Adds the deposit rule to the inherited one. A viewer standing close
    // enough may put items in, but only if this container takes them at all.
    virtual bool CanTransferFrom(const UInventoryComponent* SourceInventory) const override;

    // Server only. Idempotent — opening a container twice doesn't register the
    // same player twice.
    void AddViewer(AActor* _Viewer);
    void RemoveViewer(AActor* _Viewer);

    // Whether anyone currently has this container open
    UFUNCTION(BlueprintPure, Category = "Container")
    bool HasViewers() const;

    // Who currently has this container open. Server only, like the list itself.
    const TArray<TWeakObjectPtr<AActor>>& GetViewers() const { return Viewers; }

private:
    // Weak — a viewer can die, disconnect or be destroyed while registered,
    // and a container has no reason to keep their pawn alive
    TArray<TWeakObjectPtr<AActor>> Viewers;
};
