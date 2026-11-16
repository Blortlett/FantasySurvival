#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "InteractionInterface.h"

#include "LockedDoor.generated.h"

class UItemDefinition;
class UStaticMeshComponent;

// Fired on every machine when the door opens. The sound and anything else
// watching hang off this rather than polling IsOpen.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDoorOpenChanged, bool, bIsOpen);

/**
 * A door placed by hand in a level, such as one in a static ruin, that opens for
 * a player carrying the right item. Not part of the building system.
 *
 * The door decides for itself whether it opens. It reads the interacting
 * player's backpack and hotbar for RequiredKey and answers yes or no — it never
 * asks the quest system for permission, and it works exactly the same with no
 * quest line set at all. Reporting OpenedEventTag afterwards is the last thing
 * it does and nothing depends on the result, so a broken quest can tick no
 * boxes but can never lock the party out of their own game.
 *
 * Opening uses up one RequiredKey from the opener, and is one way and permanent.
 * Once open the door stays open for the rest of the session, so nobody needs the
 * key again to get back through.
 *
 * The swing is done here rather than in the Blueprint, so that it runs on a
 * dedicated server as well and the door's collision actually moves out of the
 * doorway. The whole DoorMesh turns about its own pivot; any frame belongs to
 * the surrounding level geometry. The time the door opened replicates alongside
 * bIsOpen, so a player who arrives mid-swing picks it up part way through and
 * one who arrives later sees it already open.
 */
UCLASS()
class COOPSURVIVAL_API ALockedDoor : public AActor, public IInteractionInterface
{
    GENERATED_BODY()

public:
    ALockedDoor();

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void PostInitializeComponents() override;
    virtual void Tick(float _DeltaSeconds) override;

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
    // a door that will not move is a hard mistake to spot. Its pivot is the
    // hinge.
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

    // Degrees DoorMesh turns about the vertical axis to open, measured from the
    // rotation it is placed with. Negative swings it the other way.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
    float OpenYaw = 90.f;

    // Seconds the swing takes. Zero snaps it open.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "0.0", Units = "s"))
    float SwingDuration = 1.2f;

    UPROPERTY(ReplicatedUsing = OnRep_IsOpen)
    bool bIsOpen = false;

    // Server world time at which the door opened, from AGameStateBase. Lets a
    // client work out how far through the swing the door already is.
    UPROPERTY(Replicated)
    double OpenedAtServerTime = 0.0;

    UFUNCTION()
    void OnRep_IsOpen();

    // Starts the swing and fires the Blueprint event. Runs on every machine —
    // the server from OnInteract, clients from OnRep_IsOpen, since OnRep never
    // runs on the machine that made the change and a listen-server host would
    // otherwise watch its own door stay shut.
    void ApplyOpenState();

    // Places DoorMesh _Alpha of the way from closed (0) to open (1)
    void SetSwingAlpha(float _Alpha);

    // Cosmetic hook for sound or effects. The swing itself is already handled.
    UFUNCTION(BlueprintImplementableEvent, Category = "Door")
    void OnDoorStateChanged(bool _bOpen);

    // A rattle for a locked handle. Multicast rather than sent to the one
    // player, because the door is not owned by anybody and cannot route a
    // client RPC — and everyone nearby hearing it is the better outcome anyway.
    UFUNCTION(NetMulticast, Unreliable)
    void Multicast_LockedFeedback();

    UFUNCTION(BlueprintImplementableEvent, Category = "Door")
    void OnLockedAttempt();

private:
    // DoorMesh's relative rotation as placed, taken before any replication
    // can open the door
    FQuat ClosedRotation = FQuat::Identity;

    float SwingAlpha = 0.f;
};
