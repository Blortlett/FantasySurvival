#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "InteractionInterface.h"

#include "LockedDoor.generated.h"

class UItemDefinition;
class UStaticMeshComponent;

// Fired on every machine when the door opens. The swing, the sound and anything
// else watching hang off this rather than polling IsOpen.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDoorOpenChanged, bool, bIsOpen);

/**
 * A door that opens for a player carrying the right item.
 *
 * The door decides for itself whether it opens. It reads the interacting
 * player's backpack and hotbar for RequiredKey and answers yes or no — it never
 * asks the quest system for permission, and it works exactly the same with no
 * quest line set at all. Reporting OpenedEventTag afterwards is the last thing
 * it does and nothing depends on the result, so a broken quest can tick no
 * boxes but can never lock the party out of their own game.
 *
 * Opening is one way and permanent. Once open the door stays open for the rest
 * of the session, so a player who drops the key on the far side is not trapped.
 *
 * The C++ owns the rule and the replicated state; the Blueprint owns the
 * movement. bIsOpen replicates, every machine runs OnDoorStateChanged, and a
 * timeline in the subclass swings the mesh.
 */
UCLASS()
class COOPSURVIVAL_API ALockedDoor : public AActor, public IInteractionInterface
{
    GENERATED_BODY()

public:
    ALockedDoor();

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // Server only, reached through APlayerCharacter::Server_Interact
    virtual void OnInteract_Implementation(AActor* _Instigator) override;

    UFUNCTION(BlueprintPure, Category = "Door")
    bool IsOpen() const { return bIsOpen; }

    // Whether _Actor is carrying what this door asks for, counting their
    // backpack and their hotbar. Reads replicated slots, so it is correct on
    // clients too and a prompt can say "locked" before anyone presses anything.
    UFUNCTION(BlueprintPure, Category = "Door")
    bool HasKey(AActor* _Actor) const;

    UPROPERTY(BlueprintAssignable, Category = "Door")
    FOnDoorOpenChanged OnOpenChanged;

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
    TObjectPtr<USceneComponent> DoorRoot;

    // Movable, because a Static mesh component cannot be rotated at runtime and
    // a door that will not move is a hard mistake to spot.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
    TObjectPtr<UStaticMeshComponent> DoorMesh;

    // What opens this door. Left unset the door is unlocked and opens for
    // anyone who interacts with it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
    TObjectPtr<UItemDefinition> RequiredKey;

    // Reported once, the moment the door opens. Authored rather than named in
    // C++ so the tag list stays the only place these are written down.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
    FGameplayTag OpenedEventTag;

    UPROPERTY(ReplicatedUsing = OnRep_IsOpen)
    bool bIsOpen = false;

    UFUNCTION()
    void OnRep_IsOpen();

    // Broadcasts and fires the Blueprint event. Runs on every machine — the
    // server from OnInteract, clients from OnRep_IsOpen, since OnRep never runs
    // on the machine that made the change and a listen-server host would
    // otherwise watch its own door stay shut.
    void ApplyOpenState();

    // The swing. Implemented in the Blueprint subclass.
    UFUNCTION(BlueprintImplementableEvent, Category = "Door")
    void OnDoorStateChanged(bool _bOpen);

    // A rattle for a locked handle. Multicast rather than sent to the one
    // player, because the door is not owned by anybody and cannot route a
    // client RPC — and everyone nearby hearing it is the better outcome anyway.
    UFUNCTION(NetMulticast, Unreliable)
    void Multicast_LockedFeedback();

    UFUNCTION(BlueprintImplementableEvent, Category = "Door")
    void OnLockedAttempt();
};
