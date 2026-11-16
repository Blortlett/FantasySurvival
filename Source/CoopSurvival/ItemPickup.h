// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractionInterface.h"

#include "ItemPickup.generated.h"

class UItemDefinition;
class UStaticMeshComponent;

/**
 * A dropped stack lying on the ground. Looking at it and pressing E hands it to
 * the player through APlayerCharacter::StowItem — no panel, the same routing as
 * a harvest or a craft. Whatever doesn't fit stays on the ground.
 *
 * One item type per pickup, in any quantity: more of the same dropped nearby
 * tops this one up rather than standing up another actor.
 *
 * The mesh is the item's own (UItemDefinition::GetPickupMesh), or the fallback
 * sack from UInventorySettings for an item with none. Only the item replicates;
 * every machine picks the mesh from it.
 *
 * The server places a pickup where its throw lands, straight away. The throw
 * itself is cosmetic: the origin, launch velocity and start time replicate once
 * with the actor, and each client flies the actor along that arc to the landing
 * spot. No physics and no replicated movement, so a field of loot costs nothing
 * once it has landed. It is dormant from spawn and only flushes when the
 * quantity changes.
 *
 * See Docs/WorldPickupPlan.md.
 */
UCLASS()
class COOPSURVIVAL_API AItemPickup : public AActor, public IInteractionInterface
{
    GENERATED_BODY()

public:
    AItemPickup();

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void BeginPlay() override;
    virtual void Tick(float _DeltaSeconds) override;

    // Hands the stack to the player who pressed E. Server only, reached through
    // APlayerCharacter::Server_Interact, which has already checked reach.
    virtual void OnInteract_Implementation(AActor* _Instigator) override;

    // The item's name alone, in place of the "'E' To Interact" prompt
    virtual FText GetInteractPrompt_Implementation() const override;

    // Server only, between SpawnActorDeferred and FinishSpawning. _ThrowOrigin
    // and _ThrowVelocity describe the arc that ends where the actor is spawned,
    // _FlightSeconds how long it takes.
    void Initialise(UItemDefinition* _Item, int32 _Quantity,
                    const FVector& _ThrowOrigin, const FVector& _ThrowVelocity, float _FlightSeconds);

    // Server only. More of the same item dropped on top of this one.
    void AddQuantity(int32 _Amount);

    UItemDefinition* GetItem() const { return Item; }
    int32 GetQuantity() const { return Quantity; }

protected:
    // Sits on the floor. The mesh hangs off it so the item's
    // PickupMeshTransform can lay it down without moving the actor.
    UPROPERTY(VisibleAnywhere, Category = "Pickup")
    TObjectPtr<USceneComponent> Root;

    // Blocks Visibility so the interact trace finds it, and nothing else, so
    // nobody trips over loot
    UPROPERTY(VisibleAnywhere, Category = "Pickup")
    TObjectPtr<UStaticMeshComponent> Mesh;

    UPROPERTY(ReplicatedUsing = OnRep_Item)
    TObjectPtr<UItemDefinition> Item;

    UPROPERTY(Replicated)
    int32 Quantity = 0;

    // The throw, written once by Initialise and never again
    UPROPERTY(Replicated)
    FVector_NetQuantize ThrowOrigin;

    UPROPERTY(Replicated)
    FVector_NetQuantize ThrowVelocity;

    // Server world time the throw began, or -1 for a pickup that was never thrown
    UPROPERTY(Replicated)
    float ThrowStartTime = -1.0f;

    UPROPERTY(Replicated)
    float FlightSeconds = 0.0f;

    UFUNCTION()
    void OnRep_Item();

    // Sets the mesh and its transform from Item, or the fallback sack
    void ApplyItemMesh();

    // Whether the throw is still in the air by server time
    bool IsInFlight() const;

    double GetServerTime() const;

    // Where the server placed the actor. The flight moves the actor locally on
    // clients and puts it back here when it lands.
    FVector LandingLocation = FVector::ZeroVector;

    FTimerHandle LifetimeTimer;
};
